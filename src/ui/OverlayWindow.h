#pragma once

#include "core/Config.h"
#include "core/OverlayState.h"
#include "platform/PlatformOverlay.h"
#include <QTimer>
#include <QWidget>
#include <memory>

class QLabel;
class QLineEdit;
class QListView;

namespace openchat {

class ChatClient;
class MessageDelegate;
class OutlinedLabel;
class SessionModel;

class OverlayWindow final : public QWidget {
  Q_OBJECT
public:
  OverlayWindow(SessionModel *model,
                ChatClient *client,
                const Config &cfg,
                QWidget *parent = nullptr);
  ~OverlayWindow() override;

  void applyConfig(const Config &cfg);
  bool registerHotkey();

  void onIncomingEvent();
  void onToggle();
  void onShow();
  void onHide();

protected:
  void paintEvent(QPaintEvent *event) override;
  void keyPressEvent(QKeyEvent *event) override;
  void resizeEvent(QResizeEvent *event) override;
  bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
  void onReturnPressed();
  void onFadeTimeout();
  void onStatusChanged();
  void onSoftError(const QString &message);
  void onFatalError(const QString &message);

private:
  OverlayLayout currentLayout() const;
  void syncPlatformState(bool restartFade = false, bool forceReposition = false);
  void showNotice(const QString &text);
  void scrollToBottomDeferred();

  SessionModel *model_ = nullptr;
  ChatClient *client_ = nullptr;
  Config cfg_;
  std::unique_ptr<PlatformOverlay> platform_;
  OverlayStateMachine state_;

  QListView *listView_ = nullptr;
  MessageDelegate *delegate_ = nullptr;
  QLabel *noticeLabel_ = nullptr;
  OutlinedLabel *promptLabel_ = nullptr;
  QLineEdit *inputEdit_ = nullptr;
  QWidget *bottomSpacer_ = nullptr;
  OutlinedLabel *statusLabel_ = nullptr;

  QTimer fadeTimer_;
  QTimer noticeTimer_;
  bool wasAtBottom_ = true;
  bool lastVisible_ = false;
  bool lastInteractive_ = false;
  bool lastWantsKeyboard_ = false;
  bool pendingEscapeHide_ = false;
};

} // namespace openchat
