#include "core/ai/ai_conversation_store.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace snipaste::core
{
namespace
{
QString conversationDirectory()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("ai-conversations"));
}
}

QString AiConversationStore::key(const QImage &image)
{
    if (image.isNull())
        return {};
    const QImage normalized = image.convertToFormat(QImage::Format_RGBA8888);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QByteArray::number(normalized.width()));
    hash.addData(QByteArrayLiteral("x"));
    hash.addData(QByteArray::number(normalized.height()));
    for (int y = 0; y < normalized.height(); ++y)
        hash.addData(QByteArrayView(reinterpret_cast<const char *>(normalized.constScanLine(y)),
                                    normalized.width() * 4));
    return QString::fromLatin1(hash.result().toHex());
}

QString AiConversationStore::path(const QImage &image)
{
    const QString imageKey = key(image);
    return imageKey.isEmpty() ? QString() : QDir(conversationDirectory()).filePath(imageKey + QStringLiteral(".json"));
}

QJsonArray AiConversationStore::load(const QImage &image)
{
    const QString filePath = path(image);
    if (filePath.isEmpty())
        return {};
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    return object.value(QStringLiteral("conversation")).toArray();
}

bool AiConversationStore::save(const QImage &image, const QJsonArray &conversation)
{
    const QString filePath = path(image);
    if (filePath.isEmpty())
        return false;
    if (!QDir().mkpath(conversationDirectory()))
        return false;
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QByteArray data = QJsonDocument(QJsonObject{
        {QStringLiteral("version"), 1},
        {QStringLiteral("conversation"), conversation}}).toJson(QJsonDocument::Compact);
    return file.write(data) == data.size() && file.commit();
}

void AiConversationStore::remove(const QImage &image)
{
    const QString filePath = path(image);
    if (!filePath.isEmpty())
        QFile::remove(filePath);
}
} // namespace snipaste::core
