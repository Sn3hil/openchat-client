#include "core/SessionModel.h"

#include <QtTest>

using namespace openchat;

class TestSessionModel : public QObject {
  Q_OBJECT
private slots:
  void welcome_replaces_buffer_atomically() {
    SessionModel model(100);
    model.appendSystemNotice(QStringLiteral("old"), 1000);
    QCOMPARE(model.rowCount(), 1);

    WelcomeFrame w;
    w.you = QStringLiteral("alice_2");
    w.created = false;
    w.members = {QStringLiteral("alice"), QStringLiteral("alice_2")};
    w.log = {
        {1, 2000, QStringLiteral("join"), QStringLiteral("alice"), {}},
        {2, 3000, QStringLiteral("msg"), QStringLiteral("alice"), QStringLiteral("<b>hi</b>")},
    };

    model.applyWelcome(QStringLiteral("Movies"), w, 4000);
    QCOMPARE(model.assignedName(), QStringLiteral("alice_2"));
    QCOMPARE(model.members(), (QStringList{QStringLiteral("alice"), QStringLiteral("alice_2")}));
    QCOMPARE(model.rowCount(), 3); // 2 log items + 1 system notice

    const auto msgIdx = model.index(1);
    QCOMPARE(model.data(msgIdx, SessionModel::BodyRole).toString(), QStringLiteral("<b>hi</b>"));
    QVERIFY(model.data(msgIdx, Qt::DisplayRole).toString().contains(QStringLiteral("<b>hi</b>")));

    const auto sysIdx = model.index(2);
    QCOMPARE(model.data(sysIdx, SessionModel::KindRole).toString(), QStringLiteral("system"));
    QVERIFY(model.data(sysIdx, SessionModel::BodyRole).toString().contains(QStringLiteral("2 online")));
  }

  void tracks_members_and_enforces_cap() {
    SessionModel model(3);
    model.appendEvent({1, 1000, QStringLiteral("join"), QStringLiteral("bob"), {}});
    QCOMPARE(model.members(), QStringList{QStringLiteral("bob")});
    model.appendEvent({2, 2000, QStringLiteral("msg"), QStringLiteral("bob"), QStringLiteral("one")});
    model.appendEvent({3, 3000, QStringLiteral("msg"), QStringLiteral("bob"), QStringLiteral("two")});
    model.appendEvent({4, 4000, QStringLiteral("leave"), QStringLiteral("bob"), {}});

    QVERIFY(model.members().isEmpty());
    QCOMPARE(model.rowCount(), 3);
    QCOMPARE(model.data(model.index(0), SessionModel::IdRole).toLongLong(), qint64{2});
    QCOMPARE(model.data(model.index(2), SessionModel::IdRole).toLongLong(), qint64{4});
  }

  void quiet_reconnect_suppresses_duplicate_notice_and_popup() {
    SessionModel model(100);
    WelcomeFrame initial;
    initial.you = QStringLiteral("alice");
    initial.created = true;
    initial.members = {QStringLiteral("alice")};
    initial.log = {{1, 1000, QStringLiteral("join"), QStringLiteral("alice"), {}}};

    QVERIFY(model.applyWelcome(QStringLiteral("r"), initial, 1500, false));
    QCOMPARE(model.rowCount(), 2); // join + "* created room..."
    QCOMPARE(model.lastSeenEventId(), qint64{1});

    model.appendEvent({2, 2000, QStringLiteral("msg"), QStringLiteral("alice"), QStringLiteral("hi")});
    QCOMPARE(model.lastSeenEventId(), qint64{2});

    // Quiet reconnect to the same session with no new events -> no notice, returns false
    WelcomeFrame quiet;
    quiet.you = QStringLiteral("alice");
    quiet.created = false;
    quiet.members = {QStringLiteral("alice")};
    quiet.log = {
        {1, 1000, QStringLiteral("join"), QStringLiteral("alice"), {}},
        {2, 2000, QStringLiteral("msg"), QStringLiteral("alice"), QStringLiteral("hi")},
    };
    QVERIFY(!model.applyWelcome(QStringLiteral("r"), quiet, 3000, true));
    QCOMPARE(model.rowCount(), 2); // no "* joined..." appended

    // Reconnect where a message arrived while offline -> returns true, still no duplicate "* joined..."
    WelcomeFrame withUnseen = quiet;
    withUnseen.log.push_back({3, 3500, QStringLiteral("msg"), QStringLiteral("bob"), QStringLiteral("missed me?")});
    QVERIFY(model.applyWelcome(QStringLiteral("r"), withUnseen, 4000, true));
    QCOMPARE(model.rowCount(), 3);
    QCOMPARE(model.lastSeenEventId(), qint64{3});

    // Reconnect after room was destroyed & recreated -> returns true and appends system notice
    WelcomeFrame recreated;
    recreated.you = QStringLiteral("alice");
    recreated.created = true;
    recreated.members = {QStringLiteral("alice")};
    recreated.log = {{1, 5000, QStringLiteral("join"), QStringLiteral("alice"), {}}};
    QVERIFY(model.applyWelcome(QStringLiteral("r"), recreated, 5500, true));
    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.data(model.index(1), SessionModel::KindRole).toString(), QStringLiteral("system"));
  }
};

QTEST_MAIN(TestSessionModel)
#include "test_session_model.moc"
