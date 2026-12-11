#include "Protocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

namespace openchat {

static std::optional<ChatEvent> parseEventObj(const QJsonObject &o) {
  if (!o.value(QStringLiteral("id")).isDouble() || !o.value(QStringLiteral("ts")).isDouble()) {
    return std::nullopt;
  }
  const auto kind = o.value(QStringLiteral("kind")).toString();
  const auto from = o.value(QStringLiteral("from")).toString();
  if (kind.isEmpty() || from.isEmpty()) return std::nullopt;

  ChatEvent ev;
  ev.id = o.value(QStringLiteral("id")).toInteger();
  ev.tsMs = o.value(QStringLiteral("ts")).toInteger();
  ev.kind = kind;
  ev.from = from;
  if (kind == QLatin1String("msg")) {
    if (!o.contains(QStringLiteral("body")) || !o.value(QStringLiteral("body")).isString()) {
      return std::nullopt;
    }
    ev.body = o.value(QStringLiteral("body")).toString();
  } else if (kind != QLatin1String("join") && kind != QLatin1String("leave")) {
    return std::nullopt;
  }
  return ev;
}

QString encodeJoin(const QString &room, const QString &name, const QString &password, const QString &clientId) {
  QJsonObject o{
      {QStringLiteral("t"), QStringLiteral("join")},
      {QStringLiteral("v"), kProtocolVersion},
      {QStringLiteral("room"), room},
      {QStringLiteral("name"), name},
      {QStringLiteral("password"), password},
      {QStringLiteral("clientId"), clientId},
  };
  return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QString encodeMsg(const QString &body) {
  QJsonObject o{
      {QStringLiteral("t"), QStringLiteral("msg")},
      {QStringLiteral("body"), body},
  };
  return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QString encodePong() {
  return QStringLiteral(R"({"t":"pong"})");
}

std::optional<ServerFrame> parseServerFrame(const QString &raw) {
  QJsonParseError err{};
  const auto doc = QJsonDocument::fromJson(raw.toUtf8(), &err);
  if (err.error != QJsonParseError::NoError || !doc.isObject()) return std::nullopt;

  const auto o = doc.object();
  const auto t = o.value(QStringLiteral("t")).toString();

  if (t == QLatin1String("ping")) {
    return PingFrame{};
  }
  if (t == QLatin1String("error")) {
    const auto code = o.value(QStringLiteral("code")).toString();
    return code.isEmpty() ? std::nullopt : std::optional<ServerFrame>(ErrorFrame{code});
  }
  if (t == QLatin1String("event")) {
    auto ev = parseEventObj(o);
    return ev ? std::optional<ServerFrame>(EventFrame{*ev}) : std::nullopt;
  }
  if (t == QLatin1String("welcome")) {
    WelcomeFrame w;
    if (!o.value(QStringLiteral("you")).isString()) return std::nullopt;
    w.you = o.value(QStringLiteral("you")).toString();
    w.created = o.value(QStringLiteral("created")).toBool(false);
    if (w.you.isEmpty() || !o.value(QStringLiteral("members")).isArray() || !o.value(QStringLiteral("log")).isArray()) {
      return std::nullopt;
    }
    for (const auto &m : o.value(QStringLiteral("members")).toArray()) {
      if (!m.isString()) return std::nullopt;
      w.members.push_back(m.toString());
    }
    for (const auto &entry : o.value(QStringLiteral("log")).toArray()) {
      if (!entry.isObject()) return std::nullopt;
      auto ev = parseEventObj(entry.toObject());
      if (!ev) return std::nullopt;
      w.log.push_back(*ev);
    }
    return w;
  }
  return std::nullopt;
}

QString formatServerError(const QString &code) {
  if (code == QLatin1String("bad_password")) return QStringLiteral("Wrong room password");
  if (code == QLatin1String("bad_room")) return QStringLiteral("Invalid room name");
  if (code == QLatin1String("room_full")) return QStringLiteral("Room is full");
  if (code == QLatin1String("server_full")) return QStringLiteral("Server room limit reached");
  if (code == QLatin1String("rate_limited")) return QStringLiteral("Sending too fast (rate limited)");
  if (code == QLatin1String("message_too_long")) return QStringLiteral("Message exceeds 1000 characters");
  if (code == QLatin1String("empty_message")) return QStringLiteral("Cannot send empty message");
  if (code == QLatin1String("unsupported_version")) return QStringLiteral("Client protocol version unsupported");
  if (code == QLatin1String("bad_frame")) return QStringLiteral("Malformed protocol frame");
  if (code == QLatin1String("not_joined")) return QStringLiteral("Client sent frame before joining");
  if (code == QLatin1String("join_timeout")) return QStringLiteral("Join handshake timed out");
  if (code == QLatin1String("already_joined")) return QStringLiteral("Already joined room");
  return QStringLiteral("Server error: %1").arg(code);
}

int countCodePoints(QStringView text) {
  int count = 0;
  for (qsizetype i = 0; i < text.size(); ++i) {
    if (text[i].isHighSurrogate() && i + 1 < text.size() && text[i + 1].isLowSurrogate()) {
      ++i;
    }
    ++count;
  }
  return count;
}

QString truncateToCodePoints(const QString &text, int maxCodePoints, bool *truncated) {
  if (maxCodePoints <= 0) {
    if (truncated) *truncated = !text.isEmpty();
    return {};
  }
  int count = 0;
  qsizetype cut = 0;
  while (cut < text.size()) {
    const qsizetype step =
        (text[cut].isHighSurrogate() && cut + 1 < text.size() && text[cut + 1].isLowSurrogate())
            ? 2
            : 1;
    if (count + 1 > maxCodePoints) {
      if (truncated) *truncated = true;
      return text.left(cut);
    }
    ++count;
    cut += step;
  }
  if (truncated) *truncated = false;
  return text;
}

} // namespace openchat
