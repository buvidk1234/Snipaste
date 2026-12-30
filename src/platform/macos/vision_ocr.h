#pragma once

#include "core/recognition/ocr_result.h"

#include <QImage>

namespace snipin::platform {

// Runs Apple's Vision text recognizer for a still image.  The implementation
// lives in Objective-C++ so the rest of the application can remain portable
// C++/Qt code.
core::OcrResult recognizeWithMacVision(const QImage &image,
                                       const QString &language = QString(), bool wordBoxes = false);

} // namespace snipin::platform
