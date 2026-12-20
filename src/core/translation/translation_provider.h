#pragma once

#include <QList>
#include <QString>
#include <memory>

namespace snipaste::core
{

struct TranslationPronunciation
{
    QString dialect;
    QString text;
};

struct TranslationDefinition
{
    QString partOfSpeech;
    QString text;
};

struct TranslationResult
{
    bool success = false;
    QString sourceText;
    QString translatedText;
    QString sourceLanguage;
    QString targetLanguage;
    QString error;
    QList<TranslationPronunciation> pronunciations;
    QList<TranslationDefinition> definitions;
};

class TranslationProvider
{
  public:
    virtual ~TranslationProvider() = default;
    virtual TranslationResult translate(const QString &sourceText, const QString &sourceLanguage,
                                        const QString &targetLanguage) = 0;
};

std::unique_ptr<TranslationProvider> makeAzureTranslationProvider(const QString &endpoint,
                                                                  const QString &key,
                                                                  const QString &region);
std::unique_ptr<TranslationProvider> makeTranslationProvider(const QString &provider);

} // namespace snipaste::core
