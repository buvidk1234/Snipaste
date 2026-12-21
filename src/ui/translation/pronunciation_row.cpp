#include "ui/translation/pronunciation_row.h"

#include "platform/speech.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QResizeEvent>
#include <QSvgRenderer>
#include <QToolButton>

namespace snipaste::ui
{
namespace
{
QIcon speakIcon()
{
    const QByteArray svg = QByteArrayLiteral(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\" viewBox=\"0 0 24 24\" "
        "fill=\"none\" stroke=\"#8a9099\" stroke-width=\"2\" stroke-linecap=\"round\" "
        "stroke-linejoin=\"round\"><path d=\"M11 5 6 9H2v6h4l5 4V5z\"/>"
        "<path d=\"M19.07 4.93a10 10 0 0 1 0 14.14M15.54 8.46a5 5 0 0 1 0 7.07\"/></svg>");
    QSvgRenderer renderer(svg);
    QPixmap pixmap(20, 20);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    renderer.render(&painter);
    return QIcon(pixmap);
}
} // namespace

QToolButton *createSpeakButton(QWidget *parent, const QString &dialect)
{
    auto *button = new QToolButton(parent);
    button->setIcon(speakIcon());
    button->setIconSize(QSize(17, 17));
    button->setFixedSize(24, 24);
    button->setToolTip(dialect.isEmpty() ? QStringLiteral("朗读原文") : QStringLiteral("朗读%1发音").arg(dialect));
    button->setAccessibleName(button->toolTip());
    button->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; border: none; padding: 0; border-radius: 5px; }"
        "QToolButton:hover { background: #eef2f8; }"));
    return button;
}

PronunciationRow::PronunciationRow(QWidget *parent) : QWidget(parent), m_row(new QHBoxLayout(this))
{
    m_row->setContentsMargins(0, 0, 0, 0);
    m_row->setAlignment(Qt::AlignLeft);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    setStyleSheet(QStringLiteral("QLabel { color: #697589; font-size: 13px; }"));
}

void PronunciationRow::setPronunciations(const QString &source,
                                         const QList<core::TranslationPronunciation> &pronunciations)
{
    while (auto *item = m_row->takeAt(0))
    {
        delete item->widget();
        delete item;
    }
    for (const auto &pronunciation : pronunciations.mid(0, 2))
    {
        auto *item = new QWidget(this);
        auto *itemLayout = new QHBoxLayout(item);
        itemLayout->setContentsMargins(0, 0, 0, 0);
        itemLayout->setSpacing(4);
        // Keep Chinese out of the IPA font to avoid loading a large fallback font set.
        auto *dialect = new QLabel(pronunciation.dialect, item);
        dialect->setTextFormat(Qt::PlainText);
        itemLayout->addWidget(dialect);
        auto *label = new QLabel(pronunciation.text, item);
        label->setFont(QFont("Segoe UI"));
        label->setObjectName(QStringLiteral("translationPronunciation"));
        label->setTextFormat(Qt::PlainText);
        itemLayout->addWidget(label);
        auto *speak = createSpeakButton(item, pronunciation.dialect);
        speak->setObjectName(QStringLiteral("pronunciationSpeak"));
        connect(speak, &QToolButton::clicked, speak, [source, dialect = pronunciation.dialect] {
            platform::speakText(source, dialect);
        });
        itemLayout->addWidget(speak);
        m_row->addWidget(item, 0, Qt::AlignLeft);
        item->show();
    }
    setVisible(!pronunciations.isEmpty());
}

void PronunciationRow::fitToWidth(int available)
{
    if (m_row->count() == 2)
    {
        constexpr int gap = 14;
        const int required = m_row->itemAt(0)->widget()->sizeHint().width() + gap +
                             m_row->itemAt(1)->widget()->sizeHint().width();
        const bool wrap = required > available;
        m_row->setDirection(wrap ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
        m_row->setSpacing(wrap ? 2 : gap);
    }
    const int wanted = m_row->sizeHint().height() + 2;
    if (minimumHeight() != wanted)
    {
        setFixedHeight(wanted);
        emit heightChanged();
    }
}

void PronunciationRow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (event->size().width() != event->oldSize().width())
        fitToWidth(event->size().width());
}

} // namespace snipaste::ui
