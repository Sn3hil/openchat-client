#include "Log.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#include <atomic>
#include <cstdio>
#include <memory>

namespace openchat {

namespace {
QMutex gLogMutex;
std::atomic<bool> gDebugEnabled{false};
std::unique_ptr<QFile> gLogFile;
} // namespace

QString defaultLogFilePath() {
  QString cacheBase = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
  if (cacheBase.isEmpty()) {
    cacheBase = QDir::home().filePath(QStringLiteral(".cache"));
  }
  const QString dirPath = QDir(cacheBase).filePath(QStringLiteral("openchat/logs"));
  const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
  return QDir(dirPath).filePath(QStringLiteral("openchat-%1.log").arg(stamp));
}

void initDebugLogging(const QString &logFilePath) {
  QMutexLocker lock(&gLogMutex);
  gDebugEnabled.store(true, std::memory_order_relaxed);
  if (logFilePath.isEmpty()) {
    gLogFile.reset();
    return;
  }
  QDir().mkpath(QFileInfo(logFilePath).absolutePath());
  auto f = std::make_unique<QFile>(logFilePath);
  if (f->open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
    gLogFile = std::move(f);
  }
}

bool isDebugLoggingEnabled() {
  return gDebugEnabled.load(std::memory_order_relaxed);
}

void logMsg(const QString &category, const QString &message) {
  if (!gDebugEnabled.load(std::memory_order_relaxed)) {
    return;
  }
  const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"));
  const QByteArray line = QStringLiteral("[%1] [%2] %3\n").arg(ts, category, message).toUtf8();

  QMutexLocker lock(&gLogMutex);
  std::fwrite(line.constData(), 1, static_cast<size_t>(line.size()), stderr);
  std::fflush(stderr);
  if (gLogFile && gLogFile->isOpen()) {
    gLogFile->write(line);
    gLogFile->flush();
  }
}

} // namespace openchat
