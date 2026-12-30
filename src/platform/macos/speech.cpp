#include "platform/speech.h"

#include <QGuiApplication>
#include <QPointer>
#include <QProcess>

namespace snipin::platform {

namespace {
QPointer<QProcess> speaker;
}

void startMacSpeech(QProcess &process, const QString &text, const QString &dialect, const QString &outputFile)
{
    QString voice = QStringLiteral("Samantha");
    if (dialect.contains(QStringLiteral("英")) || dialect.contains("GB", Qt::CaseInsensitive))
        voice = QStringLiteral("Daniel");
    else if (dialect.isEmpty()) {
        for (const QChar ch : text) {
            if (ch.script() == QChar::Script_Han) {
                voice = QStringLiteral("Tingting");
                break;
            }
        }
    }

    QStringList args{QStringLiteral("-v"), voice};
    if (!outputFile.isEmpty())
        args << QStringLiteral("-o") << outputFile;
    process.start(QStringLiteral("/usr/bin/say"), args);
    process.write(text.toUtf8());
    process.closeWriteChannel();
}

void speakText(const QString &text, const QString &dialect)
{
    if (text.trimmed().isEmpty() || QGuiApplication::platformName() != QStringLiteral("cocoa"))
        return;
    stopSpeech();
    auto *process = new QProcess(qApp);
    speaker = process;
    QObject::connect(process, &QProcess::finished, process, &QObject::deleteLater);
    QObject::connect(process, &QProcess::errorOccurred, process, &QObject::deleteLater);
    startMacSpeech(*process, text, dialect);
}

void stopSpeech()
{
    if (speaker)
        speaker->kill();
}

} // namespace snipin::platform
