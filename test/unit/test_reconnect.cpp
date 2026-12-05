#include "core/ReconnectPolicy.h"

#include <QtTest>

using namespace openchat;

class TestReconnect : public QObject {
  Q_OBJECT
private slots:
  void close_code_classification() {
    QCOMPARE(ReconnectPolicy::classifyClose(4002), DisconnectAction::StopFatal);
    QCOMPARE(ReconnectPolicy::classifyClose(4003), DisconnectAction::StopFatal);
    QCOMPARE(ReconnectPolicy::classifyClose(4005), DisconnectAction::StopFatal);
    QCOMPARE(ReconnectPolicy::classifyClose(4001), DisconnectAction::Reconnect);
    QCOMPARE(ReconnectPolicy::classifyClose(1001), DisconnectAction::Reconnect);
    QCOMPARE(ReconnectPolicy::classifyClose(1006), DisconnectAction::Reconnect);
  }

  void exponential_backoff_and_429() {
    ReconnectPolicy p;
    QCOMPARE(p.nextDelayMs(false, 1.0), 1000);
    QCOMPARE(p.nextDelayMs(false, 1.0), 2000);
    QCOMPARE(p.nextDelayMs(false, 0.0), 2000); // 4000 * 0.5
    QVERIFY(p.nextDelayMs(true, 0.0) >= 60'000);
    QVERIFY(p.nextDelayMs(true, 1.0) <= 70'000);

    for (int i = 0; i < 15; ++i) {
      const int d = p.nextDelayMs(false, 1.0);
      QVERIFY(d <= ReconnectPolicy::kMaxMs);
    }

    p.reset();
    QCOMPARE(p.nextDelayMs(false, 1.0), 1000);
  }
};

QTEST_MAIN(TestReconnect)
#include "test_reconnect.moc"
