#include "ui/translation/translation_popup.h"

#include "core/translation/wordbook_repository.h"
#include "platform/speech.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QEvent>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QResizeEvent>
#include <QSizeGrip>
#include <QSvgRenderer>
#include <QTimer>
#include <QToolButton>
#include <QTextEdit>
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
                           (filled ? QByteArrayLiteral("#ff4d4f") : QByteArrayLiteral("none")) +
                           QByteArrayLiteral(
                               "\" stroke=\"#ff4d4f\" stroke-width=\"2\" stroke-linecap=\"round\" "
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

QIcon closeIcon()
{
    const QByteArray svg = QByteArrayLiteral(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"18\" height=\"18\" viewBox=\"0 0 24 24\" "
        "fill=\"none\" stroke=\"#9aa0a6\" stroke-width=\"2\" stroke-linecap=\"round\" "
        "stroke-linejoin=\"round\"><path d=\"M6 6l12 12M18 6L6 18\"/></svg>");
    QSvgRenderer renderer(svg);
    QPixmap pixmap(18, 18);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    renderer.render(&painter);
    return QIcon(pixmap);
}

QIcon pinIcon(bool active)
{
    const QByteArray color = active ? QByteArrayLiteral("#ff4d4f") : QByteArrayLiteral("#9aa0a6");
    const QByteArray fill = active ? color : QByteArrayLiteral("none");
    const QByteArray svg = QByteArrayLiteral(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"18\" height=\"18\" viewBox=\"0 0 24 24\" "
        "fill=\"") +
                           fill + QByteArrayLiteral("\" stroke=\"") + color +
                           QByteArrayLiteral(
                               "\" stroke-width=\"1.8\" stroke-linecap=\"round\" stroke-linejoin=\"round\">"
                               "<path d=\"M8 3h8l-1 5 3 3v2H6v-2l3-3-1-5z\"/><path d=\"M12 13v8\"/>"
                               "</svg>");
    QSvgRenderer renderer(svg);
    QPixmap pixmap(18, 18);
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

QString languageLabel(const QString &language)
{
    if (language.isEmpty())
        return QStringLiteral("自动检测");
    if (language == QStringLiteral("zh-Hans") || language == QStringLiteral("zh-CN"))
        return QStringLiteral("简体中文");
    if (language == QStringLiteral("zh-Hant") || language == QStringLiteral("zh-TW"))
        return QStringLiteral("繁體中文");
    if (language == QStringLiteral("en"))
        return QStringLiteral("English");
    if (language == QStringLiteral("ja"))
        return QStringLiteral("日本語");
    if (language == QStringLiteral("ko"))
        return QStringLiteral("한국어");
    if (language == QStringLiteral("fr"))
        return QStringLiteral("Français");
    if (language == QStringLiteral("de"))
        return QStringLiteral("Deutsch");
    if (language == QStringLiteral("es"))
        return QStringLiteral("Español");
    return language;
}
} // namespace

TranslationPopup::TranslationPopup(core::WordbookRepository &repository, QWidget *parent)
    : QWidget(parent), m_repository(repository)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);

    m_bubble = new QToolButton(nullptr);
    m_bubble->setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                             Qt::NoDropShadowWindowHint);
    m_bubble->setWindowFlag(Qt::WindowDoesNotAcceptFocus, true);
    m_bubble->setAttribute(Qt::WA_ShowWithoutActivating);
    m_bubble->setAttribute(Qt::WA_TranslucentBackground);
    m_bubble->setFocusPolicy(Qt::NoFocus);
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
    dotPainter.setBrush(QColor(QStringLiteral("#ff4d4f")));
    dotPainter.drawEllipse(QRectF(8, 8, 9, 9));
    m_bubble->setIcon(QIcon(dot));
    m_bubble->setIconSize(QSize(24, 24));
    m_bubble->installEventFilter(this);
    connect(m_bubble, &QToolButton::clicked, this, [this] { openCard(false); });

    m_card = new QFrame(this);
    m_card->setObjectName(QStringLiteral("translationCard"));
    m_card->setStyleSheet(QStringLiteral(
        "#translationCard { background: #ffffff; border: 1px solid #f0d7d6; border-radius: 14px; }"
        "QLabel#translationMeta { color: #8a9099; font-size: 11px; }"
        "QToolButton#translationLanguage { color: #697586; background: #f8fafc; "
        "border: 1px solid #e4e8ee; border-radius: 6px; padding: 4px 22px 4px 8px; font-size: 11px; }"
        "QToolButton#translationLanguage:hover { color: #202124; background: #ffffff; border-color: #b7c0cc; }"
        "QToolButton#translationLanguage::menu-indicator { subcontrol-origin: padding; "
        "subcontrol-position: right center; right: 6px; }"
        "QLabel#translationLanguageArrow { color: #8a9099; font-size: 14px; }"
        "QLabel#translationPronunciation { color: #8a9099; font-size: 12px; }"
        "QToolButton#pronunciationSpeak { border: none; padding: 0; background: transparent; }"
        "QToolButton#pronunciationSpeak:hover { background: #fff1f0; border-radius: 4px; }"
        "QLabel#translationDefinitions { color: #4b5563; font-size: 13px; }"
        "QTextEdit#translationOriginal { color: #202124; background: #ffffff; border: none; "
        "border-bottom: 1px solid #e4e8ee; padding: 0; font-size: 18px; font-weight: 500; "
        "selection-background-color: #ffd6d4; }"
        "QTextEdit#translationResult { color: #202124; background: #f6f8fc; border: 1px solid #e4e9f0; "
        "border-radius: 8px; padding: 8px; font-size: 16px; font-weight: 500; "
        "selection-background-color: #dce8ff; }"
        "QToolButton { border: 1px solid #eceff2; border-radius: 7px; background: #ffffff; padding: 5px; }"
        "QToolButton:hover { background: #fff1f0; border-color: #ffb8b6; }"
        "QToolButton:disabled { background: #ffffff; border-color: #f1f2f3; }"
        "QToolButton#translationPin { border: none; padding: 2px; }"
        "QToolButton#translationPin:hover { background: #fff1f0; }"
        "QToolButton#translationClose { border: none; padding: 2px; }"
        "QToolButton#translationClose:hover { background: #fff1f0; }"));
    auto *cardLayout = new QVBoxLayout(m_card);
    cardLayout->setContentsMargins(12, 8, 12, 8);
    cardLayout->setSpacing(4);
    m_header = new QWidget(m_card);
    auto *header = new QHBoxLayout(m_header);
    header->setContentsMargins(0, 0, 0, 0);
    auto *meta = new QLabel(m_card);
    meta->setObjectName(QStringLiteral("translationMeta"));
    meta->setText(QStringLiteral("翻译结果"));
    header->addWidget(meta);
    header->addStretch();
    m_sourceLanguageButton = new QToolButton(m_card);
    m_sourceLanguageButton->setObjectName(QStringLiteral("translationLanguage"));
    m_sourceLanguageButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_sourceLanguageButton->setPopupMode(QToolButton::InstantPopup);
    m_sourceLanguageButton->setToolTip(QStringLiteral("选择输入语言"));
    m_sourceLanguageButton->setAccessibleName(QStringLiteral("输入语言"));
    m_sourceLanguageButton->setFixedHeight(32);
    m_sourceLanguageMenu = new QMenu(m_sourceLanguageButton);
    m_targetLanguageButton = new QToolButton(m_card);
    m_targetLanguageButton->setObjectName(QStringLiteral("translationLanguage"));
    m_targetLanguageButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_targetLanguageButton->setPopupMode(QToolButton::InstantPopup);
    m_targetLanguageButton->setToolTip(QStringLiteral("选择输出语言"));
    m_targetLanguageButton->setAccessibleName(QStringLiteral("输出语言"));
    m_targetLanguageButton->setFixedHeight(32);
    m_targetLanguageMenu = new QMenu(m_targetLanguageButton);
    const QList<QPair<QString, QString>> sourceLanguages = {
        {QStringLiteral("自动检测"), QString()}, {QStringLiteral("简体中文"), QStringLiteral("zh-Hans")},
        {QStringLiteral("繁體中文"), QStringLiteral("zh-Hant")}, {QStringLiteral("English"), QStringLiteral("en")},
        {QStringLiteral("日本語"), QStringLiteral("ja")}, {QStringLiteral("한국어"), QStringLiteral("ko")},
        {QStringLiteral("Français"), QStringLiteral("fr")}, {QStringLiteral("Deutsch"), QStringLiteral("de")},
        {QStringLiteral("Español"), QStringLiteral("es")}};
    const auto addLanguageActions = [this](QMenu *menu, const QList<QPair<QString, QString>> &languages,
                                           QList<QAction *> *actions) {
        for (const auto &language : languages)
        {
            auto *action = menu->addAction(language.first);
            action->setCheckable(true);
            action->setData(language.second);
            actions->append(action);
            connect(action, &QAction::triggered, this, [this, action] {
                const bool source = m_sourceLanguageActions.contains(action);
                if (source)
                    m_sourceLanguage = action->data().toString();
                else
                    m_targetLanguage = action->data().toString();
                m_translatedText.clear();
                m_result->setPlainText(QStringLiteral("翻译中…"));
                m_result->show();
                setDictionaryMode(false);
                m_save->setEnabled(false);
                m_translationSave->setEnabled(false);
                updatePronunciations({});
                updateDefinitions({});
                if (m_card->isVisible())
                    fitCardToContent();
                m_status->clear();
                m_status->hide();
                updateLanguageMenu();
                emit languageChanged(m_sourceLanguage, m_targetLanguage);
            });
        }
    };
    addLanguageActions(m_sourceLanguageMenu, sourceLanguages, &m_sourceLanguageActions);
    addLanguageActions(m_targetLanguageMenu, sourceLanguages.mid(1), &m_targetLanguageActions);
    m_sourceLanguageButton->setMenu(m_sourceLanguageMenu);
    m_targetLanguageButton->setMenu(m_targetLanguageMenu);
    header->addWidget(m_sourceLanguageButton);
    auto *languageArrow = new QLabel(QStringLiteral("→"), m_card);
    languageArrow->setObjectName(QStringLiteral("translationLanguageArrow"));
    languageArrow->setAlignment(Qt::AlignCenter);
    languageArrow->setFixedWidth(24);
    header->addWidget(languageArrow, 0, Qt::AlignVCenter);
    header->addWidget(m_targetLanguageButton);
    m_status = new QLabel(m_card);
    m_status->setObjectName(QStringLiteral("translationMeta"));
    m_status->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_status->hide();
    header->addWidget(m_status);
    m_pin = new QToolButton(m_card);
    m_pin->setObjectName(QStringLiteral("translationPin"));
    m_pin->setCheckable(true);
    m_pin->setIcon(pinIcon(false));
    m_pin->setIconSize(QSize(18, 18));
    m_pin->setToolTip(QStringLiteral("固定翻译卡片"));
    m_pin->setAccessibleName(QStringLiteral("固定翻译卡片"));
    header->addWidget(m_pin);
    m_close = new QToolButton(m_card);
    m_close->setObjectName(QStringLiteral("translationClose"));
    m_close->setIcon(closeIcon());
    m_close->setIconSize(QSize(18, 18));
    m_close->setToolTip(QStringLiteral("关闭翻译卡片"));
    m_close->setAccessibleName(QStringLiteral("关闭翻译卡片"));
    header->addWidget(m_close);
    cardLayout->addWidget(m_header);
    m_header->installEventFilter(this);
    m_header->setCursor(Qt::SizeAllCursor);
    m_original = new QTextEdit(m_card);
    m_original->setObjectName(QStringLiteral("translationOriginal"));
    m_original->setAcceptRichText(false);
    m_original->setTabChangesFocus(true);
    m_original->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_original->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_original->setFixedHeight(34);
    m_original->setLineWrapMode(QTextEdit::NoWrap);
    m_original->installEventFilter(this);
    cardLayout->addWidget(m_original);
    m_pronunciationPanel = new QWidget(m_card);
    auto *pronunciationLayout = new QHBoxLayout(m_pronunciationPanel);
    pronunciationLayout->setContentsMargins(0, 0, 0, 0);
    pronunciationLayout->setSpacing(6);
    m_pronunciationContent = new QWidget(m_pronunciationPanel);
    auto *pronunciationContentLayout = new QHBoxLayout(m_pronunciationContent);
    pronunciationContentLayout->setContentsMargins(0, 0, 0, 0);
    pronunciationContentLayout->setSpacing(10);
    pronunciationLayout->addWidget(m_pronunciationContent);
    pronunciationLayout->addStretch();
    cardLayout->addWidget(m_pronunciationPanel);
    m_definitionPanel = new QLabel(m_card);
    m_definitionPanel->setObjectName(QStringLiteral("translationDefinitions"));
    m_definitionPanel->setTextFormat(Qt::PlainText);
    m_definitionPanel->setWordWrap(true);
    m_definitionPanel->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    m_definitionPanel->installEventFilter(this);
    m_definitionPanel->hide();
    cardLayout->addWidget(m_definitionPanel);
    m_result = new QTextEdit(m_card);
    m_result->setObjectName(QStringLiteral("translationResult"));
    m_result->setReadOnly(true);
    m_result->setAcceptRichText(false);
    m_result->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    m_result->setCursorWidth(0);
    m_result->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_result->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_result->setMinimumHeight(50);
    m_result->setMaximumHeight(110);
    m_result->installEventFilter(this);
    cardLayout->addWidget(m_result);
    m_save = new QToolButton(m_pronunciationPanel);
    m_save->setIcon(starIcon(false));
    m_save->setToolTip(QStringLiteral("收藏到单词本"));
    m_save->setAccessibleName(QStringLiteral("收藏到单词本"));
    pronunciationLayout->addWidget(m_save);
    auto *actions = new QHBoxLayout;
    actions->addStretch();
    m_translationSave = new QToolButton(m_card);
    m_translationSave->setIcon(starIcon(false));
    m_translationSave->setToolTip(QStringLiteral("收藏到单词本"));
    m_translationSave->setAccessibleName(QStringLiteral("收藏到单词本"));
    actions->addWidget(m_translationSave);
    m_speak = new QToolButton(m_card);
    m_speak->setIcon(speakIcon());
    m_speak->setToolTip(QStringLiteral("朗读原文"));
    m_speak->setAccessibleName(QStringLiteral("朗读原文"));
    actions->addWidget(m_speak);
    m_copy = new QToolButton(m_card);
    m_copy->setIcon(copyIcon());
    m_copy->setToolTip(QStringLiteral("复制译文"));
    m_copy->setAccessibleName(QStringLiteral("复制译文"));
    actions->addWidget(m_copy);
    cardLayout->addLayout(actions);
    m_card->hide();
    m_card->installEventFilter(this);
    m_resizeHandle = new QSizeGrip(this);
    m_resizeHandle->setFixedSize(18, 18);
    m_resizeHandle->setCursor(Qt::SizeFDiagCursor);
    m_resizeHandle->hide();
    connect(m_close, &QToolButton::clicked, this, &TranslationPopup::hideCard);
    connect(m_pin, &QToolButton::toggled, this, [this](bool pinned) {
        m_pinned = pinned;
        m_pin->setIcon(pinIcon(pinned));
        m_pin->setToolTip(pinned ? QStringLiteral("取消固定翻译卡片") : QStringLiteral("固定翻译卡片"));
        m_pin->setAccessibleName(m_pin->toolTip());
    });
    connect(m_speak, &QToolButton::clicked, this, [this] {
        platform::speakText(m_original->toPlainText());
    });
    connect(m_copy, &QToolButton::clicked, this, [this] {
        QApplication::clipboard()->setText(m_translatedText);
        m_status->setText(QStringLiteral("已复制"));
        m_status->show();
    });
    connect(m_save, &QToolButton::clicked, this, &TranslationPopup::saveEntry);
    connect(m_translationSave, &QToolButton::clicked, this, &TranslationPopup::saveEntry);
    m_translationSave->hide();
    m_editTimer = new QTimer(this);
    m_editTimer->setSingleShot(true);
    connect(m_editTimer, &QTimer::timeout, this, [this] {
        if (m_updatingInput || !m_card->isVisible())
            return;
        const QString editedText = m_original->toPlainText().trimmed();
        m_sourceText = editedText;
        m_translatedText.clear();
        m_result->setPlainText(editedText.isEmpty() ? QStringLiteral("请输入要翻译的文字")
                                                    : QStringLiteral("翻译中…"));
        m_result->show();
        setDictionaryMode(false);
        updatePronunciations({});
        updateDefinitions({});
        m_save->setEnabled(false);
        m_translationSave->setEnabled(false);
        m_speak->setEnabled(!editedText.isEmpty());
        fitCardToContent();
        if (!editedText.isEmpty())
            emit sourceTextEdited(editedText);
    });
    connect(m_original, &QTextEdit::textChanged, this, [this] {
        if (!m_updatingInput && m_card->isVisible())
            m_editTimer->start(350);
    });
}

TranslationPopup::~TranslationPopup()
{
    delete m_bubble;
}

bool TranslationPopup::containsScreenPosition(const QPoint &screenPosition) const
{
    return frameGeometry().contains(screenPosition) ||
           (m_bubble && m_bubble->isVisible() && m_bubble->frameGeometry().contains(screenPosition));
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
    platform::stopSpeech();
    m_sourceText = sourceText;
    m_translatedText.clear();
    m_sourceLanguage = sourceLanguage;
    m_targetLanguage = targetLanguage;
    m_screenPosition = screenPosition;
    m_pinned = false;
    m_pin->setChecked(false);
    m_pin->setIcon(pinIcon(false));
    m_pin->setToolTip(QStringLiteral("固定翻译卡片"));
    m_pin->setAccessibleName(QStringLiteral("固定翻译卡片"));
    m_updatingInput = true;
    m_original->setPlainText(sourceText);
    m_updatingInput = false;
    m_result->setPlainText(QStringLiteral("翻译中…"));
    m_result->show();
    setDictionaryMode(false);
    m_status->clear();
    m_status->hide();
    updateLanguageMenu();
    m_translationRequested = false;
    m_save->setEnabled(false);
    m_speak->setEnabled(!sourceText.trimmed().isEmpty());
    m_save->setIcon(starIcon(false));
    m_save->setToolTip(QStringLiteral("收藏到单词本"));
    m_save->setAccessibleName(QStringLiteral("收藏到单词本"));
    m_translationSave->setIcon(starIcon(false));
    m_translationSave->setToolTip(QStringLiteral("收藏到单词本"));
    m_translationSave->setAccessibleName(QStringLiteral("收藏到单词本"));
    m_translationSave->setEnabled(false);
    m_userResized = false;
    m_resizeHandle->hide();
    setMinimumSize(0, 0);
    updatePronunciations({});
    updateDefinitions({});
    m_card->hide();
    m_resizeHandle->hide();
    setMinimumSize(0, 0);
    resize(1, 1);
    show();
    reposition(screenPosition);
    m_bubble->raise();
}

void TranslationPopup::setTranslation(const QString &translatedText,
                                      const QList<core::TranslationPronunciation> &pronunciations,
                                      const QList<core::TranslationDefinition> &definitions)
{
    m_translatedText = translatedText;
    m_result->setPlainText(translatedText);
    m_status->clear();
    m_status->hide();
    m_save->setEnabled(!translatedText.trimmed().isEmpty());
    m_translationSave->setEnabled(!translatedText.trimmed().isEmpty());
    setDictionaryMode(!pronunciations.isEmpty() || !definitions.isEmpty());
    updatePronunciations(pronunciations);
    updateDefinitions(definitions);
    if (m_card->isVisible())
        fitCardToContent();
}

void TranslationPopup::setTranslationError(const QString &)
{
    m_translatedText.clear();
    m_result->setPlainText(QStringLiteral("翻译失败"));
    m_status->clear();
    m_status->hide();
    m_save->setEnabled(false);
    m_translationSave->setEnabled(false);
    setDictionaryMode(false);
    updatePronunciations({});
    updateDefinitions({});
    m_result->show();
    if (m_card->isVisible())
        fitCardToContent();
}

void TranslationPopup::updatePronunciations(
    const QList<core::TranslationPronunciation> &pronunciations)
{
    auto *layout = qobject_cast<QHBoxLayout *>(m_pronunciationContent->layout());
    while (auto *item = layout->takeAt(0))
    {
        delete item->widget();
        delete item;
    }
    for (const auto &pronunciation : pronunciations)
    {
        auto *item = new QWidget(m_pronunciationContent);
        auto *itemLayout = new QHBoxLayout(item);
        itemLayout->setContentsMargins(0, 0, 0, 0);
        itemLayout->setSpacing(4);
        auto *label = new QLabel(pronunciation.dialect + QStringLiteral("  ") + pronunciation.text, item);
        label->setObjectName(QStringLiteral("translationPronunciation"));
        itemLayout->addWidget(label);
        auto *speak = new QToolButton(item);
        speak->setObjectName(QStringLiteral("pronunciationSpeak"));
        speak->setIcon(speakIcon());
        speak->setIconSize(QSize(17, 17));
        speak->setToolTip(QStringLiteral("朗读%1发音").arg(pronunciation.dialect));
        speak->setAccessibleName(speak->toolTip());
        const QString dialect = pronunciation.dialect;
        connect(speak, &QToolButton::clicked, this, [this, dialect] {
            platform::speakText(m_original->toPlainText(), dialect);
        });
        itemLayout->addWidget(speak);
        layout->addWidget(item);
    }
    layout->addStretch();
}

void TranslationPopup::updateDefinitions(const QList<core::TranslationDefinition> &definitions)
{
    QStringList lines;
    for (const auto &definition : definitions)
    {
        QString partOfSpeech = definition.partOfSpeech.trimmed();
        if (!partOfSpeech.isEmpty() && !partOfSpeech.endsWith(QChar('.')))
            partOfSpeech.append(QChar('.'));
        const QString text = definition.text.trimmed();
        if (!partOfSpeech.isEmpty() && !text.isEmpty())
            lines.append(partOfSpeech + QStringLiteral(" ") + text);
        else if (!text.isEmpty())
            lines.append(text);
        else if (!partOfSpeech.isEmpty())
            lines.append(partOfSpeech);
    }
    m_definitionPanel->setText(lines.join(QChar('\n')));
    m_definitionPanel->setVisible(m_dictionaryMode && !lines.isEmpty());
}

void TranslationPopup::updateLanguageMenu()
{
    m_sourceLanguageButton->setText(languageLabel(m_sourceLanguage));
    m_targetLanguageButton->setText(languageLabel(m_targetLanguage));
    for (QAction *action : m_sourceLanguageActions)
        action->setChecked(action->data().toString() == m_sourceLanguage);
    for (QAction *action : m_targetLanguageActions)
        action->setChecked(action->data().toString() == m_targetLanguage);
}

void TranslationPopup::setDictionaryMode(bool enabled)
{
    m_dictionaryMode = enabled;
    m_pronunciationPanel->setVisible(enabled);
    m_pronunciationContent->setVisible(enabled);
    m_result->setVisible(!enabled);
    m_translationSave->setVisible(!enabled);
    m_speak->setVisible(!enabled);
    m_copy->setVisible(!enabled);
}

void TranslationPopup::openCard(bool fromHover)
{
    if (fromHover && !m_translationRequested && m_translatedText.isEmpty())
    {
        m_translationRequested = true;
        emit translationRequested();
    }
    m_programmaticResize = true;
    setMinimumSize(320, 180);
    m_programmaticResize = false;
    show();
    m_card->show();
    m_resizeHandle->show();
    m_resizeHandle->raise();
    fitCardToContent();
    reposition(m_screenPosition);
    raise();
}

void TranslationPopup::fitCardToContent()
{
    if (m_userResized)
        return;

    m_programmaticResize = true;
    if (width() < 380)
        resize(380, 260);
    m_card->setGeometry(0, 0, width(), qMax(height(), 260));
    m_card->layout()->activate();
    const int contentHeight = m_card->sizeHint().height();
    const int cardHeight = qBound(220, contentHeight, 520);
    resize(width(), cardHeight);
    m_card->setGeometry(0, 0, width(), height());
    m_programmaticResize = false;
}

void TranslationPopup::hideCard()
{
    m_resizeHandle->hide();
    m_card->hide();
    hide();
    m_bubble->hide();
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
    m_translationSave->setIcon(starIcon(true));
    m_translationSave->setToolTip(QStringLiteral("已收藏到单词本"));
    m_translationSave->setAccessibleName(QStringLiteral("已收藏到单词本"));
    m_status->clear();
    m_status->hide();
}

void TranslationPopup::reposition(const QPoint &screenPosition)
{
    QScreen *screen = QGuiApplication::screenAt(screenPosition);
    QRect available = screen ? screen->availableGeometry().adjusted(8, 8, -8, -8)
                             : QRect(QPoint(0, 0), QSize(0, 0));

    // Keep the bubble outside the captured cursor position so showing it does
    // not immediately trigger the hover-to-translate action. The bubble and
    // card are laid out independently so expanding the card cannot move the
    // bubble away from the selected text.
    QRect bubbleRect(screenPosition + QPoint(2, 3), m_bubble->size());
    if (screen)
    {
        const int maxBubbleX = available.right() - bubbleRect.width() + 1;
        const int maxBubbleY = available.bottom() - bubbleRect.height() + 1;
        bubbleRect.moveLeft(qBound(available.left(), bubbleRect.left(), maxBubbleX));
        bubbleRect.moveTop(qBound(available.top(), bubbleRect.top(), maxBubbleY));
    }

    if (!m_card->isVisible())
    {
        m_repositioning = true;
        setGeometry(QRect(bubbleRect.topLeft(), QSize(1, 1)));
        m_repositioning = false;
        m_bubble->setGeometry(bubbleRect);
        m_bubble->show();
        m_bubble->raise();
        return;
    }

    const QSize cardSize = m_card->size();
    QRect cardRect(bubbleRect.topLeft() + QPoint(bubbleRect.width() + 4, 0), cardSize);
    if (screen)
    {
        const int maxCardX = available.right() - cardRect.width() + 1;
        const int maxCardY = available.bottom() - cardRect.height() + 1;

        if (cardRect.right() > available.right())
        {
            const int leftCardX = bubbleRect.left() - cardRect.width() - 4;
            if (leftCardX >= available.left())
                cardRect.moveLeft(leftCardX);
            else
                cardRect.moveLeft(qBound(available.left(), cardRect.left(), maxCardX));
        }

        if (cardRect.bottom() > available.bottom())
        {
            const int aboveCardY = bubbleRect.top() - cardRect.height() - 4;
            if (aboveCardY >= available.top())
                cardRect.moveTop(aboveCardY);
            else
                cardRect.moveTop(qBound(available.top(), cardRect.top(), maxCardY));
        }
    }

    m_repositioning = true;
    setGeometry(cardRect);
    m_card->setGeometry(0, 0, cardRect.width(), cardRect.height());
    m_bubble->setGeometry(bubbleRect);
    m_bubble->show();
    m_bubble->raise();
    if (m_resizeHandle->isVisible())
    {
        m_resizeHandle->move(m_card->geometry().right() - m_resizeHandle->width() + 1,
                             m_card->geometry().bottom() - m_resizeHandle->height() + 1);
        m_resizeHandle->raise();
    }
    m_repositioning = false;
}

bool TranslationPopup::eventFilter(QObject *watched, QEvent *event)
{
    if ((watched == m_original || watched == m_result || watched == m_definitionPanel) &&
        event->type() == QEvent::ContextMenu)
    {
        auto *contextEvent = static_cast<QContextMenuEvent *>(event);
        QMenu menu(this);
        menu.setStyleSheet(QStringLiteral(
            "QMenu { background: #ffffff; border: 1px solid #e4e8ee; border-radius: 8px; padding: 4px; }"
            "QMenu::item { color: #202124; padding: 7px 28px 7px 12px; border-radius: 4px; }"
            "QMenu::item:selected { background: #f3f6fb; }"
            "QMenu::item:disabled { color: #b6bdc8; }"));
        auto *copy = menu.addAction(QStringLiteral("复制"));
        auto *selectAll = menu.addAction(QStringLiteral("全选"));
        const bool hasSelection = watched == m_definitionPanel
                                      ? m_definitionPanel->hasSelectedText()
                                      : qobject_cast<QTextEdit *>(watched)->textCursor().hasSelection();
        copy->setEnabled(hasSelection);
        connect(copy, &QAction::triggered, this, [this, watched] {
            if (watched == m_definitionPanel)
                QApplication::clipboard()->setText(m_definitionPanel->selectedText());
            else if (auto *edit = qobject_cast<QTextEdit *>(watched))
                edit->copy();
        });
        connect(selectAll, &QAction::triggered, this, [this, watched] {
            if (watched == m_definitionPanel)
            {
                m_definitionPanel->setFocus();
                m_definitionPanel->setSelection(0, m_definitionPanel->text().size());
            }
            else if (auto *edit = qobject_cast<QTextEdit *>(watched))
                edit->selectAll();
        });
        menu.exec(contextEvent->globalPos());
        return true;
    }
    if (watched == m_bubble && event->type() == QEvent::Enter)
    {
        QTimer::singleShot(150, this, [this] {
            if (m_bubble->underMouse())
                openCard(true);
        });
        return false;
    }
    if ((watched == m_header || watched == m_card) && event->type() == QEvent::MouseButtonPress)
    {
        auto *mouseEvent = static_cast<QMouseEvent *>(event);
        if (mouseEvent->button() == Qt::LeftButton)
        {
            m_dragging = true;
            m_dragStart = mouseEvent->globalPosition().toPoint();
            m_dragWindowStart = pos();
            return true;
        }
    }
    if ((watched == m_header || watched == m_card) && event->type() == QEvent::MouseMove && m_dragging)
    {
        auto *mouseEvent = static_cast<QMouseEvent *>(event);
        move(m_dragWindowStart + mouseEvent->globalPosition().toPoint() - m_dragStart);
        return true;
    }
    if ((watched == m_header || watched == m_card) && event->type() == QEvent::MouseButtonRelease && m_dragging)
    {
        m_dragging = false;
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void TranslationPopup::hideEvent(QHideEvent *event)
{
    platform::stopSpeech();
    if (m_bubble)
        m_bubble->hide();
    QWidget::hideEvent(event);
}

void TranslationPopup::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_card && m_card->isVisible() && !m_repositioning)
    {
        if (!m_programmaticResize)
            m_userResized = true;
        m_card->setGeometry(0, 0, width(), height());
    }
    if (m_resizeHandle && m_resizeHandle->isVisible())
    {
        m_resizeHandle->move(m_card->geometry().right() - m_resizeHandle->width() + 1,
                             m_card->geometry().bottom() - m_resizeHandle->height() + 1);
        m_resizeHandle->raise();
    }
}

} // namespace snipaste::ui
