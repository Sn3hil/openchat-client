#include "core/Config.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace openchat;

class TestConfig : public QObject {
  Q_OBJECT
private slots:
  void round_trip_and_permissions() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("sub/config.json"));

    Config cfg;
    cfg.serverUrl = QStringLiteral("wss://chat.example.com/ws");
    cfg.room = QStringLiteral("movies");
    cfg.name = QStringLiteral("alice");
    cfg.password = QStringLiteral("s3cr3t");
    cfg.hotkey = QStringLiteral("Ctrl+Shift+C");
    cfg.corner = QStringLiteral("bottom-right");
    cfg.theme = QStringLiteral("light");
    cfg.marginX = 24;
    cfg.marginY = 36;
    cfg.widthPercent = 80;
    cfg.heightPercent = 35;
    cfg.fadeTimeoutMs = 5000;
    cfg.bgOpacity = 0.70;
    cfg.bgColor = QStringLiteral("#1a2B3c");
    cfg.fontSizePt = 14;
    cfg.unfocusOnSend = false;
    cfg.maxLocalMessages = 250;

    QString err;
    QVERIFY2(saveConfigFile(path, cfg, &err), qPrintable(err));

    const auto res = loadConfigFile(path, true);
    QVERIFY2(res.ok, qPrintable(res.error));
    QCOMPARE(res.config.serverUrl, cfg.serverUrl);
    QCOMPARE(res.config.room, cfg.room);
    QCOMPARE(res.config.name, cfg.name);
    QCOMPARE(res.config.password, cfg.password);
    QCOMPARE(res.config.hotkey, cfg.hotkey);
    QCOMPARE(res.config.corner, QStringLiteral("bottom-right"));
    QCOMPARE(res.config.theme, QStringLiteral("light"));
    QCOMPARE(res.config.marginX, 24);
    QCOMPARE(res.config.marginY, 36);
    QCOMPARE(res.config.widthPercent, 80);
    QCOMPARE(res.config.heightPercent, 35);
    QCOMPARE(res.config.fadeTimeoutMs, 5000);
    QCOMPARE(res.config.bgOpacity, 0.70);
    QCOMPARE(res.config.bgColor, QStringLiteral("#1a2b3c"));
    QCOMPARE(res.config.fontSizePt, 14);
    QCOMPARE(res.config.unfocusOnSend, false);
    QCOMPARE(res.config.maxLocalMessages, 250);

#ifdef Q_OS_UNIX
    QFile f(path);
    const auto perms = f.permissions();
    QVERIFY(perms & QFileDevice::ReadOwner);
    QVERIFY(perms & QFileDevice::WriteOwner);
    QVERIFY(!(perms & QFileDevice::ReadGroup));
    QVERIFY(!(perms & QFileDevice::ReadOther));
#endif
  }

  void validation_rejects_invalid_inputs() {
    Config cfg;
    QVERIFY(!validateConfig(cfg, false).has_value());
    QVERIFY(validateConfig(cfg, true).has_value()); // empty password

    cfg.password = QStringLiteral("pw");
    QVERIFY(!validateConfig(cfg, true).has_value());

    Config badUrl = cfg;
    badUrl.serverUrl = QStringLiteral("https://chat.example.com/ws");
    QVERIFY(validateConfig(badUrl, true).has_value());

    Config badRoom = cfg;
    badRoom.room = QStringLiteral("   ");
    QVERIFY(validateConfig(badRoom, true).has_value());

    Config badWidth = cfg;
    badWidth.widthPercent = 10;
    QVERIFY(validateConfig(badWidth, true).has_value());

    Config zeroOpacity = cfg;
    zeroOpacity.bgOpacity = 0.0;
    QVERIFY(!validateConfig(zeroOpacity, true).has_value());

    Config fullOpacity = cfg;
    fullOpacity.bgOpacity = 1.0;
    QVERIFY(!validateConfig(fullOpacity, true).has_value());

    Config negOpacity = cfg;
    negOpacity.bgOpacity = -0.05;
    QVERIFY(validateConfig(negOpacity, true).has_value());

    Config badOpacity = cfg;
    badOpacity.bgOpacity = 1.05;
    QVERIFY(validateConfig(badOpacity, true).has_value());

    Config badCorner = cfg;
    badCorner.corner = QStringLiteral("center");
    QVERIFY(validateConfig(badCorner, true).has_value());

    Config badMargin = cfg;
    badMargin.marginX = -1;
    QVERIFY(validateConfig(badMargin, true).has_value());

    Config badTheme = cfg;
    badTheme.theme = QStringLiteral("amoled-purple");
    QVERIFY(validateConfig(badTheme, true).has_value());

    Config badColor = cfg;
    badColor.bgColor = QStringLiteral("red");
    QVERIFY(validateConfig(badColor, true).has_value());

    Config shortColor = cfg;
    shortColor.bgColor = QStringLiteral("#abc");
    QVERIFY(!validateConfig(shortColor, true).has_value());
  }

  void rejects_corrupt_json_file() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("bad.json"));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("{not valid json");
    f.close();

    const auto res = loadConfigFile(path, false);
    QVERIFY(!res.ok);
  }

  void detects_valid_existing_config_file() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString missingPath = dir.filePath(QStringLiteral("missing.json"));
    QVERIFY(!hasValidConfigFile(missingPath));

    Config cfg;
    QVERIFY(saveConfigFile(missingPath, cfg));
    QVERIFY(!hasValidConfigFile(missingPath)); // password still empty

    cfg.password = QStringLiteral("secret");
    QVERIFY(saveConfigFile(missingPath, cfg));
    QVERIFY(hasValidConfigFile(missingPath));
  }
};

QTEST_MAIN(TestConfig)
#include "test_config.moc"
