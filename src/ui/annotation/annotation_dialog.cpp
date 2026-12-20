#include "ui/annotation/annotation_dialog.h"
#include "ui/annotation/annotation_canvas.h"
#include "ui/annotation/annotation_options.h"
#include "ui/clipboard_output.h"
#include "ui/snip/capture_icons.h"

#include <QButtonGroup>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QScrollBar>
#include <QSizePolicy>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#ifdef Q_OS_WIN
#include <QGuiApplication>
#include <windows.h>
#endif

namespace snipaste::ui
{

AnnotationDialog::AnnotationDialog(const QImage &image, QWidget *parent)
    : QDialog(parent), m_imageSize(image.size())
{
    setWindowFlags(Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
                   Qt::WindowMinimizeButtonHint | Qt::WindowMaximizeButtonHint |
                   Qt::WindowCloseButtonHint);
    setWindowTitle(QStringLiteral("编辑截图"));
    resize(1100, 760);
    setMinimumSize(760, 560);
    setSizeGripEnabled(true);
    setStyleSheet(QStringLiteral(
        "QDialog { background: #f4f5f7; }"
        "QFrame#annotationToolbar { background: #f4f5f6; border: 1px solid #d9dfe6; border-radius: 12px; }"
        "QFrame#annotationActions { background: transparent; border: none; border-radius: 0; }"
        "QFrame#captureOptions { background: transparent; border: none; border-radius: 0; }"
        "QToolButton { color: #464c54; background: transparent; border: 1px solid transparent; "
        "border-radius: 8px; padding: 0; }"
        "QFrame#captureOptions QToolButton { icon-size: 20px; border-radius: 6px; }"
        "QToolButton:hover { background: #e9edf1; }"
        "QToolButton:checked { color: #2167c7; background: #e6f0ff; border: 1px solid transparent; }"
        "QToolButton:disabled { color: #aeb7c4; }"
        "QToolButton#annotationFinish { color: #ffffff; background: #20b978; border: none; "
        "border-radius: 8px; padding: 0 10px; }"
        "QToolButton#annotationFinish:hover { background: #19a96c; }"
        "QToolButton#annotationFinish:pressed { background: #148f5a; }"
        "QToolTip { color: #2b3442; background: #ffffff; border: 1px solid #d4d9e1; "
        "padding: 4px 7px; font-size: 11px; }"
        "QScrollArea#annotationCanvasViewport { background: #ffffff; border: 1px solid #e1e6ed; "
        "border-radius: 8px; }"
        "QScrollArea#annotationCanvasViewport QWidget { background: #ffffff; }"));

    m_canvas = new AnnotationCanvas(image);
    m_canvas->setObjectName(QStringLiteral("annotationCanvas"));
    m_canvas->setMinimumSize(0, 0);
    m_canvas->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_canvas->setAttribute(Qt::WA_TranslucentBackground);

    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setObjectName(QStringLiteral("annotationCanvasViewport"));
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setWidgetResizable(false);
    m_scrollArea->setAlignment(Qt::AlignCenter);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scrollArea->setWidget(m_canvas);
    m_scrollArea->viewport()->installEventFilter(this);
    m_canvas->installEventFilter(this);

    auto *toolbar = new QFrame(this);
    toolbar->setObjectName(QStringLiteral("annotationToolbar"));
    auto *toolbarStack = new QVBoxLayout(toolbar);
    toolbarStack->setContentsMargins(0, 0, 0, 0);
    toolbarStack->setSpacing(0);

    auto *actions = new QFrame(toolbar);
    actions->setObjectName(QStringLiteral("annotationActions"));
    actions->setFixedHeight(48);
    auto *row = new QHBoxLayout(actions);
    row->setContentsMargins(8, 7, 8, 7);
    row->setSpacing(3);
    toolbarStack->addWidget(actions);

    const auto addButton = [actions, row](CaptureIcon icon, const QString &name, const QString &tip) {
        auto *button = new QToolButton(actions);
        button->setObjectName(name);
        button->setAccessibleName(name);
        button->setIcon(captureIcon(icon));
        button->setIconSize(QSize(20, 20));
        button->setFixedSize(32, 32);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolTip(tip);
        row->addWidget(button);
        return button;
    };
    const auto addSeparator = [actions, row] {
        row->addSpacing(4);
        auto *line = new QFrame(actions);
        line->setFrameShape(QFrame::VLine);
        line->setStyleSheet(QStringLiteral("background: #dfe4ec;"));
        line->setFixedSize(1, 26);
        row->addWidget(line);
        row->addSpacing(4);
    };

    m_annotationOptions = new AnnotationOptions(toolbar, [this] {
        if (m_canvas)
            m_canvas->refreshToolCursor();
    });
    m_annotationOptions->setCanvas(m_canvas);
    toolbarStack->addWidget(m_annotationOptions, 0, Qt::AlignLeft);

    auto *toolGroup = new QButtonGroup(actions);
    toolGroup->setExclusive(true);
    const auto addTool = [this, addButton, toolGroup](CaptureIcon icon, const QString &name,
                                                      AnnotationCanvas::Tool tool, int page) {
        auto *button = addButton(icon, name, name);
        button->setCheckable(true);
        toolGroup->addButton(button);
        connect(button, &QToolButton::clicked, this, [this, button, tool, page] {
            m_canvas->setTool(tool);
            m_annotationOptions->showPage(page);
            m_annotationOptions->setVisible(true);
            button->setChecked(true);
        });
        return button;
    };

    auto *shapes = addTool(CaptureIcon::Shapes, QStringLiteral("形状"), AnnotationCanvas::Tool::Rectangle, 0);
    addTool(CaptureIcon::Arrow, QStringLiteral("线条"), AnnotationCanvas::Tool::Arrow, 1);
    addTool(CaptureIcon::Pen, QStringLiteral("画笔"), AnnotationCanvas::Tool::Pen, 2);
    addTool(CaptureIcon::Marker, QStringLiteral("荧光笔"), AnnotationCanvas::Tool::Marker, 3);
    addTool(CaptureIcon::Mosaic, QStringLiteral("马赛克"), AnnotationCanvas::Tool::Mosaic, 4);
    addTool(CaptureIcon::Text, QStringLiteral("文字"), AnnotationCanvas::Tool::Text, 5);
    addTool(CaptureIcon::Number, QStringLiteral("序号"), AnnotationCanvas::Tool::Number, 6);
    addTool(CaptureIcon::Magnifier, QStringLiteral("放大镜标注"), AnnotationCanvas::Tool::Magnifier, 7);
    addTool(CaptureIcon::Eraser, QStringLiteral("橡皮擦"), AnnotationCanvas::Tool::Eraser, 8);
    shapes->setChecked(true);
    m_annotationOptions->showPage(0);
    m_annotationOptions->setVisible(true);

    addSeparator();
    auto *undo = addButton(CaptureIcon::Undo, QStringLiteral("撤销"), QStringLiteral("撤销"));
    auto *redo = addButton(CaptureIcon::Redo, QStringLiteral("重做"), QStringLiteral("重做"));
    undo->setEnabled(false);
    redo->setEnabled(false);
    connect(undo, &QToolButton::clicked, m_canvas, &AnnotationCanvas::undo);
    connect(redo, &QToolButton::clicked, m_canvas, &AnnotationCanvas::redo);
    connect(m_canvas, &AnnotationCanvas::historyChanged, this, [this, undo, redo] {
        undo->setEnabled(m_canvas->canUndo());
        redo->setEnabled(m_canvas->canRedo());
    });

    addSeparator();
    auto *zoomOut = addButton(CaptureIcon::Magnifier, QStringLiteral("annotationZoomOut"), QStringLiteral("缩小"));
    zoomOut->setText(QStringLiteral("−"));
    zoomOut->setIcon(QIcon());
    zoomOut->setFont(QFont(QStringLiteral("Segoe UI"), 16));
    auto *zoomLabel = new QLabel(QStringLiteral("100%"), actions);
    zoomLabel->setObjectName(QStringLiteral("annotationZoomValue"));
    zoomLabel->setAlignment(Qt::AlignCenter);
    zoomLabel->setFixedWidth(46);
    zoomLabel->setStyleSheet(QStringLiteral("color: #4b5563; font-size: 11px;"));
    row->addWidget(zoomLabel);
    m_zoomLabel = zoomLabel;
    auto *zoomIn = addButton(CaptureIcon::Magnifier, QStringLiteral("annotationZoomIn"), QStringLiteral("放大"));
    zoomIn->setText(QStringLiteral("+"));
    zoomIn->setIcon(QIcon());
    zoomIn->setFont(QFont(QStringLiteral("Segoe UI"), 16));
    connect(zoomOut, &QToolButton::clicked, this, [this] { setZoom(m_zoom / 1.2); });
    connect(zoomIn, &QToolButton::clicked, this, [this] { setZoom(m_zoom * 1.2); });

    row->addStretch();
    auto *copy = addButton(CaptureIcon::Finish, QStringLiteral("复制"), QStringLiteral("复制"));
    auto *save = addButton(CaptureIcon::Save, QStringLiteral("保存"), QStringLiteral("保存"));
    auto *cancel = addButton(CaptureIcon::Cancel, QStringLiteral("取消"), QStringLiteral("取消"));
    connect(copy, &QToolButton::clicked, this, [this] {
        copyImageToClipboard(resultImage(), false, ClipboardImageSource::Screenshot);
    });
    connect(save, &QToolButton::clicked, this, [this] {
        const QString path = QFileDialog::getSaveFileName(
            this, QStringLiteral("保存标注截图"), QStringLiteral("snipaste-annotated.png"),
            QStringLiteral("PNG 图片 (*.png);;JPEG 图片 (*.jpg *.jpeg)"));
        if (!path.isEmpty())
            resultImage().save(path);
    });
    connect(cancel, &QToolButton::clicked, this, &QDialog::reject);

    auto *finish = addButton(CaptureIcon::FinishEditing, QStringLiteral("annotationFinish"), QStringLiteral("完成"));
    finish->setText(QStringLiteral("完成"));
    finish->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    finish->setFixedWidth(68);
    connect(finish, &QToolButton::clicked, this, &QDialog::accept);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(8);
    layout->addWidget(toolbar);
    layout->addWidget(m_scrollArea, 1);

    setZoom(1.0);
}

#ifdef Q_OS_WIN
void AnnotationDialog::setVisible(bool visible)
{
    QDialog::setVisible(visible);
    if (!visible || !isVisible() || testAttribute(Qt::WA_DontShowOnScreen) ||
        QGuiApplication::platformName() != QStringLiteral("windows"))
        return;

    // A launcher can pass SW_HIDE to the first normal window. Qt then
    // considers the editor visible even though its native window is hidden.
    const auto hwnd = reinterpret_cast<HWND>(winId());
    if (!IsWindowVisible(hwnd))
        ShowWindow(hwnd, SW_SHOWNORMAL);
}
#endif

void AnnotationDialog::setAnnotationOptions(bool rememberColors, bool freeSelect, bool disableEraserEditing)
{
    m_canvas->setRememberToolColors(rememberColors);
    m_canvas->setFreeSelect(freeSelect);
    m_canvas->setDisableEraserEditing(disableEraserEditing);
}

bool AnnotationDialog::event(QEvent *event)
{
    const bool handled = QDialog::event(event);
    if (event->type() == QEvent::Show || event->type() == QEvent::DevicePixelRatioChange)
    {
        // The dialog can move between monitors with different scaling.  The
        // source image remains in physical pixels, so recalculate the logical
        // canvas size after Qt has applied the new window DPR.  Deferring the
        // update also avoids querying a transient DPR before the window handle
        // has been created.
        QTimer::singleShot(0, this, [this] {
            if (m_canvas && m_zoom > 0.0)
                setZoom(m_zoom);
        });
    }
    return handled;
}

void AnnotationDialog::setZoom(qreal zoom)
{
    if (!m_canvas || !m_scrollArea || m_imageSize.isEmpty())
        return;
    const qreal next = qBound<qreal>(0.25, zoom, 4.0);
    qreal devicePixelRatio = devicePixelRatioF();
    if (devicePixelRatio <= 0.0)
        devicePixelRatio = 1.0;
    if (qFuzzyCompare(m_zoom, next) && qFuzzyCompare(m_appliedDevicePixelRatio, devicePixelRatio))
        return;

    const QSize oldSize = m_canvas->size();
    const QSize viewportSize = m_scrollArea->viewport()->size();
    const QPointF viewportCenter(viewportSize.width() / 2.0, viewportSize.height() / 2.0);
    const QPointF scrollOffset(m_scrollArea->horizontalScrollBar()->value(),
                               m_scrollArea->verticalScrollBar()->value());
    QPointF imagePoint(0.5, 0.5);
    if (oldSize.width() > viewportSize.width())
        imagePoint.setX(qBound<qreal>(0.0, (scrollOffset.x() + viewportCenter.x()) / oldSize.width(), 1.0));
    if (oldSize.height() > viewportSize.height())
        imagePoint.setY(qBound<qreal>(0.0, (scrollOffset.y() + viewportCenter.y()) / oldSize.height(), 1.0));

    m_zoom = next;
    m_appliedDevicePixelRatio = devicePixelRatio;
    const QSize scaled(qMax(1, qRound(m_imageSize.width() * m_zoom / devicePixelRatio)),
                       qMax(1, qRound(m_imageSize.height() * m_zoom / devicePixelRatio)));
    m_canvas->setFixedSize(scaled);

    const auto updateScrollBar = [](QScrollBar *bar, qreal point, int content, int viewport) {
        if (content <= viewport)
        {
            bar->setValue(0);
            return;
        }
        const int value = qRound(point * content - viewport / 2.0);
        bar->setValue(qBound(0, value, content - viewport));
    };
    updateScrollBar(m_scrollArea->horizontalScrollBar(), imagePoint.x(), scaled.width(), viewportSize.width());
    updateScrollBar(m_scrollArea->verticalScrollBar(), imagePoint.y(), scaled.height(), viewportSize.height());
    if (m_zoomLabel)
        m_zoomLabel->setText(QStringLiteral("%1%").arg(qRound(m_zoom * 100)));
}

bool AnnotationDialog::eventFilter(QObject *watched, QEvent *event)
{
    if ((watched == m_canvas || (m_scrollArea && watched == m_scrollArea->viewport())) &&
        event->type() == QEvent::Wheel)
    {
        auto *wheel = static_cast<QWheelEvent *>(event);
        int delta = wheel->angleDelta().y();
        if (delta == 0)
            delta = wheel->pixelDelta().y();
        if (delta == 0)
            return true;
        if (wheel->modifiers().testFlag(Qt::ControlModifier))
            setZoom(m_zoom * (delta > 0 ? 1.2 : 1.0 / 1.2));
        else
        {
            QScrollBar *bar = wheel->modifiers().testFlag(Qt::ShiftModifier)
                ? m_scrollArea->horizontalScrollBar() : m_scrollArea->verticalScrollBar();
            bar->setValue(bar->value() - delta);
        }
        event->accept();
        return true;
    }
    return QDialog::eventFilter(watched, event);
}

QImage AnnotationDialog::resultImage() const
{
    m_canvas->finishTextInput();
    return m_canvas->renderedImage();
}

} // namespace snipaste::ui
