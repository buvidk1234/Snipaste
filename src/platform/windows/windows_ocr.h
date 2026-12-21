#pragma once

#include "core/recognition/ocr_result.h"
#include <QImage>

namespace snipaste::platform {

core::OcrResult recognizeWithWindowsOcr(const QImage &image, const QString &normalizedLanguage);

} // namespace snipaste::platform
