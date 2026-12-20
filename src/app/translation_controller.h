#pragma once

#include "core/translation/translation_provider.h"
#include "platform/windows/selection_monitor.h"
#include <QFutureWatcher>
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
    bool enabled() const { return m_enabled; }

  private:
    void handleSelection(const QString &sourceText, const QPoint &screenPosition);
    void startTranslation();
    void openWordbook();
    core::ConfigStore &m_config;
    core::CommandRegistry &m_commands;
    platform::SelectionMonitor m_selectionMonitor;
    std::unique_ptr<core::WordbookRepository> m_wordbook;
    std::unique_ptr<core::TranslationProvider> m_provider;
    std::unique_ptr<ui::TranslationPopup> m_popup;
    std::unique_ptr<ui::WordbookDialog> m_wordbookDialog;
    QFutureWatcher<core::TranslationResult> m_translationWatcher;
    QPoint m_pendingPosition;
    QString m_pendingSource;
    QString m_pendingSourceLanguage;
    QString m_pendingTargetLanguage;
    bool m_enabled = false;
    bool m_translationQueued = false;
};

} // namespace snipaste::app
