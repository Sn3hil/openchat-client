#pragma once

#include <QLocalServer>
#include <QObject>

namespace openchat {

class IpcBridge : public QObject {
  Q_OBJECT
public:
  explicit IpcBridge(QObject *parent = nullptr);

  static QString socketNameForConfig(const QString &configPath);
  static bool sendCommand(const QString &socketName, const QString &cmd, int timeoutMs = 400);

  bool listen(const QString &socketName);

signals:
  void commandReceived(const QString &cmd);

private slots:
  void onNewConnection();

private:
  QLocalServer server_;
};

} // namespace openchat
