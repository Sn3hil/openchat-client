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
#include <array>

namespace openchat {

namespace {
constexpr int kHPad = 12;
constexpr int kVPad = 4;
constexpr qreal kStrokeWidth = 2.8;

QColor colorForSender(const QString &from) {
  static constexpr std::array<QRgb, 8> kPalette = {
      0xFF38BDF8, // sky
      0xFFA78BFA, // violet
      0xFFF472B6, // pink
      0xFF34D399, // emerald
      0xFFFBBF24, // amber
      0xFFFB7185, // rose
      0xFF60A5FA, // blue
      0xFF2DD4BF, // teal
  };
  const size_t idx = static_cast<size_t>(qHash(from)) % kPalette.size();
  return QColor::fromRgba(kPalette[idx]);
}

void appendSpan(QString &outText,
                QList<QTextLayout::FormatRange> &fillRanges,
                QList<QTextLayout::FormatRange> &strokeRanges,
                const QString &part,
                const QColor &color,
                int weight = QFont::Normal,
                bool italic = false) {
  const int start = static_cast<int>(outText.size());
  const int len = static_cast<int>(part.size());

  QTextCharFormat fillFmt;
  fillFmt.setForeground(color);
  fillFmt.setFontWeight(weight);
  fillFmt.setFontItalic(italic);
  fillRanges.push_back({start, len, fillFmt});

  const QColor stroke = strokeColorFor(color);
  QTextCharFormat strokeFmt;
  strokeFmt.setForeground(stroke);
  strokeFmt.setTextOutline(QPen(stroke, kStrokeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  strokeFmt.setFontWeight(weight);
  strokeFmt.setFontItalic(italic);
  strokeRanges.push_back({start, len, strokeFmt});

  outText += part;
}

void buildFormattedText(const QModelIndex &index,
                        QString &outText,
                        QList<QTextLayout::FormatRange> &fillRanges,
                        QList<QTextLayout::FormatRange> &strokeRanges) {
  const QString kind = index.data(SessionModel::KindRole).toString();
  const QString from = index.data(SessionModel::FromRole).toString();
  const QString body = index.data(SessionModel::BodyRole).toString();
  const qint64 tsMs = index.data(SessionModel::TimestampRole).toLongLong();
  const QString timeStr = QStringLiteral("[%1] ").arg(
      QDateTime::fromMSecsSinceEpoch(tsMs).toString(QStringLiteral("HH:mm")));

  appendSpan(outText, fillRanges, strokeRanges, timeStr, QColor(0xCB, 0xD5, 0xE1));

  if (kind == QLatin1String("msg")) {
    appendSpan(outText, fillRanges, strokeRanges,
               QStringLiteral("<%1> ").arg(from), colorForSender(from), QFont::DemiBold);
    appendSpan(outText, fillRanges, strokeRanges, body, QColor(0xF8, 0xFA, 0xFC));
  } else if (kind == QLatin1String("join")) {
    appendSpan(outText, fillRanges, strokeRanges,
               QStringLiteral("-- %1 joined").arg(from), QColor(0x4A, 0xDE, 0x80));
  } else if (kind == QLatin1String("leave")) {
    appendSpan(outText, fillRanges, strokeRanges,
               QStringLiteral("-- %1 left").arg(from), QColor(0xFB, 0x92, 0x3C));
  } else {
    appendSpan(outText, fillRanges, strokeRanges,
               QStringLiteral("* %1").arg(body), QColor(0x7D, 0xD3, 0xFC), QFont::Normal, true);
  }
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

void MessageDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const {
  if (!index.isValid()) return;

  painter->save();
  painter->setRenderHint(QPainter::Antialiasing, true);
  QFont font = option.font;
  font.setPointSize(fontSizePt_);
  painter->setFont(font);

  QString text;
  QList<QTextLayout::FormatRange> fillRanges;
  QList<QTextLayout::FormatRange> strokeRanges;
  buildFormattedText(index, text, fillRanges, strokeRanges);

  const qreal availW = qMax<qreal>(80.0, option.rect.width() - 2 * kHPad);
  const QPointF origin(option.rect.left() + kHPad, option.rect.top() + kVPad);

  // Two-pass plain-text layout: outer hue-tinted stroke underneath, crisp fill on top.
  QTextLayout strokeLayout(text, font);
  strokeLayout.setFormats(strokeRanges);
  layoutLines(strokeLayout, availW);
  strokeLayout.draw(painter, origin);

  QTextLayout fillLayout(text, font);
  fillLayout.setFormats(fillRanges);
  layoutLines(fillLayout, availW);
  fillLayout.draw(painter, origin);

  painter->restore();
}

QSize MessageDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const {
  if (!index.isValid()) return {};

  QFont font = option.font;
  font.setPointSize(fontSizePt_);

  QString text;
  QList<QTextLayout::FormatRange> fillRanges;
  QList<QTextLayout::FormatRange> strokeRanges;
  buildFormattedText(index, text, fillRanges, strokeRanges);

  QTextLayout layout(text, font);
  const int rectW = option.rect.width() > 0 ? option.rect.width() : 480;
  const qreal availW = qMax<qreal>(80.0, rectW - 2 * kHPad);
  const qreal height = layoutLines(layout, availW);
  return QSize(rectW, qCeil(height) + 2 * kVPad);
}

} // namespace openchat
