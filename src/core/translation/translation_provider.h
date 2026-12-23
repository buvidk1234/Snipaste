#pragma once

#include <QList>
#include <QString>
#include <memory>
#include <stop_token>
#include <utility>

namespace snipaste::core
{

inline constexpr char defaultTranslationProvider[] = "youdao";
inline constexpr std::pair<const char *, const char *> translationProviders[] = {
    {"google", "Google 翻译"}, {"bing", "微软翻译"}, {"youdao", "有道翻译"}, {"ai", "AI 翻译"}};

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
TranslationResult parseYoudaoResponse(const QByteArray &body, const QString &targetLanguage);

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
