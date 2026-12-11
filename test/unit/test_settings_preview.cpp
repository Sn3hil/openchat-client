#include "core/Protocol.h"
#include "core/SessionModel.h"
#include "ui/MessageDelegate.h"
#include "ui/OverlayWindow.h"
#include "ui/SettingsDialog.h"
#include "ui/TrayController.h"

#include <QAction>
#include <QClipboard>
#include <QComboBox>
#include <QCoreApplication>
#include <QCursor>
#include <QEnterEvent>
#include <QGuiApplication>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSlider>
#include <QSpinBox>
#include <QStyleOptionViewItem>
#include <QTemporaryDir>
#include <QUrl>
#include <QWheelEvent>
#include <QtTest>

using namespace openchat;

class TestSettingsPreview : public QObject {
  Q_OBJECT
private slots:
  void live_preview_tracks_settings_and_toggles() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString cfgPath = dir.filePath(QStringLiteral("config.json"));

    Config cfg;
    cfg.room = QStringLiteral("movies");
    cfg.name = QStringLiteral("shubham");
    cfg.corner = QStringLiteral("top-left");
    cfg.widthPercent = 100;
    cfg.heightPercent = 40;
    cfg.marginX = 0;
    cfg.marginY = 0;
    cfg.bgOpacity = 0.55;
    cfg.fontSizePt = 12;

    SettingsDialog dlg(cfg, cfgPath);

    QVERIFY(dlg.previewModel() != nullptr);
    QVERIFY(dlg.previewOverlay() != nullptr);
    QVERIFY(dlg.previewModel()->rowCount() >= 4);
    QCOMPARE(dlg.previewModel()->assignedName(), QStringLiteral("shubham"));
    QVERIFY(!dlg.previewOverlay()->isVisible());

    dlg.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dlg));
    QTRY_VERIFY(dlg.previewOverlay()->isVisible());
    QVERIFY(dlg.previewOverlay()->isPreviewVisible());
    QVERIFY(dlg.previewOverlay()->mask().isEmpty());

    // Verify sample messages cover join, msg, and system items.
    bool sawJoin = false;
    bool sawMsg = false;
    bool sawOwnMsg = false;
    bool sawSystem = false;
    for (int i = 0; i < dlg.previewModel()->rowCount(); ++i) {
      const QModelIndex idx = dlg.previewModel()->index(i);
      const QString kind = idx.data(SessionModel::KindRole).toString();
      const QString from = idx.data(SessionModel::FromRole).toString();
      if (kind == QLatin1String("join")) sawJoin = true;
      if (kind == QLatin1String("msg")) {
        sawMsg = true;
        if (from == QLatin1String("shubham")) sawOwnMsg = true;
      }
      if (kind == QLatin1String("system")) sawSystem = true;
    }
    QVERIFY(sawJoin);
    QVERIFY(sawMsg);
    QVERIFY(sawOwnMsg);
    QVERIFY(sawSystem);

    // Edit overlay geometry & appearance controls and verify live update.
    auto *cornerCombo = dlg.findChild<QComboBox *>(QStringLiteral("cornerCombo"));
    auto *marginXSpin = dlg.findChild<QSpinBox *>(QStringLiteral("marginXSpin"));
    auto *marginYSpin = dlg.findChild<QSpinBox *>(QStringLiteral("marginYSpin"));
    auto *widthSpin = dlg.findChild<QSpinBox *>(QStringLiteral("widthSpin"));
    auto *heightSpin = dlg.findChild<QSpinBox *>(QStringLiteral("heightSpin"));
    auto *opacitySlider = dlg.findChild<QSlider *>(QStringLiteral("opacitySlider"));
    auto *bgColorEdit = dlg.findChild<QLineEdit *>(QStringLiteral("bgColorEdit"));
    auto *fontSpin = dlg.findChild<QSpinBox *>(QStringLiteral("fontSpin"));
    auto *roomEdit = dlg.findChild<QLineEdit *>(QStringLiteral("roomEdit"));
    auto *nameEdit = dlg.findChild<QLineEdit *>(QStringLiteral("nameEdit"));
    auto *previewBtn = dlg.findChild<QPushButton *>(QStringLiteral("PreviewToggleBtn"));

    QVERIFY(cornerCombo && marginXSpin && marginYSpin && widthSpin && heightSpin);
    QVERIFY(opacitySlider && bgColorEdit && fontSpin && roomEdit && nameEdit && previewBtn);

    const int brIdx = cornerCombo->findData(QStringLiteral("bottom-right"));
    QVERIFY(brIdx >= 0);
    cornerCombo->setCurrentIndex(brIdx);
    widthSpin->setValue(50);
    heightSpin->setValue(25);
    marginXSpin->setValue(20);
    marginYSpin->setValue(15);
    opacitySlider->setValue(80);
    bgColorEdit->setText(QStringLiteral("#1E293B"));
    fontSpin->setValue(16);
    roomEdit->setText(QStringLiteral("anime"));
    nameEdit->setText(QStringLiteral("alice"));

    QScreen *scr = QGuiApplication::primaryScreen();
    const QRect avail = scr ? scr->geometry() : QRect(0, 0, 1920, 1080);
    const int expectedW = avail.width() * 50 / 100;
    const int expectedH = avail.height() * 25 / 100;
    const int expectedX = avail.x() + avail.width() - expectedW - 20;
    const int expectedY = avail.y() + avail.height() - expectedH - 15;

    QCOMPARE(dlg.previewOverlay()->config().corner, QStringLiteral("bottom-right"));
    QCOMPARE(dlg.previewOverlay()->config().bgOpacity, 0.80);
    QCOMPARE(dlg.previewOverlay()->config().bgColor, QStringLiteral("#1e293b"));
    QCOMPARE(dlg.previewOverlay()->config().fontSizePt, 16);
    QCOMPARE(dlg.previewOverlay()->geometry(), QRect(expectedX, expectedY, expectedW, expectedH));
    QCOMPARE(dlg.previewModel()->assignedName(), QStringLiteral("alice"));

    // Toggle preview button hides and re-shows the on-screen overlay.
    previewBtn->click();
    QVERIFY(!dlg.isPreviewEnabled());
    QVERIFY(!dlg.previewOverlay()->isVisible());

    previewBtn->click();
    QVERIFY(dlg.isPreviewEnabled());
    QVERIFY(dlg.previewOverlay()->isVisible());

    // Closing/rejecting dialog hides preview overlay.
    dlg.reject();
    QVERIFY(!dlg.previewOverlay()->isVisible());
  }

  void scrollbar_is_hidden_but_wheel_scrolls() {
    SessionModel model(100);
    for (int i = 1; i <= 40; ++i) {
      model.appendEvent({i, 1000 + i * 1000, QStringLiteral("msg"), QStringLiteral("alex"),
                         QStringLiteral("sample line %1 for scrolling check").arg(i)});
    }

    Config cfg;
    cfg.widthPercent = 50;
    cfg.heightPercent = 20;
    cfg.fontSizePt = 12;

    OverlayWindow overlay(&model, nullptr, cfg);
    overlay.onShow();
    QTRY_VERIFY(overlay.isVisible());

    auto *listView = overlay.findChild<QListView *>(QStringLiteral("ListView"));
    QVERIFY(listView != nullptr);
    QCOMPARE(listView->verticalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
    QCOMPARE(listView->horizontalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);

    QTRY_VERIFY(listView->verticalScrollBar()->maximum() > 0);
    QTRY_COMPARE(listView->verticalScrollBar()->value(), listView->verticalScrollBar()->maximum());
    QVERIFY(!listView->verticalScrollBar()->isVisible());

    const int before = listView->verticalScrollBar()->value();
    const QPointF center(listView->viewport()->width() / 2.0, listView->viewport()->height() / 2.0);
    QWheelEvent wheelUp(center, listView->viewport()->mapToGlobal(center), QPoint(0, 0),
                        QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(listView->viewport(), &wheelUp);
    QVERIFY(listView->verticalScrollBar()->value() < before);
    QVERIFY(!listView->verticalScrollBar()->isVisible());
  }

  void incoming_message_scrolls_to_latest_accounting_for_input_bar() {
    SessionModel model(100);
    for (int i = 1; i <= 40; ++i) {
      model.appendEvent({i, 1000 + i * 1000, QStringLiteral("msg"), QStringLiteral("alex"),
                         QStringLiteral("scrollable message #%1").arg(i)});
    }

    Config cfg;
    cfg.widthPercent = 50;
    cfg.heightPercent = 20;
    cfg.fontSizePt = 12;

    OverlayWindow overlay(&model, nullptr, cfg);
    auto *listView = overlay.findChild<QListView *>(QStringLiteral("ListView"));
    auto *inputBar = overlay.findChild<QWidget *>(QStringLiteral("InputBar"));
    QVERIFY(listView != nullptr);
    QVERIFY(inputBar != nullptr);
    auto *bar = listView->verticalScrollBar();

    auto verifyLastItemVisible = [&]() {
      const QModelIndex last = model.index(model.rowCount() - 1);
      const QRect itemRect = listView->visualRect(last);
      const QRect vpRect = listView->viewport()->rect();
      return itemRect.isValid() && itemRect.top() >= 0 && itemRect.bottom() <= vpRect.bottom();
    };

    // Incoming event while Hidden shows overlay scrolled to the bottom without input bar.
    overlay.onIncomingEvent();
    QTRY_VERIFY(overlay.isVisible());
    QVERIFY(!inputBar->isVisible());
    QTRY_VERIFY(bar->maximum() > 0);
    QTRY_COMPARE(bar->value(), bar->maximum());
    QTRY_VERIFY(verifyLastItemVisible());
    const int heightWithoutInput = listView->height();

    // Toggling the input box shrinks listView; scroll position must advance to account for it.
    overlay.onToggle();
    QVERIFY(inputBar->isVisible());
    QTRY_VERIFY(listView->height() < heightWithoutInput);
    QTRY_COMPARE(bar->value(), bar->maximum());
    QTRY_VERIFY(verifyLastItemVisible());

    // Appending an incoming message while inputBar is visible must scroll to the new message.
    model.appendEvent({41, 41000, QStringLiteral("msg"), QStringLiteral("sam"),
                       QStringLiteral("latest incoming message while composing")});
    overlay.onIncomingEvent();
    QTRY_COMPARE(bar->value(), bar->maximum());
    QTRY_VERIFY(verifyLastItemVisible());

    // Even if user wheeled up manually, a newly received message scrolls to the latest message.
    const QPointF center(listView->viewport()->width() / 2.0, listView->viewport()->height() / 2.0);
    QWheelEvent wheelUp(center, listView->viewport()->mapToGlobal(center), QPoint(0, 0),
                        QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(listView->viewport(), &wheelUp);
    QVERIFY(bar->value() < bar->maximum());

    model.appendEvent({42, 42000, QStringLiteral("msg"), QStringLiteral("sam"),
                       QStringLiteral("newest message after scroll up")});
    overlay.onIncomingEvent();
    QTRY_COMPARE(bar->value(), bar->maximum());
    QTRY_VERIFY(verifyLastItemVisible());

    // Opening directly into Composing from Hidden also accounts for inputBar height.
    overlay.onHide();
    QTRY_VERIFY(!overlay.isVisible());
    overlay.onToggle();
    QTRY_VERIFY(overlay.isVisible());
    QVERIFY(inputBar->isVisible());
    QTRY_COMPARE(bar->value(), bar->maximum());

    model.appendEvent({43, 43000, QStringLiteral("msg"), QStringLiteral("alex"),
                       QStringLiteral("message after hidden->composing toggle")});
    overlay.onIncomingEvent();
    QTRY_COMPARE(bar->value(), bar->maximum());
    QTRY_VERIFY(verifyLastItemVisible());
  }

  void incoming_event_peeks_without_stealing_focus_and_fades_out() {
    QWidget otherApp;
    otherApp.resize(200, 120);
    otherApp.show();
    otherApp.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&otherApp));

    SessionModel model(100);
    model.appendEvent({1, 1000, QStringLiteral("msg"), QStringLiteral("alex"),
                       QStringLiteral("hello from test")});

    Config cfg;
    cfg.widthPercent = 60;
    cfg.heightPercent = 30;
    cfg.fadeTimeoutMs = 150;

    OverlayWindow overlay(&model, nullptr, cfg);
    QVERIFY(!overlay.isVisible());

    overlay.onIncomingEvent();
    QTRY_VERIFY(overlay.isVisible());
    QVERIFY(overlay.testAttribute(Qt::WA_ShowWithoutActivating));
    QVERIFY(otherApp.isActiveWindow());
    QVERIFY(!overlay.isActiveWindow());

    auto *inputEdit = overlay.findChild<QLineEdit *>(QStringLiteral("InputEdit"));
    QVERIFY(inputEdit != nullptr);
    QVERIFY(!inputEdit->isVisible());
    QVERIFY(!inputEdit->hasFocus());
    QVERIFY(overlay.isFadeTimerActive());

    // Synthetic Enter at the unchanged cursor position must not stop the fade timer.
    const QPoint localCursor = overlay.mapFromGlobal(QCursor::pos());
    QEnterEvent stationaryEnter(localCursor, localCursor, QCursor::pos());
    QCoreApplication::sendEvent(&overlay, &stationaryEnter);
    QVERIFY(overlay.isFadeTimerActive());
    QVERIFY(otherApp.isActiveWindow());

    // After fadeTimeoutMs of inactivity, the overlay fades away automatically.
    QTRY_VERIFY_WITH_TIMEOUT(!overlay.isVisible(), 1000);
    QVERIFY(!overlay.isFadeTimerActive());
    QVERIFY(!overlay.isActiveWindow());
    if (QGuiApplication::platformName() != QLatin1String("offscreen")) {
      QVERIFY(otherApp.isActiveWindow());
    } else {
      // Qt's offscreen QPA clears the active window whenever any top-level widget hides.
      otherApp.activateWindow();
      QVERIFY(QTest::qWaitForWindowActive(&otherApp));
    }

    // Re-appearing on a subsequent message also must not steal focus from otherApp.
    overlay.onIncomingEvent();
    QTRY_VERIFY(overlay.isVisible());
    QVERIFY(overlay.isFadeTimerActive());
    QVERIFY(otherApp.isActiveWindow());
    QVERIFY(!overlay.isActiveWindow());
    QVERIFY(!inputEdit->hasFocus());

    // Moving the cursor out (Leave) then back in (Enter) cancels auto-fade and reveals the
    // input bar visually, still without stealing keyboard focus until clicked.
    QEvent leaveEv(QEvent::Leave);
    QCoreApplication::sendEvent(&overlay, &leaveEv);
    QVERIFY(overlay.isFadeTimerActive());

    QEnterEvent realEnter(QPointF(10, 10), QPointF(10, 10), QPointF(10, 10));
    QCoreApplication::sendEvent(&overlay, &realEnter);
    QVERIFY(!overlay.isFadeTimerActive());
    QVERIFY(inputEdit->isVisible());
    QVERIFY(!inputEdit->hasFocus());
    QVERIFY(otherApp.isActiveWindow());

    QTest::qWait(220);
    QVERIFY(overlay.isVisible());

    QEvent exitEv(QEvent::Leave);
    QCoreApplication::sendEvent(&overlay, &exitEv);
    QVERIFY(overlay.isFadeTimerActive());
    QTRY_VERIFY_WITH_TIMEOUT(!overlay.isVisible(), 1000);
  }

  void hover_in_composing_and_multiple_enter_leave_cycles() {
    SessionModel model(100);
    model.appendEvent({1, 1000, QStringLiteral("msg"), QStringLiteral("alex"),
                       QStringLiteral("composing hover check")});

    Config cfg;
    cfg.corner = QStringLiteral("bottom-right");
    cfg.widthPercent = 40;
    cfg.heightPercent = 30;
    cfg.fadeTimeoutMs = 150;

    OverlayWindow overlay(&model, nullptr, cfg);
    overlay.onToggle();
    QTRY_VERIFY(overlay.isVisible());
    QVERIFY(!overlay.rect().contains(overlay.mapFromGlobal(QCursor::pos())));
    QVERIFY(overlay.isFadeTimerActive());

    // Entering before fade expires cancels the timer; overlay stays visible past fadeTimeoutMs.
    QTest::qWait(80);
    QEnterEvent enter1(QPointF(10, 10), QPointF(10, 10), QPointF(10, 10));
    QCoreApplication::sendEvent(&overlay, &enter1);
    QVERIFY(!overlay.isFadeTimerActive());

    QTest::qWait(220);
    QVERIFY(overlay.isVisible());

    // Leaving restarts the fade timer; re-entering before it expires cancels it again.
    QEvent leave1(QEvent::Leave);
    QCoreApplication::sendEvent(&overlay, &leave1);
    QVERIFY(overlay.isFadeTimerActive());

    QTest::qWait(80);
    QEnterEvent enter2(QPointF(15, 15), QPointF(15, 15), QPointF(15, 15));
    QCoreApplication::sendEvent(&overlay, &enter2);
    QVERIFY(!overlay.isFadeTimerActive());

    QTest::qWait(220);
    QVERIFY(overlay.isVisible());

    // Only after Leave without re-entry does the overlay fade away.
    QEvent leave2(QEvent::Leave);
    QCoreApplication::sendEvent(&overlay, &leave2);
    QVERIFY(overlay.isFadeTimerActive());
    QTRY_VERIFY_WITH_TIMEOUT(!overlay.isVisible(), 1000);
  }

  void cursor_already_at_overlay_position_stays_ignored_until_leave() {
    SessionModel model(100);
    model.appendEvent({1, 1000, QStringLiteral("msg"), QStringLiteral("alex"),
                       QStringLiteral("stationary cursor check")});

    Config cfg;
    cfg.corner = QStringLiteral("top-left");
    cfg.widthPercent = 60;
    cfg.heightPercent = 30;
    cfg.fadeTimeoutMs = 200;

    OverlayWindow overlay(&model, nullptr, cfg);
    overlay.onIncomingEvent();
    QTRY_VERIFY(overlay.isVisible());
    QVERIFY(overlay.rect().contains(overlay.mapFromGlobal(QCursor::pos())));
    QVERIFY(overlay.isFadeTimerActive());

    // Even after a delay, an Enter when cursor was already inside on appear does not stop fade.
    QTest::qWait(120);
    const QPoint localCursor = overlay.mapFromGlobal(QCursor::pos());
    QEnterEvent delayedEnter(localCursor, localCursor, QCursor::pos());
    QCoreApplication::sendEvent(&overlay, &delayedEnter);
    QVERIFY(overlay.isFadeTimerActive());
    QTRY_VERIFY_WITH_TIMEOUT(!overlay.isVisible(), 1000);

    // Re-appearing while cursor never left still requires Leave before Enter activates hover.
    overlay.onIncomingEvent();
    QTRY_VERIFY(overlay.isVisible());
    QCoreApplication::sendEvent(&overlay, &delayedEnter);
    QVERIFY(overlay.isFadeTimerActive());

    QEvent leaveEv(QEvent::Leave);
    QCoreApplication::sendEvent(&overlay, &leaveEv);
    QEnterEvent realEnter(QPointF(10, 10), QPointF(10, 10), QPointF(10, 10));
    QCoreApplication::sendEvent(&overlay, &realEnter);
    QVERIFY(!overlay.isFadeTimerActive());

    QTest::qWait(260);
    QVERIFY(overlay.isVisible());

    QEvent exitEv(QEvent::Leave);
    QCoreApplication::sendEvent(&overlay, &exitEv);
    QVERIFY(overlay.isFadeTimerActive());
    QTRY_VERIFY_WITH_TIMEOUT(!overlay.isVisible(), 1000);
  }

  void user_actions_focus_input_and_incoming_never_steals_back() {
    QWidget otherApp;
    otherApp.resize(200, 120);
    otherApp.show();
    otherApp.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&otherApp));

    SessionModel model(100);
    model.appendEvent({1, 1000, QStringLiteral("msg"), QStringLiteral("alex"),
                       QStringLiteral("user action focus check")});

    Config cfg;
    cfg.widthPercent = 60;
    cfg.heightPercent = 30;
    cfg.fadeTimeoutMs = 150;

    OverlayWindow overlay(&model, nullptr, cfg);
    auto *inputEdit = overlay.findChild<QLineEdit *>(QStringLiteral("InputEdit"));
    QVERIFY(inputEdit != nullptr);

    // Toggling from Hidden focuses InputEdit and accepts keystrokes.
    overlay.onToggle();
    QTRY_VERIFY(overlay.isVisible());
    QVERIFY(!overlay.testAttribute(Qt::WA_ShowWithoutActivating));
    QVERIFY(inputEdit->isVisible());
    QTRY_VERIFY(inputEdit->hasFocus());
    QVERIFY(overlay.isFadeTimerActive());

    QTest::qWait(80);
    QTest::keyClick(inputEdit, Qt::Key_H);
    QTest::keyClick(inputEdit, Qt::Key_I);
    QCOMPARE(inputEdit->text(), QStringLiteral("hi"));
    QVERIFY(overlay.isVisible());
    QVERIFY(overlay.isFadeTimerActive());

    // Even if user switches focus back to another app while overlay is still visible in
    // Composing mode, an incoming event must NOT steal keyboard focus back.
    otherApp.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&otherApp));
    overlay.onIncomingEvent();
    QVERIFY(otherApp.isActiveWindow());
    QVERIFY(!overlay.isActiveWindow());
    QVERIFY(!inputEdit->hasFocus());

    // Explicit user show command DOES take focus back.
    overlay.onShow();
    QTRY_VERIFY(inputEdit->hasFocus());

    // Fade out and verify toggling while Peeking (opened by incoming event) focuses InputEdit.
    QTRY_VERIFY_WITH_TIMEOUT(!overlay.isVisible(), 1000);
    otherApp.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&otherApp));

    overlay.onIncomingEvent();
    QTRY_VERIFY(overlay.isVisible());
    QVERIFY(otherApp.isActiveWindow());
    QVERIFY(!inputEdit->hasFocus());

    overlay.onToggle();
    QTRY_VERIFY(inputEdit->hasFocus());

    // Hide, peek again, hover, and click input box to focus.
    overlay.onHide();
    QTRY_VERIFY(!overlay.isVisible());
    otherApp.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&otherApp));

    overlay.onIncomingEvent();
    QTRY_VERIFY(overlay.isVisible());
    QEvent leaveEv(QEvent::Leave);
    QCoreApplication::sendEvent(&overlay, &leaveEv);
    QEnterEvent realEnter(QPointF(10, 10), QPointF(10, 10), QPointF(10, 10));
    QCoreApplication::sendEvent(&overlay, &realEnter);
    QVERIFY(inputEdit->isVisible());
    QVERIFY(!inputEdit->hasFocus());

    QMouseEvent pressEv(QEvent::MouseButtonPress, QPointF(10, 10), QPointF(10, 10),
                        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(inputEdit, &pressEv);
    QTRY_VERIFY(inputEdit->hasFocus());
  }

  void hover_cancels_fade_immediately_when_cursor_started_outside() {
    SessionModel model(100);
    model.appendEvent({1, 1000, QStringLiteral("msg"), QStringLiteral("alex"),
                       QStringLiteral("bottom-right hover check")});

    Config cfg;
    cfg.corner = QStringLiteral("bottom-right");
    cfg.widthPercent = 40;
    cfg.heightPercent = 30;
    cfg.fadeTimeoutMs = 150;

    OverlayWindow overlay(&model, nullptr, cfg);
    overlay.onIncomingEvent();
    QTRY_VERIFY(overlay.isVisible());
    QVERIFY(!overlay.rect().contains(overlay.mapFromGlobal(QCursor::pos())));
    QVERIFY(overlay.isFadeTimerActive());

    // Cursor enters from outside -> auto-fade cancels immediately until Leave.
    QEnterEvent enterEv(QPointF(10, 10), QPointF(10, 10), QPointF(10, 10));
    QCoreApplication::sendEvent(&overlay, &enterEv);
    QVERIFY(!overlay.isFadeTimerActive());

    QTest::qWait(220);
    QVERIFY(overlay.isVisible());

    QEvent leaveEv(QEvent::Leave);
    QCoreApplication::sendEvent(&overlay, &leaveEv);
    QVERIFY(overlay.isFadeTimerActive());
    QTRY_VERIFY_WITH_TIMEOUT(!overlay.isVisible(), 1000);
  }

  void tray_click_shows_menu_without_toggling_overlay() {
    TrayController tray(QStringLiteral("/tmp/openchat-test-config.json"));
    QSignalSpy toggleSpy(&tray, &TrayController::toggleRequested);

    auto *sysTray = tray.trayIcon();
    QVERIFY(sysTray != nullptr);
    emit sysTray->activated(QSystemTrayIcon::Trigger);
    emit sysTray->activated(QSystemTrayIcon::DoubleClick);
    QCOMPARE(toggleSpy.count(), 0);

    QVERIFY(tray.menu() != nullptr);
    tray.menu()->close();

    QAction *toggleAction = nullptr;
    for (QAction *act : tray.menu()->actions()) {
      if (act->text() == QLatin1String("Toggle Overlay")) {
        toggleAction = act;
        break;
      }
    }
    QVERIFY(toggleAction != nullptr);
    toggleAction->trigger();
    QCOMPARE(toggleSpy.count(), 1);
  }

  void message_delegate_groups_consecutive_sender_messages_and_paints_cleanly() {
    SessionModel model(100);
    model.appendEvent({1, 1'700'000'000'000LL, QStringLiteral("join"), QStringLiteral("arka"), {}});
    model.appendEvent({2, 1'700'000'010'000LL, QStringLiteral("msg"), QStringLiteral("arka"),
                       QStringLiteral("testing the frosted backdrop")});
    model.appendEvent({3, 1'700'000'025'000LL, QStringLiteral("msg"), QStringLiteral("arka"),
                       QStringLiteral("second consecutive line")});
    model.appendEvent({4, 1'700'000'200'000LL, QStringLiteral("msg"), QStringLiteral("arka"),
                       QStringLiteral("after group window expires")});
    model.appendEvent({5, 1'700'000'210'000LL, QStringLiteral("leave"), QStringLiteral("arka"), {}});

    MessageDelegate delegate(12);
    delegate.setBackdrop(QColor(0x0C, 0x0F, 0x16), 0.55);

    QStyleOptionViewItem opt;
    opt.rect = QRect(0, 0, 420, 40);

    const QSize firstMsg = delegate.sizeHint(opt, model.index(1));
    const QSize groupedMsg = delegate.sizeHint(opt, model.index(2));
    const QSize expiredGroupMsg = delegate.sizeHint(opt, model.index(3));

    QVERIFY(firstMsg.height() > groupedMsg.height());
    QVERIFY(expiredGroupMsg.height() > groupedMsg.height());

    QImage canvas(420, 220, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    QPainter p(&canvas);
    int y = 0;
    for (int row = 0; row < model.rowCount(); ++row) {
      const QModelIndex idx = model.index(row);
      const QSize sz = delegate.sizeHint(opt, idx);
      opt.rect = QRect(0, y, 420, sz.height());
      delegate.paint(&p, opt, idx);
      y += sz.height();
    }
    delegate.setBackdrop(QColor(0x0C, 0x0F, 0x16), 0.0);
    opt.rect = QRect(0, 0, 420, firstMsg.height());
    delegate.paint(&p, opt, model.index(1));
    p.end();
    QVERIFY(!canvas.isNull());

    Config cfg;
    cfg.corner = QStringLiteral("top-right");
    cfg.marginX = 16;
    cfg.marginY = 16;
    cfg.widthPercent = 40;
    cfg.heightPercent = 30;
    cfg.bgOpacity = 0.65;
    OverlayWindow overlay(&model, nullptr, cfg, nullptr, true);
    overlay.setPreviewVisible(true);
    QTRY_VERIFY(overlay.isVisible());
    const QPixmap shot = overlay.grab();
    QVERIFY(!shot.isNull());
  }

  void detects_links_hovers_blue_clicks_and_copies_message_text() {
    const QString msg = QStringLiteral(
        "see (https://en.wikipedia.org/wiki/Qt_(software)), www.qt.io! and foo.www.bar");
    const auto links = detectMessageLinks(msg);
    QCOMPARE(links.size(), 2);
    QCOMPARE(msg.mid(links[0].start, links[0].length),
             QStringLiteral("https://en.wikipedia.org/wiki/Qt_(software)"));
    QCOMPARE(links[0].url, QUrl(QStringLiteral("https://en.wikipedia.org/wiki/Qt_(software)")));
    QCOMPARE(msg.mid(links[1].start, links[1].length), QStringLiteral("www.qt.io"));
    QCOMPARE(links[1].url, QUrl(QStringLiteral("https://www.qt.io")));

    SessionModel model(100);
    model.appendEvent({1, 1'700'000'000'000LL, QStringLiteral("join"), QStringLiteral("alice"), {}});
    model.appendEvent({2, 1'700'000'010'000LL, QStringLiteral("msg"), QStringLiteral("alice"), msg});

    QCOMPARE(copyTextForIndex(model.index(0)), QStringLiteral("alice joined"));
    QCOMPARE(copyTextForIndex(model.index(1)), msg);
    QVERIFY(copyFullLineForIndex(model.index(1)).contains(QStringLiteral("alice: %1").arg(msg)));

    Config cfg;
    cfg.widthPercent = 60;
    cfg.heightPercent = 35;
    cfg.fontSizePt = 12;

    OverlayWindow overlay(&model, nullptr, cfg);
    QUrl openedUrl;
    overlay.setLinkOpener([&](const QUrl &url) { openedUrl = url; });
    QSignalSpy linkSpy(&overlay, &OverlayWindow::linkActivated);

    overlay.onShow();
    QTRY_VERIFY(overlay.isVisible());

    auto *listView = overlay.findChild<QListView *>(QStringLiteral("ListView"));
    auto *noticeLabel = overlay.findChild<QLabel *>(QStringLiteral("NoticeLabel"));
    QVERIFY(listView != nullptr);
    QVERIFY(noticeLabel != nullptr);
    auto *delegate = qobject_cast<MessageDelegate *>(listView->itemDelegate());
    QVERIFY(delegate != nullptr);

    const QModelIndex msgIdx = model.index(1);
    QTRY_VERIFY(listView->visualRect(msgIdx).isValid());
    const QRect itemRect = listView->visualRect(msgIdx);

    auto sendViewportMouse = [&](QEvent::Type type, const QPoint &pt, Qt::MouseButton btn = Qt::NoButton) {
      const QPointF local(pt);
      const QPointF global(listView->viewport()->mapToGlobal(pt));
      QMouseEvent ev(type, local, global, btn, btn == Qt::NoButton ? Qt::NoButton : btn, Qt::NoModifier);
      QCoreApplication::sendEvent(listView->viewport(), &ev);
    };

    // Locate pixel inside the first link and verify hover highlights it in delegate state.
    QPoint firstLinkPt(-1, -1);
    QPoint secondLinkPt(-1, -1);
    QPoint nonLinkPt(-1, -1);
    for (int y = itemRect.top() + 18; y <= itemRect.bottom() - 2; y += 2) {
      for (int x = itemRect.left() + 14; x <= itemRect.right() - 28; x += 4) {
        const QPoint pt(x, y);
        sendViewportMouse(QEvent::MouseMove, pt);
        if (delegate->hoveredLinkRow() == msgIdx) {
          if (delegate->hoveredLinkStart() == links[0].start && firstLinkPt.x() < 0) {
            firstLinkPt = pt;
          } else if (delegate->hoveredLinkStart() == links[1].start && secondLinkPt.x() < 0) {
            secondLinkPt = pt;
          }
        } else if (nonLinkPt.x() < 0 && !delegate->copyButtonRect(msgIdx, itemRect).contains(pt)) {
          nonLinkPt = pt;
        }
      }
    }
    QVERIFY2(firstLinkPt.x() >= 0, "Expected to hit first link inside viewport");
    QVERIFY2(secondLinkPt.x() >= 0, "Expected to hit second link inside viewport");
    QVERIFY2(nonLinkPt.x() >= 0, "Expected non-link coordinate inside row");

    // Hovering plain text clears link hover state & cursor.
    sendViewportMouse(QEvent::MouseMove, nonLinkPt);
    QVERIFY(!delegate->hoveredLinkRow().isValid());
    QCOMPARE(delegate->hoveredLinkStart(), -1);
    QVERIFY(!listView->viewport()->testAttribute(Qt::WA_SetCursor) ||
            listView->viewport()->cursor().shape() != Qt::PointingHandCursor);

    // Hovering link activates PointingHandCursor and sets hovered link span.
    sendViewportMouse(QEvent::MouseMove, firstLinkPt);
    QCOMPARE(delegate->hoveredLinkRow(), msgIdx);
    QCOMPARE(delegate->hoveredLinkStart(), links[0].start);
    QCOMPARE(listView->viewport()->cursor().shape(), Qt::PointingHandCursor);

    // Click first link -> opens URL via opener + linkActivated signal.
    sendViewportMouse(QEvent::MouseButtonPress, firstLinkPt, Qt::LeftButton);
    sendViewportMouse(QEvent::MouseButtonRelease, firstLinkPt, Qt::LeftButton);
    QCOMPARE(linkSpy.count(), 1);
    QCOMPARE(openedUrl, links[0].url);

    // Click second link -> opens https://www.qt.io.
    sendViewportMouse(QEvent::MouseMove, secondLinkPt);
    sendViewportMouse(QEvent::MouseButtonPress, secondLinkPt, Qt::LeftButton);
    sendViewportMouse(QEvent::MouseButtonRelease, secondLinkPt, Qt::LeftButton);
    QCOMPARE(linkSpy.count(), 2);
    QCOMPARE(openedUrl, links[1].url);

    // Paint both normal (italic) and hovered (blue italic) states onto image cleanly.
    const QPixmap shot = overlay.grab();
    QVERIFY(!shot.isNull());

    // Hover and click copy button -> copies pure message text and shows confirmation notice.
    const QRect copyRect = delegate->copyButtonRect(msgIdx, itemRect);
    QVERIFY(copyRect.isValid());
    auto *cb = QGuiApplication::clipboard();
    QVERIFY(cb != nullptr);
    cb->setText(QStringLiteral("stale"));
    sendViewportMouse(QEvent::MouseMove, copyRect.center());
    QCOMPARE(delegate->hoveredRow(), msgIdx);
    QVERIFY(delegate->isCopyButtonHovered());
    QCOMPARE(listView->viewport()->cursor().shape(), Qt::PointingHandCursor);

    sendViewportMouse(QEvent::MouseButtonPress, copyRect.center(), Qt::LeftButton);
    sendViewportMouse(QEvent::MouseButtonRelease, copyRect.center(), Qt::LeftButton);
    QCOMPARE(cb->text(), msg);
    QVERIFY(noticeLabel->isVisible());
    QVERIFY(noticeLabel->text().contains(QStringLiteral("copied"), Qt::CaseInsensitive));
  }

  void input_box_enforces_limit_on_typing_and_truncates_paste_with_warning() {
    SessionModel model(100);
    Config cfg;
    cfg.widthPercent = 60;
    cfg.heightPercent = 30;
    cfg.fadeTimeoutMs = 5000;

    OverlayWindow overlay(&model, nullptr, cfg);
    auto *inputEdit = overlay.findChild<QLineEdit *>(QStringLiteral("InputEdit"));
    auto *noticeLabel = overlay.findChild<QLabel *>(QStringLiteral("NoticeLabel"));
    QVERIFY(inputEdit != nullptr);
    QVERIFY(noticeLabel != nullptr);

    overlay.onShow();
    QTRY_VERIFY(overlay.isVisible());
    QTRY_VERIFY(inputEdit->hasFocus());

    // Fill 999 code points (including a 2-UTF-16-unit emoji surrogate pair) + 1 more char.
    const QString emoji = QStringLiteral("🚀");
    const QString seed = QString(kMaxBodyCodePoints - 2, QLatin1Char('a')) + emoji;
    QCOMPARE(countCodePoints(seed), kMaxBodyCodePoints - 1);
    inputEdit->setText(seed);

    QTest::keyClick(inputEdit, Qt::Key_B);
    QCOMPARE(countCodePoints(inputEdit->text()), kMaxBodyCodePoints);
    QVERIFY(inputEdit->text().endsWith(QLatin1Char('b')));

    // Typing past kMaxBodyCodePoints must be blocked cleanly in the input box itself.
    QTest::keyClick(inputEdit, Qt::Key_C);
    QCOMPARE(countCodePoints(inputEdit->text()), kMaxBodyCodePoints);
    QVERIFY(!inputEdit->text().endsWith(QLatin1Char('c')));
    QVERIFY(!noticeLabel->isVisible());

    // Editing via Backspace still works at the limit, freeing space for one character.
    QTest::keyClick(inputEdit, Qt::Key_Backspace);
    QCOMPARE(countCodePoints(inputEdit->text()), kMaxBodyCodePoints - 1);
    QTest::keyClick(inputEdit, Qt::Key_Z);
    QCOMPARE(countCodePoints(inputEdit->text()), kMaxBodyCodePoints);
    QVERIFY(inputEdit->text().endsWith(QLatin1Char('z')));

    // Pasting when partial room remains truncates excess text and shows warning notice.
    auto *cb = QGuiApplication::clipboard();
    QVERIFY(cb != nullptr);
    inputEdit->setText(QString(kMaxBodyCodePoints - 5, QLatin1Char('x')));
    inputEdit->setCursorPosition(inputEdit->text().size());
    cb->setText(QStringLiteral("1234567890"), QClipboard::Clipboard);
    QTest::keyClick(inputEdit, Qt::Key_V, Qt::ControlModifier);

    QCOMPARE(countCodePoints(inputEdit->text()), kMaxBodyCodePoints);
    QVERIFY(inputEdit->text().endsWith(QStringLiteral("12345")));
    QVERIFY(noticeLabel->isVisible());
    QVERIFY(noticeLabel->text().contains(QStringLiteral("truncated"), Qt::CaseInsensitive));

    // Pasting when already at limit keeps text at 1000 chars and warns.
    noticeLabel->hide();
    cb->setText(QStringLiteral("extra"), QClipboard::Clipboard);
    QTest::keyClick(inputEdit, Qt::Key_V, Qt::ControlModifier);
    QCOMPARE(countCodePoints(inputEdit->text()), kMaxBodyCodePoints);
    QVERIFY(inputEdit->text().endsWith(QStringLiteral("12345")));
    QVERIFY(noticeLabel->isVisible());
    QVERIFY(noticeLabel->text().contains(QStringLiteral("truncated"), Qt::CaseInsensitive));

    // Pasting directly into an empty box above 1000 chars also truncates & warns.
    noticeLabel->hide();
    inputEdit->clear();
    cb->setText(QString(kMaxBodyCodePoints + 250, QLatin1Char('p')), QClipboard::Clipboard);
    inputEdit->paste();
    QCOMPARE(countCodePoints(inputEdit->text()), kMaxBodyCodePoints);
    QVERIFY(noticeLabel->isVisible());
    QVERIFY(noticeLabel->text().contains(QStringLiteral("truncated"), Qt::CaseInsensitive));
  }
};

QTEST_MAIN(TestSettingsPreview)
#include "test_settings_preview.moc"
