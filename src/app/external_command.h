#pragma once

#include <QString>
#include <QStringList>

namespace snipin::app {

QString expandEnvironmentVariables(const QString &value);
bool startExternalCommand(const QStringList &command);
void playConfiguredSound(const QString &configuredFile);

} // namespace snipin::app
