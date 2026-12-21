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
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QByteArray>

namespace snipaste::core
{

namespace
{
void waitForReply(QNetworkReply *reply, std::stop_token token)
{
    std::stop_callback abort(token, [reply] {
        QMetaObject::invokeMethod(reply, &QNetworkReply::abort, Qt::QueuedConnection);
    });
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QTimer::singleShot(6500, &loop, [reply] { reply->abort(); });
    if (!reply->isFinished())
        loop.exec();
}

bool lookupYoudaoDictionary(TranslationResult &result, std::stop_token token)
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
    waitForReply(reply, token);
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
                    // Phrases often have a full definition without a part-of-speech prefix.
                    static const QRegularExpression prefix(QStringLiteral(R"(^([A-Za-z]+)\.\s*)"));
                    const auto match = prefix.match(text);
                    const auto definition = match.hasMatch() ? text.mid(match.capturedEnd()) : text;
                    if (!definition.isEmpty())
                        result.definitions.append({match.captured(1), definition});
                }
            }
        }
    }
    return !result.pronunciations.isEmpty() || !result.definitions.isEmpty();
}

} // namespace

QString translationTarget(const QString &text, const QString &source, const QString &target)
{
    if (target != "zh-en")
        return target;
    static const QRegularExpression chinese(QStringLiteral(R"(\p{Han})"));
    const bool fromChinese = source.startsWith("zh") || (source.isEmpty() && chinese.match(text).hasMatch());
    return fromChinese ? QStringLiteral("en") : QStringLiteral("zh-Hans");
}

bool hasChineseDefinition(const QList<TranslationDefinition> &definitions)
{
    static const QRegularExpression chinese(QStringLiteral(R"(\p{Han})"));
    for (const auto &definition : definitions)
        if (definition.text.contains(chinese))
            return true;
    return false;
}

QString TranslationDefinition::plainText() const
{
    return partOfSpeech.isEmpty() ? text : partOfSpeech + ". " + text;
}

QString TranslationDefinition::html() const
{
    if (partOfSpeech.isEmpty())
        return text.toHtmlEscaped();
    return "<span style='color:#697383'>" + partOfSpeech.toHtmlEscaped() + ".</span>&nbsp;&nbsp;" +
           text.toHtmlEscaped();
}

QString displayTranslation(const QString &translation, const QList<TranslationDefinition> &definitions)
{
    if (!hasChineseDefinition(definitions))
        return translation;
    QStringList lines;
    for (const auto &definition : definitions)
        lines << definition.plainText();
    return lines.join('\n');
}

bool needsDictionary(const TranslationResult &result)
{
    static const QRegularExpression term(
        QStringLiteral(R"(^[A-Za-z]+(?:[-'’][A-Za-z]+)*(?:\s+[A-Za-z]+(?:[-'’][A-Za-z]+)*){0,3}$)"));
    return result.success && result.targetLanguage == "zh-Hans" &&
           (result.sourceLanguage.isEmpty() || result.sourceLanguage.startsWith("en")) &&
           result.sourceText.size() <= 80 && term.match(result.sourceText.trimmed()).hasMatch();
}

void lookupEnglishDictionary(TranslationResult &result, std::stop_token token)
{
    const QString word = result.sourceText.trimmed();
    if (!needsDictionary(result) || token.stop_requested() || lookupYoudaoDictionary(result, token) ||
        token.stop_requested())
        return;

    const QString encodedWord = QString::fromUtf8(QUrl::toPercentEncoding(word.toLower()));
    const QUrl url(QStringLiteral("https://api.dictionaryapi.dev/api/v2/entries/en/") + encodedWord);
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "Mozilla/5.0");
    QNetworkAccessManager manager;
    QNetworkReply *reply = manager.get(request);
    waitForReply(reply, token);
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

class AzureTranslationProvider final : public TranslationProvider
{
  public:
    AzureTranslationProvider(QString endpoint, QString key, QString region)
        : m_endpoint(std::move(endpoint)), m_key(std::move(key)), m_region(std::move(region))
    {
    }

    TranslationResult translate(const QString &sourceText, const QString &sourceLanguage,
                                const QString &targetLanguage, std::stop_token token) override
    {
        TranslationResult result;
        result.sourceText = sourceText;
        result.sourceLanguage = sourceLanguage;
        result.targetLanguage = targetLanguage;
        if (token.stop_requested())
            return result;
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
        waitForReply(reply, token);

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
                                const QString &targetLanguage, std::stop_token token) override
    {
        TranslationResult result;
        result.sourceText = sourceText;
        result.sourceLanguage = sourceLanguage;
        result.targetLanguage = targetLanguage;
        if (token.stop_requested())
            return result;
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
        waitForReply(reply, token);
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
        return result;
    }
};

class BingWebTranslationProvider final : public TranslationProvider
{
  public:
    TranslationResult translate(const QString &sourceText, const QString &sourceLanguage,
                                const QString &targetLanguage, std::stop_token token) override
    {
        TranslationResult result;
        result.sourceText = sourceText;
        result.sourceLanguage = sourceLanguage;
        result.targetLanguage = targetLanguage;
        if (token.stop_requested())
            return result;
        QNetworkAccessManager manager;
        manager.setCookieJar(new QNetworkCookieJar(&manager));
        QNetworkRequest pageRequest(QUrl(QStringLiteral("https://www.bing.com/translator")));
        pageRequest.setRawHeader("User-Agent", "Mozilla/5.0");
        QNetworkReply *pageReply = manager.get(pageRequest);
        waitForReply(pageReply, token);
        if (pageReply->error() != QNetworkReply::NoError)
        {
            result.error = pageReply->errorString();
            pageReply->deleteLater();
            return result;
        }
        const QUrl pageUrl = pageReply->url();
        const QString page = QString::fromUtf8(pageReply->readAll());
        pageReply->deleteLater();
        // Bing redirects to a regional page. Use that page's own form and session.
        const auto ig = QRegularExpression(R"re(IG:"([^"]+)")re").match(page).captured(1);
        const auto iid = QRegularExpression(R"re(id="rich_tta"[^>]*data-iid="([^"]+)")re").match(page).captured(1);
        const auto fields = QRegularExpression(R"(params_AbusePreventionHelper\s*=\s*(\[[^\]]+\]))")
                                .match(page).captured(1);
        const auto values = QJsonDocument::fromJson(fields.toUtf8()).array();
        if (pageUrl.scheme() != "https" || !pageUrl.host().endsWith(".bing.com") ||
            ig.isEmpty() || iid.isEmpty() || values.size() < 2 || values.at(1).toString().isEmpty())
        {
            result.error = "微软翻译暂时不可用，请稍后重试或切换引擎。";
            return result;
        }
        if (token.stop_requested())
            return result;
        QUrl url = pageUrl.resolved(QUrl("/ttranslatev3"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("isVertical"), QStringLiteral("1"));
        query.addQueryItem(QStringLiteral("IG"), ig);
        query.addQueryItem(QStringLiteral("IID"), iid + ".1");
        url.setQuery(query);
        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::ContentTypeHeader,
                          QStringLiteral("application/x-www-form-urlencoded"));
        request.setRawHeader("User-Agent", "Mozilla/5.0");
        request.setRawHeader("Referer", pageUrl.toEncoded());
        const auto from = sourceLanguage.isEmpty() ? QString("auto-detect") : sourceLanguage;
        const QByteArray form = "fromLang=" + QUrl::toPercentEncoding(from) +
            "&text=" + QUrl::toPercentEncoding(sourceText) + "&to=" + QUrl::toPercentEncoding(targetLanguage) +
            "&key=" + QByteArray::number(values.at(0).toInteger()) +
            "&token=" + QUrl::toPercentEncoding(values.at(1).toString());
        QNetworkReply *reply = manager.post(request, form);
        waitForReply(reply, token);
        if (reply->error() != QNetworkReply::NoError)
        {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            result.error = status == 401 || status == 403
                ? QString("微软翻译拒绝了请求（HTTP %1），请重试或在上方切换引擎。").arg(status)
                : reply->errorString();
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
    if (provider.compare("google", Qt::CaseInsensitive) == 0 || provider == "Google 翻译")
        return std::make_unique<GoogleWebTranslationProvider>();
    return std::make_unique<BingWebTranslationProvider>();
}

} // namespace snipaste::core
