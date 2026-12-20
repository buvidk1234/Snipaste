#include "core/translation/translation_provider.h"

#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QNetworkCookieJar>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#include <QByteArray>

namespace snipaste::core
{

bool lookupYoudaoDictionary(TranslationResult &result)
{
    const QString word = result.sourceText.trimmed();
    QUrl url(QStringLiteral("https://dict.youdao.com/jsonapi"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("jsonversion"), QStringLiteral("2"));
    query.addQueryItem(QStringLiteral("q"), word);
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "Mozilla/5.0");
    QNetworkAccessManager manager;
    QNetworkReply *reply = manager.get(request);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    if (reply->error() != QNetworkReply::NoError)
    {
        reply->deleteLater();
        return false;
    }
    const QJsonDocument document = QJsonDocument::fromJson(reply->readAll());
    reply->deleteLater();
    if (!document.isObject())
        return false;

    const QJsonArray simpleWords = document.object().value(QStringLiteral("simple"))
                                       .toObject()
                                       .value(QStringLiteral("word"))
                                       .toArray();
    for (const QJsonValue &value : simpleWords)
    {
        const QJsonObject wordObject = value.toObject();
        const QString uk = wordObject.value(QStringLiteral("ukphone")).toString().trimmed();
        const QString us = wordObject.value(QStringLiteral("usphone")).toString().trimmed();
        if (!uk.isEmpty())
            result.pronunciations.append({QStringLiteral("英式"), QStringLiteral("/") + uk + QStringLiteral("/")});
        if (!us.isEmpty())
            result.pronunciations.append({QStringLiteral("美式"), QStringLiteral("/") + us + QStringLiteral("/")});
    }

    const QJsonArray dictionaryWords = document.object().value(QStringLiteral("ec"))
                                           .toObject()
                                           .value(QStringLiteral("word"))
                                           .toArray();
    for (const QJsonValue &value : dictionaryWords)
    {
        const QJsonArray translations = value.toObject().value(QStringLiteral("trs")).toArray();
        for (const QJsonValue &translationValue : translations)
        {
            const QJsonArray translationItems = translationValue.toObject().value(QStringLiteral("tr")).toArray();
            for (const QJsonValue &itemValue : translationItems)
            {
                const QJsonValue definitionValue = itemValue.toObject()
                                                       .value(QStringLiteral("l"))
                                                       .toObject()
                                                       .value(QStringLiteral("i"));
                QStringList definitionTexts;
                if (definitionValue.isString())
                    definitionTexts.append(definitionValue.toString());
                else if (definitionValue.isArray())
                {
                    for (const QJsonValue &textValue : definitionValue.toArray())
                    {
                        if (textValue.isString())
                            definitionTexts.append(textValue.toString());
                    }
                }
                for (const QString &rawText : definitionTexts)
                {
                    const QString text = rawText.trimmed();
                    if (text.isEmpty())
                        continue;
                    const int separator = text.indexOf(QChar('.'));
                    const QString partOfSpeech = separator > 0 ? text.left(separator).trimmed() : QString();
                    const QString definition = separator > 0 ? text.mid(separator + 1).trimmed() : text;
                    if (!partOfSpeech.isEmpty() && !definition.isEmpty())
                        result.definitions.append({partOfSpeech, definition});
                }
            }
        }
    }
    return !result.pronunciations.isEmpty() || !result.definitions.isEmpty();
}

void lookupEnglishPronunciations(TranslationResult &result)
{
    const QString word = result.sourceText.trimmed();
    if (!result.success ||
        !QRegularExpression(QStringLiteral("^[A-Za-z]+(?:[-'][A-Za-z]+)?(?:\\s+[A-Za-z]+(?:[-'][A-Za-z]+)?)*$"))
             .match(word)
             .hasMatch())
        return;
    if (!result.sourceLanguage.trimmed().isEmpty() &&
        result.sourceLanguage.compare(QStringLiteral("en"), Qt::CaseInsensitive) != 0 &&
        result.sourceLanguage.compare(QStringLiteral("en-US"), Qt::CaseInsensitive) != 0 &&
        result.sourceLanguage.compare(QStringLiteral("en-GB"), Qt::CaseInsensitive) != 0)
        return;

    if (lookupYoudaoDictionary(result))
        return;

    const QString encodedWord = QString::fromUtf8(QUrl::toPercentEncoding(word.toLower()));
    const QUrl url(QStringLiteral("https://api.dictionaryapi.dev/api/v2/entries/en/") + encodedWord);
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "Mozilla/5.0");
    QNetworkAccessManager manager;
    QNetworkReply *reply = manager.get(request);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    if (reply->error() != QNetworkReply::NoError)
    {
        reply->deleteLater();
        return;
    }
    const QJsonDocument document = QJsonDocument::fromJson(reply->readAll());
    reply->deleteLater();
    if (!document.isArray() || document.array().isEmpty())
        return;

    const QJsonObject entry = document.array().first().toObject();
    const QJsonArray phonetics = entry.value(QStringLiteral("phonetics")).toArray();
    for (const QJsonValue &value : phonetics)
    {
        const QJsonObject phonetic = value.toObject();
        const QString text = phonetic.value(QStringLiteral("text")).toString().trimmed();
        if (text.isEmpty())
            continue;
        const QString audio = phonetic.value(QStringLiteral("audio")).toString().toLower();
        const QString dialect = audio.contains(QStringLiteral("-uk")) || audio.contains(QStringLiteral("/uk/"))
                                    ? QStringLiteral("英式")
                                : QStringLiteral("美式");
        bool duplicate = false;
        for (const auto &existing : result.pronunciations)
        {
            if (existing.dialect == dialect && existing.text == text)
            {
                duplicate = true;
                break;
            }
        }
        if (!duplicate)
            result.pronunciations.append({dialect, text});
    }
    if (result.pronunciations.isEmpty())
    {
        const QString text = entry.value(QStringLiteral("phonetic")).toString().trimmed();
        if (!text.isEmpty())
            result.pronunciations.append({QStringLiteral("美式"), text});
    }

    const QJsonArray meanings = entry.value(QStringLiteral("meanings")).toArray();
    for (const QJsonValue &meaningValue : meanings)
    {
        const QJsonObject meaning = meaningValue.toObject();
        const QString partOfSpeech = meaning.value(QStringLiteral("partOfSpeech")).toString().trimmed();
        const QJsonArray definitions = meaning.value(QStringLiteral("definitions")).toArray();
        const int count = qMin(2, definitions.size());
        for (int index = 0; index < count; ++index)
        {
            const QString definition =
                definitions.at(index).toObject().value(QStringLiteral("definition")).toString().trimmed();
            if (!definition.isEmpty() && !partOfSpeech.isEmpty())
                result.definitions.append({partOfSpeech, definition});
        }
    }
}

class UnavailableTranslationProvider final : public TranslationProvider
{
  public:
    TranslationResult translate(const QString &sourceText, const QString &sourceLanguage,
                                const QString &targetLanguage) override
    {
        TranslationResult result;
        result.sourceText = sourceText;
        result.sourceLanguage = sourceLanguage;
        result.targetLanguage = targetLanguage;
        result.error = QStringLiteral("AI 翻译尚未接入");
        return result;
    }
};

class AzureTranslationProvider final : public TranslationProvider
{
  public:
    AzureTranslationProvider(QString endpoint, QString key, QString region)
        : m_endpoint(std::move(endpoint)), m_key(std::move(key)), m_region(std::move(region))
    {
    }

    TranslationResult translate(const QString &sourceText, const QString &sourceLanguage,
                                const QString &targetLanguage) override
    {
        TranslationResult result;
        result.sourceText = sourceText;
        result.sourceLanguage = sourceLanguage;
        result.targetLanguage = targetLanguage;
        if (m_key.trimmed().isEmpty())
        {
            result.error = QStringLiteral("未配置 Azure Translator 密钥");
            return result;
        }

        QUrl url(m_endpoint.trimmed());
        if (!url.isValid() || url.scheme().isEmpty())
        {
            result.error = QStringLiteral("Azure Translator 地址无效");
            return result;
        }
        QUrlQuery query(url);
        query.addQueryItem(QStringLiteral("api-version"), QStringLiteral("3.0"));
        if (!sourceLanguage.trimmed().isEmpty())
            query.addQueryItem(QStringLiteral("from"), sourceLanguage.trimmed());
        query.addQueryItem(QStringLiteral("to"), targetLanguage.trimmed().isEmpty()
                                                   ? QStringLiteral("zh-Hans")
                                                   : targetLanguage.trimmed());
        url.setQuery(query);

        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        request.setRawHeader("Ocp-Apim-Subscription-Key", m_key.toUtf8());
        if (!m_region.trimmed().isEmpty())
            request.setRawHeader("Ocp-Apim-Subscription-Region", m_region.toUtf8());

        QJsonObject textObject;
        textObject.insert(QStringLiteral("Text"), sourceText);
        const QByteArray body = QJsonDocument(QJsonArray{textObject}).toJson(QJsonDocument::Compact);

        QNetworkAccessManager manager;
        QNetworkReply *reply = manager.post(request, body);
        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();

        if (reply->error() != QNetworkReply::NoError)
        {
            result.error = reply->errorString();
            reply->deleteLater();
            return result;
        }

        const QJsonDocument document = QJsonDocument::fromJson(reply->readAll());
        reply->deleteLater();
        if (!document.isArray() || document.array().isEmpty())
        {
            result.error = QStringLiteral("Azure Translator 返回内容无效");
            return result;
        }
        const QJsonObject first = document.array().first().toObject();
        const QJsonArray translations = first.value(QStringLiteral("translations")).toArray();
        if (translations.isEmpty())
        {
            result.error = QStringLiteral("Azure Translator 没有返回译文");
            return result;
        }
        result.translatedText = translations.first().toObject().value(QStringLiteral("text")).toString();
        result.success = !result.translatedText.isEmpty();
        if (!result.success)
            result.error = QStringLiteral("Azure Translator 返回空译文");
        lookupEnglishPronunciations(result);
        return result;
    }

  private:
    QString m_endpoint;
    QString m_key;
    QString m_region;
};

class GoogleWebTranslationProvider final : public TranslationProvider
{
  public:
    TranslationResult translate(const QString &sourceText, const QString &sourceLanguage,
                                const QString &targetLanguage) override
    {
        TranslationResult result;
        result.sourceText = sourceText;
        result.sourceLanguage = sourceLanguage;
        result.targetLanguage = targetLanguage;
        QUrl url(QStringLiteral("https://translate.googleapis.com/translate_a/single"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("client"), QStringLiteral("gtx"));
        query.addQueryItem(QStringLiteral("sl"),
                           sourceLanguage.trimmed().isEmpty() ? QStringLiteral("auto") : sourceLanguage);
        query.addQueryItem(QStringLiteral("tl"), targetLanguage == QStringLiteral("zh-Hans")
                                                     ? QStringLiteral("zh-CN")
                                                     : targetLanguage);
        query.addQueryItem(QStringLiteral("dt"), QStringLiteral("t"));
        query.addQueryItem(QStringLiteral("q"), sourceText);
        url.setQuery(query);
        QNetworkRequest request(url);
        request.setRawHeader("User-Agent", "Mozilla/5.0");
        QNetworkAccessManager manager;
        QNetworkReply *reply = manager.get(request);
        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();
        if (reply->error() != QNetworkReply::NoError)
        {
            result.error = reply->errorString();
            reply->deleteLater();
            return result;
        }
        const QJsonDocument document = QJsonDocument::fromJson(reply->readAll());
        reply->deleteLater();
        if (!document.isArray() || document.array().isEmpty())
        {
            result.error = QStringLiteral("Google 翻译返回内容无效");
            return result;
        }
        QStringList parts;
        for (const QJsonValue &segment : document.array().first().toArray())
        {
            const QJsonArray values = segment.toArray();
            if (!values.isEmpty())
                parts.append(values.first().toString());
        }
        result.translatedText = parts.join(QString());
        result.success = !result.translatedText.isEmpty();
        if (!result.success)
            result.error = QStringLiteral("Google 翻译返回空译文");
        lookupEnglishPronunciations(result);
        return result;
    }
};

class BingWebTranslationProvider final : public TranslationProvider
{
  public:
    TranslationResult translate(const QString &sourceText, const QString &sourceLanguage,
                                const QString &targetLanguage) override
    {
        TranslationResult result;
        result.sourceText = sourceText;
        result.sourceLanguage = sourceLanguage;
        result.targetLanguage = targetLanguage;
        QNetworkAccessManager manager;
        manager.setCookieJar(new QNetworkCookieJar(&manager));
        QNetworkRequest pageRequest(QUrl(QStringLiteral("https://www.bing.com/translator")));
        pageRequest.setRawHeader("User-Agent", "Mozilla/5.0");
        QNetworkReply *pageReply = manager.get(pageRequest);
        QEventLoop pageLoop;
        QObject::connect(pageReply, &QNetworkReply::finished, &pageLoop, &QEventLoop::quit);
        pageLoop.exec();
        if (pageReply->error() != QNetworkReply::NoError)
        {
            result.error = pageReply->errorString();
            pageReply->deleteLater();
            return result;
        }
        const QString page = QString::fromUtf8(pageReply->readAll());
        pageReply->deleteLater();
        const QRegularExpression igPattern(QStringLiteral("IG:\\\"([^\\\"]+)\\\""));
        const QRegularExpressionMatch igMatch = igPattern.match(page);
        if (!igMatch.hasMatch())
        {
            result.error = QStringLiteral("微软翻译未返回会话标识");
            return result;
        }
        QUrl url(QStringLiteral("https://www.bing.com/ttranslatev3"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("isVertical"), QStringLiteral("1"));
        query.addQueryItem(QStringLiteral("IG"), igMatch.captured(1));
        query.addQueryItem(QStringLiteral("IID"), QStringLiteral("translator.5028.1"));
        url.setQuery(query);
        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::ContentTypeHeader,
                          QStringLiteral("application/x-www-form-urlencoded"));
        request.setRawHeader("User-Agent", "Mozilla/5.0");
        request.setRawHeader("Referer", "https://www.bing.com/translator");
        QUrlQuery form;
        form.addQueryItem(QStringLiteral("fromLang"),
                          sourceLanguage.trimmed().isEmpty() ? QStringLiteral("auto-detect")
                                                             : sourceLanguage);
        form.addQueryItem(QStringLiteral("text"), sourceText);
        form.addQueryItem(QStringLiteral("to"), targetLanguage);
        QNetworkReply *reply = manager.post(request, form.query(QUrl::FullyEncoded).toUtf8());
        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();
        if (reply->error() != QNetworkReply::NoError)
        {
            result.error = reply->errorString();
            reply->deleteLater();
            return result;
        }
        const QJsonDocument document = QJsonDocument::fromJson(reply->readAll());
        reply->deleteLater();
        if (!document.isArray() || document.array().isEmpty())
        {
            result.error = QStringLiteral("微软翻译返回内容无效");
            return result;
        }
        const QJsonArray translations =
            document.array().first().toObject().value(QStringLiteral("translations")).toArray();
        if (translations.isEmpty())
        {
            result.error = QStringLiteral("微软翻译没有返回译文");
            return result;
        }
        result.translatedText = translations.first().toObject().value(QStringLiteral("text")).toString();
        result.success = !result.translatedText.isEmpty();
        if (!result.success)
            result.error = QStringLiteral("微软翻译返回空译文");
        lookupEnglishPronunciations(result);
        return result;
    }
};

std::unique_ptr<TranslationProvider> makeAzureTranslationProvider(const QString &endpoint,
                                                                  const QString &key,
                                                                  const QString &region)
{
    return std::make_unique<AzureTranslationProvider>(
        endpoint.isEmpty() ? QStringLiteral("https://api.cognitive.microsofttranslator.com/translate")
                           : endpoint,
        key, region);
}

std::unique_ptr<TranslationProvider> makeTranslationProvider(const QString &provider)
{
    if (provider.compare(QStringLiteral("ai"), Qt::CaseInsensitive) == 0 ||
        provider.contains(QStringLiteral("AI"), Qt::CaseInsensitive))
        return std::make_unique<UnavailableTranslationProvider>();
    if (provider.compare(QStringLiteral("bing"), Qt::CaseInsensitive) == 0 ||
        provider.contains(QStringLiteral("微软")))
        return std::make_unique<BingWebTranslationProvider>();
    return std::make_unique<GoogleWebTranslationProvider>();
}

} // namespace snipaste::core
