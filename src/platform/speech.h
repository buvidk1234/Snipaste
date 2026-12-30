#pragma once

#include <QString>
#ifdef Q_OS_MACOS
class QProcess;
#endif

namespace snipin::platform
{

void speakText(const QString &text, const QString &dialect = {});
void stopSpeech();
#ifdef Q_OS_MACOS
void startMacSpeech(QProcess &process, const QString &text, const QString &dialect, const QString &outputFile = {});
#endif

} // namespace snipin::platform
