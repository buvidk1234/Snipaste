#include "core/translation/wordbook_repository.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSqlQuery>
#include <QUuid>

namespace snipaste::core
{
namespace
{
QString classify(const WordbookEntry &entry)
{
    const QString text = entry.sourceText.simplified();
    static const QRegularExpression phrase(
        QStringLiteral(R"(^[\p{L}\p{M}\d]+(?:[-'’][\p{L}\p{M}\d]+)*(?: [\p{L}\p{M}\d]+(?:[-'’][\p{L}\p{M}\d]+)*){0,3}$)"));
    static const QRegularExpression han(QStringLiteral(R"(\p{Han})"));
    if (!entry.definitions.isEmpty() ||
        (phrase.match(text).hasMatch() && (!han.match(text).hasMatch() || text.size() <= 5)))
        return QStringLiteral("word");
    return QStringLiteral("sentence");
}

QByteArray dictionaryData(const WordbookEntry &entry)
{
    QJsonArray pronunciations;
    for (const auto &p : entry.pronunciations)
        pronunciations.append(QJsonObject{{"dialect", p.dialect}, {"text", p.text}});
    QJsonArray definitions;
    for (const auto &d : entry.definitions)
        definitions.append(QJsonObject{{"partOfSpeech", d.partOfSpeech}, {"text", d.text}});
    return QJsonDocument(QJsonObject{{"pronunciations", pronunciations}, {"definitions", definitions}})
        .toJson(QJsonDocument::Compact);
}

void readDictionary(WordbookEntry &entry, const QJsonObject &object)
{
    for (const auto &p : object.value("pronunciations").toArray())
        entry.pronunciations.append({p.toObject().value("dialect").toString(), p.toObject().value("text").toString()});
    for (const auto &d : object.value("definitions").toArray())
        entry.definitions.append({d.toObject().value("partOfSpeech").toString(), d.toObject().value("text").toString()});
}

QString normalizedKey(const WordbookEntry &entry)
{
    return entry.sourceText.simplified().toCaseFolded() + QChar(0x1f) +
           entry.sourceLanguage.toCaseFolded() + QChar(0x1f) + entry.targetLanguage.toCaseFolded();
}

bool insertEntry(const QSqlDatabase &db, const WordbookEntry &entry, bool replace)
{
    const bool dictionaryOnly = hasChineseDefinition(entry.definitions);
    if (entry.id.isEmpty() || entry.sourceText.trimmed().isEmpty() ||
        (!dictionaryOnly && entry.translatedText.trimmed().isEmpty()))
        return false;
    QSqlQuery query(db);
    QString sql = "INSERT INTO entries(id, normalized, source, translation, source_language, target_language,"
                  " kind, created_at, updated_at, dictionary) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"
                  " ON CONFLICT(normalized) ";
    sql += replace ? "DO UPDATE SET source=excluded.source, translation=excluded.translation,"
                     " updated_at=excluded.updated_at, kind=excluded.kind, dictionary=excluded.dictionary"
                   : "DO NOTHING";
    if (!query.prepare(sql))
        return false;
    query.addBindValue(entry.id);
    query.addBindValue(normalizedKey(entry));
    query.addBindValue(entry.sourceText);
    query.addBindValue(dictionaryOnly ? QStringLiteral("") : entry.translatedText);
    query.addBindValue(entry.sourceLanguage);
    query.addBindValue(entry.targetLanguage);
    query.addBindValue(classify(entry));
    query.addBindValue(entry.createdAt);
    query.addBindValue(entry.updatedAt);
    query.addBindValue(dictionaryData(entry));
    return query.exec();
}
} // namespace

WordbookRepository::WordbookRepository(const QString &filePath)
    : m_db(QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString()))
{
    const QDir dir = QFileInfo(filePath).absoluteDir();
    m_db.setDatabaseName(filePath);
    m_db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=300");
    if (!dir.mkpath(".") || !m_db.open())
        return;
    QSqlQuery query(m_db);
    if (!query.exec("PRAGMA user_version") || !query.next())
        return;
    const int version = query.value(0).toInt();
    query.finish();
    if (version == 1)
    {
        m_readable = query.exec("SELECT id, normalized, source, translation, source_language, target_language,"
                                " kind, created_at, updated_at, dictionary FROM entries LIMIT 0");
        return;
    }
    if (version != 0 || !m_db.transaction())
        return;
    m_readable = query.exec("CREATE TABLE entries(id TEXT PRIMARY KEY, normalized TEXT NOT NULL UNIQUE,"
                            " source TEXT NOT NULL, translation TEXT NOT NULL, source_language TEXT,"
                            " target_language TEXT, kind TEXT NOT NULL, created_at TEXT, updated_at TEXT,"
                            " dictionary BLOB)") &&
                 query.exec("PRAGMA user_version=1") && m_db.commit();
    if (!m_readable)
        m_db.rollback();
}

WordbookRepository::~WordbookRepository()
{
    const auto name = m_db.connectionName();
    m_db = {};
    QSqlDatabase::removeDatabase(name);
}

QVector<WordbookEntry> WordbookRepository::entries() const
{
    QVector<WordbookEntry> result;
    if (!m_readable)
        return result;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    if (!query.exec("SELECT id, source, translation, source_language, target_language, kind, created_at,"
                    " updated_at, dictionary FROM entries ORDER BY rowid DESC"))
        return result;
    while (query.next())
    {
        WordbookEntry entry;
        entry.id = query.value(0).toString();
        entry.sourceText = query.value(1).toString();
        entry.sourceLanguage = query.value(3).toString();
        entry.targetLanguage = query.value(4).toString();
        entry.kind = query.value(5).toString();
        entry.createdAt = query.value(6).toString();
        entry.updatedAt = query.value(7).toString();
        readDictionary(entry, QJsonDocument::fromJson(query.value(8).toByteArray()).object());
        entry.translatedText = displayTranslation(query.value(2).toString(), entry.definitions);
        result.append(entry);
    }
    return result;
}

QString WordbookRepository::findId(const WordbookEntry &entry) const
{
    if (!m_readable)
        return {};
    QSqlQuery query(m_db);
    query.prepare("SELECT id FROM entries WHERE normalized=?");
    query.addBindValue(normalizedKey(entry));
    return query.exec() && query.next() ? query.value(0).toString() : QString();
}

bool WordbookRepository::upsert(WordbookEntry entry)
{
    entry.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    entry.updatedAt = entry.createdAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    if (!m_readable || !insertEntry(m_db, entry, true))
        return false;
    emit changed();
    return true;
}

bool WordbookRepository::completeDictionary(const TranslationResult &result)
{
    if (!m_readable || (result.definitions.isEmpty() && result.pronunciations.isEmpty()))
        return true;
    // The user can save (or remove) the translation while the dictionary request is in flight.
    WordbookEntry entry;
    entry.sourceText = result.sourceText;
    entry.sourceLanguage = result.sourceLanguage;
    entry.targetLanguage = result.targetLanguage;
    entry.pronunciations = result.pronunciations;
    entry.definitions = result.definitions;
    QSqlQuery query(m_db);
    query.prepare("UPDATE entries SET dictionary=?, kind=?, translation=?"
                  " WHERE normalized=? AND translation=? AND dictionary=?");
    query.addBindValue(dictionaryData(entry));
    query.addBindValue(classify(entry));
    query.addBindValue(hasChineseDefinition(entry.definitions) ? QStringLiteral("") : result.translatedText);
    query.addBindValue(normalizedKey(entry));
    query.addBindValue(result.translatedText);
    query.addBindValue(dictionaryData({}));
    if (!query.exec())
        return false;
    if (query.numRowsAffected())
        emit changed();
    return true;
}

bool WordbookRepository::remove(const QSet<QString> &ids)
{
    if (!m_readable || !m_db.transaction())
        return false;
    QSqlQuery query(m_db);
    query.prepare("DELETE FROM entries WHERE id=?");
    for (const auto &id : ids)
    {
        query.bindValue(0, id);
        if (!query.exec())
        {
            m_db.rollback();
            return false;
        }
    }
    return finishTransaction();
}

bool WordbookRepository::restore(const QVector<WordbookEntry> &deleted)
{
    if (!m_readable || !m_db.transaction())
        return false;
    for (const auto &entry : deleted)
    {
        if (!insertEntry(m_db, entry, false))
        {
            m_db.rollback();
            return false;
        }
    }
    return finishTransaction();
}

bool WordbookRepository::finishTransaction()
{
    if (!m_db.commit())
    {
        m_db.rollback();
        return false;
    }
    emit changed();
    return true;
}

} // namespace snipaste::core
