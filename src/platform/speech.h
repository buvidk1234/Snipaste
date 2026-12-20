#pragma once

#include <QString>

namespace snipaste::platform
{

void speakText(const QString &text, const QString &dialect = {});
void stopSpeech();

} // namespace snipaste::platform
