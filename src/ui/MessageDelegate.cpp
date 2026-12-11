#include "MessageDelegate.h"

#include "core/SessionModel.h"
#include <QDateTime>
#include <QHash>
#include <QPainter>
#include <QPen>
#include <QRegularExpression>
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
constexpr int kCopyBtnWidth = 24;
constexpr int kCopyBtnHeight = 20;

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

bool hasMoreClosingDelims(const QString &s, QChar openChar, QChar closeChar) {
  int balance = 0;
  for (QChar ch : s) {
    if (ch == openChar) ++balance;
    else if (ch == closeChar) --balance;
  }
  return balance < 0;
}

qsizetype trimTrailingUrlPunctuation(const QString &text, qsizetype start, qsizetype len) {
  while (len > 0) {
    const QChar last = text[start + len - 1];
    if (last == QLatin1Char('.') || last == QLatin1Char(',') || last == QLatin1Char(';') ||
        last == QLatin1Char(':') || last == QLatin1Char('!') || last == QLatin1Char('?') ||
        last == QLatin1Char('\'') || last == QLatin1Char('"') || last == QLatin1Char('`')) {
      --len;
      continue;
    }
    if (last == QLatin1Char(')') &&
        hasMoreClosingDelims(text.mid(start, len), QLatin1Char('('), QLatin1Char(')'))) {
      --len;
      continue;
    }
    if (last == QLatin1Char(']') &&
        hasMoreClosingDelims(text.mid(start, len), QLatin1Char('['), QLatin1Char(']'))) {
      --len;
      continue;
    }
    break;
  }
  return len;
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
  bool lightBackdrop = false;
  PreparedText header;
  PreparedText body;
  QList<TextLink> links;
};

RowRenderData buildRowRenderData(const QModelIndex &index,
                                 const QFont &baseOptionFont,
                                 int fontSizePt,
                                 const QColor &bgColor,
                                 qreal bgOpacity,
                                 const QModelIndex &hoveredLinkRow,
                                 int hoveredLinkStart,
                                 int hoveredLinkLength) {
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
  const QColor hoverLinkColor = lightBackdrop ? QColor(0x25, 0x63, 0xEB) : QColor(0x60, 0xA5, 0xFA);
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
  out.lightBackdrop = lightBackdrop;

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

    out.links = detectMessageLinks(body);
    int cursor = 0;
    for (const auto &link : out.links) {
      if (link.start > cursor) {
        appendSegment(out.body,
                      body.mid(cursor, link.start - cursor),
                      bodyFont,
                      bodyColor,
                      softShadow,
                      strokeWidth,
                      strokeAlpha);
      }
      const bool hovered = (hoveredLinkRow.isValid() && index == hoveredLinkRow &&
                            link.start == hoveredLinkStart && link.length == hoveredLinkLength);
      QFont linkFont = bodyFont;
      linkFont.setItalic(true);
      linkFont.setUnderline(hovered);
      appendSegment(out.body,
                    body.mid(link.start, link.length),
                    linkFont,
                    hovered ? hoverLinkColor : bodyColor,
                    softShadow,
                    strokeWidth,
                    strokeAlpha);
      cursor = link.start + link.length;
    }
    if (cursor < body.size()) {
      appendSegment(out.body,
                    body.mid(cursor),
                    bodyFont,
                    bodyColor,
                    softShadow,
                    strokeWidth,
                    strokeAlpha);
    }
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

void paintCopyButton(QPainter *painter,
                     const QRect &btnRect,
                     bool lightBackdrop,
                     bool hovered) {
  if (!btnRect.isValid()) return;
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing, true);

  const QColor pillBg = lightBackdrop
      ? (hovered ? QColor(226, 232, 240, 245) : QColor(241, 245, 249, 225))
      : (hovered ? QColor(39, 46, 63, 240) : QColor(24, 28, 38, 220));
  const QColor pillBorder = hovered
      ? (lightBackdrop ? QColor(37, 99, 235, 190) : QColor(96, 165, 250, 200))
      : (lightBackdrop ? QColor(15, 23, 42, 42) : QColor(255, 255, 255, 34));
  const QColor iconColor = hovered
      ? (lightBackdrop ? QColor(0x25, 0x63, 0xEB) : QColor(0x60, 0xA5, 0xFA))
      : (lightBackdrop ? QColor(0x47, 0x55, 0x69) : QColor(0xA1, 0xA1, 0xAA));

  const QRectF r = QRectF(btnRect).adjusted(0.5, 0.5, -0.5, -0.5);
  painter->setBrush(pillBg);
  painter->setPen(QPen(pillBorder, 1.0));
  painter->drawRoundedRect(r, 5.0, 5.0);

  // Two crisp overlapping page outlines centered inside btnRect.
  const qreal cx = btnRect.center().x() + 0.5;
  const qreal cy = btnRect.center().y() + 0.5;
  painter->setBrush(Qt::NoBrush);
  painter->setPen(QPen(iconColor, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  const QRectF front(cx - 4.5, cy - 2.5, 6.5, 7.5);
  painter->drawRoundedRect(front, 1.2, 1.2);
  painter->drawPolyline(QPolygonF{
      QPointF(cx - 2.0, cy - 2.5),
      QPointF(cx - 2.0, cy - 5.0),
      QPointF(cx + 4.5, cy - 5.0),
      QPointF(cx + 4.5, cy + 2.5),
      QPointF(cx + 2.0, cy + 2.5),
  });

  painter->restore();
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

QList<TextLink> detectMessageLinks(const QString &text) {
  QList<TextLink> links;
  if (text.isEmpty()) return links;

  static const QRegularExpression kUrlRe(
      QStringLiteral(R"((?:https?://|www\.)[^\s<>\"'`]+)"),
      QRegularExpression::CaseInsensitiveOption);

  auto it = kUrlRe.globalMatch(text);
  while (it.hasNext()) {
    const QRegularExpressionMatch match = it.next();
    const qsizetype start = match.capturedStart();
    qsizetype len = match.capturedLength();

    const QString rawMatch = text.mid(start, len);
    const bool isWww = rawMatch.startsWith(QLatin1String("www."), Qt::CaseInsensitive);
    if (isWww && start > 0) {
      const QChar prev = text[start - 1];
      if (prev.isLetterOrNumber() || prev == QLatin1Char('.')) {
        continue;
      }
    }

    len = trimTrailingUrlPunctuation(text, start, len);
    if (len <= (isWww ? 4 : 7)) continue;

    const QString slice = text.mid(start, len);
    const QString candidate = isWww ? QStringLiteral("https://%1").arg(slice) : slice;
    const QUrl url = QUrl::fromUserInput(candidate);
    const QString scheme = url.scheme().toLower();
    if (!url.isValid() || (scheme != QLatin1String("http") && scheme != QLatin1String("https"))) {
      continue;
    }
    const QString host = url.host();
    if (host.isEmpty()) continue;
    if (isWww && host.indexOf(QLatin1Char('.'), 4) <= 4) continue;

    links.push_back({static_cast<int>(start), static_cast<int>(len), url});
  }
  return links;
}

QString copyTextForIndex(const QModelIndex &index) {
  if (!index.isValid()) return {};
  const QString kind = index.data(SessionModel::KindRole).toString();
  const QString from = index.data(SessionModel::FromRole).toString();
  const QString body = index.data(SessionModel::BodyRole).toString();
  if (kind == QLatin1String("msg")) return body;
  if (kind == QLatin1String("join")) return QStringLiteral("%1 joined").arg(from);
  if (kind == QLatin1String("leave")) return QStringLiteral("%1 left").arg(from);
  return body;
}

QString copyFullLineForIndex(const QModelIndex &index) {
  if (!index.isValid()) return {};
  const qint64 tsMs = index.data(SessionModel::TimestampRole).toLongLong();
  const QString timeStr = QDateTime::fromMSecsSinceEpoch(tsMs).toString(QStringLiteral("HH:mm"));
  const QString kind = index.data(SessionModel::KindRole).toString();
  if (kind == QLatin1String("msg")) {
    return QStringLiteral("[%1] %2: %3")
        .arg(timeStr,
             index.data(SessionModel::FromRole).toString(),
             index.data(SessionModel::BodyRole).toString());
  }
  return QStringLiteral("[%1] %2").arg(timeStr, copyTextForIndex(index));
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

void MessageDelegate::setHoverState(const QModelIndex &rowIndex,
                                    bool overCopyButton,
                                    const QModelIndex &linkRow,
                                    int linkStart,
                                    int linkLength) {
  hoveredRow_ = rowIndex.isValid() ? QPersistentModelIndex(rowIndex) : QPersistentModelIndex();
  hoveredCopyButton_ = hoveredRow_.isValid() && overCopyButton;
  hoveredLinkRow_ = linkRow.isValid() ? QPersistentModelIndex(linkRow) : QPersistentModelIndex();
  hoveredLinkStart_ = hoveredLinkRow_.isValid() ? linkStart : -1;
  hoveredLinkLength_ = hoveredLinkRow_.isValid() ? linkLength : 0;
}

void MessageDelegate::clearHoverState() {
  hoveredRow_ = QPersistentModelIndex();
  hoveredCopyButton_ = false;
  hoveredLinkRow_ = QPersistentModelIndex();
  hoveredLinkStart_ = -1;
  hoveredLinkLength_ = 0;
}

QRect MessageDelegate::copyButtonRect(const QModelIndex &index, const QRect &itemRect) const {
  if (!index.isValid() || !itemRect.isValid() || itemRect.width() < kCopyBtnWidth + 2 * kHPad) {
    return {};
  }
  const QString kind = index.data(SessionModel::KindRole).toString();
  const int preferredY = itemRect.top() + (kind == QLatin1String("msg")
                                               ? (index.row() == 0 ? kFirstTopPad : 4)
                                               : (index.row() == 0 ? kFirstTopPad : kMetaTopPad) - 2);
  const int minY = itemRect.top() + 2;
  const int maxY = qMax(minY, itemRect.bottom() - kCopyBtnHeight - 1);
  return QRect(itemRect.right() - kHPad - kCopyBtnWidth + 1,
               std::clamp(preferredY, minY, maxY),
               kCopyBtnWidth,
               kCopyBtnHeight);
}

std::optional<TextLink> MessageDelegate::linkAt(const QModelIndex &index,
                                                const QStyleOptionViewItem &option,
                                                const QPoint &pos) const {
  if (!index.isValid() || !option.rect.contains(pos)) return std::nullopt;
  if (index.data(SessionModel::KindRole).toString() != QLatin1String("msg")) return std::nullopt;
  if (hoveredRow_.isValid() && index == hoveredRow_ && copyButtonRect(index, option.rect).contains(pos)) {
    return std::nullopt;
  }

  QFont font = option.font;
  font.setPointSize(fontSizePt_);

  const RowRenderData row = buildRowRenderData(
      index, option.font, fontSizePt_, bgColor_, bgOpacity_,
      hoveredLinkRow_, hoveredLinkStart_, hoveredLinkLength_);
  if (row.links.isEmpty()) return std::nullopt;

  const qreal availW = qMax<qreal>(80.0, option.rect.width() - 2 * kHPad);
  qreal bodyY = option.rect.top() + row.topPad;
  if (row.hasHeader) {
    QTextLayout headerLayout(row.header.text, font);
    headerLayout.setFormats(row.header.fills);
    bodyY += layoutLines(headerLayout, availW) + kHeaderBodyGap;
  }

  QTextLayout bodyLayout(row.body.text, font);
  bodyLayout.setFormats(row.body.fills);
  layoutLines(bodyLayout, availW);

  const qreal originX = option.rect.left() + kHPad;
  for (int i = 0; i < bodyLayout.lineCount(); ++i) {
    const QTextLine line = bodyLayout.lineAt(i);
    const QRectF lineRect(originX + line.x(), bodyY + line.y(), line.naturalTextWidth(), line.height());
    if (!lineRect.contains(QPointF(pos))) continue;

    const int charIdx = line.xToCursor(pos.x() - originX, QTextLine::CursorOnCharacter);
    if (charIdx < line.textStart() || charIdx >= line.textStart() + line.textLength()) continue;

    for (const auto &link : row.links) {
      if (charIdx >= link.start && charIdx < link.start + link.length) {
        return link;
      }
    }
  }
  return std::nullopt;
}

void MessageDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const {
  if (!index.isValid()) return;

  painter->save();
  painter->setRenderHint(QPainter::Antialiasing, true);
  painter->setRenderHint(QPainter::TextAntialiasing, true);

  QFont font = option.font;
  font.setPointSize(fontSizePt_);
  painter->setFont(font);

  const RowRenderData row = buildRowRenderData(
      index, option.font, fontSizePt_, bgColor_, bgOpacity_,
      hoveredLinkRow_, hoveredLinkStart_, hoveredLinkLength_);

  const bool rowHovered = (hoveredRow_.isValid() && index == hoveredRow_);
  if (rowHovered) {
    painter->save();
    painter->setPen(Qt::NoPen);
    painter->setBrush(row.lightBackdrop ? QColor(0, 0, 0, 12) : QColor(255, 255, 255, 11));
    painter->drawRoundedRect(QRectF(option.rect).adjusted(6.0, 1.0, -6.0, -1.0), 6.0, 6.0);
    painter->restore();
  }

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

  if (rowHovered && !copyTextForIndex(index).isEmpty()) {
    paintCopyButton(painter, copyButtonRect(index, option.rect), row.lightBackdrop, hoveredCopyButton_);
  }

  painter->restore();
}

QSize MessageDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const {
  if (!index.isValid()) return {};

  QFont font = option.font;
  font.setPointSize(fontSizePt_);

  const RowRenderData row = buildRowRenderData(
      index, option.font, fontSizePt_, bgColor_, bgOpacity_,
      hoveredLinkRow_, hoveredLinkStart_, hoveredLinkLength_);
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
