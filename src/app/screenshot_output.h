#pragma once
#include "ui/output/image_output.h"
#include <QImage>
#include <QMap>
#include "core/annotation/annotation_document.h"
#include <QObject>
namespace snipaste::core
{
class ConfigStore;
}
namespace snipaste::ui
{
class PasteManager;
}
namespace snipaste::app
{
class ScreenshotOutput final : public QObject
{
  public:
    ScreenshotOutput(core::ConfigStore &config, ui::PasteManager &pastes, QObject *parent = nullptr);
    void autoSave(const QImage &image);
    using Results = QMap<QString, ui::OutputResult>;
    Results execute(const QImage &image, const QString &spec);
    void showPaste(const QImage &image, const QImage &source = {}, const core::AnnotationDocument &annotations = {});

  private:
    int imageQuality() const;
    static bool saveImage(const QImage &image, const QString &path, int quality);
    core::ConfigStore &m_config;
    ui::PasteManager &m_pastes;
};
} // namespace snipaste::app
