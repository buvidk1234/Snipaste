#pragma once
#include <QStringList>
class QCommandLineParser;
namespace snipin::app
{
void configureCommandLine(QCommandLineParser &parser);
qint64 commandBlockDeadline(const QStringList &arguments);
} // namespace snipin::app
