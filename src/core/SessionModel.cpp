#include "SessionModel.h"

#include <QDateTime>
#include <algorithm>

namespace openchat {

SessionModel::SessionModel(int maxMessages, QObject *parent)
    : QAbstractListModel(parent), maxMessages_(std::max(1, maxMessages)) {}

int SessionModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(items_.size());
}

QVariant SessionModel::data(const QModelIndex &index, int role) const {
  if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(items_.size())) {
    return {};
  }
  const auto &ev = items_[static_cast<size_t>(index.row())];
  switch (role) {
    case Qt::DisplayRole: {
      const auto t = QDateTime::fromMSecsSinceEpoch(ev.tsMs).toString(QStringLiteral("HH:mm"));
      if (ev.kind == QLatin1String("msg")) {
        return QStringLiteral("[%1] <%2> %3").arg(t, ev.from, ev.body);
      }
      if (ev.kind == QLatin1String("join")) {
        return QStringLiteral("[%1] -- %2 joined").arg(t, ev.from);
      }
      if (ev.kind == QLatin1String("leave")) {
        return QStringLiteral("[%1] -- %2 left").arg(t, ev.from);
      }
      return QStringLiteral("[%1] * %2").arg(t, ev.body);
    }
    case KindRole: return ev.kind;
    case FromRole: return ev.from;
    case BodyRole: return ev.body;
    case TimestampRole: return ev.tsMs;
    case IdRole: return ev.id;
    default: return {};
  }
}

void SessionModel::setMaxMessages(int maxMessages) {
  maxMessages_ = std::max(1, maxMessages);
  while (static_cast<int>(items_.size()) > maxMessages_) {
    beginRemoveRows(QModelIndex(), 0, 0);
    items_.pop_front();
    endRemoveRows();
  }
}

bool SessionModel::applyWelcome(const QString &roomName,
                                const WelcomeFrame &w,
                                qint64 localNowMs,
                                bool isReconnect) {
  const qint64 prevSeenId = lastSeenEventId_;
  qint64 maxLogId = 0;
  for (const auto &ev : w.log) {
    maxLogId = std::max(maxLogId, ev.id);
  }

  const bool roomRecreated = w.created || (isReconnect && maxLogId < prevSeenId);
  const bool quietSameSession = isReconnect && !roomRecreated;
  const bool hasUnseen = roomRecreated || (maxLogId > prevSeenId);

  beginResetModel();
  items_.clear();
  you_ = w.you;
  members_ = w.members;
  for (const auto &ev : w.log) {
    items_.push_back(ev);
    if (static_cast<int>(items_.size()) > maxMessages_) {
      items_.pop_front();
    }
  }
  lastSeenEventId_ = maxLogId;

  if (!quietSameSession) {
    const QString note = w.created
        ? QStringLiteral("created room \"%1\" as %2").arg(roomName, w.you)
        : QStringLiteral("joined \"%1\" as %2 (%3 online)").arg(roomName, w.you).arg(w.members.size());
    items_.push_back({0, localNowMs, QStringLiteral("system"), QString(), note});
    if (static_cast<int>(items_.size()) > maxMessages_) {
      items_.pop_front();
    }
  }
  endResetModel();

  return !isReconnect || hasUnseen;
}

void SessionModel::appendEvent(const ChatEvent &ev) {
  if (ev.id > lastSeenEventId_) {
    lastSeenEventId_ = ev.id;
  }
  if (ev.kind == QLatin1String("join") && !members_.contains(ev.from)) {
    members_.push_back(ev.from);
  }
  if (ev.kind == QLatin1String("leave")) {
    members_.removeAll(ev.from);
  }
  pushTrimmed(ev);
}

void SessionModel::appendSystemNotice(const QString &text, qint64 localNowMs) {
  pushTrimmed({0, localNowMs, QStringLiteral("system"), QString(), text});
}

void SessionModel::pushTrimmed(const ChatEvent &ev) {
  if (static_cast<int>(items_.size()) >= maxMessages_) {
    beginRemoveRows(QModelIndex(), 0, 0);
    items_.pop_front();
    endRemoveRows();
  }
  const int row = static_cast<int>(items_.size());
  beginInsertRows(QModelIndex(), row, row);
  items_.push_back(ev);
  endInsertRows();
}

} // namespace openchat
