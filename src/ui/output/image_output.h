#pragma once

#include "core/config/config_store.h"
#include <QImage>
#include <QString>

namespace snipaste::ui {

enum class OutputResult { Success, Cancelled, Failed };

OutputResult saveCaptureImage(const QImage &image, QString &path, int quality,
                              const QString &fallbackExtension = {});
QImage addDropShadow(const QImage &source);
QImage removeRedundantAlpha(const QImage &source, bool enabled);
QImage addSoftwareMetadata(const QImage &source, bool enabled);
bool printImage(const QImage &image);
QString outputFilePath(const QString &value, const snipaste::core::ConfigStore &config);

} // namespace snipaste::ui
