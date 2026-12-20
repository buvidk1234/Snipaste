#include "app/translation_controller.h"

#include "core/command/command_registry.h"
#include "core/config/config_store.h"
#include "core/translation/wordbook_repository.h"
#include "ui/translation/translation_popup.h"
#include "ui/wordbook/wordbook_dialog.h"

#include <QFileInfo>
#include <QFuture>
#include <QDir>
#include <QStandardPaths>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace snipaste::app
{

TranslationController::TranslationController(core::ConfigStore &config, core::CommandRegistry &commands,
                                             QObject *parent)
    : QObject(parent), m_config(config), m_commands(commands),
      m_selectionMonitor(this)
{
    const QString dataDirectory = QFileInfo(config.filePath()).absolutePath();
    m_wordbook = std::make_unique<core::WordbookRepository>(
        QDir(dataDirectory).filePath(QStringLiteral("translation.json")));
    m_wordbook->load();
    m_commands.registerCommand(
        {QStringLiteral("translation.wordbook"), QStringLiteral("单词本"), [this] { openWordbook(); }});
    connect(&m_selectionMonitor, &platform::SelectionMonitor::selectionCaptured, this,
            &TranslationController::handleSelection);
    connect(&m_selectionMonitor, &platform::SelectionMonitor::mousePressed, this,
            [this](const QPoint &screenPosition) {
                if (!m_popup || !m_popup->isVisible())
                    return;
                if (!m_popup->isPinned() && !m_popup->containsScreenPosition(screenPosition))
                    m_popup->hide();
            });
    connect(&m_translationWatcher, &QFutureWatcher<core::TranslationResult>::finished, this, [this] {
        if (m_translationWatcher.isCanceled())
        {
            if (m_translationQueued)
            {
                m_translationQueued = false;
                QTimer::singleShot(0, this, &TranslationController::startTranslation);
            }
            return;
        }
        const core::TranslationResult result = m_translationWatcher.result();
        if (!m_enabled)
            return;
        if (result.sourceText != m_pendingSource || result.sourceLanguage != m_pendingSourceLanguage ||
            result.targetLanguage != m_pendingTargetLanguage)
        {
            if (m_translationQueued)
            {
                m_translationQueued = false;
                QTimer::singleShot(0, this, &TranslationController::startTranslation);
            }
            return;
        }
        if (!m_popup)
            return;
        if (!result.success)
        {
            m_popup->setTranslationError(result.error);
            return;
        }
        m_popup->setTranslation(result.translatedText, result.pronunciations, result.definitions);
    });
}

TranslationController::~TranslationController() = default;

void TranslationController::applySettings()
{
    m_enabled = m_config.value(QStringLiteral("translation/enabled"), false).toBool();
    if (!m_enabled)
    {
        m_selectionMonitor.stop();
        if (m_popup)
            m_popup->hide();
        return;
    }
    if (!m_selectionMonitor.isActive())
        m_selectionMonitor.start();
}

void TranslationController::handleSelection(const QString &sourceText, const QPoint &screenPosition)
{
    if (!m_enabled || sourceText.trimmed().isEmpty())
        return;
    if (m_translationWatcher.isRunning())
        m_translationWatcher.cancel();
    m_translationQueued = false;
    m_pendingSource = sourceText;
    m_pendingPosition = screenPosition;
    const QString target = m_config
                               .value(QStringLiteral("translation/targetLanguage"),
                                      QStringLiteral("zh-Hans"))
                               .toString();
    const QString source = m_config.value(QStringLiteral("translation/sourceLanguage")).toString();
    m_pendingSourceLanguage = source;
    m_pendingTargetLanguage = target;
    if (!m_popup)
    {
        m_popup = std::make_unique<ui::TranslationPopup>(*m_wordbook);
        connect(m_popup.get(), &ui::TranslationPopup::translationRequested, this,
                &TranslationController::startTranslation);
        connect(m_popup.get(), &ui::TranslationPopup::sourceTextEdited, this, [this](const QString &text) {
            m_pendingSource = text;
            if (m_translationWatcher.isRunning())
                m_translationWatcher.cancel();
            m_translationQueued = false;
            startTranslation();
        });
        connect(m_popup.get(), &ui::TranslationPopup::languageChanged, this,
                [this](const QString &sourceLanguage, const QString &targetLanguage) {
                    m_pendingSourceLanguage = sourceLanguage;
                    m_pendingTargetLanguage = targetLanguage;
                    m_config.setValue(QStringLiteral("translation/sourceLanguage"), sourceLanguage);
                    m_config.setValue(QStringLiteral("translation/targetLanguage"), targetLanguage);
                    if (m_translationWatcher.isRunning())
                        m_translationWatcher.cancel();
                    m_translationQueued = false;
                    startTranslation();
                });
    }
    m_popup->showPending(sourceText, source, target, m_pendingPosition);
}

void TranslationController::startTranslation()
{
    if (!m_enabled || m_pendingSource.trimmed().isEmpty())
        return;
    if (m_translationWatcher.isRunning())
    {
        m_translationQueued = true;
        return;
    }
    m_translationQueued = false;
    const QString sourceText = m_pendingSource;
    const QString provider =
        m_config.value(QStringLiteral("translation/provider"), QStringLiteral("google")).toString();
    const QString target = m_config
                               .value(QStringLiteral("translation/targetLanguage"),
                                      QStringLiteral("zh-Hans"))
                               .toString();
    const QString source = m_config.value(QStringLiteral("translation/sourceLanguage")).toString();
    m_translationWatcher.setFuture(QtConcurrent::run(
        [sourceText, source, target, provider] {
            auto translationProvider = core::makeTranslationProvider(provider);
            return translationProvider->translate(sourceText, source, target);
        }));
}

void TranslationController::openWordbook()
{
    if (!m_wordbookDialog)
        m_wordbookDialog = std::make_unique<ui::WordbookDialog>(*m_wordbook);
    m_wordbookDialog->showNormal();
#ifdef Q_OS_WIN
    // CMake's run target can launch the tray process with SW_HIDE. Make sure
    // the modeless wordbook dialog becomes visible when opened from the tray.
    ShowWindow(reinterpret_cast<HWND>(m_wordbookDialog->winId()), SW_SHOWNORMAL);
#endif
    m_wordbookDialog->raise();
    m_wordbookDialog->activateWindow();
}

} // namespace snipaste::app
