#include "IpcBridge.h"

#include <QCryptographicHash>
#include <QFileInfo>
#include <QLocalSocket>

namespace openchat {

IpcBridge::IpcBridge(QObject *parent) : QObject(parent) {
  connect(&server_, &QLocalServer::newConnection, this, &IpcBridge::onNewConnection);
}

QString IpcBridge::socketNameForConfig(const QString &configPath) {
  const auto hash = QCryptographicHash::hash(QFileInfo(configPath).absoluteFilePath().toUtf8(),
                                           QCryptographicHash::Sha256)
                        .toHex()
                        .left(12);
  return QStringLiteral("openchat-%1").arg(QString::fromLatin1(hash));
}

bool IpcBridge::sendCommand(const QString &socketName, const QString &cmd, int timeoutMs) {
  QLocalSocket sock;
  sock.connectToServer(socketName);
  if (!sock.waitForConnected(timeoutMs)) return false;
  sock.write((cmd + QLatin1Char('\n')).toUtf8());
  sock.flush();
  sock.waitForBytesWritten(timeoutMs);
  sock.disconnectFromServer();
  return true;
}

bool IpcBridge::listen(const QString &socketName) {
  // If an instance is already alive, don't steal its socket
  if (sendCommand(socketName, QStringLiteral("ping"), 150)) return false;
  QLocalServer::removeServer(socketName); // clean stale Unix socket after crash
  return server_.listen(socketName);
}

void IpcBridge::onNewConnection() {
  while (auto *sock = server_.nextPendingConnection()) {
    connect(sock, &QLocalSocket::readyRead, this, [this, sock]() {
      while (sock->canReadLine()) {
        const auto cmd = QString::fromUtf8(sock->readLine()).trimmed();
        if (!cmd.isEmpty() && cmd != QLatin1String("ping")) {
          emit commandReceived(cmd);
        }
      }
    });
    connect(sock, &QLocalSocket::disconnected, sock, &QObject::deleteLater);
  }
}

} // namespace openchat
