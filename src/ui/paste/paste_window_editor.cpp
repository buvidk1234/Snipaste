#include "ui/paste/paste_window.h"
#include "core/paste/image_transform.h"
#include "platform/keyboard.h"
#include "ui/annotation/annotation_dialog.h"
#include "ui/annotation/annotation_canvas.h"
#include "ui/annotation/toolbar_layout.h"
#include "ui/annotation/annotation_options.h"
#include "ui/clipboard_output.h"
#include "ui/paste/paste_manager.h"
#include "ui/annotation/annotation_toolbar.h"
#include "ui/snip/capture_support.h"
#include "ui/snip/snip_overlay.h"

#include <QApplication>
#include <QButtonGroup>
#include <QContextMenuEvent>
#include <QFileDialog>
#include <QGraphicsEffect>
#include <QGraphicsDropShadowEffect>
#include <QGraphicsProxyWidget>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScreen>
#include <QSignalBlocker>
#include <QStackedLayout>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <memory>
#include <QWheelEvent>

namespace snipaste::ui
{
namespace
{
// The proxy keeps editing coordinates in source pixels while the view applies
// rotation, mirroring and zoom. Text input and shape handles use the same map.
class PasteColorEffect final : public QGraphicsEffect
{
  public:
    bool grayscale = false;
    bool inverted = false;

  protected:
    void draw(QPainter *painter) override
    {
        QPoint offset;
        const QPixmap source = sourcePixmap(Qt::DeviceCoordinates, &offset, NoPad);
        QImage image = core::transformImage(source.toImage(), {0, false, false, grayscale, inverted});
        image.setDevicePixelRatio(source.devicePixelRatio());
        painter->save();
        painter->setWorldTransform(QTransform());
        painter->drawImage(offset, image);
        painter->restore();
    }
};
}

class PasteEditorView final : public QGraphicsView
{
  public:
    explicit PasteEditorView(PasteWindow *owner) : QGraphicsView(owner), m_owner(owner) {}

  protected:
    void drawForeground(QPainter *painter, const QRectF &) override
    {
        painter->save();
        painter->resetTransform();
        if (m_owner->m_selectionThumbnailDragging && m_owner->m_selectionThumbnailMoved)
        {
            const QRect selection = QRect(m_owner->m_selectionThumbnailOrigin,
                                          m_owner->m_selectionThumbnailCurrent).normalized();
            painter->setPen(QPen(QColor(255, 210, 70, 235), 1, Qt::DashLine));
            painter->setBrush(Qt::NoBrush);
            const QRect clipped = selection.intersected(m_owner->rect());
            if (!clipped.isEmpty())
                painter->drawRect(clipped.adjusted(0, 0, -1, -1));
        }
        m_owner->paintBorder(*painter);
        painter->restore();
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (isInteractive() && event->button() == Qt::LeftButton)
            QGraphicsView::mousePressEvent(event);
        else
            m_owner->mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (isInteractive() && !m_owner->m_pressed && !m_owner->m_selectionThumbnailCandidate)
            QGraphicsView::mouseMoveEvent(event);
        else
        {
            m_owner->mouseMoveEvent(event);
            viewport()->setCursor(m_owner->cursor());
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (isInteractive() && !m_owner->m_pressed && !m_owner->m_selectionThumbnailCandidate)
            QGraphicsView::mouseReleaseEvent(event);
        else
            m_owner->mouseReleaseEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (isInteractive())
            QGraphicsView::mouseDoubleClickEvent(event);
        else
            m_owner->mouseDoubleClickEvent(event);
    }

    void wheelEvent(QWheelEvent *event) override
    {
        if (isInteractive())
            QGraphicsView::wheelEvent(event);
        else
            m_owner->wheelEvent(event);
    }

    void contextMenuEvent(QContextMenuEvent *event) override
    {
        m_owner->contextMenuEvent(event);
    }

  private:
    PasteWindow *m_owner;
};

void PasteWindow::createEditor()
{
    if (m_canvas)
        return;
    m_editor = new PasteEditorView(this);
    m_editor->setObjectName(QStringLiteral("pasteEditor"));
    m_editor->setFrameShape(QFrame::NoFrame);
    m_editor->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_editor->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_editor->setStyleSheet(QStringLiteral("QGraphicsView { background: transparent; border: none; }"));
    m_editor->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_editor->setTransformationAnchor(QGraphicsView::NoAnchor);
    m_editor->setResizeAnchor(QGraphicsView::NoAnchor);
    m_editor->installEventFilter(this);
    m_editor->viewport()->installEventFilter(this);
    auto *scene = new QGraphicsScene(m_editor);
    m_editor->setScene(scene);
    m_canvas = new AnnotationCanvas(m_sourceImage);
    m_canvas->setObjectName(QStringLiteral("pasteCanvas"));
    m_canvas->setMinimumSize(0, 0);
    m_canvas->setAttribute(Qt::WA_TranslucentBackground);
    m_canvas->resize(m_sourceImage.size().expandedTo(QSize(1, 1)));
    m_canvas->installEventFilter(this);
    m_canvasProxy = scene->addWidget(m_canvas);
    m_canvasProxy->setGraphicsEffect(new PasteColorEffect);

    m_toolbar = new QFrame(this, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    m_toolbar->setObjectName(QStringLiteral("pasteToolbar"));
    m_toolbar->setAttribute(Qt::WA_TranslucentBackground);
    m_toolbar->setAttribute(Qt::WA_ShowWithoutActivating);
    m_toolbar->setAttribute(Qt::WA_QuitOnClose, false);
    m_toolbar->installEventFilter(this);
    auto *stack = new QVBoxLayout(m_toolbar);
    stack->setContentsMargins(0, 0, 0, 0);
    stack->setSpacing(0);
    auto *actions = new QFrame(m_toolbar);
    actions->setObjectName(QStringLiteral("pasteActions"));
    AnnotationToolbar::styleFloatingFrame(m_toolbar, actions);
    auto *row = new QHBoxLayout(actions);
    row->setContentsMargins(8, 5, 8, 5);
    row->setSpacing(1);
    actions->setFixedHeight(46);
    stack->addWidget(actions);
    m_annotationOptions = new AnnotationOptions(m_toolbar, [this] { updateEditorGeometry(); }, this);
    stack->addWidget(m_annotationOptions, 0, Qt::AlignLeft);
    m_annotationOptions->hide();

    const auto addToolbarShadow = [](QWidget *widget) {
        auto *shadow = new QGraphicsDropShadowEffect(widget);
        shadow->setBlurRadius(12);
        shadow->setOffset(0, 4);
        shadow->setColor(QColor(38, 51, 72, 32));
        widget->setGraphicsEffect(shadow);
    };
    addToolbarShadow(actions);
    addToolbarShadow(m_annotationOptions);
    const int buttonSize = captureToolbarButtonSize(screen()->availableGeometry().width());
    const auto button = [actions, row, buttonSize](CaptureIcon icon, const QString &name, const QString &shortcut) {
        auto *b = new QToolButton(actions);
        b->setObjectName(name);
        b->setAccessibleName(name);
        b->setIcon(captureIcon(icon));
        b->setIconSize(QSize(16, 16));
        b->setFixedSize(buttonSize, buttonSize);
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolTip(shortcut.isEmpty() ? name : QStringLiteral("%1 (%2)").arg(name, shortcut));
        row->addWidget(b);
        return b;
    };
    const auto separator = [actions, row] {
        auto *line = new QFrame(actions);
        line->setFrameShape(QFrame::VLine);
        line->setStyleSheet(QStringLiteral("background: #c4c9cf;"));
        line->setFixedSize(1, 26);
        row->addSpacing(4);
        row->addWidget(line);
        row->addSpacing(4);
    };
    auto *tools = new AnnotationToolbar(m_annotationOptions, button);
    connect(tools, &AnnotationToolbar::toolToggled, this, [this](bool enabled) {
        if (enabled)
            setAnnotationsVisible(true);
        updateEditorGeometry();
        setFocus();
    });
    connect(tools, &AnnotationToolbar::optionsChanged, this, &PasteWindow::updateEditorGeometry);
    separator();
    connect(button(CaptureIcon::Ocr, QStringLiteral("文字识别"), QString()),
            &QToolButton::clicked, this, &PasteWindow::extractText);
    auto *scrollCapture = button(CaptureIcon::Scroll, QStringLiteral("滚动截图"), QString());
    scrollCapture->setToolTip(QStringLiteral("滚动截图：手动滚动后采集当前视口"));
    connect(scrollCapture, &QToolButton::clicked, this, &PasteWindow::startScrollCapture);
#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
    scrollCapture->setEnabled(false);
    scrollCapture->setToolTip(QStringLiteral("当前平台不支持滚动截图"));
#endif
    auto *undo = button(CaptureIcon::Undo, QStringLiteral("撤销"), snipaste::platform::primaryShortcutText(QStringLiteral("Z")));
    auto *redo = button(CaptureIcon::Redo, QStringLiteral("重做"), snipaste::platform::primaryShortcutText(QStringLiteral("Y")));
    tools->bindHistory(undo, redo);
    tools->setCanvas(m_canvas);
    connect(m_canvas, &AnnotationCanvas::historyChanged, this, [this] { rebuildImage(); });
    separator();
    connect(button(CaptureIcon::Cancel, QStringLiteral("取消"), QStringLiteral("Esc")),
            &QToolButton::clicked, this, [this] { setToolbarVisible(false); });
    auto *share = button(CaptureIcon::Share, QStringLiteral("分享"), QString());
    connect(share, &QToolButton::clicked, this,
            [this, share] { showShareMenu(share->mapToGlobal(QPoint(0, share->height()))); });
    connect(button(CaptureIcon::Save, QStringLiteral("保存"), snipaste::platform::primaryShortcutText(QStringLiteral("S"))),
            &QToolButton::clicked, this, &PasteWindow::saveImage);
    auto *copy = button(CaptureIcon::Finish, QStringLiteral("完成"),
                        snipaste::platform::primaryShortcutText(QStringLiteral("C")));
    copy->setToolTip(QStringLiteral("复制到剪贴板 (%1)").arg(snipaste::platform::primaryShortcutText(QStringLiteral("C"))));
    connect(copy,
            &QToolButton::clicked, this, &PasteWindow::copyImage);
    auto *more = button(CaptureIcon::More, QStringLiteral("更多"), QString());
    more->setFixedWidth(buttonSize);
    more->setToolTip(QStringLiteral("更多输出操作"));
    connect(more, &QToolButton::clicked, this, [this, more] {
        auto *menu = new QMenu(m_toolbar);
        menu->setObjectName(QStringLiteral("pasteOutputMenu"));
        menu->setAttribute(Qt::WA_DeleteOnClose);
        populateOutputMenu(menu);
        menu->popup(more->mapToGlobal(QPoint(0, more->height())));
    });
    connect(button(CaptureIcon::FinishEditing, QStringLiteral("完成编辑"), QStringLiteral("Enter / Space / Esc")),
            &QToolButton::clicked, this, [this] { setToolbarVisible(false); });

    row->activate();
    actions->adjustSize();
    connect(m_annotationOptions->stack(), &QStackedLayout::currentChanged, this,
            [this] { updateEditorGeometry(); });
    for (QWidget *widget : m_toolbar->findChildren<QWidget *>())
        if (!widget->isWindow())
            widget->installEventFilter(this);
    m_toolbar->hide();
}

void PasteWindow::setAnnotations(const core::AnnotationDocument &document, const QImage &source)
{
    if (!source.isNull())
        setSourceImage(source);
    createEditor();
    m_canvas->setDocument(document);
    rebuildImage();
}

void PasteWindow::setToolbarVisible(bool visible)
{
    if (visible)
        createEditor();
    if (m_canvas && !visible)
        m_canvas->finishTextInput();
    m_showToolbar = visible;
    if (m_annotationOptions && !visible)
        m_annotationOptions->closePopups();
    rebuildImage();
    updateEditorGeometry();
    if (isVisible())
    {
        activateWindow();
        setFocus();
    }
}

void PasteWindow::setAnnotationsVisible(bool visible)
{
    if (m_canvas)
        m_canvas->finishTextInput();
    m_showAnnotations = visible;
    rebuildImage();
}

void PasteWindow::updateEditorGeometry()
{
    if (!m_editor || !m_canvasProxy || !m_toolbar || !m_annotationOptions)
        return;
    m_editor->setGeometry(rect());
    const QTransform rotation = QTransform().rotate(90 * m_rotationQuarterTurns);
    const QTransform flip = QTransform::fromScale(m_flipHorizontal ? -1 : 1, m_flipVertical ? -1 : 1);
    const QTransform orientation = rotation * flip;
    const QRectF sourceBounds(m_canvas->rect());
    const QRectF bounds = orientation.mapRect(sourceBounds);
    // Normalize the image origin in the same transform used for annotation
    // input, avoiding negative scrollbar rounding after rotation or mirroring.
    m_editor->setSceneRect(sourceBounds);
    m_editor->setTransform(orientation * QTransform::fromTranslate(-bounds.x(), -bounds.y()) *
                          QTransform::fromScale(width() / bounds.width(), height() / bounds.height()));
    const qreal ratio = m_disableDpiScaling ? 1.0 : devicePixelRatioF();
    const bool nativeSize = qAbs(width() * ratio - m_image.width()) < 0.5 &&
                            qAbs(height() * ratio - m_image.height()) < 0.5;
    m_editor->setRenderHint(QPainter::SmoothPixmapTransform, m_smoothScale && !nativeSize);
    auto *effect = static_cast<PasteColorEffect *>(m_canvasProxy->graphicsEffect());
    effect->grayscale = m_grayscale;
    effect->inverted = m_inverted;
    effect->setEnabled(m_grayscale || m_inverted);
    effect->update();
    const auto tools = m_toolbar->findChild<QButtonGroup *>(QStringLiteral("annotationTools"));
    bool activeTool = false;
    if (tools)
        for (auto *button : tools->buttons())
            activeTool |= button->isChecked();
    const bool editing = m_showToolbar && m_showAnnotations && activeTool;
    m_editor->setInteractive(editing);
    m_canvas->setPreviewOnly(!editing);
    m_canvas->setAnnotationsVisible(m_showAnnotations);
    if (!editing)
    {
        setCursor(Qt::ArrowCursor);
        m_editor->viewport()->setCursor(Qt::ArrowCursor);
    }
    m_editor->setVisible(isVisible());
    m_toolbar->setWindowFlag(Qt::WindowStaysOnTopHint, m_alwaysOnTop);
    m_toolbar->setVisible(isVisible() && m_showToolbar && !m_clickThrough);
    if (!m_toolbar->isVisible())
        return;
    if (auto *page = m_annotationOptions->stack()->currentWidget())
    {
        Q_UNUSED(page);
        m_annotationOptions->fitCurrentPage();
    }
    m_toolbar->setFixedHeight(m_toolbar->sizeHint().height());
    updateToolbarPosition();
}

void PasteWindow::updateToolbarPosition()
{
    if (!m_toolbar || !m_toolbar->isVisible())
        return;
    QScreen *target = QGuiApplication::screenAt(frameGeometry().center());
    if (!target)
        target = screen();
    const auto layout = calculateToolbarLayout(target->availableGeometry(), frameGeometry(), m_toolbar->size(), 7);
    m_toolbar->move(layout.actions.topLeft());
}

void PasteWindow::copyImage()
{
    if (m_canvas)
        m_canvas->finishTextInput();
    rebuildImage();
    if (m_pasteManager)
        emit copyRequested(this);
    else
        copyImageToClipboard(m_image, false, ClipboardImageSource::Paste);
}

void PasteWindow::saveImage()
{
    if (m_canvas)
        m_canvas->finishTextInput();
    rebuildImage();
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("保存贴图"), QStringLiteral("snipaste.png"),
        QStringLiteral("PNG 图片 (*.png);;JPEG 图片 (*.jpg *.jpeg)"));
    if (!path.isEmpty())
        m_image.save(path);
}

void PasteWindow::showShareMenu(const QPoint &position)
{
    auto *menu = new QMenu(m_toolbar);
    menu->setObjectName(QStringLiteral("pasteShareMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->addAction(QStringLiteral("复制图像"), this, &PasteWindow::copyImage)->setShortcut(QKeySequence::Copy);
    menu->addAction(QStringLiteral("复制图像文件"), this, [this] {
        m_canvas->finishTextInput();
        rebuildImage();
        copyImageToClipboard(m_image, true, ClipboardImageSource::Paste);
    });
    menu->addAction(QStringLiteral("保存图像…"), this, &PasteWindow::saveImage)->setShortcut(QKeySequence::Save);
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() != QStringLiteral("offscreen"))
        menu->addAction(QStringLiteral("系统分享"), this, [this] {
            m_canvas->finishTextInput();
            rebuildImage();
            if (!showNativeShare(this, m_image))
                copyImageToClipboard(m_image, true, ClipboardImageSource::Paste);
        });
#endif
    menu->popup(position);
}

void PasteWindow::startScrollCapture()
{
    QScreen *target = screen();
    const QRect selection = frameGeometry().translated(-target->geometry().topLeft());
    setToolbarVisible(false);
    hide();
    // Let the pin, shadow and toolbar leave the desktop before recapturing.
    QTimer::singleShot(80, this, [this, target, selection] {
        auto *overlay = new SnipOverlay(target, false, false, selection, this);
        auto editHandoff = std::make_shared<bool>(false);
        const auto createResult = [this](const QImage &image, bool edit) {
            if (image.isNull())
                return;
            auto *result = m_pasteManager ? m_pasteManager->createPaste(image) : new PasteWindow(image);
            if (!m_pasteManager)
                result->showAtCursor();
            if (edit)
                result->setToolbarVisible(true);
        };
        connect(overlay, &SnipOverlay::screenshotCaptured, this,
                [createResult](const QImage &image) { createResult(image, false); });
        connect(overlay, &SnipOverlay::pasteRequested, this,
                [createResult](const QImage &image) { createResult(image, false); });
        connect(overlay, &SnipOverlay::annotateRequested, this,
                [this, editHandoff](const QImage &image) {
                    if (image.isNull())
                        return;
                    *editHandoff = true;
                    QTimer::singleShot(0, this, [this, image] {
                        // This is a separate image-editing window. A hidden
                        // paste window must not become its owner because the
                        // scroll-capture handoff closes the capture layer
                        // immediately before opening the editor.
                        AnnotationDialog dialog(image);
                        dialog.show();
                        dialog.raise();
                        dialog.activateWindow();
                        if (dialog.exec() != QDialog::Accepted)
                        {
                            showExisting();
                            setToolbarVisible(true);
                            return;
                        }

                        const QImage annotated = dialog.resultImage();
                        if (annotated.isNull())
                        {
                            showExisting();
                            setToolbarVisible(true);
                            return;
                        }
                        if (m_pasteManager)
                            m_pasteManager->createPaste(annotated);
                        else
                        {
                            setSourceImage(annotated);
                            showExisting();
                        }
                    });
                });
        connect(overlay, &SnipOverlay::sessionClosed, this, [this, editHandoff] {
            if (*editHandoff)
                return;
            showExisting();
            setToolbarVisible(true);
        });
        overlay->show();
        overlay->startScrollCapture();
    });
}

bool PasteWindow::eventFilter(QObject *watched, QEvent *event)
{
    auto *widget = qobject_cast<QWidget *>(watched);
    if (event->type() == QEvent::Wheel && m_showToolbar && m_canvas &&
        m_editor->isInteractive() && widget &&
        (widget == m_toolbar || m_toolbar->isAncestorOf(widget)))
    {
        QApplication::sendEvent(m_canvas, event);
        return true;
    }
    if (event->type() == QEvent::Close && watched == m_toolbar)
    {
        setToolbarVisible(false);
        event->ignore();
        return true;
    }
    if (event->type() == QEvent::KeyPress)
    {
        auto *key = static_cast<QKeyEvent *>(event);
        const auto modifiers = key->modifiers();
        const bool command = modifiers.testFlag(snipaste::platform::primaryModifier());
        const bool plain = modifiers == Qt::NoModifier;
        const bool tool = (command && key->key() >= Qt::Key_1 && key->key() <= Qt::Key_9) ||
                          (plain && (key->key() == Qt::Key_B || key->key() == Qt::Key_T ||
                                     key->key() == Qt::Key_N || key->key() == Qt::Key_E));
        if ((plain && (key->key() == Qt::Key_Space || key->key() == Qt::Key_Return ||
                       key->key() == Qt::Key_Enter || key->key() == Qt::Key_Escape || key->key() == Qt::Key_Tab)) || tool ||
            (command && (key->key() == Qt::Key_S || key->key() == Qt::Key_W ||
                         (key->key() == Qt::Key_C && !modifiers.testFlag(Qt::ShiftModifier)))))
        {
            keyPressEvent(key);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
} // namespace snipaste::ui
