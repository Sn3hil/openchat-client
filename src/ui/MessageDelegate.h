#pragma once

#include <QColor>
#include <QStyledItemDelegate>

namespace openchat {

QColor strokeColorFor(const QColor &fill);

class MessageDelegate final : public QStyledItemDelegate {
  Q_OBJECT
public:
  explicit MessageDelegate(int fontSizePt = 12, QObject *parent = nullptr);

  void setFontSizePt(int fontSizePt);
  int fontSizePt() const { return fontSizePt_; }

  void setBackdrop(const QColor &bgColor, qreal bgOpacity);

  void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
  QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

private:
  int fontSizePt_ = 12;
  QColor bgColor_{12, 15, 22};
  qreal bgOpacity_ = 0.55;
};

} // namespace openchat
