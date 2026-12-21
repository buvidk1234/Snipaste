#pragma once

#include <QList>
#include <QString>
#include <memory>
#include <stop_token>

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
    QString plainText() const;
    QString html() const;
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

QString translationTarget(const QString &text, const QString &source, const QString &target);
bool hasChineseDefinition(const QList<TranslationDefinition> &definitions);
QString displayTranslation(const QString &translation, const QList<TranslationDefinition> &definitions);
bool needsDictionary(const TranslationResult &result);
void lookupEnglishDictionary(TranslationResult &result, std::stop_token token = {});

class TranslationProvider
{
  public:
    virtual ~TranslationProvider() = default;
    virtual TranslationResult translate(const QString &sourceText, const QString &sourceLanguage,
                                        const QString &targetLanguage, std::stop_token token = {}) = 0;
};

std::unique_ptr<TranslationProvider> makeAzureTranslationProvider(const QString &endpoint,
                                                                  const QString &key,
                                                                  const QString &region);
std::unique_ptr<TranslationProvider> makeTranslationProvider(const QString &provider);

} // namespace snipaste::core
