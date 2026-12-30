#include "ui/output/image_output.h"

#include "core/command/argument_parser.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#ifdef Q_OS_MACOS
#include <QFile>
#endif
#include <QFileInfo>
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QStandardPaths>

namespace snipin::ui {
using core::expandOutputFilePattern;

#ifdef Q_OS_MACOS
// Only for generated paths. Explicit Save As keeps the user's overwrite choice.
bool saveGeneratedImage(const QImage &image, QString &path, int quality)
{
    if (image.isNull() || path.isEmpty())
        return false;
    if (QFileInfo(path).suffix().isEmpty())
        path += QStringLiteral(".png");
    const QFileInfo target(path);
    const QByteArray format = target.suffix().toLatin1();
    for (int index = 0; ; ++index) {
        const QString candidate = index == 0 ? path : target.dir().filePath(
            target.completeBaseName() + QStringLiteral(" (%1).").arg(index) + target.suffix());
        QFile file(candidate);
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            if (QFileInfo(candidate).isFile())
                continue;
            return false;
        }
        if (!image.save(&file, format.constData(), quality) || !file.flush()) {
            file.remove();
            return false;
        }
        path = candidate;
        return true;
    }
}
#endif

OutputResult saveCaptureImage(const QImage &image, QString &path, int quality, const QString &fallbackExtension)
{
    if (path.isEmpty())
        return OutputResult::Cancelled;
    if (QFileInfo(path).suffix().trimmed().isEmpty())
        path += QChar('.') + (fallbackExtension.isEmpty() ? QStringLiteral("png") : fallbackExtension);
    return image.save(path, nullptr, quality) ? OutputResult::Success : OutputResult::Failed;
}

QImage addDropShadow(const QImage &source)
{
    if (source.isNull())
        return {};
    constexpr int margin = 12;
    QImage result(source.size() + QSize(margin * 2, margin * 2),
                  QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.setOpacity(0.18);
    for (int offset = 4; offset >= 1; --offset)
        painter.drawImage(margin + offset, margin + offset, source);
    painter.setOpacity(1.0);
    painter.drawImage(margin, margin, source);
    return result;
}

QImage removeRedundantAlpha(const QImage &source, bool enabled)
{
    if (!enabled || source.isNull() || !source.hasAlphaChannel())
        return source;
    for (int y = 0; y < source.height(); ++y) {
        for (int x = 0; x < source.width(); ++x)
            if (qAlpha(source.pixel(x, y)) != 255)
                return source;
    }
    return source.convertToFormat(QImage::Format_RGB32);
}

QImage addSoftwareMetadata(const QImage &source, bool enabled)
{
    if (!enabled || source.isNull())
        return source;
    QImage result = source;
    result.setText(QStringLiteral("Software"),
                   QStringLiteral("Snipin %1").arg(QCoreApplication::applicationVersion()));
    result.setText(QStringLiteral("Comment"), QStringLiteral("Created by Snipin"));
    return result;
}

bool printImage(const QImage &image)
{
    if (image.isNull())
        return false;
    QPrinter printer(QPrinter::HighResolution);
    printer.setDocName(QStringLiteral("Snipin screenshot"));
    QPrintDialog dialog(&printer);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    QPainter painter(&printer);
    if (!painter.isActive())
        return false;
    const QRect page = printer.pageRect(QPrinter::DevicePixel).toRect();
    const QImage scaled = image.scaled(page.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    const QPoint topLeft(page.left() + (page.width() - scaled.width()) / 2,
                         page.top() + (page.height() - scaled.height()) / 2);
    painter.drawImage(topLeft, scaled);
    return true;
}

QString outputFilePath(const QString &value, const snipin::core::ConfigStore &config)
{
    QString path = value.trimmed();
    if (path.isEmpty())
        return {};
    path = expandOutputFilePattern(path, QDateTime::currentDateTime());
    if (QFileInfo(path).isRelative()) {
        const QString directory = config.value(QStringLiteral("output/saveDirectory"),
                                               QStandardPaths::writableLocation(QStandardPaths::PicturesLocation))
                                      .toString();
        path = QDir(directory).filePath(path);
    }
    return QDir::cleanPath(path);
}

} // namespace snipin::ui
