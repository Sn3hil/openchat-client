#include "ChatClient.h"

#include "core/Log.h"
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QUuid>
#include <QtGlobal>

namespace openchat {

ChatClient::ChatClient(QObject *parent)
    : QObject(parent), clientId_(QUuid::createUuid().toString(QUuid::WithoutBraces)) {
  watchdogTimer_.setSingleShot(true);
  watchdogTimer_.setInterval(ReconnectPolicy::kWatchdogMs);
  reconnectTimer_.setSingleShot(true);

  connect(&ws_, &QWebSocket::connected, this, &ChatClient::onConnected);
  connect(&ws_, &QWebSocket::disconnected, this, &ChatClient::onDisconnected);
  connect(&ws_, &QWebSocket::textMessageReceived, this, &ChatClient::onTextMessage);
  connect(&ws_, &QWebSocket::errorOccurred, this, &ChatClient::onSocketError);
  connect(&watchdogTimer_, &QTimer::timeout, this, &ChatClient::onWatchdogTimeout);
  connect(&reconnectTimer_, &QTimer::timeout, this, &ChatClient::openSocket);
}

void ChatClient::start(const Config &cfg) {
  reconnectTimer_.stop();
  watchdogTimer_.stop();
  if (ws_.state() != QAbstractSocket::UnconnectedState) {
    stopping_ = true;
    ws_.abort();
  }
  cfg_ = cfg;
  stopping_ = false;
  hasJoinedCurrentSession_ = false;
  policy_.reset();
  openSocket();
}

void ChatClient::stop() {
  stopping_ = true;
  hasJoinedCurrentSession_ = false;
  watchdogTimer_.stop();
  reconnectTimer_.stop();
  if (ws_.state() != QAbstractSocket::UnconnectedState) {
    ws_.close();
  }
  setStatus(Status::Disconnected);
}

void ChatClient::reconnectNow() {
  reconnectTimer_.stop();
  watchdogTimer_.stop();
  if (ws_.state() != QAbstractSocket::UnconnectedState) {
    stopping_ = true;
    ws_.abort();
  }
  stopping_ = false;
  hasJoinedCurrentSession_ = false;
  policy_.reset();
  openSocket();
}

bool ChatClient::sendChatMessage(const QString &body, QString *localError) {
  if (status_ != Status::Connected) {
    if (localError) *localError = QStringLiteral("Not connected");
    return false;
  }
  const QString trimmed = body.trimmed();
  if (trimmed.isEmpty()) {
    return false;
  }
  if (countCodePoints(trimmed) > kMaxBodyCodePoints) {
    if (localError) *localError = QStringLiteral("Message exceeds 1000 characters");
    return false;
  }
  ws_.sendTextMessage(encodeMsg(trimmed));
  return true;
}

void ChatClient::openSocket() {
  if (stopping_) return;
  lastErrorCode_.clear();
  saw429_ = false;
  setStatus(Status::Connecting, cfg_.serverUrl);
  QNetworkRequest req{QUrl(cfg_.serverUrl)};
  ws_.open(req);
}

void ChatClient::onConnected() {
  lastErrorCode_.clear();
  watchdogTimer_.start();
  ws_.sendTextMessage(encodeJoin(cfg_.room, cfg_.name, cfg_.password, clientId_));
}

void ChatClient::onTextMessage(const QString &raw) {
  watchdogTimer_.start(); // any inbound frame proves liveness
  auto parsed = parseServerFrame(raw);
  if (!parsed) return;

  if (std::holds_alternative<PingFrame>(*parsed)) {
    ws_.sendTextMessage(encodePong());
    return;
  }

  if (auto *w = std::get_if<WelcomeFrame>(&*parsed)) {
    const bool isReconnect = hasJoinedCurrentSession_;
    hasJoinedCurrentSession_ = true;
    policy_.reset();
    setStatus(Status::Connected, QStringLiteral("%1 (%2)").arg(cfg_.room, w->you));
    emit welcomeReceived(*w, isReconnect);
    return;
  }
  if (auto *e = std::get_if<EventFrame>(&*parsed)) {
    emit eventReceived(e->event);
    return;
  }
  if (auto *err = std::get_if<ErrorFrame>(&*parsed)) {
    lastErrorCode_ = err->code;
    emit softErrorReceived(formatServerError(err->code));
  }
}

void ChatClient::onSocketError(QAbstractSocket::SocketError) {
  // QWebSocket exposes HTTP handshake failures via errorString(), e.g. "429 Too Many Requests"
  if (ws_.errorString().contains(QLatin1String("429"))) {
    saw429_ = true;
  }
  const QString errStr = ws_.errorString();
  QTimer::singleShot(0, this, [this, errStr]() {
    if (stopping_ || status_ == Status::FatalError || status_ == Status::Disconnected) return;
    if (ws_.state() == QAbstractSocket::UnconnectedState && !reconnectTimer_.isActive()) {
      scheduleReconnect(saw429_, errStr.isEmpty() ? QStringLiteral("Connection error") : errStr);
    }
  });
}

void ChatClient::onDisconnected() {
  watchdogTimer_.stop();
  if (stopping_) return;

  const int code = static_cast<int>(ws_.closeCode());
  logMsg(QStringLiteral("net"),
         QStringLiteral("disconnected closeCode=%1 reason=%2 error=%3")
             .arg(code)
             .arg(ws_.closeReason(), ws_.errorString()));
  if (ReconnectPolicy::classifyClose(code) == DisconnectAction::StopFatal) {
    QString msg = lastErrorCode_.isEmpty()
        ? (code == CloseCode::Replaced ? QStringLiteral("Disconnected: replaced by another session")
                                       : QStringLiteral("Connection rejected (code %1)").arg(code))
        : formatServerError(lastErrorCode_);
    setStatus(Status::FatalError, msg);
    emit fatalErrorReceived(msg);
    return;
  }
  scheduleReconnect(saw429_, ws_.closeReason().isEmpty() ? ws_.errorString() : ws_.closeReason());
}

void ChatClient::onWatchdogTimeout() {
  stopping_ = true;
  ws_.abort();
  stopping_ = false;
  scheduleReconnect(false, QStringLiteral("Watchdog timeout (75s silent)"));
}

void ChatClient::scheduleReconnect(bool was429, const QString &reason) {
  const double jitter = QRandomGenerator::global()->generateDouble();
  const int delayMs = policy_.nextDelayMs(was429, jitter);
  setStatus(Status::Reconnecting,
            QStringLiteral("%1 — retry in %2s").arg(reason).arg(qRound(delayMs / 1000.0)));
  reconnectTimer_.start(delayMs);
}

void ChatClient::setStatus(Status s, const QString &detail) {
  status_ = s;
  logMsg(QStringLiteral("net"),
         QStringLiteral("status=%1 detail=%2").arg(static_cast<int>(s)).arg(detail));
  emit statusChanged(s, detail);
}

} // namespace openchat
