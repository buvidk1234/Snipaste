#pragma once

#include <QString>
#include <QVector>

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
};

class WordbookRepository final
{
  public:
    explicit WordbookRepository(QString filePath);

    bool load();
    bool save();
    bool upsert(WordbookEntry entry);
    bool remove(const QStringList &ids);
    const QVector<WordbookEntry> &entries() const { return m_entries; }
    QString filePath() const { return m_filePath; }

  private:
    static QString normalizedKey(const WordbookEntry &entry);
    QString m_filePath;
    QVector<WordbookEntry> m_entries;
};

} // namespace snipaste::core
