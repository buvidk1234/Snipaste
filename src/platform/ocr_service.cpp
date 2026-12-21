#include "platform/ocr_service.h"

#ifdef Q_OS_WIN
#include "platform/windows/windows_ocr.h"
#elif defined(Q_OS_MACOS)
#include "platform/macos/vision_ocr.h"
#endif

#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace snipaste::platform {
using core::OcrResult;

namespace {

QString normalizedOcrLanguage(const QString &value)
{
    const QString language = value.trimmed();
    if (language.isEmpty())
        return {};
    const QString folded = language.toCaseFolded();
    if (folded == QStringLiteral("system")
        || folded == QStringLiteral("default")
        || language.contains(QStringLiteral("默认")))
        return {};
    if (folded == QStringLiteral("eng")
        || folded == QStringLiteral("en")
        || folded.startsWith(QStringLiteral("en-"))
        || folded.contains(QStringLiteral("english")))
        return QStringLiteral("en");
    if (folded == QStringLiteral("chi_sim")
        || folded == QStringLiteral("chi-sim")
        || folded == QStringLiteral("zh")
        || folded.startsWith(QStringLiteral("zh-"))
        || language.contains(QStringLiteral("中文")))
        return QStringLiteral("zh");
    // The preferences page stores localized labels. Older config files may
    // contain a GBK-to-UTF-8 display form, so unknown non-ASCII labels map to
    // the supported Simplified Chinese option.
    for (const QChar character : language)
        if (character.unicode() > 0x7f)
            return QStringLiteral("zh");
    return language;
}

bool requestsTesseract(const QString &engine)
{
    return engine.trimmed().compare(QStringLiteral("tesseract"), Qt::CaseInsensitive) == 0;
}

QString tesseractLanguage(const QString &language)
{
    const QString normalized = normalizedOcrLanguage(language);
    if (normalized.isEmpty())
        return QStringLiteral("eng+chi_sim");
    if (normalized == QStringLiteral("en"))
        return QStringLiteral("eng");
    if (normalized == QStringLiteral("zh"))
        return QStringLiteral("chi_sim");
    return normalized;
}

OcrResult recognizeWithTesseract(const QImage &image, const QString &language)
{
    const QString executable = QStandardPaths::findExecutable(QStringLiteral("tesseract"));
    if (executable.isEmpty()) {
        return {false,
                {},
                QStringLiteral("未找到可用的 OCR 引擎。请启用系统 OCR，或安装 Tesseract 并将其加入 PATH。")};
    }

    QTemporaryFile inputFile;
    inputFile.setFileTemplate(QDir::tempPath() + QStringLiteral("/snipaste-ocr-XXXXXX.png"));
    if (!inputFile.open() || !image.save(inputFile.fileName(), "PNG"))
        return {false, {}, QStringLiteral("无法创建 OCR 临时图像")};
    inputFile.close();

    QProcess process;
    process.setProgram(executable);
    process.setArguments({inputFile.fileName(), QStringLiteral("stdout"),
                          QStringLiteral("-l"), tesseractLanguage(language), QStringLiteral("tsv")});
    process.start();
    if (!process.waitForStarted(1000))
        return {false, {}, QStringLiteral("无法启动 Tesseract OCR")};
    if (!process.waitForFinished(15000)) {
        process.kill();
        return {false, {}, QStringLiteral("OCR 超时")};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString error = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
        return {false,
                {},
                error.isEmpty() ? QStringLiteral("Tesseract OCR 执行失败") : error};
    }

    return core::parseTesseractTsv(process.readAllStandardOutput());
}

} // namespace

#ifdef Q_OS_WIN
OcrResult OcrService::recognizeScreenText(const QImage &image)
{
    // Automatic selection capture must never pass screen pixels to a subprocess or temp file.
    return recognizeWithWindowsOcr(image, {});
}
#endif

OcrResult OcrService::recognize(const QImage &image,
                                const QString &engine,
                                const QString &language)
{
    if (image.isNull())
        return {false, {}, QStringLiteral("没有可识别的图像")};

    const bool forceTesseract = requestsTesseract(engine);
    const QString normalizedLanguage = normalizedOcrLanguage(language);
    OcrResult nativeResult;

#if defined(Q_OS_MACOS)
    if (!forceTesseract) {
        nativeResult = recognizeWithMacVision(image, normalizedLanguage);
        if (nativeResult.success)
            return nativeResult;
    }
#endif

#ifdef Q_OS_WIN
    if (!forceTesseract) {
        nativeResult = recognizeWithWindowsOcr(image, normalizedLanguage);
        if (nativeResult.success)
            return nativeResult;
    }
#endif

    // Keep Tesseract as a portable fallback for the automatic/native mode,
    // while an explicit Tesseract selection always uses that engine.
    const OcrResult tesseractResult = recognizeWithTesseract(image, normalizedLanguage);
    if (tesseractResult.success)
        return tesseractResult;

    if (!nativeResult.error.isEmpty() && !tesseractResult.error.isEmpty())
        return {false, {}, nativeResult.error + QStringLiteral("\n") + tesseractResult.error};
    return tesseractResult;
}

} // namespace snipaste::platform
