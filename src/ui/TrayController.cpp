#include "TrayController.h"

#include <QAction>
#include <QCoreApplication>
#include <QCursor>
#include <QIcon>
#include <QMenu>
#include <QProcess>

namespace openchat {

TrayController::TrayController(const QString &configPath, QObject *parent)
    : QObject(parent), configPath_(configPath) {
  menu_ = new QMenu();
  statusAction_ = menu_->addAction(QStringLiteral("Status: Disconnected"));
  statusAction_->setEnabled(false);
  menu_->addSeparator();

  auto *toggleAct = menu_->addAction(QStringLiteral("Toggle Overlay"));
  auto *editAct = menu_->addAction(QStringLiteral("Edit Config..."));
  auto *reconnectAct = menu_->addAction(QStringLiteral("Reconnect"));
  menu_->addSeparator();
  auto *quitAct = menu_->addAction(QStringLiteral("Quit"));

  connect(toggleAct, &QAction::triggered, this, &TrayController::toggleRequested);
  connect(editAct, &QAction::triggered, this, &TrayController::onEditConfig);
  connect(reconnectAct, &QAction::triggered, this, &TrayController::reconnectRequested);
  connect(quitAct, &QAction::triggered, this, &TrayController::quitRequested);

  tray_.setContextMenu(menu_);
  connect(&tray_, &QSystemTrayIcon::activated, this, &TrayController::onActivated);
  updateStatus(ChatClient::Status::Disconnected, {});
}

TrayController::~TrayController() {
  delete menu_;
}

void TrayController::show() {
  tray_.show();
}

void TrayController::updateStatus(ChatClient::Status status, const QString &detail) {
  QString iconPath;
  QString label;
  switch (status) {
    case ChatClient::Status::Connected:
      iconPath = QStringLiteral(":/assets/openchat-connected.svg");
      label = QStringLiteral("Connected");
      break;
    case ChatClient::Status::Connecting:
      iconPath = QStringLiteral(":/assets/openchat-connecting.svg");
      label = QStringLiteral("Connecting");
      break;
    case ChatClient::Status::Reconnecting:
      iconPath = QStringLiteral(":/assets/openchat-connecting.svg");
      label = QStringLiteral("Reconnecting");
      break;
    case ChatClient::Status::FatalError:
      iconPath = QStringLiteral(":/assets/openchat-disconnected.svg");
      label = QStringLiteral("Error");
      break;
    case ChatClient::Status::Disconnected:
      iconPath = QStringLiteral(":/assets/openchat-disconnected.svg");
      label = QStringLiteral("Disconnected");
      break;
  }
  const QString full = detail.isEmpty() ? label : QStringLiteral("%1: %2").arg(label, detail);
  tray_.setIcon(QIcon(iconPath));
  tray_.setToolTip(QStringLiteral("OpenChat — %1").arg(full));
  statusAction_->setText(full);
}

void TrayController::showNotification(const QString &title, const QString &message) {
  if (tray_.isVisible()) {
    tray_.showMessage(title, message, QSystemTrayIcon::Information, 5000);
  }
}

void TrayController::onActivated(QSystemTrayIcon::ActivationReason reason) {
#ifdef Q_OS_MACOS
  // macOS NSStatusItem natively opens the attached context menu on click.
  Q_UNUSED(reason);
#else
  if ((reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) && menu_) {
    menu_->popup(QCursor::pos());
  }
#endif
}

void TrayController::onEditConfig() {
  QProcess::startDetached(QCoreApplication::applicationFilePath(),
                          {QStringLiteral("--settings"), QStringLiteral("--config"), configPath_});
}

} // namespace openchat
