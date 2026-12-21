#pragma once

#include "core/ai/ai_client.h"
#include "core/translation/translation_provider.h"
#include "platform/windows/selection_monitor.h"
#include <QCache>
#include <QImage>
#include <QPointer>
#include <stop_token>
#include <QObject>
#include <memory>

namespace snipaste::core
{
class CommandRegistry;
class ConfigStore;
class WordbookRepository;
}

namespace snipaste::ui
{
class SnipOverlay;
class TranslationPopup;
class WordbookDialog;
}

namespace snipaste::app
{

class TranslationController final : public QObject
{
    Q_OBJECT

  public:
    TranslationController(core::ConfigStore &config, core::CommandRegistry &commands,
                          QObject *parent = nullptr);
    ~TranslationController() override;

    void applySettings();
    void translateScreenshot(ui::SnipOverlay *overlay, const QImage &image);
    bool enabled() const { return m_enabled; }

  private:
    void ensureWordbook();
    void bindPopup(ui::TranslationPopup *popup);
    void cancel();
    core::AiSettings aiSettings(bool image) const;
    void explain(const QString &text, const QString &translation, bool fromWordbook);
    void handleSelection(const QString &sourceText, const QPoint &screenPosition, bool hover,
                         platform::SelectionTarget target);
    void startTranslation(const QString &text, const QString &source, const QString &target,
                          const QString &provider);
    void translateText(const QString &text, const QString &source, const QString &direction,
                       const QString &provider);
    void requestAi(const QString &text, const QString &source, const QString &direction,
                   const QString &cacheKey);
    void openWordbook();
    core::ConfigStore &m_config;
    core::CommandRegistry &m_commands;
    platform::SelectionMonitor m_selectionMonitor;
    platform::SelectionTarget m_selectionTarget;
    std::unique_ptr<core::WordbookRepository> m_wordbook;
    std::unique_ptr<ui::TranslationPopup> m_selectionPopup;
    QPointer<ui::TranslationPopup> m_popup;
    std::unique_ptr<core::AiClient> m_ai;
    QImage m_image;
    std::stop_source m_stop;
    std::unique_ptr<ui::WordbookDialog> m_wordbookDialog;
    std::unique_ptr<core::AiClient> m_wordbookAi;
    QCache<QString, core::TranslationResult> m_cache{64};
    quint64 m_request = 0;
    struct Settings {
        bool selection = false;
        bool hover = false;
        QString provider;
        QString source;
        QString target;
        core::AiSettings textAi;
        core::AiSettings imageAi;
    } m_settings;
    bool m_enabled = false;
    bool m_imageRequest = false;
};

} // namespace snipaste::app
