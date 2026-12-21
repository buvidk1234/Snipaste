#include "platform/windows/windows_ocr.h"
#include "core/recognition/ocr_image.h"

#include <QPainter>
#include <QTransform>
#include <exception>
#include <windows.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/base.h>

namespace snipaste::platform {
using core::OcrResult;

namespace {

struct WindowsOcrImage {
    QImage pixels;
    QSize contentSize;
    int padding = 16;
};

WindowsOcrImage prepareWindowsOcrImage(const QImage &source, int maxDimension)
{
    WindowsOcrImage prepared;
    QImage image = source.convertToFormat(QImage::Format_RGB32);
    const int available = maxDimension - 2 * prepared.padding;
    const qreal scale = qMin<qreal>(1, qreal(available) / qMax(image.width(), image.height()));
    const QSize target(qMax(1, qRound(image.width() * scale)), qMax(1, qRound(image.height() * scale)));
    if (target != image.size())
        image = image.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    image.setDevicePixelRatio(1);
    prepared.contentSize = image.size();
    prepared.pixels = QImage(image.width() + prepared.padding * 2,
                             image.height() + prepared.padding * 2, QImage::Format_RGB32);
    prepared.pixels.fill(Qt::white);
    QPainter painter(&prepared.pixels);
    painter.drawImage(prepared.padding, prepared.padding, image);
    return prepared;
}

OcrResult recognizeWindowsImage(const QImage &image, int maxDimension,
                               const winrt::Windows::Media::Ocr::OcrEngine &engine)
{
    const auto prepared = prepareWindowsOcrImage(image, maxDimension);
    const QImage &rgba = prepared.pixels;
    const auto writer = winrt::Windows::Storage::Streams::DataWriter();
    const auto *begin = reinterpret_cast<const uint8_t *>(rgba.constBits());
    writer.WriteBytes(winrt::array_view<const uint8_t>(begin, begin + rgba.sizeInBytes()));
    const auto bitmap = winrt::Windows::Graphics::Imaging::SoftwareBitmap::CreateCopyFromBuffer(
        writer.DetachBuffer(), winrt::Windows::Graphics::Imaging::BitmapPixelFormat::Bgra8,
        rgba.width(), rgba.height(), winrt::Windows::Graphics::Imaging::BitmapAlphaMode::Ignore);
    const auto ocr = engine.RecognizeAsync(bitmap).get();
    QTransform orientation;
    if (const auto angle = ocr.TextAngle()) {
        // Windows reports word rectangles in its deskewed coordinate space.
        // Apply the reported rotation about the OCR bitmap's center before
        // removing padding or mapping back to the original source pixels.
        orientation.translate(rgba.width() / 2.0, rgba.height() / 2.0);
        orientation.rotate(angle.Value());
        orientation.translate(-rgba.width() / 2.0, -rgba.height() / 2.0);
    }
    OcrResult result;
    const qreal sx = qreal(image.width()) / prepared.contentSize.width();
    const qreal sy = qreal(image.height()) / prepared.contentSize.height();
    int lineIndex = 0;
    for (const auto &line : ocr.Lines()) {
        const QString text = QString::fromWCharArray(line.Text().c_str());
        if (text.isEmpty())
            continue;
        if (!result.text.isEmpty())
            result.text += QChar('\n');
        const qsizetype lineStart = result.text.size();
        result.text += text;
        qsizetype searchFrom = 0;
        for (const auto &word : line.Words()) {
            const QString wordText = QString::fromWCharArray(word.Text().c_str());
            if (wordText.isEmpty())
                continue;
            const qsizetype offset = text.indexOf(wordText, searchFrom);
            if (offset < 0)
                continue;
            const auto rect = word.BoundingRect();
            const QRectF positioned = orientation.mapRect(QRectF(rect.X, rect.Y, rect.Width, rect.Height));
            const QRectF bounds((positioned.x() - prepared.padding) * sx,
                                (positioned.y() - prepared.padding) * sy,
                                positioned.width() * sx, positioned.height() * sy);
            result.boxes.append({bounds.intersected(QRectF(image.rect())),
                                 lineStart + offset, wordText.size(), lineIndex});
            searchFrom = offset + wordText.size();
        }
        ++lineIndex;
    }
    if (result.text.isEmpty())
        result.text = QString::fromWCharArray(ocr.Text().c_str()).trimmed();
    result.success = !result.text.isEmpty();
    if (!result.success)
        result.error = QStringLiteral("没有识别到文字");
    return result;
}

} // namespace

OcrResult recognizeWithWindowsOcr(const QImage &image, const QString &requestedLanguage)
{
    // QtConcurrent runs this function on a worker thread. That thread does
    // not necessarily have a COM apartment yet, while WinRT requires one.
    // If Qt already initialized the thread in a different apartment, WinRT
    // can still use the existing apartment and reports RPC_E_CHANGED_MODE.
    bool initializedApartment = false;
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        initializedApartment = true;
    } catch (const winrt::hresult_error &error) {
        if (error.code() != RPC_E_CHANGED_MODE)
            return {false, {}, QStringLiteral("Windows 原生 OCR 初始化失败: %1")
                                     .arg(QString::fromWCharArray(error.message().c_str()))};
    }

    OcrResult result;
    try {
        {
            auto engine = winrt::Windows::Media::Ocr::OcrEngine{nullptr};
            if (!requestedLanguage.isEmpty()) {
                const auto available =
                    winrt::Windows::Media::Ocr::OcrEngine::AvailableRecognizerLanguages();
                for (const auto &availableLanguage : available) {
                    const QString tag = QString::fromWCharArray(availableLanguage.LanguageTag().c_str());
                    if (tag.startsWith(requestedLanguage, Qt::CaseInsensitive)) {
                        engine = winrt::Windows::Media::Ocr::OcrEngine::TryCreateFromLanguage(
                            availableLanguage);
                        if (engine)
                            break;
                    }
                }
                if (!engine)
                    result.error = QStringLiteral("Windows OCR 未安装所选语言包");
            } else {
                engine = winrt::Windows::Media::Ocr::OcrEngine::TryCreateFromUserProfileLanguages();
            }
            if (!engine && result.error.isEmpty()) {
                // A user may have an OCR language pack installed without it
                // being the current Windows display language. Prefer Chinese
                // and English before falling back to the first installed pack.
                const auto available =
                    winrt::Windows::Media::Ocr::OcrEngine::AvailableRecognizerLanguages();
                const auto tryLanguage = [&engine, &available](const QString &prefix) {
                    for (const auto &availableLanguage : available) {
                        const QString tag = QString::fromWCharArray(availableLanguage.LanguageTag().c_str());
                        if (tag.startsWith(prefix, Qt::CaseInsensitive)) {
                            engine = winrt::Windows::Media::Ocr::OcrEngine::TryCreateFromLanguage(availableLanguage);
                            if (engine)
                                return;
                        }
                    }
                };
                tryLanguage(QStringLiteral("zh"));
                if (!engine)
                    tryLanguage(QStringLiteral("en"));
                if (!engine) {
                    for (const auto &availableLanguage : available) {
                        engine = winrt::Windows::Media::Ocr::OcrEngine::TryCreateFromLanguage(
                            availableLanguage);
                        if (engine)
                            break;
                    }
                }
            }
            if (!engine) {
                if (result.error.isEmpty())
                    result.error = QStringLiteral(
                        "Windows 未安装可用的 OCR 语言包。请在 Windows 设置中安装中文或英文语言包，"
                        "或将 Tesseract 加入 PATH。");
            } else {
                const auto limit = winrt::Windows::Media::Ocr::OcrEngine::MaxImageDimension();
                const int maxDimension = limit > 0 ? int(limit) : 2600;
                const QImage source = image.convertToFormat(QImage::Format_RGB32);
                result = recognizeWindowsImage(source, maxDimension, engine);
                const QImage enhanced = core::detail::enhanceOcrContrast(source);
                if (enhanced.cacheKey() != source.cacheKey()) {
                    // Retain the original pass for high-contrast words. A
                    // second system-OCR pass only repairs dim text regions.
                    try {
                        const auto recovered = recognizeWindowsImage(enhanced, maxDimension, engine);
                        result = core::detail::mergeLowContrastText(source, result, recovered);
                    } catch (const winrt::hresult_error &) {
                        // An optional retry cannot discard a usable result.
                    }
                }
            }
        }
    } catch (const winrt::hresult_error &error) {
        result.error = QStringLiteral("Windows 原生 OCR 失败: %1")
                           .arg(QString::fromWCharArray(error.message().c_str()));
    } catch (const std::exception &error) {
        result.error = QStringLiteral("Windows 原生 OCR 失败: %1")
                           .arg(QString::fromLocal8Bit(error.what()));
    }

    if (initializedApartment) {
        // Cached activation factories must not outlive the last COM apartment.
        // The next OCR request can run after this worker's apartment is gone.
        winrt::clear_factory_cache();
        winrt::uninit_apartment();
    }
    return result;
}

} // namespace snipaste::platform
