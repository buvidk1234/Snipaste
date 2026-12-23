#include "ui/translation/translation_popup.h"

#include "platform/speech.h"
#include "ui/translation/pronunciation_row.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QBackingStore>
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
#include <QRegularExpression>
#include <QScreen>
#include <QScrollBar>
#include <QResizeEvent>
#include <QSizeGrip>
#include <QShortcut>
#include <QStyle>
#include <QSvgRenderer>
#include <QTimer>
#include <QToolButton>
#include <QTextEdit>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace snipaste::ui
{
namespace
{
#ifdef Q_OS_WIN
void avoidSelectionToolbar(QToolButton *bubble)
{
    // Other selection tools can appear just after our bubble at the same mouse-up point.
    const HWND handle = reinterpret_cast<HWND>(bubble->winId());
    RECT dot{}, other{};
    if (!GetWindowRect(handle, &dot))
        return;
    const POINT center{(dot.left + dot.right) / 2, (dot.top + dot.bottom) / 2};
    const HWND top = GetAncestor(WindowFromPoint(center), GA_ROOT);
    if (!top || top == handle || top == GetForegroundWindow() || !GetWindowRect(top, &other))
        return;
    const qreal scale = bubble->devicePixelRatioF();
    if (other.bottom - other.top > 96 * scale || other.right - other.left > 600 * scale)
        return;
    const QRect available = bubble->screen()->availableGeometry();
    const int right = bubble->x() + qCeil((other.right - dot.left) / scale) + 4;
    const int left = bubble->x() - qCeil((dot.right - other.left) / scale) - 4;
    const int x = right + bubble->width() <= available.right() ? right : left;
    if (x >= available.left() && qAbs(x - bubble->x()) < 120)
        bubble->move(x, bubble->y());
}
#endif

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
                               "2.428a2.12 2.12 0 0 0-1.973 0L6.396 21.01a.53.53 0 0 1-.77-.56l.881-5.139"
                               "a2.12 2.12 0 0 0-.611-1.879L2.16 9.795a.53.53 0 0 1 .294-.906l5.165-.755a2.12"
                               " 2.12 0 0 0 1.597-1.16z\"/></svg>");
    QSvgRenderer renderer(svg);
    QPixmap pixmap(40, 40);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    renderer.render(&painter, QRectF(QPointF(), pixmap.deviceIndependentSize()));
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

QIcon explanationIcon()
{
    const QByteArray svg = QByteArrayLiteral(
        R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="#6352bd" )"
        R"(stroke-width="2" stroke-linejoin="round" stroke-linecap="round">)"
        R"(<path d="M11.017 2.814a1 1 0 0 1 1.966 0l1.051 5.558a2 2 0 0 0 1.594 1.594)"
        R"(l5.558 1.051a1 1 0 0 1 0 1.966l-5.558 1.051a2 2 0 0 0-1.594 1.594)"
        R"(l-1.051 5.558a1 1 0 0 1-1.966 0l-1.051-5.558a2 2 0 0 0-1.594-1.594)"
        R"(l-5.558-1.051a1 1 0 0 1 0-1.966l5.558-1.051a2 2 0 0 0 1.594-1.594z"/>)"
        R"(<path d="M20 2v4"/><path d="M22 4h-4"/><circle cx="4" cy="20" r="2"/></svg>)");
    QSvgRenderer renderer(svg);
    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    renderer.render(&painter);
    return QIcon(pixmap);
}

QString languageLabel(const QString &language)
{
    if (language == "zh-en")
        return QStringLiteral("中英互译");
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
    if (!parent)
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &TranslationPopup::hideCard);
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
    connect(m_bubble, &QToolButton::clicked, this, [this] { openCard(); });

    m_editTimer = new QTimer(this);
    m_editTimer->setSingleShot(true);
    connect(m_editTimer, &QTimer::timeout, this, [this] { request(); });
}

void TranslationPopup::createCard()
{
    m_card = new QFrame(this);
    m_card->setObjectName(QStringLiteral("translationCard"));
    m_card->setStyleSheet(QStringLiteral(
        "#translationCard { background: white; border: 1px solid #dce0e6; border-radius: 13px; }"
        "QToolButton { background: transparent; color: #465163; border: none; padding: 4px; border-radius: 5px; }"
        "QToolButton:hover { background: #eef2f8; }"
        "QToolButton:disabled { color: #a6afbf; }"
        "QToolButton[dropdown=true] { font-size: 13px; padding: 3px 15px 3px 3px; }"
        "QToolButton::menu-indicator { subcontrol-position: right center; right: 1px; }"
        "QLabel#translationMeta { color: #697589; font-size: 13px; }"
        "QLabel#translationLanguageArrow { color: #8791a1; font-size: 15px; }"
        "QTextEdit { background: white; border: none; padding: 0; selection-background-color: #dce8ff; }"
        "QTextEdit#translationDefinitions { color: #303947; font-size: 15px; }"
        "QTextEdit#translationOriginal { color: #485363; font-size: 16px; }"
        "QTextEdit#translationOriginal[word=true] { color: #232931; font-size: 23px; font-weight: 600; }"
        "QTextEdit#translationResult { color: #121b29; font-size: 17px; border-top: 1px solid #ebedf1; padding-top: 6px; }"
        "QToolButton#translationExplain { color: #6352bd; font-size: 13px; font-weight: 500; }"
        "QTextEdit#translationExplanation { color: #45445a; background: #f6f5fd; border-radius: 9px; "
        "padding: 7px; font-size: 14px; }"));
    auto *cardLayout = new QVBoxLayout(m_card);
    cardLayout->setContentsMargins(12, 8, 12, 8);
    cardLayout->setSpacing(7);
    m_header = new QWidget(m_card);
    auto *header = new QHBoxLayout(m_header);
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(3);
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
                updateLanguageMenu();
                emit languageChanged(m_sourceLanguage, m_targetLanguage);
                request();
            });
        }
    };
    addLanguageActions(m_sourceLanguageMenu, sourceLanguages, &m_sourceLanguageActions);
    auto targets = sourceLanguages.mid(1);
    targets.prepend({"中英互译", "zh-en"});
    addLanguageActions(m_targetLanguageMenu, targets, &m_targetLanguageActions);
    m_sourceLanguageButton->setMenu(m_sourceLanguageMenu);
    m_targetLanguageButton->setMenu(m_targetLanguageMenu);
    header->addWidget(m_sourceLanguageButton);
    auto *languageArrow = new QLabel(QStringLiteral("→"), m_card);
    languageArrow->setObjectName(QStringLiteral("translationLanguageArrow"));
    languageArrow->setAlignment(Qt::AlignCenter);
    languageArrow->setFixedWidth(16);
    header->addWidget(languageArrow, 0, Qt::AlignVCenter);
    header->addWidget(m_targetLanguageButton);
    header->addStretch();
    m_provider = new QToolButton(m_header);
    m_provider->setObjectName("translationProvider");
    m_provider->setAccessibleName("翻译引擎");
    m_provider->setPopupMode(QToolButton::InstantPopup);
    auto *providers = new QMenu(m_provider);
    for (auto *button : {m_sourceLanguageButton, m_targetLanguageButton, m_provider})
        button->setProperty("dropdown", true);
    providers->addAction("微软翻译")->setData("bing");
    providers->addAction("Google 翻译")->setData("google");
    providers->addAction("AI 翻译")->setData("ai");
    for (auto *action : providers->actions())
        action->setCheckable(true);
    m_provider->setMenu(providers);
    setProvider(m_providerId);
    connect(providers, &QMenu::triggered, this, [this](QAction *action) {
        setProvider(action->data().toString());
        request();
    });
    header->addWidget(m_provider);
    m_status = new QLabel(m_card);
    m_status->setObjectName(QStringLiteral("translationMeta"));
    m_status->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_status->hide();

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
    const auto divider = [this, cardLayout] {
        auto *line = new QFrame(m_card);
        line->setFixedHeight(1);
        line->setStyleSheet("background: #edf0f4;");
        cardLayout->addWidget(line);
    };
    divider();
    m_original = new QTextEdit(m_card);
    m_original->setObjectName(QStringLiteral("translationOriginal"));
    m_original->setAcceptRichText(false);
    m_original->setTabChangesFocus(true);
    m_original->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_original->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_original->setFixedHeight(34);
    m_original->setLineWrapMode(QTextEdit::WidgetWidth);
    m_sourceRow = new QHBoxLayout;
    m_sourceRow->addWidget(m_original);
    cardLayout->addLayout(m_sourceRow);
    m_pronunciationPanel = new PronunciationRow(m_card);
    cardLayout->addWidget(m_pronunciationPanel);
    m_definitionPanel = new QTextEdit(m_card);
    m_definitionPanel->setObjectName("translationDefinitions");
    m_definitionPanel->setReadOnly(true);
    m_definitionPanel->setCursorWidth(0);
    m_definitionPanel->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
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
    m_result->setFixedHeight(52);
    for (auto *edit : {m_original, m_definitionPanel, m_result})
    {
        edit->installEventFilter(this);
        edit->viewport()->installEventFilter(this);
    }
    cardLayout->addWidget(m_result);
    divider();
    m_actions = new QHBoxLayout;
    m_retry = new QToolButton(m_card);
    m_retry->setText("重试");
    connect(m_retry, &QToolButton::clicked, this, [this] { request(); });
    m_actions->addWidget(m_retry);
    m_explain = new QToolButton(m_card);
    m_explain->setObjectName("translationExplain");
    m_explain->setIcon(explanationIcon());
    m_explain->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_explain->setText("AI 详解");
    m_explain->setAccessibleName("AI 详解");
    m_explain->setToolTip("将原文和译文发送给 AI，按语境解释");
    m_actions->addWidget(m_explain);
    m_actions->addStretch();
    m_actions->addWidget(m_status);
    m_save = new QToolButton(m_card);
    m_save->setObjectName("translationSave");
    m_speak = createSpeakButton(m_card);
    m_actions->addWidget(m_speak);
    m_copy = new QToolButton(m_card);
    m_copy->setObjectName("translationCopy");
    m_copy->setIcon(QIcon(":/resources/translation-copy.svg"));
    m_copy->setToolTip(QStringLiteral("复制译文"));
    m_copy->setAccessibleName(QStringLiteral("复制译文"));
    m_actions->addWidget(m_save);
    m_actions->addWidget(m_copy);
    cardLayout->addLayout(m_actions);
    m_explanation = new QTextEdit(m_card);
    m_explanation->setObjectName("translationExplanation");
    m_explanation->setReadOnly(true);
    m_explanation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_explanation->hide();
    cardLayout->addWidget(m_explanation);
    connect(m_explain, &QToolButton::clicked, this, [this] {
        if (m_explanation->isVisible() && !m_explanationFailed)
        {
            m_explanation->hide();
            m_explain->setText("AI 详解");
        }
        else
        {
            m_explanation->show();
            m_explain->setText("收起详解");
            if (m_explanationFailed || m_explanation->toPlainText().isEmpty())
            {
                setExplanation("正在生成详解…");
                emit explanationRequested(m_sourceText, m_translatedText);
            }
        }
        fitCardToContent();
    });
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
    connect(&m_repository, &core::WordbookRepository::changed, this, &TranslationPopup::updateFavorite);
    connect(m_original, &QTextEdit::textChanged, this, [this] {
        if (m_updatingInput || !m_card->isVisible())
            return;
        emit invalidated();
        m_fromImage = false;
        emit sourceEdited();
        m_sourceText = m_original->toPlainText().trimmed();
        resetResult();
        fitCardToContent();
        m_editTimer->start(m_provider->property("provider") == "ai" ? 750 : 350);
    });
}

TranslationPopup::~TranslationPopup()
{
    delete m_bubble;
}

bool TranslationPopup::containsScreenPosition(const QPoint &screenPosition) const
{
    return QApplication::activePopupWidget() || frameGeometry().contains(screenPosition) ||
           (m_bubble && m_bubble->isVisible() && m_bubble->frameGeometry().contains(screenPosition));
}

void TranslationPopup::showTranslation(const QString &sourceText, const QString &translatedText,
                                       const QString &sourceLanguage, const QString &targetLanguage,
                                       const QPoint &screenPosition)
{
    showPending(sourceText, sourceLanguage, targetLanguage, screenPosition);
    if (!translatedText.isEmpty())
    {
        prepareCard();
        resetResult();
        setTranslation(translatedText);
    }
}

void TranslationPopup::showPending(const QString &sourceText, const QString &sourceLanguage,
                                   const QString &targetLanguage, const QPoint &screenPosition)
{
    platform::stopSpeech();
    m_translatedText.clear();
    m_sourceLanguage = sourceLanguage;
    m_targetLanguage = targetLanguage;
    m_screenPosition = screenPosition;
    m_pinned = false;
    m_sourceText = sourceText;
    m_pendingSelection = false;
    m_bubble->setToolTip(sourceText.isEmpty() && !parentWidget() ? "复制所选文字并翻译" : "打开翻译");
    m_editTimer->stop();
    m_translationRequested = false;
    m_userResized = false;
    if (parentWidget())
        return;
    if (m_card)
    {
        m_card->hide();
        m_resizeHandle->hide();
    }
    setMinimumSize(0, 0);
    resize(1, 1);
    show();
    reposition(screenPosition);
    m_bubble->raise();
#ifdef Q_OS_WIN
    QTimer::singleShot(180, this, [this, screenPosition] {
        if (m_bubble->isVisible() && !cardVisible() && m_screenPosition == screenPosition)
            avoidSelectionToolbar(m_bubble);
    });
#endif
}

void TranslationPopup::setProvider(const QString &provider)
{
    m_providerId = provider;
    if (!m_provider)
        return;
    for (auto *action : m_provider->menu()->actions())
    {
        action->setChecked(action->data() == provider);
        if (action->isChecked())
        {
            m_provider->setProperty("provider", provider);
            m_provider->setText(action->text());
        }
    }
}

void TranslationPopup::showScreenshot(const QRect &selection)
{
    prepareCard();
    m_fromImage = true;
    m_pin->hide();
    m_resizeHandle->hide();
    m_original->setPlaceholderText("截图原文");
    setMinimumSize(370, 180);
    resize(402, 220);
    show();
    m_card->show();
    request();
    fitCardToContent();
    const int right = selection.right() + 12;
    const int x = right + width() <= parentWidget()->width() ? right : selection.left() - width() - 12;
    move(qBound(0, x, qMax(0, parentWidget()->width() - width())),
         qBound(0, selection.top(), qMax(0, parentWidget()->height() - height())));
}

void TranslationPopup::setSourceText(const QString &text)
{
    m_sourceText = text;
    if (m_pendingSelection)
    {
        m_pendingSelection = false;
        if (text.isEmpty())
        {
            m_bubble->setToolTip("未读取到文字，点击重试");
            return;
        }
        prepareCard();
        resetResult();
        openCard();
        return;
    }
    m_updatingInput = true;
    m_original->setPlainText(text);
    m_updatingInput = false;
    m_speak->setEnabled(!text.isEmpty());
}

void TranslationPopup::setExplanation(const QString &text, bool failed)
{
    m_explanationFailed = failed;
    m_explanation->setPlainText(text);
    if (failed)
        m_explain->setText("重试 AI 详解");
    fitCardToContent();
}

void TranslationPopup::setTranslation(const QString &translatedText,
                                      const QList<core::TranslationPronunciation> &pronunciations,
                                      const QList<core::TranslationDefinition> &definitions)
{
    m_translatedText = core::displayTranslation(translatedText, definitions);
    const bool word = !definitions.isEmpty() || !pronunciations.isEmpty() ||
                      (!m_sourceText.isEmpty() && m_sourceText.size() <= 30 &&
                       !m_sourceText.contains(QRegularExpression(R"([\s。！？.!?])")) &&
                       (m_sourceText.size() <= 5 || !m_sourceText.contains(QRegularExpression(R"(\p{Han})"))));
    if (m_original->property("word").toBool() != word)
    {
        if (word)
        {
            m_actions->removeWidget(m_save);
            m_sourceRow->addWidget(m_save, 0, Qt::AlignVCenter);
        }
        else
        {
            m_sourceRow->removeWidget(m_save);
            m_actions->insertWidget(m_actions->indexOf(m_copy), m_save);
        }
        m_original->setProperty("word", word);
        m_original->style()->unpolish(m_original);
        m_original->style()->polish(m_original);
    }
    m_pronunciations = pronunciations;
    m_definitions = definitions;
    const bool dictionaryOnly = core::hasChineseDefinition(definitions);
    m_result->setPlainText(dictionaryOnly ? QString() : translatedText);
    m_result->setVisible(!dictionaryOnly);
    m_copy->setToolTip(dictionaryOnly ? "复制释义" : "复制译文");
    m_copy->setAccessibleName(m_copy->toolTip());
    m_speak->setVisible(pronunciations.isEmpty());
    m_copy->setEnabled(!m_translatedText.isEmpty());
    m_retry->hide();
    m_explain->setVisible(!m_translatedText.isEmpty());
    m_pronunciationPanel->setPronunciations(m_sourceText, pronunciations);
    updateDefinitions(definitions);
    updateFavorite();
    if (m_card->isVisible())
        fitCardToContent();
}

void TranslationPopup::resetResult()
{
    m_status->hide();
    m_explanation->hide();
    m_explanation->clear();
    m_explanationFailed = false;
    m_explain->setText("AI 详解");
    m_result->setToolTip({});
    setTranslation({});
    m_speak->setEnabled(!m_sourceText.isEmpty());
    m_result->setPlainText(m_sourceText.isEmpty() ? "请输入要翻译的文字" : "翻译中…");
}

void TranslationPopup::request()
{
    m_editTimer->stop();
    resetResult();
    if (m_sourceText.isEmpty() && !m_fromImage)
        return;
    if (m_fromImage)
        m_result->setPlainText("正在翻译截图…");
    m_translationRequested = true;
    emit translationRequested(m_sourceText, m_sourceLanguage, m_targetLanguage, m_provider->property("provider").toString());
}

void TranslationPopup::setTranslationError(const QString &error)
{
    resetResult();
    m_result->setPlainText(error.isEmpty() ? "翻译失败，请重试或切换引擎" : error);
    m_result->setToolTip(error.toHtmlEscaped());
    m_retry->show();
    fitCardToContent();
}

void TranslationPopup::updateDefinitions(const QList<core::TranslationDefinition> &definitions)
{
    QStringList lines;
    for (const auto &definition : definitions)
        lines << definition.html();
    m_definitionPanel->setHtml(lines.join("<br>"));
    m_definitionPanel->setVisible(!lines.isEmpty());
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

void TranslationPopup::prepareCard()
{
    if (!m_card)
        createCard();
    m_pin->setChecked(false);
    updateLanguageMenu();
    m_original->setPlainText(m_sourceText);
}

void TranslationPopup::openCard()
{
    // The copy fallback may return an image or no text. Keep the bubble until it succeeds.
    if (m_pendingSelection)
        return;
    if (m_sourceText.isEmpty())
    {
        m_pendingSelection = true;
        m_translationRequested = true;
        emit translationRequested({}, m_sourceLanguage, m_targetLanguage, m_providerId);
        return;
    }
    if (!m_translationRequested && m_translatedText.isEmpty())
    {
        prepareCard();
        request();
    }
    m_programmaticResize = true;
    setMinimumSize(370, 180);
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
    m_programmaticResize = true;
    if (!m_userResized && width() < 402)
        resize(402, 260);
    if (!m_pronunciationPanel->isHidden())
    {
        const auto margins = m_card->layout()->contentsMargins();
        m_pronunciationPanel->fitToWidth(width() - margins.left() - margins.right());
    }
    m_card->setGeometry(0, 0, width(), qMax(height(), 260));
    m_card->layout()->activate();
    const auto fitText = [](QTextEdit *edit, int low, int high) {
        edit->document()->setTextWidth(qMax(100, edit->viewport()->width()));
        edit->setFixedHeight(qBound(low, qCeil(edit->document()->size().height()) + 4, high));
    };
    fitText(m_original, 36, 100);
    if (m_explanation->isVisible())
    {
        m_explanation->document()->setTextWidth(qMax(100, width() - 64));
        m_explanation->setFixedHeight(qBound(54, qCeil(m_explanation->document()->size().height()) + 20, 148));
    }
    if (m_result->isVisible())
    {
        m_result->document()->setTextWidth(qMax(100, width() - 66));
        m_result->setFixedHeight(qBound(52, qCeil(m_result->document()->size().height()) + 22, 140));
    }
    if (m_definitionPanel->isVisible())
        fitText(m_definitionPanel, 38, 180);
    m_card->layout()->activate();
    const int contentHeight = m_card->layout()->totalSizeHint().height();
    setMinimumHeight(qMax(180, contentHeight));
    const int cardHeight = m_userResized ? qMax(height(), minimumHeight()) : minimumHeight();
    resize(width(), cardHeight);
    m_card->setGeometry(0, 0, width(), height());
    if (parentWidget())
        move(x(), qBound(0, y(), qMax(0, parentWidget()->height() - height())));
    else if (auto *current = screen(); current && geometry().bottom() > current->availableGeometry().bottom())
        move(x(), qMax(current->availableGeometry().top(), current->availableGeometry().bottom() - height() - 8));
    m_programmaticResize = false;
}

void TranslationPopup::hideCard()
{
    if (m_card)
    {
        m_resizeHandle->hide();
        m_card->hide();
    }
    hide();
}

void TranslationPopup::saveEntry()
{
    const auto value = entry();
    const auto id = m_repository.findId(value);
    const bool ok = id.isEmpty() ? m_repository.upsert(value) : m_repository.remove({id});
    m_status->setText(ok ? QString() : QStringLiteral("写入失败"));
    m_status->setVisible(!ok);
}

core::WordbookEntry TranslationPopup::entry() const
{
    core::WordbookEntry value;
    value.sourceText = m_sourceText;
    value.translatedText = m_translatedText;
    value.sourceLanguage = m_sourceLanguage;
    value.targetLanguage = core::translationTarget(m_sourceText, m_sourceLanguage, m_targetLanguage);
    value.pronunciations = m_pronunciations;
    value.definitions = m_definitions;
    return value;
}

void TranslationPopup::updateFavorite()
{
    const bool saved = !m_translatedText.isEmpty() && !m_repository.findId(entry()).isEmpty();
    m_save->setEnabled(!m_translatedText.trimmed().isEmpty());
    m_save->setIcon(starIcon(saved));
    m_save->setToolTip(saved ? "取消收藏" : "收藏到单词本");
    m_save->setAccessibleName(m_save->toolTip());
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

    if (!cardVisible())
    {
        m_repositioning = true;
        setGeometry(QRect(bubbleRect.topLeft(), QSize(1, 1)));
        m_repositioning = false;
        m_bubble->setGeometry(bubbleRect);
        m_bubble->show();
        m_bubble->raise();
        return;
    }

    bubbleRect = m_bubble->geometry();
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
    m_bubble->hide();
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
        auto *edit = qobject_cast<QTextEdit *>(watched);
        copy->setEnabled(edit->textCursor().hasSelection());
        connect(copy, &QAction::triggered, edit, &QTextEdit::copy);
        if (edit == m_original)
            menu.addAction(QStringLiteral("全选"), edit, &QTextEdit::selectAll);
        menu.exec(contextEvent->globalPos());
        return true;
    }
    if (watched == m_bubble && event->type() == QEvent::Enter)
    {
        QTimer::singleShot(150, this, [this] {
            if (m_bubble->isVisible() && m_bubble->underMouse() && !cardVisible() && !m_translationRequested)
                openCard();
        });
        return false;
    }
    if (event->type() != QEvent::MouseButtonPress && event->type() != QEvent::MouseMove &&
        event->type() != QEvent::MouseButtonRelease)
        return QWidget::eventFilter(watched, event);
    auto *edit = qobject_cast<QTextEdit *>(watched->parent());
    if (watched != m_header && watched != m_card && !edit)
        return QWidget::eventFilter(watched, event);

    auto *mouseEvent = static_cast<QMouseEvent *>(event);
    if (event->type() == QEvent::MouseButtonPress && mouseEvent->button() == Qt::LeftButton)
    {
        if (edit)
        {
            const QPoint offset(edit->horizontalScrollBar()->value(), edit->verticalScrollBar()->value());
            if (edit->document()->documentLayout()->hitTest(mouseEvent->position() + offset, Qt::ExactHit) >= 0)
                return false;
        }
        m_dragging = true;
        m_dragStart = mouseEvent->globalPosition().toPoint();
        m_dragWindowStart = pos();
        return !edit; // Let a plain click place the text cursor.
    }
    if (event->type() == QEvent::MouseMove && m_dragging && mouseEvent->buttons().testFlag(Qt::LeftButton))
    {
        QPoint next = m_dragWindowStart + mouseEvent->globalPosition().toPoint() - m_dragStart;
        if (parentWidget())
        {
            next.setX(qBound(0, next.x(), qMax(0, parentWidget()->width() - width())));
            next.setY(qBound(0, next.y(), qMax(0, parentWidget()->height() - height())));
        }
        move(next);
        return true;
    }
    if (event->type() == QEvent::MouseButtonRelease && mouseEvent->button() == Qt::LeftButton && m_dragging)
    {
        m_dragging = false;
        return !edit;
    }
    return QWidget::eventFilter(watched, event);
}

void TranslationPopup::hideEvent(QHideEvent *event)
{
    m_dragging = false;
    platform::stopSpeech();
    emit invalidated();
    m_editTimer->stop();
    if (m_bubble)
        m_bubble->hide();
    QWidget::hideEvent(event);
    // Screenshot translations share the capture overlay's backing store.
    if (isWindow() && !isVisible())
        if (auto *store = backingStore())
            store->resize(QSize(1, 1));
    emit dismissed();
}

void TranslationPopup::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_card && m_card->isVisible() && !m_repositioning)
    {
        if (!m_programmaticResize)
        {
            m_userResized = true;
            if (m_pronunciations.size() >= 2 && event->oldSize().width() != width())
                fitCardToContent();
        }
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
