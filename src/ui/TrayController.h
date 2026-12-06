#pragma once

#include "net/ChatClient.h"
#include <QObject>
#include <QSystemTrayIcon>

class QAction;
class QMenu;

namespace openchat {

class TrayController final : public QObject {
  Q_OBJECT
public:
  explicit TrayController(const QString &configPath, QObject *parent = nullptr);
  ~TrayController() override;

  void show();
  void updateStatus(ChatClient::Status status, const QString &detail);
  void showNotification(const QString &title, const QString &message);
  QMenu *menu() const { return menu_; }
  QSystemTrayIcon *trayIcon() { return &tray_; }

signals:
  void toggleRequested();
  void reconnectRequested();
  void quitRequested();

private slots:
  void onActivated(QSystemTrayIcon::ActivationReason reason);
  void onEditConfig();

private:
  QString configPath_;
  QSystemTrayIcon tray_;
  QMenu *menu_ = nullptr;
  QAction *statusAction_ = nullptr;
};

} // namespace openchat
