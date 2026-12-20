#pragma once

#include <QPoint>
#include <QWidget>

namespace snipaste::core
{
class WordbookRepository;
}

class QLabel;
class QEvent;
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
    void showPending(const QString &sourceText, const QString &sourceLanguage,
                     const QString &targetLanguage, const QPoint &screenPosition);
    void setTranslation(const QString &translatedText);
    void setTranslationError(const QString &error);
    void showTranslation(const QString &sourceText, const QString &translatedText,
                         const QString &sourceLanguage, const QString &targetLanguage,
                         const QPoint &screenPosition);

  signals:
    void translationRequested();
    void sourceTextEdited(const QString &sourceText);

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

  private:
    void openCard(bool fromHover);
    void hideCard();
    void saveEntry();
    void restartHideTimer();
    void reposition(const QPoint &screenPosition);
    core::WordbookRepository &m_repository;
    QPoint m_screenPosition;
    QString m_sourceText;
    QString m_translatedText;
    QString m_sourceLanguage;
    QString m_targetLanguage;
    QToolButton *m_bubble = nullptr;
    QWidget *m_card = nullptr;
    QTextEdit *m_original = nullptr;
    QTextEdit *m_result = nullptr;
    QLabel *m_status = nullptr;
    QToolButton *m_save = nullptr;
    QToolButton *m_close = nullptr;
    QTimer *m_hideTimer = nullptr;
    QTimer *m_editTimer = nullptr;
    bool m_updatingInput = false;
    bool m_translationRequested = false;
};

} // namespace snipaste::ui
