#pragma once

#include "Protocol.h"
#include <QAbstractListModel>
#include <deque>

namespace openchat {

class SessionModel : public QAbstractListModel {
  Q_OBJECT
public:
  enum Roles {
    KindRole = Qt::UserRole + 1,
    FromRole,
    BodyRole,
    TimestampRole,
    IdRole,
  };

  explicit SessionModel(int maxMessages = 500, QObject *parent = nullptr);

  int rowCount(const QModelIndex &parent = QModelIndex()) const override;
  QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

  void setMaxMessages(int maxMessages);
  void applyWelcome(const QString &roomName, const WelcomeFrame &w, qint64 localNowMs);
  void appendEvent(const ChatEvent &ev);
  void appendSystemNotice(const QString &text, qint64 localNowMs);

  QString assignedName() const { return you_; }
  QStringList members() const { return members_; }

private:
  void pushTrimmed(const ChatEvent &ev);

  int maxMessages_ = 500;
  QString you_;
  QStringList members_;
  std::deque<ChatEvent> items_;
};

} // namespace openchat
