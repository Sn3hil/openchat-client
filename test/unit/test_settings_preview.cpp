#include "core/SessionModel.h"
#include "ui/OverlayWindow.h"
#include "ui/SettingsDialog.h"
#include "ui/TrayController.h"

#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QCursor>
#include <QEnterEvent>
#include <QGuiApplication>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSlider>
#include <QSpinBox>
#include <QTemporaryDir>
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

  void incoming_event_focuses_input_and_fades_out() {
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
    QVERIFY(!overlay.testAttribute(Qt::WA_ShowWithoutActivating));

    auto *inputEdit = overlay.findChild<QLineEdit *>(QStringLiteral("InputEdit"));
    QVERIFY(inputEdit != nullptr);
    QVERIFY(inputEdit->isVisible());
    QTRY_VERIFY(inputEdit->hasFocus());
    QVERIFY(overlay.isFadeTimerActive());

    // Synthetic Enter at the unchanged cursor position must not stop the fade timer.
    const QPoint localCursor = overlay.mapFromGlobal(QCursor::pos());
    QEnterEvent stationaryEnter(localCursor, localCursor, QCursor::pos());
    QCoreApplication::sendEvent(&overlay, &stationaryEnter);
    QVERIFY(overlay.isFadeTimerActive());

    // Typing resets the fade timer and delivers keystrokes into InputEdit.
    QTest::qWait(80);
    QTest::keyClick(inputEdit, Qt::Key_H);
    QTest::keyClick(inputEdit, Qt::Key_I);
    QCOMPARE(inputEdit->text(), QStringLiteral("hi"));
    QVERIFY(overlay.isVisible());
    QVERIFY(overlay.isFadeTimerActive());

    // After fadeTimeoutMs of inactivity, the overlay fades away automatically.
    QTRY_VERIFY_WITH_TIMEOUT(!overlay.isVisible(), 1000);
    QVERIFY(!overlay.isFadeTimerActive());

    // Simulate OS restoring focus to the other app while overlay is hidden.
    otherApp.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&otherApp));

    // Re-appearing on a subsequent message takes focus back from otherApp and starts the fade timer.
    overlay.onIncomingEvent();
    QTRY_VERIFY(overlay.isVisible());
    QVERIFY(overlay.isFadeTimerActive());
    QTRY_VERIFY(inputEdit->hasFocus());

    // Moving the cursor out (Leave) then back in (Enter) cancels auto-fade until Leave.
    QEvent leaveEv(QEvent::Leave);
    QCoreApplication::sendEvent(&overlay, &leaveEv);
    QVERIFY(overlay.isFadeTimerActive());

    QEnterEvent realEnter(QPointF(10, 10), QPointF(10, 10), QPointF(10, 10));
    QCoreApplication::sendEvent(&overlay, &realEnter);
    QVERIFY(!overlay.isFadeTimerActive());

    QTest::qWait(220);
    QVERIFY(overlay.isVisible());

    QEvent exitEv(QEvent::Leave);
    QCoreApplication::sendEvent(&overlay, &exitEv);
    QVERIFY(overlay.isFadeTimerActive());
    QTRY_VERIFY_WITH_TIMEOUT(!overlay.isVisible(), 1000);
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
};

QTEST_MAIN(TestSettingsPreview)
#include "test_settings_preview.moc"
