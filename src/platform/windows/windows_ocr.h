#pragma once

#include "core/recognition/ocr_result.h"
#include <QImage>

namespace snipin::platform {

core::OcrResult recognizeWithWindowsOcr(const QImage &image, const QString &normalizedLanguage);

} // namespace snipin::platform
