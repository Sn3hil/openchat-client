#include "net/ChatClient.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QWebSocketServer>
#include <QtTest>

using namespace openchat;

class TestWsClient : public QObject {
  Q_OBJECT
private slots:
  void joins_exchanges_messages_and_stops_on_fatal_codes() {
    QWebSocketServer srv(QStringLiteral("mock"), QWebSocketServer::NonSecureMode);
    QVERIFY(srv.listen(QHostAddress::LocalHost, 0));

    QString seenClientId;
    bool seenPong = false;
    QWebSocket *serverSock = nullptr;

    connect(&srv, &QWebSocketServer::newConnection, &srv, [&]() {
      auto *sock = srv.nextPendingConnection();
      serverSock = sock;
      connect(sock, &QWebSocket::textMessageReceived, sock,
              [sock, &seenClientId, &seenPong](const QString &msg) {
                const auto obj = QJsonDocument::fromJson(msg.toUtf8()).object();
                const auto t = obj.value(QStringLiteral("t")).toString();
                if (t == QLatin1String("join")) {
                  seenClientId = obj.value(QStringLiteral("clientId")).toString();
                  const auto pw = obj.value(QStringLiteral("password")).toString();
                  if (pw == QLatin1String("bad")) {
                    sock->sendTextMessage(QStringLiteral(R"({"t":"error","code":"bad_password"})"));
                    sock->close(static_cast<QWebSocketProtocol::CloseCode>(4002),
                                QStringLiteral("bad_password"));
                  } else if (pw == QLatin1String("dup")) {
                    sock->close(static_cast<QWebSocketProtocol::CloseCode>(4003),
                                QStringLiteral("replaced"));
                  } else {
                    sock->sendTextMessage(QStringLiteral(
                        R"({"t":"welcome","you":"alice","created":true,"members":["alice"],"log":[{"id":1,"ts":1,"kind":"join","from":"alice"}]})"));
                  }
                } else if (t == QLatin1String("msg")) {
                  const QString body = obj.value(QStringLiteral("body")).toString();
                  sock->sendTextMessage(QStringLiteral(
                                            R"({"t":"event","id":2,"ts":2,"kind":"msg","from":"alice","body":"%1"})")
                                            .arg(body));
                } else if (t == QLatin1String("pong")) {
                  seenPong = true;
                }
              });
    });

    ChatClient client;
    Config cfg;
    cfg.serverUrl = QStringLiteral("ws://127.0.0.1:%1/ws").arg(srv.serverPort());
    cfg.room = QStringLiteral("r");
    cfg.name = QStringLiteral("alice");
    cfg.password = QStringLiteral("good");

    QSignalSpy welcomeSpy(&client, &ChatClient::welcomeReceived);
    QSignalSpy eventSpy(&client, &ChatClient::eventReceived);
    client.start(cfg);
    QTRY_COMPARE(welcomeSpy.count(), 1);
    QCOMPARE(welcomeSpy.at(0).at(1).toBool(), false);
    QVERIFY(!seenClientId.isEmpty());
    QCOMPARE(client.status(), ChatClient::Status::Connected);

    // Send a message and verify server broadcast round-trip
    QVERIFY(client.sendChatMessage(QStringLiteral("hello world")));
    QTRY_COMPARE(eventSpy.count(), 1);
    QCOMPARE(eventSpy.takeFirst().at(0).value<ChatEvent>().body, QStringLiteral("hello world"));

    // Server ping triggers pong
    QVERIFY(serverSock != nullptr);
    serverSock->sendTextMessage(QStringLiteral(R"({"t":"ping"})"));
    QTRY_VERIFY(seenPong);

    // Simulate transient tunnel drop (1001) -> auto-reconnect emits isReconnect=true with same clientId
    const QString initialCid = seenClientId;
    seenClientId.clear();
    serverSock->close(QWebSocketProtocol::CloseCodeGoingAway, QStringLiteral("edge_reset"));
    QTRY_COMPARE_WITH_TIMEOUT(welcomeSpy.count(), 2, 3000);
    QCOMPARE(welcomeSpy.at(1).at(1).toBool(), true);
    QCOMPARE(seenClientId, initialCid);

    // Bad password (4002) -> FatalError without auto-reconnect
    cfg.password = QStringLiteral("bad");
    QSignalSpy fatalSpy(&client, &ChatClient::fatalErrorReceived);
    client.start(cfg);
    QTRY_COMPARE(fatalSpy.count(), 1);
    QCOMPARE(client.status(), ChatClient::Status::FatalError);
    QCOMPARE(fatalSpy.takeFirst().at(0).toString(), QStringLiteral("Wrong room password"));

    // Replaced (4003) -> FatalError without auto-reconnect
    cfg.password = QStringLiteral("dup");
    client.start(cfg);
    QTRY_COMPARE(fatalSpy.count(), 1);
    QCOMPARE(client.status(), ChatClient::Status::FatalError);
  }

  void enters_reconnecting_on_closed_port() {
    QTcpServer probe;
    QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
    const quint16 deadPort = probe.serverPort();
    probe.close();

    ChatClient client;
    Config cfg;
    cfg.serverUrl = QStringLiteral("ws://127.0.0.1:%1/ws").arg(deadPort);
    cfg.room = QStringLiteral("r");
    cfg.password = QStringLiteral("pw");

    client.start(cfg);
    QTRY_COMPARE(client.status(), ChatClient::Status::Reconnecting);
    client.stop();
    QCOMPARE(client.status(), ChatClient::Status::Disconnected);
  }
};

QTEST_MAIN(TestWsClient)
#include "test_ws_client.moc"
