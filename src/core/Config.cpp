#include "Config.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

namespace openchat {

namespace {
std::optional<QString> normalizeHexColor(const QString &raw) {
  const QString s = raw.trimmed();
  static const QRegularExpression kHex6(QStringLiteral("^#[0-9a-fA-F]{6}$"));
  if (kHex6.match(s).hasMatch()) {
    return s.toLower();
  }
  static const QRegularExpression kHex3(QStringLiteral("^#[0-9a-fA-F]{3}$"));
  if (kHex3.match(s).hasMatch()) {
    const QString low = s.toLower();
    return QStringLiteral("#%1%1%2%2%3%3").arg(low[1]).arg(low[2]).arg(low[3]);
  }
  return std::nullopt;
}
} // namespace

QString cornerToString(OverlayCorner corner) {
  switch (corner) {
    case OverlayCorner::TopLeft: return QStringLiteral("top-left");
    case OverlayCorner::TopRight: return QStringLiteral("top-right");
    case OverlayCorner::BottomLeft: return QStringLiteral("bottom-left");
    case OverlayCorner::BottomRight: return QStringLiteral("bottom-right");
  }
  return QStringLiteral("top-left");
}

std::optional<OverlayCorner> parseOverlayCorner(const QString &str) {
  const QString s = str.trimmed().toLower();
  if (s == QLatin1String("top-left")) return OverlayCorner::TopLeft;
  if (s == QLatin1String("top-right")) return OverlayCorner::TopRight;
  if (s == QLatin1String("bottom-left")) return OverlayCorner::BottomLeft;
  if (s == QLatin1String("bottom-right")) return OverlayCorner::BottomRight;
  return std::nullopt;
}

QString defaultConfigPath() {
  const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
  return QDir(dir).filePath(QStringLiteral("config.json"));
}

bool hasValidConfigFile(const QString &path) {
  return QFileInfo::exists(path) && loadConfigFile(path, true).ok;
}

std::optional<QString> validateConfig(const Config &cfg, bool requirePassword) {
  const QUrl url(cfg.serverUrl.trimmed());
  if (!url.isValid() ||
      (url.scheme() != QLatin1String("ws") && url.scheme() != QLatin1String("wss")) ||
      url.host().isEmpty()) {
    return QStringLiteral("serverUrl must be a valid ws:// or wss:// URL");
  }
  if (cfg.room.trimmed().isEmpty()) {
    return QStringLiteral("room must not be empty");
  }
  if (requirePassword && (cfg.password.isEmpty() || cfg.password.size() > 128)) {
    return QStringLiteral("password must be 1..128 characters");
  }
  if (!cfg.password.isEmpty() && cfg.password.size() > 128) {
    return QStringLiteral("password must be <= 128 characters");
  }
  if (!parseOverlayCorner(cfg.corner)) {
    return QStringLiteral("corner must be top-left, top-right, bottom-left, or bottom-right");
  }
  const QString themeNorm = cfg.theme.trimmed().toLower();
  if (themeNorm != QLatin1String("dark") && themeNorm != QLatin1String("light")) {
    return QStringLiteral("theme must be dark or light");
  }
  if (cfg.marginX < 0 || cfg.marginX > 500) {
    return QStringLiteral("marginX must be in 0..500");
  }
  if (cfg.marginY < 0 || cfg.marginY > 500) {
    return QStringLiteral("marginY must be in 0..500");
  }
  if (cfg.widthPercent < 20 || cfg.widthPercent > 100) {
    return QStringLiteral("widthPercent must be in 20..100");
  }
  if (cfg.heightPercent < 10 || cfg.heightPercent > 80) {
    return QStringLiteral("heightPercent must be in 10..80");
  }
  if (cfg.fadeTimeoutMs < 1000 || cfg.fadeTimeoutMs > 60000) {
    return QStringLiteral("fadeTimeoutMs must be in 1000..60000");
  }
  if (cfg.bgOpacity < 0.0 || cfg.bgOpacity > 1.0) {
    return QStringLiteral("bgOpacity must be in 0.00..1.00");
  }
  if (!normalizeHexColor(cfg.bgColor)) {
    return QStringLiteral("bgColor must be a #RRGGBB hex color");
  }
  if (cfg.fontSizePt < 8 || cfg.fontSizePt > 32) {
    return QStringLiteral("fontSizePt must be in 8..32");
  }
  if (cfg.maxLocalMessages < 50 || cfg.maxLocalMessages > 2000) {
    return QStringLiteral("maxLocalMessages must be in 50..2000");
  }
  return std::nullopt;
}

ConfigResult loadConfigFile(const QString &path, bool requirePassword) {
  Config cfg;
  QFile f(path);
  if (!f.exists()) {
    if (auto err = validateConfig(cfg, requirePassword)) {
      return {false, cfg, *err};
    }
    return {true, cfg, {}};
  }
  if (!f.open(QIODevice::ReadOnly)) {
    return {false, cfg, QStringLiteral("failed to open %1: %2").arg(path, f.errorString())};
  }
  QJsonParseError perr{};
  const auto doc = QJsonDocument::fromJson(f.readAll(), &perr);
  if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
    return {false, cfg, QStringLiteral("invalid JSON in %1: %2").arg(path, perr.errorString())};
  }
  const auto o = doc.object();
  if (o.contains(QStringLiteral("serverUrl")) && o.value(QStringLiteral("serverUrl")).isString()) {
    cfg.serverUrl = o.value(QStringLiteral("serverUrl")).toString();
  }
  if (o.contains(QStringLiteral("room")) && o.value(QStringLiteral("room")).isString()) {
    cfg.room = o.value(QStringLiteral("room")).toString();
  }
  if (o.contains(QStringLiteral("name")) && o.value(QStringLiteral("name")).isString()) {
    cfg.name = o.value(QStringLiteral("name")).toString();
  }
  if (o.contains(QStringLiteral("password")) && o.value(QStringLiteral("password")).isString()) {
    cfg.password = o.value(QStringLiteral("password")).toString();
  }
  if (o.contains(QStringLiteral("hotkey")) && o.value(QStringLiteral("hotkey")).isString()) {
    cfg.hotkey = o.value(QStringLiteral("hotkey")).toString();
  }
  if (o.contains(QStringLiteral("corner")) && o.value(QStringLiteral("corner")).isString()) {
    cfg.corner = o.value(QStringLiteral("corner")).toString();
  }
  if (o.contains(QStringLiteral("theme")) && o.value(QStringLiteral("theme")).isString()) {
    cfg.theme = o.value(QStringLiteral("theme")).toString().trimmed().toLower();
  }
  if (o.contains(QStringLiteral("marginX"))) {
    cfg.marginX = o.value(QStringLiteral("marginX")).toInt(cfg.marginX);
  }
  if (o.contains(QStringLiteral("marginY"))) {
    cfg.marginY = o.value(QStringLiteral("marginY")).toInt(cfg.marginY);
  }
  if (o.contains(QStringLiteral("widthPercent"))) {
    cfg.widthPercent = o.value(QStringLiteral("widthPercent")).toInt(cfg.widthPercent);
  }
  if (o.contains(QStringLiteral("heightPercent"))) {
    cfg.heightPercent = o.value(QStringLiteral("heightPercent")).toInt(cfg.heightPercent);
  }
  if (o.contains(QStringLiteral("fadeTimeoutMs"))) {
    cfg.fadeTimeoutMs = o.value(QStringLiteral("fadeTimeoutMs")).toInt(cfg.fadeTimeoutMs);
  }
  if (o.contains(QStringLiteral("bgOpacity"))) {
    cfg.bgOpacity = o.value(QStringLiteral("bgOpacity")).toDouble(cfg.bgOpacity);
  }
  if (o.contains(QStringLiteral("bgColor")) && o.value(QStringLiteral("bgColor")).isString()) {
    const QString raw = o.value(QStringLiteral("bgColor")).toString();
    cfg.bgColor = normalizeHexColor(raw).value_or(raw.trimmed());
  }
  if (o.contains(QStringLiteral("fontSizePt"))) {
    cfg.fontSizePt = o.value(QStringLiteral("fontSizePt")).toInt(cfg.fontSizePt);
  }
  if (o.contains(QStringLiteral("unfocusOnSend"))) {
    cfg.unfocusOnSend = o.value(QStringLiteral("unfocusOnSend")).toBool(cfg.unfocusOnSend);
  }
  if (o.contains(QStringLiteral("maxLocalMessages"))) {
    cfg.maxLocalMessages = o.value(QStringLiteral("maxLocalMessages")).toInt(cfg.maxLocalMessages);
  }

  if (auto err = validateConfig(cfg, requirePassword)) {
    return {false, cfg, *err};
  }
  return {true, cfg, {}};
}

bool saveConfigFile(const QString &path, const Config &cfg, QString *errOut) {
  QFileInfo fi(path);
  if (!QDir().mkpath(fi.absolutePath())) {
    if (errOut) *errOut = QStringLiteral("failed to create config directory");
    return false;
  }
  QFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    if (errOut) *errOut = f.errorString();
    return false;
  }
  QJsonObject o{
      {QStringLiteral("serverUrl"), cfg.serverUrl},
      {QStringLiteral("room"), cfg.room},
      {QStringLiteral("name"), cfg.name},
      {QStringLiteral("password"), cfg.password},
      {QStringLiteral("hotkey"), cfg.hotkey},
      {QStringLiteral("corner"), cfg.corner},
      {QStringLiteral("theme"), cfg.theme},
      {QStringLiteral("marginX"), cfg.marginX},
      {QStringLiteral("marginY"), cfg.marginY},
      {QStringLiteral("widthPercent"), cfg.widthPercent},
      {QStringLiteral("heightPercent"), cfg.heightPercent},
      {QStringLiteral("fadeTimeoutMs"), cfg.fadeTimeoutMs},
      {QStringLiteral("bgOpacity"), cfg.bgOpacity},
      {QStringLiteral("bgColor"), cfg.bgColor},
      {QStringLiteral("fontSizePt"), cfg.fontSizePt},
      {QStringLiteral("unfocusOnSend"), cfg.unfocusOnSend},
      {QStringLiteral("maxLocalMessages"), cfg.maxLocalMessages},
  };
  const QByteArray payload = QJsonDocument(o).toJson(QJsonDocument::Indented);
  if (f.write(payload) != payload.size()) {
    if (errOut) *errOut = f.errorString();
    return false;
  }
  f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner); // 0600 because password may be stored
  return true;
}

} // namespace openchat
