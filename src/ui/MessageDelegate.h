#pragma once

#include <QColor>
#include <QList>
#include <QPersistentModelIndex>
#include <QRect>
#include <QString>
#include <QStyledItemDelegate>
#include <QUrl>
#include <optional>

namespace openchat {

struct TextLink {
  int start = 0;
  int length = 0;
  QUrl url;
};

QColor strokeColorFor(const QColor &fill);
QList<TextLink> detectMessageLinks(const QString &text);
QString copyTextForIndex(const QModelIndex &index);
QString copyFullLineForIndex(const QModelIndex &index);

class MessageDelegate final : public QStyledItemDelegate {
  Q_OBJECT
public:
  explicit MessageDelegate(int fontSizePt = 12, QObject *parent = nullptr);

  void setFontSizePt(int fontSizePt);
  int fontSizePt() const { return fontSizePt_; }

  void setBackdrop(const QColor &bgColor, qreal bgOpacity);

  void setHoverState(const QModelIndex &rowIndex,
                     bool overCopyButton,
                     const QModelIndex &linkRow,
                     int linkStart,
                     int linkLength);
  void clearHoverState();

  QModelIndex hoveredRow() const { return hoveredRow_; }
  bool isCopyButtonHovered() const { return hoveredCopyButton_; }
  QModelIndex hoveredLinkRow() const { return hoveredLinkRow_; }
  int hoveredLinkStart() const { return hoveredLinkStart_; }
  int hoveredLinkLength() const { return hoveredLinkLength_; }

  std::optional<TextLink> linkAt(const QModelIndex &index,
                                   const QStyleOptionViewItem &option,
                                   const QPoint &pos) const;
  QRect copyButtonRect(const QModelIndex &index, const QRect &itemRect) const;

  void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
  QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

private:
  int fontSizePt_ = 12;
  QColor bgColor_{12, 15, 22};
  qreal bgOpacity_ = 0.55;
  QPersistentModelIndex hoveredRow_;
  bool hoveredCopyButton_ = false;
  QPersistentModelIndex hoveredLinkRow_;
  int hoveredLinkStart_ = -1;
  int hoveredLinkLength_ = 0;
};

} // namespace openchat
