#pragma once

#include <QString>

namespace snipin::platform
{

void speakText(const QString &text, const QString &dialect = {});
void stopSpeech();

} // namespace snipin::platform
