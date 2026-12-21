#pragma once

#include "core/translation/translation_provider.h"

#include <QObject>
#include <QSet>
#include <QSqlDatabase>

namespace snipaste::core
{

struct WordbookEntry
{
    QString id;
    QString sourceText;
    QString translatedText;
    QString sourceLanguage;
    QString targetLanguage;
    QString kind;
    QString createdAt;
    QString updatedAt;
    QList<TranslationPronunciation> pronunciations;
    QList<TranslationDefinition> definitions;
};

class WordbookRepository final : public QObject
{
    Q_OBJECT

  public:
    explicit WordbookRepository(const QString &filePath);
    ~WordbookRepository() override;

    bool readable() const { return m_readable; }
    bool upsert(WordbookEntry entry);
    bool completeDictionary(const TranslationResult &result);
    bool remove(const QSet<QString> &ids);
    bool restore(const QVector<WordbookEntry> &deleted);
    QString findId(const WordbookEntry &entry) const;
    QVector<WordbookEntry> entries() const;

  signals:
    void changed();

  private:
    bool finishTransaction();
    QSqlDatabase m_db;
    bool m_readable = false;
};

} // namespace snipaste::core
