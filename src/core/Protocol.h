#pragma once

#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <optional>
#include <variant>
#include <vector>

namespace openchat {

inline constexpr int kProtocolVersion = 1;
inline constexpr int kMaxBodyCodePoints = 1000;
inline constexpr int kMaxPasswordChars = 128;
inline constexpr int kMaxClientIdChars = 64;

namespace CloseCode {
inline constexpr int JoinTimeout = 4001;
inline constexpr int AuthFailed = 4002;
inline constexpr int Replaced = 4003;
inline constexpr int ProtocolError = 4005;
} // namespace CloseCode

struct ChatEvent {
  qint64 id = 0;
  qint64 tsMs = 0;
  QString kind; // "msg" | "join" | "leave" | "system"
  QString from;
  QString body;
};

struct WelcomeFrame {
  QString you;
  bool created = false;
  QStringList members;
  std::vector<ChatEvent> log;
};

struct EventFrame {
  ChatEvent event;
};

struct PingFrame {};

struct ErrorFrame {
  QString code;
};

using ServerFrame = std::variant<WelcomeFrame, EventFrame, PingFrame, ErrorFrame>;

QString encodeJoin(const QString &room, const QString &name, const QString &password, const QString &clientId);
QString encodeMsg(const QString &body);
QString encodePong();

std::optional<ServerFrame> parseServerFrame(const QString &raw);
QString formatServerError(const QString &code);

int countCodePoints(QStringView text);
QString truncateToCodePoints(const QString &text, int maxCodePoints, bool *truncated = nullptr);

} // namespace openchat

Q_DECLARE_METATYPE(openchat::ChatEvent)
Q_DECLARE_METATYPE(openchat::WelcomeFrame)
