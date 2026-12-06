#include "core/Config.h"
#include "core/Log.h"
#include "core/SessionModel.h"
#include "ipc/IpcBridge.h"
#include "net/ChatClient.h"
#include "platform/PlatformOverlay.h"
#include "ui/OverlayWindow.h"
#include "ui/SettingsDialog.h"
#include "ui/TrayController.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QProcess>
#include <QStyleFactory>
#include <QStringList>
#include <cstdio>

#ifdef OPENCHAT_HAS_LAYERSHELL
#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
#include <LayerShellQt/Shell>
#endif
#endif

namespace {

bool hasFlagArg(int argc, char *argv[], const char *flag) {
  for (int i = 1; i < argc; ++i) {
    if (QString::fromLocal8Bit(argv[i]) == QLatin1String(flag)) return true;
  }
  return false;
}

void applyCliOverrides(openchat::Config &cfg, const QCommandLineParser &parser) {
  if (parser.isSet(QStringLiteral("server"))) cfg.serverUrl = parser.value(QStringLiteral("server"));
  if (parser.isSet(QStringLiteral("room"))) cfg.room = parser.value(QStringLiteral("room"));
  if (parser.isSet(QStringLiteral("name"))) cfg.name = parser.value(QStringLiteral("name"));
  if (parser.isSet(QStringLiteral("password"))) cfg.password = parser.value(QStringLiteral("password"));
  if (parser.isSet(QStringLiteral("password-env"))) {
    const QString envName = parser.value(QStringLiteral("password-env"));
    const QByteArray val = qgetenv(envName.toUtf8().constData());
    if (!val.isEmpty()) cfg.password = QString::fromUtf8(val);
  }
}

void setupParser(QCommandLineParser &parser) {
  parser.setApplicationDescription(QStringLiteral("OpenChat translucent always-on-top chat overlay"));
  parser.addHelpOption();
  parser.addVersionOption();
  parser.addOption({QStringLiteral("config"), QStringLiteral("Path to config.json"), QStringLiteral("path")});
  parser.addOption({QStringLiteral("headless"), QStringLiteral("Run overlay + tray daemon without Settings dialog")});
  parser.addOption({QStringLiteral("settings"), QStringLiteral("Open the Settings dialog")});
  parser.addOption({QStringLiteral("toggle"), QStringLiteral("Toggle compose overlay on running daemon")});
  parser.addOption({QStringLiteral("show"), QStringLiteral("Show overlay on running daemon")});
  parser.addOption({QStringLiteral("hide"), QStringLiteral("Hide overlay on running daemon")});
  parser.addOption({QStringLiteral("quit"), QStringLiteral("Quit running daemon")});
  parser.addOption({QStringLiteral("server"), QStringLiteral("Override server WebSocket URL"), QStringLiteral("url")});
  parser.addOption({QStringLiteral("room"), QStringLiteral("Override room name"), QStringLiteral("room")});
  parser.addOption({QStringLiteral("name"), QStringLiteral("Override display name"), QStringLiteral("name")});
  parser.addOption({QStringLiteral("password"), QStringLiteral("Override room password"), QStringLiteral("password")});
  parser.addOption({QStringLiteral("password-env"), QStringLiteral("Read password from environment variable"), QStringLiteral("var")});
  parser.addOption({QStringLiteral("debug"), QStringLiteral("Enable debug logging to ~/.cache/openchat/logs/ and stderr")});
  parser.addOption({QStringLiteral("log-file"), QStringLiteral("Override debug log file path (implies --debug)"), QStringLiteral("path")});
}

} // namespace

int main(int argc, char *argv[]) {
  const bool wantHeadless = hasFlagArg(argc, argv, "--headless");
  const bool wantIpcCmd = hasFlagArg(argc, argv, "--toggle") ||
                          hasFlagArg(argc, argv, "--show") ||
                          hasFlagArg(argc, argv, "--hide") ||
                          hasFlagArg(argc, argv, "--quit") ||
                          hasFlagArg(argc, argv, "--help") ||
                          hasFlagArg(argc, argv, "-h") ||
                          hasFlagArg(argc, argv, "--version") ||
                          hasFlagArg(argc, argv, "-v");

  if (wantIpcCmd) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("openchat"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    QCommandLineParser parser;
    setupParser(parser);
    parser.process(app);

    const QString configPath = parser.isSet(QStringLiteral("config"))
        ? parser.value(QStringLiteral("config"))
        : openchat::defaultConfigPath();
    const QString ipcName = openchat::IpcBridge::socketNameForConfig(configPath);

    QString cmd;
    if (parser.isSet(QStringLiteral("toggle"))) cmd = QStringLiteral("toggle");
    else if (parser.isSet(QStringLiteral("show"))) cmd = QStringLiteral("show");
    else if (parser.isSet(QStringLiteral("hide"))) cmd = QStringLiteral("hide");
    else if (parser.isSet(QStringLiteral("quit"))) cmd = QStringLiteral("quit");

    if (!openchat::IpcBridge::sendCommand(ipcName, cmd)) {
      std::fprintf(stderr, "openchat: no running instance for %s\n", qPrintable(configPath));
      return 1;
    }
    return 0;
  }

#ifdef OPENCHAT_HAS_LAYERSHELL
#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
  // On Qt < 6.5, useLayerShell() sets QT_WAYLAND_SHELL_INTEGRATION=layer-shell for the whole process.
  if (wantHeadless) {
    LayerShellQt::Shell::useLayerShell();
  }
#else
  Q_UNUSED(wantHeadless);
#endif
#endif

  QApplication app(argc, argv);
  QCoreApplication::setApplicationName(QStringLiteral("openchat"));
  QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

  if (!hasFlagArg(argc, argv, "--debug") && !hasFlagArg(argc, argv, "--log-file")) {
    QLoggingCategory::setFilterRules(QStringLiteral(
        "qt.qpa.wayland.textinput.warning=false\n"
        "qt.qpa.wayland.textinput.debug=false\n"
        "qt.qpa.wayland.warning=false"));
  }

  QCommandLineParser parser;
  setupParser(parser);
  parser.process(app);

  const QString configPath = parser.isSet(QStringLiteral("config"))
      ? parser.value(QStringLiteral("config"))
      : openchat::defaultConfigPath();
  const QString ipcName = openchat::IpcBridge::socketNameForConfig(configPath);

  const bool explicitSettings = parser.isSet(QStringLiteral("settings"));
  const bool explicitHeadless = parser.isSet(QStringLiteral("headless"));

  if (!explicitHeadless && !explicitSettings) {
    // Default launch: if daemon is already running, stay hidden and exit without stealing focus.
    if (openchat::IpcBridge::sendCommand(ipcName, QStringLiteral("ping"))) {
      return 0;
    }
  }

  bool needSettings = explicitSettings;
  if (!explicitSettings && !explicitHeadless) {
    if (!QFileInfo::exists(configPath)) {
      needSettings = true;
    } else {
      auto existing = openchat::loadConfigFile(configPath, false);
      if (!existing.ok) {
        needSettings = true;
      } else {
        applyCliOverrides(existing.config, parser);
        needSettings = openchat::validateConfig(existing.config, true).has_value();
      }
    }
  }

  if (needSettings) {
    if (auto *fusion = QStyleFactory::create(QStringLiteral("Fusion"))) {
      QApplication::setStyle(fusion);
    }
    auto loaded = openchat::loadConfigFile(configPath, false);
    openchat::Config cfg = loaded.config;
    applyCliOverrides(cfg, parser);

    openchat::SettingsDialog dlg(cfg, configPath);
    if (dlg.exec() != QDialog::Accepted) {
      return 0;
    }
    if (!openchat::IpcBridge::sendCommand(ipcName, QStringLiteral("reload"))) {
      QProcess proc;
      proc.setProgram(QCoreApplication::applicationFilePath());
      proc.setArguments({QStringLiteral("--headless"), QStringLiteral("--config"), configPath});
      proc.setStandardInputFile(QProcess::nullDevice());
      proc.setStandardOutputFile(QProcess::nullDevice());
      proc.setStandardErrorFile(QProcess::nullDevice());
      proc.startDetached();
    }
    return 0;
  }

#if defined(OPENCHAT_HAS_LAYERSHELL) && (QT_VERSION < QT_VERSION_CHECK(6, 5, 0))
  if (!explicitHeadless) {
    // On Qt < 6.5, re-launch with --headless so LayerShellQt::Shell::useLayerShell() runs pre-QApplication.
    QProcess proc;
    proc.setProgram(QCoreApplication::applicationFilePath());
    QStringList args = QCoreApplication::arguments().mid(1);
    args.prepend(QStringLiteral("--headless"));
    proc.setArguments(args);
    proc.setStandardInputFile(QProcess::nullDevice());
    proc.setStandardOutputFile(QProcess::nullDevice());
    proc.setStandardErrorFile(QProcess::nullDevice());
    proc.startDetached();
    return 0;
  }
#endif

  // Headless overlay daemon mode
  app.setQuitOnLastWindowClosed(false);
  openchat::configureHeadlessApplication();

  if (parser.isSet(QStringLiteral("debug")) || parser.isSet(QStringLiteral("log-file"))) {
    const QString logPath = parser.isSet(QStringLiteral("log-file"))
        ? parser.value(QStringLiteral("log-file"))
        : openchat::defaultLogFilePath();
    openchat::initDebugLogging(logPath);
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext &ctx, const QString &msg) {
      const QString cat = ctx.category ? QString::fromUtf8(ctx.category) : QStringLiteral("qt");
      openchat::logMsg(cat, msg);
    });
    openchat::logMsg(QStringLiteral("main"),
                     QStringLiteral("starting headless daemon (platform=%1 config=%2 log=%3)")
                         .arg(QGuiApplication::platformName(), configPath, logPath));
  } else {
    QLoggingCategory::setFilterRules(QStringLiteral(
        "qt.qpa.wayland.textinput.warning=false\n"
        "qt.qpa.wayland.textinput.debug=false\n"
        "qt.qpa.wayland.warning=false"));
  }

  auto loaded = openchat::loadConfigFile(configPath, false);
  if (!loaded.ok) {
    std::fprintf(stderr, "openchat: %s\n", qPrintable(loaded.error));
    return 2;
  }
  openchat::Config cfg = loaded.config;
  applyCliOverrides(cfg, parser);
  if (const auto err = openchat::validateConfig(cfg, true)) {
    std::fprintf(stderr, "openchat: invalid config (%s): %s\n", qPrintable(configPath), qPrintable(*err));
    return 2;
  }

  openchat::IpcBridge ipc;
  if (!ipc.listen(ipcName)) {
    return 0;
  }

  openchat::SessionModel model(cfg.maxLocalMessages);
  openchat::ChatClient client;
  openchat::OverlayWindow overlay(&model, &client, cfg);
  openchat::TrayController tray(configPath);

  QObject::connect(&client, &openchat::ChatClient::welcomeReceived, &model,
                   [&model, &cfg](const openchat::WelcomeFrame &w) {
                     openchat::logMsg(QStringLiteral("msg"),
                                      QStringLiteral("WELCOME room=%1 you=%2 created=%3 members=%4 log=%5")
                                          .arg(cfg.room, w.you)
                                          .arg(w.created)
                                          .arg(w.members.size())
                                          .arg(w.log.size()));
                     model.applyWelcome(cfg.room, w, QDateTime::currentMSecsSinceEpoch());
                   });
  QObject::connect(&client, &openchat::ChatClient::eventReceived, &model,
                   [&model, &overlay](const openchat::ChatEvent &ev) {
                     openchat::logMsg(QStringLiteral("msg"),
                                      QStringLiteral("EVENT id=%1 kind=%2 from=%3 bodyLen=%4")
                                          .arg(ev.id)
                                          .arg(ev.kind, ev.from)
                                          .arg(ev.body.size()));
                     model.appendEvent(ev);
                     overlay.onIncomingEvent();
                   });
  QObject::connect(&client, &openchat::ChatClient::fatalErrorReceived, &model,
                   [&model, &tray](const QString &msg) {
                     openchat::logMsg(QStringLiteral("net"), QStringLiteral("FATAL: %1").arg(msg));
                     model.appendSystemNotice(msg, QDateTime::currentMSecsSinceEpoch());
                     tray.showNotification(QStringLiteral("OpenChat"), msg);
                   });
  QObject::connect(&client, &openchat::ChatClient::statusChanged, &tray, &openchat::TrayController::updateStatus);

  QObject::connect(&tray, &openchat::TrayController::toggleRequested, &overlay, &openchat::OverlayWindow::onToggle);
  QObject::connect(&tray, &openchat::TrayController::reconnectRequested, &client, &openchat::ChatClient::reconnectNow);
  QObject::connect(&tray, &openchat::TrayController::quitRequested, &app, &QCoreApplication::quit);

  QObject::connect(&ipc, &openchat::IpcBridge::commandReceived, &app,
                   [&](const QString &cmd) {
                     openchat::logMsg(QStringLiteral("ipc"), QStringLiteral("CMD: %1").arg(cmd));
                     if (cmd == QLatin1String("toggle")) {
                       overlay.onToggle();
                     } else if (cmd == QLatin1String("show")) {
                       overlay.onShow();
                     } else if (cmd == QLatin1String("hide")) {
                       overlay.onHide();
                     } else if (cmd == QLatin1String("quit")) {
                       client.stop();
                       app.quit();
                     } else if (cmd == QLatin1String("reload")) {
                       auto reloaded = openchat::loadConfigFile(configPath, true);
                       if (!reloaded.ok) {
                         model.appendSystemNotice(QStringLiteral("Config reload failed: %1").arg(reloaded.error),
                                                  QDateTime::currentMSecsSinceEpoch());
                         overlay.onIncomingEvent();
                         return;
                       }
                       cfg = reloaded.config;
                       model.setMaxMessages(cfg.maxLocalMessages);
                       overlay.applyConfig(cfg);
                       client.start(cfg);
                     }
                   });

  tray.show();
  client.start(cfg);
  return app.exec();
}
