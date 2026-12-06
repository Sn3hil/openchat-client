#pragma once

#include <QString>
#include <optional>

namespace openchat {

enum class OverlayCorner { TopLeft, TopRight, BottomLeft, BottomRight };

QString cornerToString(OverlayCorner corner);
std::optional<OverlayCorner> parseOverlayCorner(const QString &str);

struct Config {
  QString serverUrl = QStringLiteral("ws://127.0.0.1:3000/ws");
  QString room = QStringLiteral("test");
  QString name = QStringLiteral("user");
  QString password;
  QString hotkey = QStringLiteral("Ctrl+Shift+Return");
  QString corner = QStringLiteral("top-left");
  QString theme = QStringLiteral("dark");
  int marginX = 0;
  int marginY = 0;
  int widthPercent = 100;
  int heightPercent = 40;
  int fadeTimeoutMs = 7000;
  double bgOpacity = 0.55;
  QString bgColor = QStringLiteral("#0c0f16");
  int fontSizePt = 12;
  bool unfocusOnSend = true;
  int maxLocalMessages = 500;
};

struct ConfigResult {
  bool ok = false;
  Config config;
  QString error;
};

QString defaultConfigPath();
bool hasValidConfigFile(const QString &path);
ConfigResult loadConfigFile(const QString &path, bool requirePassword = false);
bool saveConfigFile(const QString &path, const Config &cfg, QString *errOut = nullptr);
std::optional<QString> validateConfig(const Config &cfg, bool requirePassword);

} // namespace openchat
