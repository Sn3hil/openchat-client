#include "core/OverlayState.h"

#include <QtTest>

using namespace openchat;

class TestOverlayState : public QObject {
  Q_OBJECT
private slots:
  void incoming_peeks_and_fades_when_not_hovered() {
    OverlayStateMachine sm;
    QVERIFY(!sm.outputs().visible);
    QVERIFY(!sm.outputs().interactive);

    sm.onIncomingEvent();
    QCOMPARE(sm.mode(), OverlayMode::Peeking);
    QVERIFY(sm.outputs().visible);
    QVERIFY(sm.outputs().interactive);
    QVERIFY(!sm.outputs().wantsKeyboard);
    QVERIFY(sm.outputs().runFadeTimer);

    sm.onHoverChanged(true);
    QVERIFY(!sm.outputs().runFadeTimer);
    sm.onFadeTimerExpired();
    QCOMPARE(sm.mode(), OverlayMode::Peeking);

    sm.onHoverChanged(false);
    QVERIFY(sm.outputs().runFadeTimer);
    sm.onFadeTimerExpired();
    QCOMPARE(sm.mode(), OverlayMode::Hidden);
    QVERIFY(!sm.outputs().visible);
    QVERIFY(!sm.outputs().interactive);
  }

  void escape_sets_hover_latch_and_hotkey_composes() {
    OverlayStateMachine sm;
    sm.onToggleHotkey();
    QCOMPARE(sm.mode(), OverlayMode::Composing);
    QVERIFY(sm.outputs().wantsKeyboard);
    QVERIFY(!sm.outputs().runFadeTimer);

    sm.onHoverChanged(true);
    sm.onEscape();
    QCOMPARE(sm.mode(), OverlayMode::Hidden);
    QVERIFY(sm.hoverSuppressed());

    sm.onHoverChanged(false);
    QVERIFY(!sm.hoverSuppressed());
  }

  void send_and_focus_transitions() {
    OverlayStateMachine sm;
    sm.onShowCommand();
    QCOMPARE(sm.mode(), OverlayMode::Peeking);

    sm.onFocusInputClicked();
    QCOMPARE(sm.mode(), OverlayMode::Composing);

    sm.onMessageSent(false);
    QCOMPARE(sm.mode(), OverlayMode::Composing);

    sm.onMessageSent(true);
    QCOMPARE(sm.mode(), OverlayMode::Peeking);

    sm.onToggleHotkey();
    QCOMPARE(sm.mode(), OverlayMode::Composing);

    sm.onToggleHotkey();
    QCOMPARE(sm.mode(), OverlayMode::Hidden);
  }
};

QTEST_MAIN(TestOverlayState)
#include "test_overlay_state.moc"
