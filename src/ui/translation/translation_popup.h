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

namespace snipaste::ui
{

class TranslationPopup final : public QWidget
{
    Q_OBJECT

  public:
    explicit TranslationPopup(core::WordbookRepository &repository, QWidget *parent = nullptr);
    void showTranslation(const QString &sourceText, const QString &translatedText,
                         const QString &sourceLanguage, const QString &targetLanguage,
                         const QPoint &screenPosition);

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

  private:
    void openCard();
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
    QLabel *m_original = nullptr;
    QLabel *m_result = nullptr;
    QLabel *m_status = nullptr;
    QToolButton *m_save = nullptr;
    QTimer *m_hideTimer = nullptr;
};

} // namespace snipaste::ui
