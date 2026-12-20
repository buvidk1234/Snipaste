#pragma once

#include "core/translation/translation_provider.h"

#include <QPoint>
#include <QWidget>

namespace snipaste::core
{
class WordbookRepository;
}

class QLabel;
class QEvent;
class QHideEvent;
class QMenu;
class QAction;
class QResizeEvent;
class QSizeGrip;
class QToolButton;
class QTimer;
class QTextEdit;

namespace snipaste::ui
{

class TranslationPopup final : public QWidget
{
    Q_OBJECT

  public:
    explicit TranslationPopup(core::WordbookRepository &repository, QWidget *parent = nullptr);
    ~TranslationPopup() override;
    bool containsScreenPosition(const QPoint &screenPosition) const;
    bool isPinned() const { return m_pinned; }
    void showPending(const QString &sourceText, const QString &sourceLanguage,
                     const QString &targetLanguage, const QPoint &screenPosition);
    void setTranslation(const QString &translatedText,
                        const QList<core::TranslationPronunciation> &pronunciations = {},
                        const QList<core::TranslationDefinition> &definitions = {});
    void setTranslationError(const QString &error);
    void showTranslation(const QString &sourceText, const QString &translatedText,
                         const QString &sourceLanguage, const QString &targetLanguage,
                         const QPoint &screenPosition);

  signals:
    void translationRequested();
    void sourceTextEdited(const QString &sourceText);
    void languageChanged(const QString &sourceLanguage, const QString &targetLanguage);

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

  private:
    void openCard(bool fromHover);
    void hideCard();
    void saveEntry();
    void updatePronunciations(const QList<core::TranslationPronunciation> &pronunciations);
    void updateDefinitions(const QList<core::TranslationDefinition> &definitions);
    void updateLanguageMenu();
    void setDictionaryMode(bool enabled);
    void fitCardToContent();
    void reposition(const QPoint &screenPosition);
    core::WordbookRepository &m_repository;
    QPoint m_screenPosition;
    QString m_sourceText;
    QString m_translatedText;
    QString m_sourceLanguage;
    QString m_targetLanguage;
    QToolButton *m_bubble = nullptr;
    QWidget *m_card = nullptr;
    QWidget *m_header = nullptr;
    QSizeGrip *m_resizeHandle = nullptr;
    QTextEdit *m_original = nullptr;
    QTextEdit *m_result = nullptr;
    QWidget *m_pronunciationPanel = nullptr;
    QWidget *m_pronunciationContent = nullptr;
    QLabel *m_definitionPanel = nullptr;
    QLabel *m_status = nullptr;
    QToolButton *m_sourceLanguageButton = nullptr;
    QToolButton *m_targetLanguageButton = nullptr;
    QToolButton *m_save = nullptr;
    QToolButton *m_translationSave = nullptr;
    QToolButton *m_pin = nullptr;
    QToolButton *m_close = nullptr;
    QToolButton *m_speak = nullptr;
    QToolButton *m_copy = nullptr;
    QMenu *m_sourceLanguageMenu = nullptr;
    QMenu *m_targetLanguageMenu = nullptr;
    QList<QAction *> m_sourceLanguageActions;
    QList<QAction *> m_targetLanguageActions;
    QTimer *m_editTimer = nullptr;
    bool m_updatingInput = false;
    bool m_translationRequested = false;
    bool m_dictionaryMode = false;
    bool m_pinned = false;
    bool m_dragging = false;
    bool m_programmaticResize = false;
    bool m_repositioning = false;
    bool m_userResized = false;
    QPoint m_dragStart;
    QPoint m_dragWindowStart;
};

} // namespace snipaste::ui
