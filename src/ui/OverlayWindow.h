#pragma once

#include "core/Config.h"
#include "core/OverlayState.h"
#include "platform/PlatformOverlay.h"
#include <QElapsedTimer>
#include <QPersistentModelIndex>
#include <QPoint>
#include <QStyleOptionViewItem>
#include <QTimer>
#include <QUrl>
#include <QWidget>
#include <functional>
#include <memory>

class QGraphicsDropShadowEffect;
class QLabel;
class QLineEdit;
class QListView;

namespace openchat {

class ChatClient;
class MessageDelegate;
class OutlinedLabel;
class OverlayInputEdit;
class SessionModel;

class OverlayWindow final : public QWidget {
  Q_OBJECT
public:
  using LinkOpener = std::function<void(const QUrl &)>;

  OverlayWindow(SessionModel *model,
                ChatClient *client,
                const Config &cfg,
                QWidget *parent = nullptr,
                bool previewMode = false);
  ~OverlayWindow() override;

  void applyConfig(const Config &cfg);
  bool registerHotkey();
  void setPreviewVisible(bool visible);
  bool isPreviewVisible() const { return previewMode_ && previewVisible_; }
  const Config &config() const { return cfg_; }
  bool isFadeTimerActive() const { return fadeTimer_.isActive(); }

  void setLinkOpener(LinkOpener opener);

  void onIncomingEvent();
  void onToggle();
  void onShow();
  void onHide();

signals:
  void linkActivated(const QUrl &url);

protected:
  void paintEvent(QPaintEvent *event) override;
  void keyPressEvent(QKeyEvent *event) override;
  void resizeEvent(QResizeEvent *event) override;
  bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
  void onReturnPressed();
  void onFadeTimeout();
  void onSoftError(const QString &message);
  void onFatalError(const QString &message);

private:
  OverlayLayout currentLayout() const;
  void syncPlatformState(bool restartFade = false,
                         bool forceReposition = false,
                         bool focusRequested = false);
  void showNotice(const QString &text, bool isError = true);
  void scrollToBottomNow();
  void scrollToBottomDeferred();
  void refreshFadeTimer();
  void onPlatformHoverChanged(bool inside);

  QStyleOptionViewItem viewOptionForRow(const QModelIndex &index) const;
  void updateListHover(const QPoint &viewportPos);
  void clearListHover();
  void copyTextToClipboard(const QString &text, const QString &noticeText);
  void openLink(const QUrl &url);
  void showMessageContextMenu(const QPoint &viewportPos, const QPoint &globalPos);

  SessionModel *model_ = nullptr;
  ChatClient *client_ = nullptr;
  Config cfg_;
  std::unique_ptr<PlatformOverlay> platform_;
  OverlayStateMachine state_;
  LinkOpener linkOpener_;

  QListView *listView_ = nullptr;
  MessageDelegate *delegate_ = nullptr;
  QLabel *noticeLabel_ = nullptr;
  QWidget *inputBar_ = nullptr;
  OutlinedLabel *promptLabel_ = nullptr;
  OverlayInputEdit *inputEdit_ = nullptr;
  QGraphicsDropShadowEffect *inputShadow_ = nullptr;

  QTimer fadeTimer_;
  QTimer noticeTimer_;
  bool stickToBottom_ = true;
  bool autoScrolling_ = false;
  bool lastVisible_ = false;
  bool lastInteractive_ = false;
  bool lastWantsKeyboard_ = false;
  bool pendingEscapeHide_ = false;
  bool previewMode_ = false;
  bool previewVisible_ = false;
  bool ignoreHoverUntilLeave_ = false;
  bool awaitingFirstPaint_ = false;
  bool mapGraceActive_ = false;
  bool contextMenuOpen_ = false;
  bool enforcingInputLimit_ = false;
  QPoint lastViewportMousePos_{-1, -1};
  QPersistentModelIndex pressedCopyRow_;
  QPersistentModelIndex pressedLinkRow_;
  int pressedLinkStart_ = -1;
  int pressedLinkLength_ = 0;
  QUrl pressedLinkUrl_;
  QPoint pressPos_;
  QElapsedTimer showTimer_;
};

} // namespace openchat
