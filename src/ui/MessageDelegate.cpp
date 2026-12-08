#include "MessageDelegate.h"

#include "core/SessionModel.h"
#include <QDateTime>
#include <QHash>
#include <QPainter>
#include <QPen>
#include <QTextCharFormat>
#include <QTextLayout>
#include <QTextOption>
#include <QtMath>
#include <algorithm>
#include <array>

namespace openchat {

namespace {
constexpr int kHPad = 14;
constexpr int kFirstTopPad = 4;
constexpr int kGroupTopPad = 10;
constexpr int kGroupedTopPad = 3;
constexpr int kMetaTopPad = 7;
constexpr int kBottomPad = 2;
constexpr qreal kHeaderBodyGap = 2.0;
constexpr qreal kMaxStrokeWidth = 2.4;
constexpr qint64 kGroupWindowMs = 120'000;

QColor colorForSender(const QString &from, bool lightBackdrop) {
  static constexpr std::array<QRgb, 8> kDarkPalette = {
      0xFF60A5FA, // cobalt sky
      0xFF6EE7B7, // soft emerald
      0xFFA78BFA, // violet
      0xFFF472B6, // pink
      0xFFFBBF24, // amber
      0xFF2DD4BF, // teal
      0xFFFB7185, // rose
      0xFF38BDF8, // cyan sky
  };
  static constexpr std::array<QRgb, 8> kLightPalette = {
      0xFF1D4ED8, // deep blue
      0xFF047857, // deep emerald
      0xFF6D28D9, // deep violet
      0xFFBE185D, // deep pink
      0xFFB45309, // deep amber
      0xFF0F766E, // deep teal
      0xFFBE123C, // deep rose
      0xFF0369A1, // deep cyan
  };
  const auto &palette = lightBackdrop ? kLightPalette : kDarkPalette;
  const size_t idx = static_cast<size_t>(qHash(from)) % palette.size();
  return QColor::fromRgba(palette[idx]);
}

bool isGroupedWithPrevious(const QModelIndex &index) {
  if (!index.isValid() || index.row() <= 0) return false;
  if (index.data(SessionModel::KindRole).toString() != QLatin1String("msg")) return false;

  const QModelIndex prev = index.siblingAtRow(index.row() - 1);
  if (!prev.isValid()) return false;
  if (prev.data(SessionModel::KindRole).toString() != QLatin1String("msg")) return false;
  if (prev.data(SessionModel::FromRole).toString() != index.data(SessionModel::FromRole).toString()) {
    return false;
  }
  const qint64 curTs = index.data(SessionModel::TimestampRole).toLongLong();
  const qint64 prevTs = prev.data(SessionModel::TimestampRole).toLongLong();
  const qint64 delta = curTs - prevTs;
  return delta >= 0 && delta <= kGroupWindowMs;
}

struct PreparedText {
  QString text;
  QList<QTextLayout::FormatRange> fills;
  QList<QTextLayout::FormatRange> shadows;
  QList<QTextLayout::FormatRange> strokes;
};

void appendSegment(PreparedText &out,
                   const QString &part,
                   const QFont &font,
                   const QColor &fillColor,
                   const QColor &shadowColor,
                   qreal strokeWidth,
                   int strokeAlpha) {
  if (part.isEmpty()) return;
  const int start = static_cast<int>(out.text.size());
  const int len = static_cast<int>(part.size());

  QTextCharFormat fillFmt;
  fillFmt.setFont(font);
  fillFmt.setForeground(fillColor);
  out.fills.push_back({start, len, fillFmt});

  if (shadowColor.alpha() > 0) {
    QTextCharFormat shadowFmt;
    shadowFmt.setFont(font);
    shadowFmt.setForeground(shadowColor);
    out.shadows.push_back({start, len, shadowFmt});
  }

  if (strokeWidth > 0.05 && strokeAlpha > 0) {
    QColor stroke = strokeColorFor(fillColor);
    stroke.setAlpha(strokeAlpha);
    QTextCharFormat strokeFmt;
    strokeFmt.setFont(font);
    strokeFmt.setForeground(stroke);
    strokeFmt.setTextOutline(QPen(stroke, strokeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    out.strokes.push_back({start, len, strokeFmt});
  }

  out.text += part;
}

qreal layoutLines(QTextLayout &layout, qreal maxWidth) {
  QTextOption textOpt;
  textOpt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
  layout.setTextOption(textOpt);
  layout.beginLayout();
  qreal y = 0.0;
  while (true) {
    QTextLine line = layout.createLine();
    if (!line.isValid()) break;
    line.setLineWidth(maxWidth);
    line.setPosition(QPointF(0.0, y));
    y += line.height();
  }
  layout.endLayout();
  return y;
}

void drawPrepared(QPainter *painter,
                  const QFont &baseFont,
                  const PreparedText &prep,
                  qreal maxWidth,
                  const QPointF &origin) {
  if (!prep.strokes.isEmpty()) {
    QTextLayout strokeLayout(prep.text, baseFont);
    strokeLayout.setFormats(prep.strokes);
    layoutLines(strokeLayout, maxWidth);
    strokeLayout.draw(painter, origin);
  } else if (!prep.shadows.isEmpty()) {
    QTextLayout shadowLayout(prep.text, baseFont);
    shadowLayout.setFormats(prep.shadows);
    layoutLines(shadowLayout, maxWidth);
    shadowLayout.draw(painter, origin + QPointF(0.0, 1.0));
  }

  QTextLayout fillLayout(prep.text, baseFont);
  fillLayout.setFormats(prep.fills);
  layoutLines(fillLayout, maxWidth);
  fillLayout.draw(painter, origin);
}

struct RowRenderData {
  int topPad = kFirstTopPad;
  int bottomPad = kBottomPad;
  bool hasHeader = false;
  PreparedText header;
  PreparedText body;
};

RowRenderData buildRowRenderData(const QModelIndex &index,
                                 const QFont &baseOptionFont,
                                 int fontSizePt,
                                 const QColor &bgColor,
                                 qreal bgOpacity) {
  const bool lightBackdrop = (bgOpacity >= 0.45 && bgColor.lightness() > 160);
  const qreal transparentFactor = std::clamp((0.35 - bgOpacity) / 0.35, 0.0, 1.0);
  const qreal strokeWidth = kMaxStrokeWidth * transparentFactor;
  const int strokeAlpha = qRound(235.0 * transparentFactor);
  const int shadowAlpha = lightBackdrop
      ? 0
      : qRound(std::clamp(110.0 * (1.0 - bgOpacity * 0.75), 24.0, 110.0));
  const QColor softShadow(0, 0, 0, shadowAlpha);

  QFont bodyFont = baseOptionFont;
  bodyFont.setPointSize(fontSizePt);
  bodyFont.setWeight(QFont::Normal);
  bodyFont.setItalic(false);

  QFont nameFont = bodyFont;
  nameFont.setWeight(QFont::DemiBold);

  QFont timeFont = bodyFont;
  timeFont.setPointSizeF(qMax<qreal>(8.0, fontSizePt * 0.84));
  timeFont.setWeight(QFont::Normal);

  QFont metaFont = bodyFont;
  metaFont.setPointSizeF(qMax<qreal>(8.5, fontSizePt * 0.92));
  metaFont.setWeight(QFont::Normal);

  const QColor bodyColor = lightBackdrop ? QColor(0x0F, 0x17, 0x2A) : QColor(0xE4, 0xE4, 0xE7);
  const QColor timeColor = lightBackdrop ? QColor(0x64, 0x74, 0x8B) : QColor(0x71, 0x71, 0x7A);
  const QColor metaColor = lightBackdrop ? QColor(0x47, 0x55, 0x69) : QColor(0x9C, 0xA3, 0xAF);
  const QColor sysColor = lightBackdrop ? QColor(0x47, 0x55, 0x69) : QColor(0x94, 0xA3, 0xB8);

  const QString kind = index.data(SessionModel::KindRole).toString();
  const QString from = index.data(SessionModel::FromRole).toString();
  const QString body = index.data(SessionModel::BodyRole).toString();
  const qint64 tsMs = index.data(SessionModel::TimestampRole).toLongLong();
  const QString timeStr = QDateTime::fromMSecsSinceEpoch(tsMs).toString(QStringLiteral("HH:mm"));
  const bool isFirst = (index.row() == 0);

  RowRenderData out;
  if (kind == QLatin1String("msg")) {
    const bool grouped = isGroupedWithPrevious(index);
    out.topPad = isFirst ? kFirstTopPad : (grouped ? kGroupedTopPad : kGroupTopPad);
    out.bottomPad = kBottomPad;
    out.hasHeader = !grouped;
    if (out.hasHeader) {
      appendSegment(out.header,
                    from,
                    nameFont,
                    colorForSender(from, lightBackdrop),
                    softShadow,
                    strokeWidth,
                    strokeAlpha);
      appendSegment(out.header,
                    QStringLiteral("  %1").arg(timeStr),
                    timeFont,
                    timeColor,
                    softShadow,
                    strokeWidth,
                    strokeAlpha);
    }
    appendSegment(out.body, body, bodyFont, bodyColor, softShadow, strokeWidth, strokeAlpha);
    return out;
  }

  out.topPad = isFirst ? kFirstTopPad : kMetaTopPad;
  out.bottomPad = kBottomPad + 1;
  out.hasHeader = false;

  QString summary;
  QColor summaryColor = metaColor;
  if (kind == QLatin1String("join")) {
    summary = QStringLiteral("%1 joined").arg(from);
  } else if (kind == QLatin1String("leave")) {
    summary = QStringLiteral("%1 left").arg(from);
  } else {
    summary = body;
    summaryColor = sysColor;
  }

  appendSegment(out.body, summary, metaFont, summaryColor, softShadow, strokeWidth, strokeAlpha);
  appendSegment(out.body,
                QStringLiteral("  %1").arg(timeStr),
                timeFont,
                timeColor,
                softShadow,
                strokeWidth,
                strokeAlpha);
  return out;
}
} // namespace

QColor strokeColorFor(const QColor &fill) {
  int h = 0;
  int s = 0;
  int v = 0;
  int a = 255;
  fill.getHsv(&h, &s, &v, &a);
  // Hue-tinted dark outline gives strong contrast on both bright and dark video frames.
  return QColor::fromHsv(h < 0 ? 0 : h, qMin(s, 220), 20, 240);
}

MessageDelegate::MessageDelegate(int fontSizePt, QObject *parent)
    : QStyledItemDelegate(parent), fontSizePt_(fontSizePt) {}

void MessageDelegate::setFontSizePt(int fontSizePt) {
  fontSizePt_ = fontSizePt;
}

void MessageDelegate::setBackdrop(const QColor &bgColor, qreal bgOpacity) {
  bgColor_ = bgColor.isValid() ? bgColor : QColor(12, 15, 22);
  bgOpacity_ = std::clamp(bgOpacity, 0.0, 1.0);
}

void MessageDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const {
  if (!index.isValid()) return;

  painter->save();
  painter->setRenderHint(QPainter::Antialiasing, true);
  painter->setRenderHint(QPainter::TextAntialiasing, true);

  QFont font = option.font;
  font.setPointSize(fontSizePt_);
  painter->setFont(font);

  const RowRenderData row = buildRowRenderData(index, option.font, fontSizePt_, bgColor_, bgOpacity_);
  const qreal availW = qMax<qreal>(80.0, option.rect.width() - 2 * kHPad);
  qreal y = option.rect.top() + row.topPad;

  if (row.hasHeader) {
    QTextLayout measureHeader(row.header.text, font);
    measureHeader.setFormats(row.header.fills);
    const qreal headerH = layoutLines(measureHeader, availW);
    drawPrepared(painter, font, row.header, availW, QPointF(option.rect.left() + kHPad, y));
    y += headerH + kHeaderBodyGap;
  }

  drawPrepared(painter, font, row.body, availW, QPointF(option.rect.left() + kHPad, y));
  painter->restore();
}

QSize MessageDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const {
  if (!index.isValid()) return {};

  QFont font = option.font;
  font.setPointSize(fontSizePt_);

  const RowRenderData row = buildRowRenderData(index, option.font, fontSizePt_, bgColor_, bgOpacity_);
  const int rectW = option.rect.width() > 0 ? option.rect.width() : 480;
  const qreal availW = qMax<qreal>(80.0, rectW - 2 * kHPad);

  qreal totalH = row.topPad + row.bottomPad;
  if (row.hasHeader) {
    QTextLayout headerLayout(row.header.text, font);
    headerLayout.setFormats(row.header.fills);
    totalH += layoutLines(headerLayout, availW) + kHeaderBodyGap;
  }

  QTextLayout bodyLayout(row.body.text, font);
  bodyLayout.setFormats(row.body.fills);
  totalH += layoutLines(bodyLayout, availW);

  return QSize(rectW, qCeil(totalH));
}

} // namespace openchat
