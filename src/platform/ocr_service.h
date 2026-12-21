#pragma once

#include "core/recognition/ocr_result.h"
#include <QImage>

namespace snipaste::platform {

class OcrService final
{
public:
    // engine accepts the preference labels (for example "系统自带" or
    // "Tesseract"); language accepts the preference labels or a native
    // language code. Empty values preserve the historical automatic behavior.
    static core::OcrResult recognize(const QImage &image,
                               const QString &engine = QString(),
                               const QString &language = QString());
#ifdef Q_OS_WIN
    static core::OcrResult recognizeScreenText(const QImage &image);
#endif
};

} // namespace snipaste::platform
