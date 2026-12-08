#pragma once

#include "core/Config.h"
#include "core/Protocol.h"
#include "core/ReconnectPolicy.h"
#include <QObject>
#include <QTimer>
#include <QWebSocket>

namespace openchat {

class ChatClient : public QObject {
  Q_OBJECT
public:
  enum class Status { Disconnected, Connecting, Connected, Reconnecting, FatalError };
  Q_ENUM(Status)

  explicit ChatClient(QObject *parent = nullptr);

  void start(const Config &cfg);
  void stop();
  void reconnectNow();
  bool sendChatMessage(const QString &body, QString *localError = nullptr);
  Status status() const { return status_; }
  QString clientId() const { return clientId_; }

signals:
  void statusChanged(Status status, const QString &detail);
  void welcomeReceived(const WelcomeFrame &w, bool isReconnect);
  void eventReceived(const ChatEvent &ev);
  void softErrorReceived(const QString &message);
  void fatalErrorReceived(const QString &message);

private slots:
  void onConnected();
  void onDisconnected();
  void onTextMessage(const QString &raw);
  void onSocketError(QAbstractSocket::SocketError err);
  void onWatchdogTimeout();

private:
  void openSocket();
  void scheduleReconnect(bool was429, const QString &reason);
  void setStatus(Status s, const QString &detail = {});

  QWebSocket ws_;
  QTimer watchdogTimer_;
  QTimer reconnectTimer_;
  ReconnectPolicy policy_;
  Config cfg_;
  QString clientId_;
  QString lastErrorCode_;
  bool stopping_ = false;
  bool saw429_ = false;
  bool hasJoinedCurrentSession_ = false;
  Status status_ = Status::Disconnected;
};

} // namespace openchat
