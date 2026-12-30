#pragma once

#include "core/config/config_store.h"
#include <QImage>
#include <QString>

namespace snipin::ui {

enum class OutputResult { Success, Cancelled, Failed };

#ifdef Q_OS_MACOS
bool saveGeneratedImage(const QImage &image, QString &path, int quality);
#endif

OutputResult saveCaptureImage(const QImage &image, QString &path, int quality,
                              const QString &fallbackExtension = {});
QImage addDropShadow(const QImage &source);
QImage removeRedundantAlpha(const QImage &source, bool enabled);
QImage addSoftwareMetadata(const QImage &source, bool enabled);
bool printImage(const QImage &image);
QString outputFilePath(const QString &value, const snipin::core::ConfigStore &config);

} // namespace snipin::ui
