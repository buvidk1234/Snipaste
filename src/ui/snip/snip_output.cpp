#include "ui/snip/snip_overlay.h"
#include "ui/output/image_output.h"
#include "core/command/argument_parser.h"
#include "ui/clipboard_output.h"

#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QStandardPaths>
#include <QToolTip>

namespace snipin::ui
{

QString SnipOverlay::outputFileName() const
{
    QString defaultName = snipin::core::expandOutputFilePattern(
        m_outputFileNamePattern.trimmed().isEmpty() ? QStringLiteral("Snipin_$yyyy-MM-dd_HH-mm-ss$.png")
                                                    : m_outputFileNamePattern,
        QDateTime::currentDateTime());
    if (defaultName.trimmed().isEmpty())
        defaultName = QStringLiteral("snipin.png");
    return defaultName;
}

void SnipOverlay::completeOutput(const QImage &image, const QRect &selection, const QImage &background)
{
    m_outputEmitted = true;
    emit selectionCaptured(selection);
    emit screenshotCaptured(image);
    emit screenshotCapturedWithBackground(image, background);
}

void SnipOverlay::copySelection(bool closeAfter, bool copyAsFileShortcut)
{
    if (!m_selectionConfirmed && !m_dragging && m_selection.isEmpty())
        m_selection = m_hoverSelection;
    const QImage image = selectionImage();
    if (image.isNull())
        return;

    completeOutput(image, globalSelection(), m_cleanBackground);
    if (!m_clipboardOutputHandled)
        copyImageToClipboard(image, m_copyAsFileMode, copyAsFileShortcut);
    playCaptureSound();
    if (closeAfter)
    {
        close();
    }
}

void SnipOverlay::saveSelection(bool closeAfter)
{
    const QImage image = selectionImage();
    if (image.isNull())
        return;

    QString defaultName = outputFileName();
    if (m_rememberExtension && !m_lastSavedExtension.isEmpty())
    {
        QFileInfo rememberedInfo(defaultName);
        const QString baseName = rememberedInfo.completeBaseName();
        if (!baseName.isEmpty())
            defaultName =
                rememberedInfo.path() == QStringLiteral(".")
                    ? baseName + QChar('.') + m_lastSavedExtension
                    : QDir(rememberedInfo.path()).filePath(baseName + QChar('.') + m_lastSavedExtension);
    }
    const bool hiddenForDialog = m_hideOnFileDialog && isVisible();
    if (hiddenForDialog)
        hide();
    const QPointer<SnipOverlay> overlay(this);
    const auto generation = m_sessionGeneration;
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("保存截图"), defaultName,
        QStringLiteral("PNG 图片 (*.png);;JPEG 图片 (*.jpg *.jpeg);;所有文件 (*.*)"));
    if (!overlay || generation != m_sessionGeneration)
        return;
    const QString fallback = m_rememberExtension ? m_lastSavedExtension : QString();
    if (saveCaptureImage(image, path, m_outputImageQuality, fallback) != OutputResult::Success)
    {
        if (hiddenForDialog)
            show();
        return;
    }
    completeOutput(image, globalSelection(), m_cleanBackground);
    if (m_rememberExtension)
    {
        m_lastSavedExtension = QFileInfo(path).suffix().trimmed().toLower();
        emit fileSaved(path);
    }
    if (closeAfter)
        close();
    else if (hiddenForDialog)
        show();
}

void SnipOverlay::quickSaveSelection(bool closeAfter)
{
    const QImage image = selectionImage();
    if (image.isNull())
        return;
    const QString directory = m_quickSaveDirectory.trimmed().isEmpty()
                                  ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
                                  : m_quickSaveDirectory;
    if (!QDir().mkpath(directory))
        return;
    QString fileName = outputFileName();
    QString path = QFileInfo(fileName).isAbsolute() ? QDir::cleanPath(fileName) : QDir(directory).filePath(fileName);
#ifdef Q_OS_MACOS
    if (!saveGeneratedImage(image, path, m_outputImageQuality))
#else
    if (saveCaptureImage(image, path, m_outputImageQuality) != OutputResult::Success)
#endif
        return;
    completeOutput(image, globalSelection(), m_cleanBackground);
    if (m_captureSoundQuickSave)
        playCaptureSound();
    emit quickSaveCompleted(path);
    if (m_quickSaveNotification)
        QToolTip::showText(QCursor::pos(), QStringLiteral("已保存截图：%1").arg(path), nullptr, QRect(),
                           3000);
    if (closeAfter)
        close();
}

void SnipOverlay::printSelection(bool closeAfter)
{
    const QImage image = selectionImage();
    if (image.isNull())
        return;
    emit printRequested(image);
    completeOutput(image, globalSelection(), m_cleanBackground);
    if (closeAfter)
        close();
}

bool SnipOverlay::pasteSelection(bool closeAfter)
{
    const QImage image = selectionImage();
    if (image.isNull())
        return false;

    completeOutput(image, globalSelection(), m_cleanBackground);
    emit pasteRequested(image);
    if (closeAfter)
        close();
    return true;
}

void SnipOverlay::executeConfiguredAction(const QString &action, bool closeAfter)
{
    const QString normalized = action.trimmed();
    if (normalized.isEmpty() || normalized == QStringLiteral("无"))
        return;
    if (normalized == QStringLiteral("复制到剪贴板"))
        copySelection(closeAfter);
    else if (normalized == QStringLiteral("贴到屏幕"))
        pasteSelection(closeAfter);
    else if (normalized == QStringLiteral("保存文件"))
        saveSelection(closeAfter);
}

void SnipOverlay::annotateSelection()
{
    const QImage image = selectionImage();
    if (image.isNull())
        return;

    emit selectionCaptured(globalSelection());
    emit annotateRequested(image);
    close();
}

void SnipOverlay::barcodeSelection()
{
    const QImage image = selectionImage();
    if (image.isNull())
        return;

    completeOutput(image, globalSelection(), m_cleanBackground);
    emit barcodeRequested(image);
    close();
}

} // namespace snipin::ui
