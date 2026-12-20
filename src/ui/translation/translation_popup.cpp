#include "ui/translation/translation_popup.h"

#include "core/translation/wordbook_repository.h"

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QScreen>
#include <QSvgRenderer>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace snipaste::ui
{
namespace
{
QIcon starIcon(bool filled)
{
    const QByteArray svg = QByteArrayLiteral(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\" viewBox=\"0 0 24 24\" "
        "fill=\"") +
                           (filled ? QByteArrayLiteral("currentColor") : QByteArrayLiteral("none")) +
                           QByteArrayLiteral(
                               "\" stroke=\"currentColor\" stroke-width=\"2\" stroke-linecap=\"round\" "
                               "stroke-linejoin=\"round\"><path d=\"M11.525 2.295a.53.53 0 0 1 .95 0l2.31 "
                               "4.679a2.12 2.12 0 0 0 1.595 1.16l5.166.756a.53.53 0 0 1 .294.904l-3.736 "
                               "3.638a2.12 2.12 0 0 0-.611 1.878l.882 5.14a.53.53 0 0 1-.771.56l-4.618-"
                               "2.428a2.12 2.12 0 0 0-1.973 0L6.396 21.01a.53.53 0 0 1-.77-.56l.881-5.139a"
                               ".12 2.12 0 0 0-.611-1.879L2.16 9.795a.53.53 0 0 1 .294-.906l5.165-.755a2.12"
                               " 2.12 0 0 0 1.597-1.16z\"/></svg>");
    QSvgRenderer renderer(svg);
    QPixmap pixmap(20, 20);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    renderer.render(&painter);
    return QIcon(pixmap);
}

QIcon copyIcon()
{
    const QByteArray svg = QByteArrayLiteral(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\" viewBox=\"0 0 24 24\" "
        "fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\" stroke-linecap=\"round\" "
        "stroke-linejoin=\"round\"><rect width=\"14\" height=\"14\" x=\"8\" y=\"8\" rx=\"2\" ry=\"2\"/>"
        "<path d=\"M4 16c-1.1 0-2-.9-2-2V4c0-1.1.9-2 2-2h10c1.1 0 2 .9 2 2\"/></svg>");
    QSvgRenderer renderer(svg);
    QPixmap pixmap(20, 20);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    renderer.render(&painter);
    return QIcon(pixmap);
}
} // namespace

TranslationPopup::TranslationPopup(core::WordbookRepository &repository, QWidget *parent)
    : QWidget(parent), m_repository(repository)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);

    m_bubble = new QToolButton(this);
    m_bubble->setFixedSize(24, 24);
    m_bubble->setCursor(Qt::PointingHandCursor);
    m_bubble->setToolTip(QStringLiteral("打开翻译"));
    m_bubble->setStyleSheet(
        QStringLiteral("QToolButton { border: none; background: transparent; padding: 0; }"));
    QPixmap dot(24, 24);
    dot.fill(Qt::transparent);
    QPainter dotPainter(&dot);
    dotPainter.setRenderHint(QPainter::Antialiasing);
    dotPainter.setPen(Qt::NoPen);
    dotPainter.setBrush(QColor(QStringLiteral("#5e6ad2")));
    dotPainter.drawEllipse(QRectF(8, 8, 9, 9));
    m_bubble->setIcon(QIcon(dot));
    m_bubble->setIconSize(QSize(24, 24));
    m_bubble->installEventFilter(this);
    connect(m_bubble, &QToolButton::clicked, this, [this] { openCard(false); });

    m_card = new QFrame(this);
    m_card->setObjectName(QStringLiteral("translationCard"));
    m_card->setStyleSheet(QStringLiteral(
        "#translationCard { background: #ffffff; border: 1px solid #e1e5eb; border-radius: 10px; }"
        "QLabel#translationMeta { color: #737b86; font-size: 11px; }"
        "QLabel#translationResult { color: #39428d; background: #f1f2ff; border-radius: 6px; "
        "padding: 9px; font-size: 15px; }"
        "QToolButton { border: 1px solid #e1e5eb; border-radius: 6px; background: #ffffff; padding: 4px; }"
        "QToolButton:hover { background: #f4f5f7; border-color: #b9c2cf; }"));
    auto *cardLayout = new QVBoxLayout(m_card);
    cardLayout->setContentsMargins(14, 12, 14, 12);
    cardLayout->setSpacing(8);
    auto *header = new QHBoxLayout;
    auto *meta = new QLabel(m_card);
    meta->setObjectName(QStringLiteral("translationMeta"));
    meta->setText(QStringLiteral("翻译"));
    header->addWidget(meta);
    header->addStretch();
    m_status = new QLabel(m_card);
    m_status->setObjectName(QStringLiteral("translationMeta"));
    header->addWidget(m_status);
    cardLayout->addLayout(header);
    m_original = new QLabel(m_card);
    m_original->setWordWrap(true);
    m_original->setMaximumHeight(58);
    cardLayout->addWidget(m_original);
    m_result = new QLabel(m_card);
    m_result->setObjectName(QStringLiteral("translationResult"));
    m_result->setWordWrap(true);
    cardLayout->addWidget(m_result);
    auto *actions = new QHBoxLayout;
    actions->addStretch();
    auto *copy = new QToolButton(m_card);
    copy->setIcon(copyIcon());
    copy->setToolTip(QStringLiteral("复制译文"));
    copy->setAccessibleName(QStringLiteral("复制译文"));
    actions->addWidget(copy);
    m_save = new QToolButton(m_card);
    m_save->setIcon(starIcon(false));
    m_save->setToolTip(QStringLiteral("收藏到单词本"));
    m_save->setAccessibleName(QStringLiteral("收藏到单词本"));
    actions->addWidget(m_save);
    cardLayout->addLayout(actions);
    m_card->hide();
    m_card->installEventFilter(this);
    connect(copy, &QToolButton::clicked, this, [this] {
        QApplication::clipboard()->setText(m_translatedText);
        m_status->setText(QStringLiteral("已复制"));
    });
    connect(m_save, &QToolButton::clicked, this, &TranslationPopup::saveEntry);
    m_hideTimer = new QTimer(this);
    m_hideTimer->setSingleShot(true);
    connect(m_hideTimer, &QTimer::timeout, this, &TranslationPopup::hideCard);
}

void TranslationPopup::showTranslation(const QString &sourceText, const QString &translatedText,
                                       const QString &sourceLanguage, const QString &targetLanguage,
                                       const QPoint &screenPosition)
{
    showPending(sourceText, sourceLanguage, targetLanguage, screenPosition);
    if (!translatedText.isEmpty())
        setTranslation(translatedText);
}

void TranslationPopup::showPending(const QString &sourceText, const QString &sourceLanguage,
                                   const QString &targetLanguage, const QPoint &screenPosition)
{
    m_sourceText = sourceText;
    m_translatedText.clear();
    m_sourceLanguage = sourceLanguage;
    m_targetLanguage = targetLanguage;
    m_screenPosition = screenPosition;
    m_original->setText(sourceText);
    m_result->setText(QStringLiteral("翻译中…"));
    m_status->setText(sourceLanguage + QStringLiteral(" → ") + targetLanguage);
    m_translationRequested = false;
    m_save->setEnabled(false);
    m_save->setIcon(starIcon(false));
    m_save->setToolTip(QStringLiteral("收藏到单词本"));
    m_save->setAccessibleName(QStringLiteral("收藏到单词本"));
    m_card->hide();
    resize(24, 24);
    reposition(screenPosition);
    show();
    raise();
    restartHideTimer();
}

void TranslationPopup::setTranslation(const QString &translatedText)
{
    m_translatedText = translatedText;
    m_result->setText(translatedText);
    m_status->setText(m_sourceLanguage + QStringLiteral(" → ") + m_targetLanguage);
    m_save->setEnabled(!translatedText.trimmed().isEmpty());
    restartHideTimer();
}

void TranslationPopup::setTranslationError(const QString &error)
{
    m_translatedText.clear();
    m_result->setText(QStringLiteral("翻译失败"));
    m_status->setText(error);
    m_save->setEnabled(false);
    restartHideTimer();
}

void TranslationPopup::openCard(bool fromHover)
{
    if (fromHover && !m_translationRequested && m_translatedText.isEmpty())
    {
        m_translationRequested = true;
        emit translationRequested();
    }
    m_card->show();
    resize(360, 190);
    m_card->move(28, 0);
    reposition(m_screenPosition);
    raise();
    restartHideTimer();
}

void TranslationPopup::hideCard()
{
    hide();
    m_card->hide();
}

void TranslationPopup::saveEntry()
{
    core::WordbookEntry entry;
    entry.sourceText = m_sourceText;
    entry.translatedText = m_translatedText;
    entry.sourceLanguage = m_sourceLanguage;
    entry.targetLanguage = m_targetLanguage;
    m_repository.upsert(entry);
    m_save->setIcon(starIcon(true));
    m_save->setToolTip(QStringLiteral("已收藏到单词本"));
    m_save->setAccessibleName(QStringLiteral("已收藏到单词本"));
    m_status->setText(QStringLiteral("已保存到单词本"));
    restartHideTimer();
}

void TranslationPopup::restartHideTimer()
{
    m_hideTimer->start(5000);
}

void TranslationPopup::reposition(const QPoint &screenPosition)
{
    QPoint target = screenPosition + QPoint(2, 2);
    QScreen *screen = QGuiApplication::screenAt(screenPosition);
    if (screen)
    {
        const QRect available = screen->availableGeometry();
        target.setX(qMin(target.x(), available.right() - width() - 8));
        target.setY(qMin(target.y(), available.bottom() - height() - 8));
        target.setX(qMax(target.x(), available.left() + 8));
        target.setY(qMax(target.y(), available.top() + 8));
    }
    move(target);
}

bool TranslationPopup::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_bubble && event->type() == QEvent::Enter)
    {
        QTimer::singleShot(150, this, [this] {
            if (m_bubble->underMouse())
                openCard(true);
        });
        return false;
    }
    if ((watched == m_bubble || watched == m_card) &&
        (event->type() == QEvent::Enter || event->type() == QEvent::MouseMove))
        restartHideTimer();
    return QWidget::eventFilter(watched, event);
}

} // namespace snipaste::ui
