#include "core/Protocol.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

using namespace openchat;

class TestProtocol : public QObject {
  Q_OBJECT
private slots:
  void encodes_client_frames() {
    const auto joinJson = QJsonDocument::fromJson(
        encodeJoin(QStringLiteral("Movies"), QStringLiteral("alice"), QStringLiteral("pw"),
                   QStringLiteral("11111111-1111-4111-8111-111111111111"))
            .toUtf8());
    QVERIFY(joinJson.isObject());
    const auto jo = joinJson.object();
    QCOMPARE(jo.value(QStringLiteral("t")).toString(), QStringLiteral("join"));
    QCOMPARE(jo.value(QStringLiteral("v")).toInt(), 1);
    QCOMPARE(jo.value(QStringLiteral("room")).toString(), QStringLiteral("Movies"));
    QCOMPARE(jo.value(QStringLiteral("name")).toString(), QStringLiteral("alice"));
    QCOMPARE(jo.value(QStringLiteral("password")).toString(), QStringLiteral("pw"));
    QCOMPARE(jo.value(QStringLiteral("clientId")).toString(),
             QStringLiteral("11111111-1111-4111-8111-111111111111"));

    const auto msgJson = QJsonDocument::fromJson(encodeMsg(QStringLiteral("hello")).toUtf8());
    QCOMPARE(msgJson.object().value(QStringLiteral("t")).toString(), QStringLiteral("msg"));
    QCOMPARE(msgJson.object().value(QStringLiteral("body")).toString(), QStringLiteral("hello"));

    const auto pongJson = QJsonDocument::fromJson(encodePong().toUtf8());
    QCOMPARE(pongJson.object().value(QStringLiteral("t")).toString(), QStringLiteral("pong"));
  }

  void replays_golden_fixture() {
    QFile f(QStringLiteral(OPENCHAT_FIXTURES_DIR "/transcript.json"));
    QVERIFY2(f.open(QIODevice::ReadOnly), "Failed to open transcript.json");
    const auto doc = QJsonDocument::fromJson(f.readAll());
    QVERIFY(doc.isObject());
    const auto root = doc.object();

    auto toStr = [&](const char *key) {
      return QString::fromUtf8(
          QJsonDocument(root.value(QLatin1String(key)).toObject()).toJson(QJsonDocument::Compact));
    };

    const auto w1 = parseServerFrame(toStr("serverWelcomeCreated"));
    QVERIFY(w1.has_value());
    const auto *wf1 = std::get_if<WelcomeFrame>(&*w1);
    QVERIFY(wf1 != nullptr);
    QCOMPARE(wf1->you, QStringLiteral("alice"));
    QVERIFY(wf1->created);
    QCOMPARE(wf1->members, QStringList{QStringLiteral("alice")});
    QCOMPARE(wf1->log.size(), size_t{1});
    QCOMPARE(wf1->log[0].kind, QStringLiteral("join"));
    QCOMPARE(wf1->log[0].tsMs, qint64{1733400002000});

    const auto w2 = parseServerFrame(toStr("serverWelcomeCollision"));
    QVERIFY(w2.has_value());
    const auto *wf2 = std::get_if<WelcomeFrame>(&*w2);
    QVERIFY(wf2 != nullptr);
    QCOMPARE(wf2->you, QStringLiteral("alice_2"));
    QVERIFY(!wf2->created);
    QCOMPARE(wf2->members.size(), 2);
    QCOMPARE(wf2->log.size(), size_t{2});

    const auto evMsg = parseServerFrame(toStr("serverEventMsg"));
    QVERIFY(evMsg.has_value());
    const auto *em = std::get_if<EventFrame>(&*evMsg);
    QVERIFY(em != nullptr);
    QCOMPARE(em->event.id, qint64{3});
    QCOMPARE(em->event.kind, QStringLiteral("msg"));
    QCOMPARE(em->event.from, QStringLiteral("alice"));
    QCOMPARE(em->event.body, QStringLiteral("anyone seen the new trailer?"));

    const auto evJoin = parseServerFrame(toStr("serverEventJoin"));
    QVERIFY(evJoin.has_value());
    QCOMPARE(std::get<EventFrame>(*evJoin).event.kind, QStringLiteral("join"));

    const auto evLeave = parseServerFrame(toStr("serverEventLeave"));
    QVERIFY(evLeave.has_value());
    QCOMPARE(std::get<EventFrame>(*evLeave).event.kind, QStringLiteral("leave"));

    const auto ping = parseServerFrame(toStr("serverPing"));
    QVERIFY(ping.has_value());
    QVERIFY(std::holds_alternative<PingFrame>(*ping));

    const auto errPw = parseServerFrame(toStr("serverErrorBadPassword"));
    QVERIFY(errPw.has_value());
    QCOMPARE(std::get<ErrorFrame>(*errPw).code, QStringLiteral("bad_password"));

    const auto errRl = parseServerFrame(toStr("serverErrorRateLimited"));
    QVERIFY(errRl.has_value());
    QCOMPARE(std::get<ErrorFrame>(*errRl).code, QStringLiteral("rate_limited"));
  }

  void rejects_malformed_frames() {
    QVERIFY(!parseServerFrame(QStringLiteral("not json")));
    QVERIFY(!parseServerFrame(QStringLiteral("[]")));
    QVERIFY(!parseServerFrame(QStringLiteral(R"({"t":"unknown"})")));
    QVERIFY(!parseServerFrame(QStringLiteral(R"({"t":"error"})")));
    QVERIFY(!parseServerFrame(QStringLiteral(R"({"t":"error","code":""})")));
    QVERIFY(!parseServerFrame(QStringLiteral(R"({"t":"event","id":1,"ts":1,"kind":"msg","from":"a"})")));
    QVERIFY(!parseServerFrame(QStringLiteral(R"({"t":"event","id":1,"ts":1,"kind":"bogus","from":"a"})")));
    QVERIFY(!parseServerFrame(QStringLiteral(R"({"t":"event","kind":"join","from":"a"})")));
    QVERIFY(!parseServerFrame(QStringLiteral(R"({"t":"welcome","you":"","members":[],"log":[]})")));
    QVERIFY(!parseServerFrame(QStringLiteral(R"({"t":"welcome","you":"a","members":[1],"log":[]})")));
  }

  void formats_all_error_codes() {
    const QStringList codes = {
        QStringLiteral("bad_frame"),           QStringLiteral("unsupported_version"),
        QStringLiteral("not_joined"),          QStringLiteral("bad_room"),
        QStringLiteral("bad_password"),        QStringLiteral("room_full"),
        QStringLiteral("server_full"),         QStringLiteral("join_timeout"),
        QStringLiteral("already_joined"),      QStringLiteral("empty_message"),
        QStringLiteral("message_too_long"),    QStringLiteral("rate_limited"),
    };
    for (const auto &c : codes) {
      const auto msg = formatServerError(c);
      QVERIFY(!msg.isEmpty());
      QVERIFY(!msg.startsWith(QStringLiteral("Server error:")));
    }
    QCOMPARE(formatServerError(QStringLiteral("custom_x")), QStringLiteral("Server error: custom_x"));
  }

  void counts_and_truncates_unicode_code_points() {
    const QString emoji = QStringLiteral("🚀");
    QCOMPARE(emoji.size(), 2); // UTF-16 surrogate pair
    QCOMPARE(countCodePoints(emoji), 1);

    const QString mixed = QStringLiteral("ab") + emoji + QStringLiteral("c") + emoji;
    QCOMPARE(countCodePoints(mixed), 5);
    QCOMPARE(countCodePoints(mixed), static_cast<int>(mixed.toUcs4().size()));

    bool truncated = true;
    QCOMPARE(truncateToCodePoints(mixed, 5, &truncated), mixed);
    QVERIFY(!truncated);

    QCOMPARE(truncateToCodePoints(mixed, 3, &truncated), QStringLiteral("ab") + emoji);
    QVERIFY(truncated);

    // Ensure truncation before a surrogate pair never leaves a dangling high surrogate.
    const QString justTwo = truncateToCodePoints(mixed, 2, &truncated);
    QCOMPARE(justTwo, QStringLiteral("ab"));
    QVERIFY(truncated);

    QCOMPARE(truncateToCodePoints(mixed, 0, &truncated), QString());
    QVERIFY(truncated);
  }
};

QTEST_MAIN(TestProtocol)
#include "test_protocol.moc"
