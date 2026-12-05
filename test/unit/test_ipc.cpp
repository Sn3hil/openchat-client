#include "ipc/IpcBridge.h"

#include <QSignalSpy>
#include <QUuid>
#include <QtTest>

using namespace openchat;

class TestIpc : public QObject {
  Q_OBJECT
private slots:
  void socket_name_is_deterministic_and_unique() {
    const QString a1 = IpcBridge::socketNameForConfig(QStringLiteral("/tmp/a/config.json"));
    const QString a2 = IpcBridge::socketNameForConfig(QStringLiteral("/tmp/a/config.json"));
    const QString b = IpcBridge::socketNameForConfig(QStringLiteral("/tmp/b/config.json"));
    QCOMPARE(a1, a2);
    QVERIFY(a1 != b);
    QVERIFY(a1.startsWith(QStringLiteral("openchat-")));
  }

  void sends_commands_and_prevents_hijack() {
    const QString sock = QStringLiteral("openchat-test-%1")
                             .arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    IpcBridge srv;
    QVERIFY(srv.listen(sock));

    IpcBridge duplicate;
    QVERIFY(!duplicate.listen(sock));

    QSignalSpy spy(&srv, &IpcBridge::commandReceived);
    QVERIFY(IpcBridge::sendCommand(sock, QStringLiteral("toggle")));
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toString(), QStringLiteral("toggle"));
  }
};

QTEST_MAIN(TestIpc)
#include "test_ipc.moc"
