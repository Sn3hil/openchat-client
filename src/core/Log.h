#pragma once

#include <QString>

namespace openchat {

void initDebugLogging(const QString &logFilePath);
bool isDebugLoggingEnabled();
QString defaultLogFilePath();
void logMsg(const QString &category, const QString &message);

} // namespace openchat
