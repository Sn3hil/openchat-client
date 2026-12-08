#include "core/OverlayState.h"

#include <QtTest>

using namespace openchat;

class TestOverlayState : public QObject {
  Q_OBJECT
private slots:
  void incoming_peeks_without_focus_and_fades_when_not_hovered() {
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
    QVERIFY(!sm.outputs().wantsKeyboard);
  }

  void escape_resets_hover_sets_latch_and_hotkey_composes() {
    OverlayStateMachine sm;
    sm.onToggleHotkey();
    QCOMPARE(sm.mode(), OverlayMode::Composing);
    QVERIFY(sm.outputs().wantsKeyboard);
    QVERIFY(sm.outputs().runFadeTimer);

    sm.onHoverChanged(true);
    sm.onEscape();
    QCOMPARE(sm.mode(), OverlayMode::Hidden);
    QVERIFY(!sm.hovering());
    QVERIFY(sm.hoverSuppressed());

    // Re-appearing on an incoming event after escape must peek without stealing focus
    // and must not leave hovering stuck true.
    sm.onIncomingEvent();
    QCOMPARE(sm.mode(), OverlayMode::Peeking);
    QVERIFY(!sm.outputs().wantsKeyboard);
    QVERIFY(sm.outputs().runFadeTimer);

    // Toggling while peeking promotes to Composing with keyboard focus.
    sm.onToggleHotkey();
    QCOMPARE(sm.mode(), OverlayMode::Composing);
    QVERIFY(sm.outputs().wantsKeyboard);

    sm.onHoverChanged(true);
    sm.onEscape();
    sm.onHoverChanged(false);
    QVERIFY(!sm.hoverSuppressed());
  }

  void send_and_focus_transitions() {
    OverlayStateMachine sm;
    sm.onShowCommand();
    QCOMPARE(sm.mode(), OverlayMode::Composing);
    QVERIFY(sm.outputs().wantsKeyboard);
    QVERIFY(sm.outputs().runFadeTimer);

    sm.onMessageSent(false);
    QCOMPARE(sm.mode(), OverlayMode::Composing);
    QVERIFY(sm.outputs().wantsKeyboard);

    sm.onMessageSent(true);
    QCOMPARE(sm.mode(), OverlayMode::Peeking);
    QVERIFY(!sm.outputs().wantsKeyboard);
    QVERIFY(sm.outputs().runFadeTimer);

    // Server echo of own sent message while peeking must not steal focus back.
    sm.onIncomingEvent();
    QCOMPARE(sm.mode(), OverlayMode::Peeking);
    QVERIFY(!sm.outputs().wantsKeyboard);

    sm.onFocusInputClicked();
    QCOMPARE(sm.mode(), OverlayMode::Composing);
    QVERIFY(sm.outputs().wantsKeyboard);

    // Incoming message while actively composing keeps Composing mode intact.
    sm.onIncomingEvent();
    QCOMPARE(sm.mode(), OverlayMode::Composing);
    QVERIFY(sm.outputs().wantsKeyboard);

    sm.onToggleHotkey();
    QCOMPARE(sm.mode(), OverlayMode::Hidden);
    QVERIFY(!sm.hovering());
  }
};

QTEST_MAIN(TestOverlayState)
#include "test_overlay_state.moc"
