#pragma once

#include "core/translation/wordbook_repository.h"

#include <QPoint>
#include <QWidget>


class QLabel;
class QEvent;
class QHideEvent;
class QHBoxLayout;
class QMenu;
class QAction;
class QResizeEvent;
class QSizeGrip;
class QToolButton;
class QTimer;
class QTextEdit;

namespace snipaste::ui
{

class PronunciationRow;
class TranslationBubble;
struct BubbleOptions;

class TranslationPopup final : public QWidget
{
    Q_OBJECT

  public:
    explicit TranslationPopup(core::WordbookRepository &repository, QWidget *parent = nullptr);
    ~TranslationPopup() override;
    bool containsScreenPosition(const QPoint &screenPosition) const;
    bool isPinned() const { return m_pinned; }
    bool cardVisible() const { return m_card && m_card->isVisible(); }
    void showPending(const QString &sourceText, const QString &sourceLanguage,
                     const QString &targetLanguage, const QPoint &screenPosition);
    void setTranslation(const QString &translatedText,
                        const QList<core::TranslationPronunciation> &pronunciations = {},
                        const QList<core::TranslationDefinition> &definitions = {});
    void setProvider(const QString &provider);
    void setBubbleOptions(const BubbleOptions &options);
    void showScreenshot(const QRect &selection);
    void setSourceText(const QString &text);
    void setExplanation(const QString &text, bool failed = false);
    void setTranslationError(const QString &error);
    void showTranslation(const QString &sourceText, const QString &translatedText,
                         const QString &sourceLanguage, const QString &targetLanguage,
                         const QPoint &screenPosition);

  signals:
    void translationRequested(const QString &text, const QString &source, const QString &target,
                              const QString &provider);
    void explanationRequested(const QString &text, const QString &translation);
    void dismissed();
    void sourceEdited();
    void invalidated();
    void languageChanged(const QString &sourceLanguage, const QString &targetLanguage);

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

  private:
    void createCard();
    void prepareCard();
    void openCard();
    void request();
    void resetResult();
    void updateFavorite();
    core::WordbookEntry entry() const;
    void hideCard();
    void saveEntry();
    void updateDefinitions(const QList<core::TranslationDefinition> &definitions);
    void updateLanguageMenu();
    void fitCardToContent();
    void reposition(const QPoint &screenPosition);
    core::WordbookRepository &m_repository;
    QPoint m_screenPosition;
    QString m_sourceText;
    QString m_translatedText;
    QString m_sourceLanguage;
    QString m_targetLanguage;
    TranslationBubble *m_bubble = nullptr;
    QWidget *m_card = nullptr;
    QWidget *m_header = nullptr;
    QSizeGrip *m_resizeHandle = nullptr;
    QHBoxLayout *m_sourceRow = nullptr;
    QHBoxLayout *m_actions = nullptr;
    QTextEdit *m_original = nullptr;
    QTextEdit *m_result = nullptr;
    PronunciationRow *m_pronunciationPanel = nullptr;
    QTextEdit *m_definitionPanel = nullptr;
    QLabel *m_status = nullptr;
    QToolButton *m_sourceLanguageButton = nullptr;
    QToolButton *m_targetLanguageButton = nullptr;
    QToolButton *m_save = nullptr;
    QToolButton *m_retry = nullptr;
    QString m_providerId = core::defaultTranslationProvider;
    QToolButton *m_provider = nullptr;
    QToolButton *m_explain = nullptr;
    QTextEdit *m_explanation = nullptr;
    bool m_explanationFailed = false;
    bool m_fromImage = false;
    bool m_pendingSelection = false;
    QList<core::TranslationPronunciation> m_pronunciations;
    QList<core::TranslationDefinition> m_definitions;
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
    bool m_pinned = false;
    bool m_dragging = false;
    bool m_programmaticResize = false;
    bool m_repositioning = false;
    bool m_userResized = false;
    QPoint m_dragStart;
    QPoint m_dragWindowStart;
};

} // namespace snipaste::ui
