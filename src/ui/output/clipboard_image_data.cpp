#include "ui/output/clipboard_image_data.h"

#include <QBuffer>
#include <QClipboard>
#include <QGuiApplication>
#include <QUrl>

namespace snipaste::ui
{

ClipboardImageData::ClipboardImageData(const QImage &image, bool includeWindowsBitmap)
    : m_includeWindowsBitmap(includeWindowsBitmap && !image.isNull())
{
    setImageData(image);
}

std::function<void()> ClipboardImageData::snapshotImage(const QMimeData *mime)
{
    if (!mime || !mime->hasImage())
        return {};
    for (const auto &format : mime->formats())
        if (format != "application/x-qt-image" && format != "image/bmp" && format != "text/uri-list")
            return {};

    // Share the pixels, not the QMimeData object that Qt destroys on the next copy.
    const auto image = qvariant_cast<QImage>(mime->imageData());
    if (image.isNull())
        return {};
    return [image, urls = mime->urls(), bitmap = mime->hasFormat("image/bmp")] {
        auto *data = new ClipboardImageData(image, bitmap);
        if (!urls.isEmpty())
            data->setUrls(urls);
        QGuiApplication::clipboard()->setMimeData(data);
    };
}

QStringList ClipboardImageData::formats() const
{
    QStringList result = QMimeData::formats();
    if (m_includeWindowsBitmap)
        result.append(QStringLiteral("image/bmp"));
    return result;
}

bool ClipboardImageData::hasFormat(const QString &mimeType) const
{
    return (m_includeWindowsBitmap && mimeType == QStringLiteral("image/bmp")) ||
           QMimeData::hasFormat(mimeType);
}

QVariant ClipboardImageData::retrieveData(const QString &mimeType, QMetaType preferredType) const
{
    if (m_includeWindowsBitmap && mimeType == QStringLiteral("image/bmp"))
    {
        QByteArray bytes;
        QBuffer buffer(&bytes);
        if (!buffer.open(QIODevice::WriteOnly) || !qvariant_cast<QImage>(imageData()).save(&buffer, "BMP"))
            return {};
        // Do not cache the encoded copy: the shared image is sufficient for
        // later requests, and retaining both costs another full frame at idle.
        return bytes;
    }
    return QMimeData::retrieveData(mimeType, preferredType);
}

} // namespace snipaste::ui
