#include "core/translation/wordbook_repository.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>
#include <algorithm>

namespace snipaste::core
{
namespace
{
QJsonObject toJson(const WordbookEntry &entry)
{
    return {
        {QStringLiteral("id"), entry.id},
        {QStringLiteral("sourceText"), entry.sourceText},
        {QStringLiteral("translatedText"), entry.translatedText},
        {QStringLiteral("sourceLanguage"), entry.sourceLanguage},
        {QStringLiteral("targetLanguage"), entry.targetLanguage},
        {QStringLiteral("kind"), entry.kind},
        {QStringLiteral("createdAt"), entry.createdAt},
        {QStringLiteral("updatedAt"), entry.updatedAt},
    };
}

WordbookEntry fromJson(const QJsonObject &object)
{
    return {
        object.value(QStringLiteral("id")).toString(),
        object.value(QStringLiteral("sourceText")).toString(),
        object.value(QStringLiteral("translatedText")).toString(),
        object.value(QStringLiteral("sourceLanguage")).toString(),
        object.value(QStringLiteral("targetLanguage")).toString(),
        object.value(QStringLiteral("kind")).toString(),
        object.value(QStringLiteral("createdAt")).toString(),
        object.value(QStringLiteral("updatedAt")).toString(),
    };
}
} // namespace

WordbookRepository::WordbookRepository(QString filePath) : m_filePath(std::move(filePath)) {}

bool WordbookRepository::load()
{
    m_entries.clear();
    QFile file(m_filePath);
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isArray())
        return false;
    for (const QJsonValue &value : document.array())
    {
        const WordbookEntry entry = fromJson(value.toObject());
        if (!entry.sourceText.trimmed().isEmpty())
            m_entries.append(entry);
    }
    return true;
}

bool WordbookRepository::save()
{
    QDir().mkpath(QFileInfo(m_filePath).absolutePath());
    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    QJsonArray array;
    for (const WordbookEntry &entry : m_entries)
        array.append(toJson(entry));
    file.write(QJsonDocument(array).toJson(QJsonDocument::Indented));
    return file.commit();
}

bool WordbookRepository::upsert(WordbookEntry entry)
{
    const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    if (entry.id.isEmpty())
        entry.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (entry.createdAt.isEmpty())
        entry.createdAt = now;
    entry.updatedAt = now;
    if (entry.kind.isEmpty())
        entry.kind = entry.sourceText.contains(QRegularExpression(QStringLiteral("[\\s\\p{P}]")))
                         ? QStringLiteral("sentence")
                         : QStringLiteral("word");

    const QString key = normalizedKey(entry);
    for (WordbookEntry &existing : m_entries)
    {
        if (normalizedKey(existing) == key)
        {
            entry.id = existing.id;
            entry.createdAt = existing.createdAt;
            existing = entry;
            return save();
        }
    }
    m_entries.prepend(entry);
    return save();
}

bool WordbookRepository::remove(const QStringList &ids)
{
    if (ids.isEmpty())
        return true;
    const qsizetype before = m_entries.size();
    m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(),
                                   [&ids](const WordbookEntry &entry) { return ids.contains(entry.id); }),
                    m_entries.end());
    return before == m_entries.size() || save();
}

QString WordbookRepository::normalizedKey(const WordbookEntry &entry)
{
    return entry.sourceText.simplified().toCaseFolded() + QChar(0x1f) +
           entry.sourceLanguage.toCaseFolded() + QChar(0x1f) +
           entry.targetLanguage.toCaseFolded();
}

} // namespace snipaste::core
