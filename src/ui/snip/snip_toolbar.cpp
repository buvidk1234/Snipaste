#include "platform/keyboard.h"
#include "ui/annotation/annotation_canvas.h"
#include "ui/annotation/annotation_option_widgets.h"
#include "ui/annotation/annotation_options.h"
#include "ui/annotation/annotation_toolbar.h"
#include "ui/snip/snip_overlay.h"

#include <QComboBox>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedLayout>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace snipaste::ui
{

void SnipOverlay::createToolbar()
{
    if (m_toolbar)
        return;
    m_toolbar = new QFrame(this);
    m_toolbar->setObjectName(QStringLiteral("captureToolbar"));
    m_toolbar->setCursor(Qt::ArrowCursor);
    auto *stack = new QVBoxLayout(m_toolbar);
    stack->setContentsMargins(0, 0, 0, 0);
    stack->setSpacing(0);
    auto *actions = new QFrame(m_toolbar);
    actions->setObjectName(QStringLiteral("captureActions"));
    AnnotationToolbar::styleFloatingFrame(m_toolbar, actions);
    auto *row = new QHBoxLayout(actions);
    // Keep the action row compact enough to fit every action at its fixed
    // button size. A larger layout spacing makes the last actions overflow
    // the frame and causes the whole toolbar to look oversized on DPI-scaled
    // displays.
    row->setContentsMargins(8, 5, 8, 5);
    row->setSpacing(1);
    actions->setFixedHeight(46);
    stack->addWidget(actions);

    m_annotationOptions = new AnnotationOptions(m_toolbar, [this] { refreshAnnotationCursor(); }, this);
    m_toolOptions = m_annotationOptions;
    m_toolOptionsStack = m_annotationOptions->stack();
    stack->addWidget(m_toolOptions, 0, Qt::AlignLeft);

    const auto addToolbarShadow = [](QWidget *widget) {
        auto *shadow = new QGraphicsDropShadowEffect(widget);
        shadow->setBlurRadius(12);
        shadow->setOffset(0, 3);
        shadow->setColor(QColor(38, 51, 72, 24));
        widget->setGraphicsEffect(shadow);
    };
    addToolbarShadow(m_toolbar);

    if (width() < 480)
        row->setSpacing(0);
    const int buttonSize = captureToolbarButtonSize(width());
    const auto button = [row, actions, buttonSize](CaptureIcon icon, const QString &name, const QString &tip) {
        auto *b = new QToolButton(actions);
        b->setObjectName(name);
        b->setAccessibleName(name);
        b->setIcon(captureIcon(icon));
        b->setIconSize(QSize(16, 16));
        b->setFixedSize(buttonSize, buttonSize);
        b->setProperty("captureActionButton", true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolTip(tip);
        row->addWidget(b);
        return b;
    };
    const auto separator = [actions, row] {
        auto *line = new QFrame(actions);
        line->setFrameShape(QFrame::VLine);
        line->setStyleSheet(QStringLiteral("background: #cfd5dc;"));
        line->setFixedSize(1, 26);
        row->addSpacing(4);
        row->addWidget(line);
        row->addSpacing(4);
    };
    m_annotationToolbar = new AnnotationToolbar(m_annotationOptions, button);
    connect(m_annotationToolbar, &AnnotationToolbar::toolToggled, this, [this](bool enabled) {
        m_canvas->setAttribute(Qt::WA_TransparentForMouseEvents, !enabled);
        if (enabled) {
            refreshAnnotationCursor();
            QTimer::singleShot(0, this, [this] { refreshAnnotationCursor(); });
        }
        updateToolbarGeometry();
        setFocus();
    });
    connect(m_annotationToolbar, &AnnotationToolbar::optionsChanged, this, &SnipOverlay::updateToolbarGeometry);
    separator();
    connect(button(CaptureIcon::Ocr, QStringLiteral("文字识别"), QStringLiteral("识别选区文字")),
            &QToolButton::clicked, this, &SnipOverlay::ocrSelection);
    const auto selectionImage = [this] {
        if (m_canvas)
            m_canvas->finishTextInput();
        return m_canvas ? m_canvas->renderedImage() : m_background.copy(imageSelection());
    };
    connect(button(CaptureIcon::Translate, QStringLiteral("截图翻译"), QStringLiteral("翻译选区内容")),
            &QToolButton::clicked, this, [this, selectionImage] {
                const auto image = selectionImage();
                if (!image.isNull())
                    emit translationRequested(image);
            });
    connect(button(CaptureIcon::Ai, QStringLiteral("AI"), QStringLiteral("与 AI 聊聊这张截图")),
            &QToolButton::clicked, this, [this, selectionImage] {
                const auto image = selectionImage();
                if (!image.isNull())
                    emit aiRequested(image);
            });
    auto *scrollCapture = button(CaptureIcon::Scroll, QStringLiteral("滚动截图"),
                                 QStringLiteral("滚动截图：手动滚动后采集当前视口"));
    connect(scrollCapture, &QToolButton::clicked, this, &SnipOverlay::startScrollCapture);
#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
    scrollCapture->setEnabled(false);
    scrollCapture->setToolTip(QStringLiteral("当前平台不支持滚动截图"));
#endif
    auto *undo =
        button(CaptureIcon::Undo, QStringLiteral("撤销"),
               QStringLiteral("撤销 (%1)").arg(snipaste::platform::primaryShortcutText(QStringLiteral("Z"))));
    auto *redo =
        button(CaptureIcon::Redo, QStringLiteral("重做"),
               QStringLiteral("重做 (%1)").arg(snipaste::platform::primaryShortcutText(QStringLiteral("Y"))));
    m_annotationToolbar->bindHistory(undo, redo);
    separator();
    connect(button(CaptureIcon::Cancel, QStringLiteral("取消"), QStringLiteral("取消截图 (Esc)")),
            &QToolButton::clicked, this, &SnipOverlay::close);
    auto *share = button(CaptureIcon::Share, QStringLiteral("分享"), QStringLiteral("分享图像"));
    m_shareButton = share;
    share->setVisible(m_showShareButton);
    connect(share, &QToolButton::clicked, this,
            [this, share] { showOutputMenu(share->mapToGlobal(QPoint(0, share->height())), true); });
    connect(button(CaptureIcon::Paste, QStringLiteral("贴图"),
                   QStringLiteral("贴到屏幕 (%1)")
                       .arg(snipaste::platform::primaryShortcutText(QStringLiteral("T")))),
            &QToolButton::clicked, this, [this] { pasteSelection(); });
    connect(
        button(CaptureIcon::Save, QStringLiteral("保存"),
               QStringLiteral("保存 (%1)").arg(snipaste::platform::primaryShortcutText(QStringLiteral("S")))),
        &QToolButton::clicked, this, [this] { saveSelection(); });
    connect(button(CaptureIcon::Finish, QStringLiteral("完成"), QStringLiteral("复制到剪贴板 (Enter)")),
            &QToolButton::clicked, this, [this] { copySelection(); });
    m_outputOptionsButton = button(CaptureIcon::More, QStringLiteral("更多"), QStringLiteral("更多输出操作"));
    m_outputOptionsButton->setFixedWidth(buttonSize);
    m_outputOptionsButton->setProperty("captureActionButton", false);
    m_outputOptionsButton->setVisible(!m_hideOutputOptions);
    connect(m_outputOptionsButton, &QToolButton::clicked, this, [this] {
        showOutputMenu(m_outputOptionsButton->mapToGlobal(QPoint(0, m_outputOptionsButton->height())));
    });

    row->activate();
    actions->adjustSize();

    m_toolbar->installEventFilter(this);
    m_toolOptions->installEventFilter(this);
    // Wheel events over child buttons/sliders are delivered to those widgets,
    // so filtering only the two frames misses the actual toolbar interaction.
    for (QWidget *widget : m_toolbar->findChildren<QWidget *>())
        if (!widget->isWindow())
            widget->installEventFilter(this);

    // Option widgets keep their own bindings and state.
    // Keep additional commands accessible without displacing the reference toolbar actions.
    m_toolbar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_toolbar, &QWidget::customContextMenuRequested, this,
            [this](const QPoint &pos) { showOutputMenu(m_toolbar->mapToGlobal(pos)); });

    m_toolOptions->hide();
    m_toolbar->hide();
    createSizeToolbar();

    connect(m_toolOptionsStack, &QStackedLayout::currentChanged, this, [this](int index) {
        if (!m_toolOptions || !m_toolOptionsStack)
            return;
        if (QWidget *w = m_toolOptionsStack->widget(index))
        {
            Q_UNUSED(w);
            m_annotationOptions->fitCurrentPage();
        }
        if (m_toolbar)
        {
            m_toolbar->adjustSize();
        }
        if (m_toolOptions->isVisible())
        {
            updateToolbarGeometry();
        }
    });
}

void SnipOverlay::setHideOutputOptions(bool enabled)
{
    m_hideOutputOptions = enabled;
    if (m_outputOptionsButton)
        m_outputOptionsButton->setVisible(!enabled);
    updateToolbarGeometry();
}

void SnipOverlay::setShowShareButton(bool enabled)
{
    m_showShareButton = enabled;
    if (m_shareButton)
        m_shareButton->setVisible(enabled);
    updateToolbarGeometry();
}

void SnipOverlay::saveAnnotationPreferences()
{
    if (!m_canvas)
        return;
    auto preferences = m_canvas->toolPreferences();
    preferences.insert(QStringLiteral("groups"), m_annotationToolbar->groups());
    if (preferences == m_annotationPreferences)
        return;
    m_annotationPreferences = preferences;
    emit annotationPreferencesChanged(preferences);
}

void SnipOverlay::confirmSelection()
{
    if (m_selection.isEmpty() || m_canvas)
        return;
    invalidateTargetDetection();
    setHoverSelection({}, false);
    if (!m_toolbar)
        createToolbar();
    // Saved desktops use the same full-frame coordinates as normal captures.
    // A legacy history item without a desktop keeps its original image size.
    const bool historyOverride = !m_selectionImageOverride.isNull();
    QImage image = historyOverride ? m_selectionImageOverride : m_background;
    m_selectionImageOverride = {};
    image.setDevicePixelRatio(1);
    m_canvas = m_preparedCanvas ? m_preparedCanvas : new AnnotationCanvas(image, this);
    m_canvas->setCaptureImage(image, {}, historyOverride ? QSizeF(m_selection.size()) : QSizeF(size()));
    m_canvas->setCanvasFrame(historyOverride ? QPoint() : m_selection.topLeft(),
                             historyOverride ? QSizeF(m_selection.size()) : QSizeF(size()),
                             historyOverride ? QRect() : m_selection);
    m_canvas->setBackgroundVisible(historyOverride);
    m_canvas->setAutoSelectOnCreation(m_autoSelectAnnotations);
    m_canvas->setRememberToolColors(m_rememberToolColors);
    m_canvas->setFreeSelect(m_freeSelect);
    m_canvas->setDisableEraserEditing(m_disableEraserEditing);
    m_canvas->setToolPreferences(m_annotationPreferences);
    const auto groups = m_annotationPreferences.value(QStringLiteral("groups")).toMap();
    if (m_defaultAnnotation == QStringLiteral("矩形"))
        m_canvas->setTool(AnnotationCanvas::Tool::Rectangle);
    else if (m_defaultAnnotation == QStringLiteral("箭头"))
        m_canvas->setTool(AnnotationCanvas::Tool::Arrow);
    m_canvas->setObjectName(QStringLiteral("selectionCanvas"));
    m_canvas->installEventFilter(this);
    m_canvas->setMinimumSize(0, 0);
    m_canvas->setGeometry(m_selection);
    m_canvas->setAttribute(Qt::WA_TranslucentBackground);
    m_canvas->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_canvas->show();
    if (m_selectionBorder)
    {
        m_selectionBorder->show();
        m_selectionBorder->raise();
        m_selectionBorder->update();
    }
    m_toolbar->raise();
    m_sizeToolbar->raise();
    m_annotationToolbar->setCanvas(m_canvas, groups);
    m_selectionConfirmed = true;
    updateToolbarGeometry();
    update();
}

void SnipOverlay::resetSelection()
{
    saveAnnotationPreferences();
    if (m_selectionBorder)
        m_selectionBorder->hide();
    invalidateTargetDetection();
    setHoverSelection({}, false);
    clearOcrOverlay();
    if (!m_toolbar)
        createToolbar();
    m_transformingSelection = false;
    m_movingSelection = false;
    m_resizeEdges = {};
    m_selectionConfirmed = false;
    m_externalDrawing = false;
    m_selection = {};
    m_selectionImageOverride = {};
    m_annotationToolbar->setCanvas(nullptr);
    if (m_preparedCanvas)
    {
        m_preparedCanvas->hide();
        m_preparedCanvas->resetCapture();
        m_preparedCanvas->setObjectName(QStringLiteral("preparedSelectionCanvas"));
    }
    else
    {
        delete m_canvas;
    }
    m_canvas = nullptr;
    m_toolbar->hide();
    m_sizeToolbar->hide();
    m_toolOptions->hide();
    for (auto *b : m_toolbar->findChildren<QToolButton *>())
    {
        QSignalBlocker blocker(b);
        b->setChecked(false);
    }
    update();
}

} // namespace snipaste::ui
