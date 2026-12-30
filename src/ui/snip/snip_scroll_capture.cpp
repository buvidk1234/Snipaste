#include "ui/snip/snip_overlay.h"
#include "ui/snip/scroll_capture_session.h"
#include "ui/output/image_output.h"
#include "platform/screen_capture.h"
#include "platform/windows/capture_target.h"
#if defined(Q_OS_MACOS)
#include "platform/macos/capture.h"
#include "platform/macos/system.h"
#include "ui/clipboard_output.h"
#include <QScopeGuard>
#endif
#include "ui/snip/scroll_capture_panel.h"
#include "ui/snip/scroll_capture_preview.h"
#ifdef Q_OS_WIN
#include "platform/windows/window_capture.h"
#endif

#include <QApplication>
#include <QClipboard>
#include <QCursor>
#include <QEventLoop>
#include <QFileDialog>
#include <QFrame>
#include <QGuiApplication>
#include <QMessageBox>
#include <QMetaObject>
#include <QPainter>
#include <QScreen>
#include <QTimer>

#ifdef Q_OS_WIN
#include <qscreen_platform.h>
#include <windows.h>
#endif

namespace snipin::ui {

#ifdef Q_OS_MACOS
class ScrollCaptureOverlay final : public QWidget
{
public:
    explicit ScrollCaptureOverlay(SnipOverlay *overlay) : m_overlay(overlay)
    {
        setObjectName(QStringLiteral("scrollCaptureOverlay"));
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
            | Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_MacAlwaysShowToolWindow);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (m_overlay) {
            QPainter painter(this);
            m_overlay->paintScrollCaptureOverlay(painter);
        }
    }

private:
    QPointer<SnipOverlay> m_overlay;
};
#endif

namespace {

#ifdef Q_OS_WIN
// Qt only receives mouse messages for its own windows. During scrolling
// capture the target belongs to another process, so a low-level mouse hook is
// used solely to notice a wheel or completed scrollbar drag.
QPointer<SnipOverlay> g_scrollInputOverlay;
HWND g_scrollInputTarget = nullptr;
HHOOK g_scrollInputHook = nullptr;
bool g_scrollMouseDown = false;
bool g_scrollMouseDragged = false;
POINT g_scrollMouseDownPoint{};
QRect g_scrollSelectionRect{};

bool isScrollTargetWindow(HWND window)
{
    if (!window || !g_scrollInputTarget)
        return false;
    return window == g_scrollInputTarget || IsChild(g_scrollInputTarget, window)
        || GetAncestor(window, GA_ROOT) == g_scrollInputTarget;
}

LRESULT CALLBACK scrollInputHookProc(int code, WPARAM message, LPARAM data)
{
    if (code == HC_ACTION && g_scrollInputOverlay && data) {
        const auto *mouse = reinterpret_cast<const MSLLHOOKSTRUCT *>(data);
        const HWND window = WindowFromPoint(mouse->pt);
        const bool insideSelection = !g_scrollSelectionRect.isEmpty()
            && g_scrollSelectionRect.contains(QPoint(mouse->pt.x, mouse->pt.y));
        const bool isTarget = isScrollTargetWindow(window) || insideSelection;

        if (message == WM_LBUTTONDOWN) {
            g_scrollMouseDown = isTarget;
            g_scrollMouseDragged = false;
            g_scrollMouseDownPoint = mouse->pt;
        } else if (message == WM_MOUSEMOVE && g_scrollMouseDown) {
            const int dx = mouse->pt.x - g_scrollMouseDownPoint.x;
            const int dy = mouse->pt.y - g_scrollMouseDownPoint.y;
            if (qAbs(dx) >= 4 || qAbs(dy) >= 4)
                g_scrollMouseDragged = true;
        }

        const bool verticalWheel = message == WM_MOUSEWHEEL;
        const bool horizontalWheel = message == WM_MOUSEHWHEEL;
        const bool wheel = verticalWheel || horizontalWheel;
        const bool dragRelease = message == WM_LBUTTONUP && g_scrollMouseDragged;
        if (((wheel && isTarget) && !(mouse->flags & LLMHF_INJECTED)) || dragRelease) {
            int direction = 0;
            if (verticalWheel) {
                // Windows reports a negative wheel delta while the document
                // moves down and a positive delta while it moves up.
                direction = GET_WHEEL_DELTA_WPARAM(mouse->mouseData) < 0 ? 1 : -1;
            } else if (dragRelease) {
                direction = mouse->pt.y >= g_scrollMouseDownPoint.y ? 1 : -1;
            }
            QPointer<SnipOverlay> overlay = g_scrollInputOverlay;
            QMetaObject::invokeMethod(overlay, "scheduleManualScrollCapture",
                                      Qt::QueuedConnection, Q_ARG(int, direction));
        }
        if (message == WM_LBUTTONUP) {
            g_scrollMouseDown = false;
            g_scrollMouseDragged = false;
        }
    }
    return CallNextHookEx(g_scrollInputHook, code, message, data);
}

void installScrollInputHook(SnipOverlay *overlay, HWND target, const QRect &selection)
{
    g_scrollInputOverlay = overlay;
    g_scrollInputTarget = target;
    g_scrollSelectionRect = selection;
    g_scrollInputHook = SetWindowsHookExW(WH_MOUSE_LL, scrollInputHookProc,
                                          nullptr, 0);
    g_scrollMouseDown = false;
    g_scrollMouseDragged = false;
}

void uninstallScrollInputHook(SnipOverlay *overlay)
{
    if (g_scrollInputOverlay != overlay)
        return;
    if (g_scrollInputHook) {
        UnhookWindowsHookEx(g_scrollInputHook);
        g_scrollInputHook = nullptr;
    }
    g_scrollInputTarget = nullptr;
    g_scrollInputOverlay = nullptr;
    g_scrollSelectionRect = {};
    g_scrollMouseDown = false;
    g_scrollMouseDragged = false;
}
#endif

QString captureStatus(const snipin::core::VerticalScrollStitcher &stitcher)
{
    const QSize size = stitcher.size();
    if (size.isEmpty())
        return QStringLiteral("等待采集");
    return QStringLiteral("已采集 %1 次，长图 %2 × %3 px")
        .arg(stitcher.frameCount())
        .arg(size.width())
        .arg(size.height());
}

#ifdef Q_OS_WIN
QRect nativeScreenGeometry(QScreen *screen)
{
    if (!screen)
        return {};
    HMONITOR monitor = nullptr;
    if (const auto *native = screen->nativeInterface<QNativeInterface::QWindowsScreen>())
        monitor = native->handle();
    if (!monitor)
        return {};
    MONITORINFO info{sizeof(MONITORINFO)};
    if (!GetMonitorInfoW(monitor, &info))
        return {};
    return QRect(info.rcMonitor.left, info.rcMonitor.top,
                 info.rcMonitor.right - info.rcMonitor.left,
                 info.rcMonitor.bottom - info.rcMonitor.top);
}

QRect nativeSelectionGeometry(QScreen *screen, const QRect &globalSelection)
{
    if (!screen || globalSelection.isEmpty())
        return globalSelection;
    const QRect logicalScreen = screen->geometry();
    const QRect nativeScreen = nativeScreenGeometry(screen);
    if (logicalScreen.isEmpty() || nativeScreen.isEmpty())
        return globalSelection;
    const qreal scaleX = qreal(nativeScreen.width()) / logicalScreen.width();
    const qreal scaleY = qreal(nativeScreen.height()) / logicalScreen.height();
    const int left = nativeScreen.left()
        + qRound((globalSelection.left() - logicalScreen.left()) * scaleX);
    const int top = nativeScreen.top()
        + qRound((globalSelection.top() - logicalScreen.top()) * scaleY);
    const int right = nativeScreen.left()
        + qRound((qreal(globalSelection.left() - logicalScreen.left())
                  + globalSelection.width()) * scaleX);
    const int bottom = nativeScreen.top()
        + qRound((qreal(globalSelection.top() - logicalScreen.top())
                  + globalSelection.height()) * scaleY);
    return QRect(left, top, qMax(1, right - left), qMax(1, bottom - top));
}

QImage cropScrollViewport(const QImage &window, quintptr targetWindow, QScreen *screen,
                          const QRect &globalSelection)
{
    if (window.isNull())
        return {};
    const HWND windowHandle = reinterpret_cast<HWND>(targetWindow);
    RECT client{};
    POINT clientOrigin{0, 0};
    if (!GetClientRect(windowHandle, &client)
        || !ClientToScreen(windowHandle, &clientOrigin)
        || client.right <= client.left || client.bottom <= client.top)
        return {};
    // GraphicsCaptureItem for an HWND is the client area. Using GetWindowRect
    // here includes the non-client frame and shifts the saved region.
    const QRect windowRect(clientOrigin.x, clientOrigin.y,
                           client.right - client.left, client.bottom - client.top);
    const QRect nativeSelection = nativeSelectionGeometry(screen, globalSelection);
    const QRect local = nativeSelection.translated(-windowRect.topLeft());
    const qreal scaleX = qreal(window.width()) / windowRect.width();
    const qreal scaleY = qreal(window.height()) / windowRect.height();
    const int left = qRound(local.left() * scaleX);
    const int top = qRound(local.top() * scaleY);
    const int right = qRound((qreal(local.left()) + local.width()) * scaleX);
    const int bottom = qRound((qreal(local.top()) + local.height()) * scaleY);
    const QRect pixels(left, top, qMax(1, right - left), qMax(1, bottom - top));
    const QRect clipped = pixels.intersected(window.rect());
    return clipped.isEmpty() ? QImage() : window.copy(clipped);
}
#endif

} // namespace

void SnipOverlay::startScrollCapture()
{
#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
    QMessageBox::information(this, QStringLiteral("滚动截图"),
                             QStringLiteral("当前平台不支持滚动截图。"));
    return;
#else
    if (m_scroll || !m_selectionConfirmed || m_selection.isEmpty())
        return;

    quintptr targetWindow = 0;
    const QRect target = platform::captureTargetAt(
        m_selection.center(), size(), winId(), false,
        m_excludedDetectionProcesses, m_unstableDetectionProcesses, &targetWindow);
    if (!targetWindow || target.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("滚动截图"),
                                 QStringLiteral("没有找到可滚动的目标窗口，请先选中窗口内容。"));
        return;
    }

    auto session = std::make_unique<ScrollCaptureSession>();
    session->screen = QGuiApplication::screenAt(globalSelection().center());
    if (!session->screen)
        session->screen = QGuiApplication::primaryScreen();
    if (!session->screen)
        return;
    session->window = targetWindow;
    session->globalSelection = globalSelection();
    session->originalCursor = QCursor::pos();
#ifdef Q_OS_WIN
    session->windowCapture = std::make_unique<platform::WindowsGraphicsCapture>();
    if (!session->windowCapture->start(targetWindow)) {
        QMessageBox::information(this, QStringLiteral("滚动截图"),
                                 QStringLiteral("当前系统无法启用 Windows Graphics Capture。"));
        return;
    }
#endif
    m_scroll = std::move(session);
    connect(&m_scroll->manualTimer, &QTimer::timeout, this, &SnipOverlay::captureScrollFrame);

    // Bottom floating toolbar with Edit, Save, Cancel, Finish actions
    m_scrollPanel = new ScrollCapturePanel();
    // The first viewport is captured asynchronously. Keep output actions
    // disabled until there is a real stitched image to edit or save.
    m_scrollPanel->setBusy(true);
    connect(m_scrollPanel, &ScrollCapturePanel::editRequested,
            this, &SnipOverlay::editScrollCapture);
    connect(m_scrollPanel, &ScrollCapturePanel::saveRequested,
            this, &SnipOverlay::saveScrollCapture);
    connect(m_scrollPanel, &ScrollCapturePanel::finishRequested,
            this, &SnipOverlay::finishScrollCapture);
    connect(m_scrollPanel, &ScrollCapturePanel::cancelRequested,
            this, &SnipOverlay::cancelScrollCapture);
    connect(m_scrollPanel, &ScrollCapturePanel::captureRequested,
            this, &SnipOverlay::captureScrollFrame);
    connect(m_scrollPanel, &ScrollCapturePanel::autoScrollToggled,
            this, &SnipOverlay::requestAutoScroll);

    // Right-side live preview panel
    m_scrollPreview = new ScrollCapturePreview();
    connect(m_scrollPanel, &ScrollCapturePanel::statusChanged,
            m_scrollPreview, &ScrollCapturePreview::setStatus);
#ifdef Q_OS_MACOS
    connect(m_scrollPanel, &ScrollCapturePanel::statusChanged, this, [this] {
        if (m_scroll)
            updateScrollCaptureLayout();
    });
    m_scrollPanel->setStatus(QStringLiteral("正在采集首屏，请稍候…"));
#endif
    // Hide normal selection toolbars and border resize handles
    m_toolbar->hide();
    if (m_sizeToolbar)
        m_sizeToolbar->hide();
    if (m_toolOptions)
        m_toolOptions->hide();
    if (m_selectionBorder)
        m_selectionBorder->hide();

    // Keep overlay active and update layout
    show();
    raise();
    updateScrollCaptureLayout();

    // Punch out the viewport hole so the underlying window receives mouse input
    applyScrollCaptureWindowRegion();

    m_scrollPreview->show();
    m_scrollPreview->raise();
    m_scrollPanel->show();
    m_scrollPanel->raise();

#ifdef Q_OS_WIN
    installScrollInputHook(this, reinterpret_cast<HWND>(m_scroll->window), m_scroll->globalSelection);
#else
    // A browser's scrollbar and much of its scrollable content can be
    // outside a narrow selection. Only the selected pixels are stitched.
    const QRect window = platform::macWindowBounds(m_scroll->window);
    platform::startMacScrollInputMonitor(this, window.united(m_scroll->globalSelection));
#endif

    // Capture initial frame
    QTimer::singleShot(24, m_scroll.get(), [this] { captureScrollFrame(); });
#endif
}

void SnipOverlay::updateScrollCaptureLayout()
{
    QScreen *screen = m_scroll->screen;
    if (!screen)
        screen = QGuiApplication::screenAt(m_scroll->globalSelection.center());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect bounds = screen ? screen->availableGeometry() : geometry();
    const QRect globalSel = m_scroll->globalSelection.isEmpty() ? globalSelection() : m_scroll->globalSelection;

    if (m_scrollPreview) {
        const int margin = 8;
        const int gap = 18;
        const int previewWidth = 220;
        const int maxPreviewHeight = qMax(1, bounds.height() - margin * 2);
        m_scrollPreview->setPreviewBounds(QSize(previewWidth, maxPreviewHeight));
        const QSize previewSize = m_scrollPreview->size();
        if (!previewSize.isEmpty()) {
            const int rightX = globalSel.right() + gap;
            const int leftX = globalSel.left() - previewSize.width() - gap;
            int previewX = rightX;
            if (rightX + previewSize.width() > bounds.right() - margin
                && leftX >= bounds.left() + margin)
                previewX = leftX;
            const int minPreviewX = bounds.left() + margin;
            const int maxPreviewX = qMax(minPreviewX,
                                        bounds.right() - previewSize.width() - margin);
            previewX = qBound(minPreviewX, previewX, maxPreviewX);
            const int minPreviewY = bounds.top() + margin;
            const int maxPreviewY = qMax(minPreviewY,
                                        bounds.bottom() - previewSize.height() - margin);
            const int previewY = qBound(minPreviewY, globalSel.top(), maxPreviewY);
            const QPoint previewPosition(previewX, previewY);
            if (m_scrollPreview->pos() != previewPosition)
                m_scrollPreview->move(previewPosition);
        }
    }

    if (m_scrollPanel) {
        const int tbW = m_scrollPanel->width();
        const int tbH = m_scrollPanel->height();
        const int minToolbarX = bounds.left() + 8;
        const int maxToolbarX = qMax(minToolbarX, bounds.right() - tbW - 8);
        const int tbX = qBound(minToolbarX,
                               globalSel.center().x() - tbW / 2,
                               maxToolbarX);
        int tbY = globalSel.bottom() + 16;
        if (tbY + tbH > bounds.bottom() - 8)
            tbY = bounds.bottom() - tbH - 8;
        const QPoint toolbarPosition(tbX, tbY);
        if (m_scrollPanel->pos() != toolbarPosition)
            m_scrollPanel->move(toolbarPosition);
    }
}

void SnipOverlay::applyScrollCaptureWindowRegion()
{
#ifdef Q_OS_WIN
    const qreal dpr = devicePixelRatioF();
    const int l = qRound(m_selection.left() * dpr);
    const int t = qRound(m_selection.top() * dpr);
    const int r = qRound((m_selection.right() + 1) * dpr);
    const int b = qRound((m_selection.bottom() + 1) * dpr);
    const int w = qRound(width() * dpr);
    const int h = qRound(height() * dpr);

    HRGN fullRgn = CreateRectRgn(0, 0, w, h);
    HRGN holeRgn = CreateRectRgn(l, t, r, b);
    CombineRgn(fullRgn, fullRgn, holeRgn, RGN_DIFF);
    SetWindowRgn(reinterpret_cast<HWND>(winId()), fullRgn, TRUE);
    DeleteObject(holeRgn);
#elif defined(Q_OS_MACOS)
    // Cocoa masks only clip drawing; hide the capture overlay so native
    // scrolling and scrollbar drags reach the target application.
    hide();
    if (!m_scrollOverlay)
        m_scrollOverlay = new ScrollCaptureOverlay(this);
    m_scrollOverlay->setGeometry(geometry());
    m_scrollOverlay->show();
    m_scrollOverlay->raise();
#endif
}

void SnipOverlay::restoreWindowRegion()
{
#ifdef Q_OS_WIN
    SetWindowRgn(reinterpret_cast<HWND>(winId()), nullptr, TRUE);
#endif
}

void SnipOverlay::scheduleManualScrollCapture(int direction)
{
#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
    Q_UNUSED(direction)
    return;
#else
#ifdef Q_OS_MACOS
    if (!m_scroll || m_scroll->autoRunning || !m_scrollPanel)
        return;
    m_scrollPanel->setBusy(true);
    m_scroll->scheduleManualFrame(direction);
#else
    if (m_scroll && !m_scroll->autoRunning && m_scrollPanel)
        m_scroll->scheduleManualFrame(direction);
#endif
#endif
}

QImage SnipOverlay::captureScrollViewport() const
{
#if defined(Q_OS_MACOS)
    // A desktop-independent window capture excludes our always-visible
    // toolbar and preview, even when the selection fills the screen.
    const QImage window = platform::captureMacWindow(m_scroll->window);
    const QRect pixels = platform::screenCapturePixelRect(
        platform::macWindowBounds(m_scroll->window), window.size(), m_scroll->globalSelection);
    return pixels.isEmpty() ? QImage() : window.copy(pixels);
#elif !defined(Q_OS_WIN)
    return {};
#else
    if (!m_scroll->windowCapture || !m_scroll->windowCapture->isActive())
        return {};
    return cropScrollViewport(m_scroll->windowCapture->latestFrame(), m_scroll->window,
                              m_scroll->screen,
                              m_scroll->globalSelection);
#endif
}

void SnipOverlay::captureScrollFrame()
{
#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
    return;
#else
    if (!m_scroll || m_scroll->busy || !m_scrollPanel)
        return;
#ifdef Q_OS_WIN
    const bool targetExists = IsWindow(reinterpret_cast<HWND>(m_scroll->window));
#else
    const bool targetExists = platform::macWindowExists(m_scroll->window);
#endif
    if (!targetExists) {
        requestAutoScroll(false);
        m_scrollPanel->setStatus(QStringLiteral("目标窗口已关闭。"));
#ifdef Q_OS_MACOS
        m_scroll->inputPending = false;
        m_scroll->matchRetryCount = 0;
        m_scrollPanel->setBusy(!m_scroll->outputReady());
#endif
        return;
    }

    m_scroll->busy = true;
#ifdef Q_OS_MACOS
    m_scrollPanel->setBusy(true);
#endif
    m_scroll->frameDirection = m_scroll->pendingDirection < 0 ? -1 : 1;
    m_scroll->inputPending = false;
    m_scroll->streamAdded = false;
#ifdef Q_OS_WIN
    m_scroll->windowCapture->discardFrames();
#endif
    m_scroll->stability.reset();
    // ScreenCaptureKit can take longer to produce its first sample. Start
    // the motion budget once that sample exists, so setup cannot consume it.
    m_scroll->settleElapsed.invalidate();
    const quint64 generation = ++m_scroll->generation;

#ifdef Q_OS_WIN
    const HWND target = reinterpret_cast<HWND>(m_scroll->window);
    const HWND foreground = GetForegroundWindow();
    const HWND targetRoot = GetAncestor(target, GA_ROOT);
    if (foreground != target && foreground != targetRoot) {
        SetForegroundWindow(target);
        BringWindowToTop(target);
    }
#else
    platform::activateMacWindow(m_scroll->window);
#endif
    QTimer::singleShot(16, m_scroll.get(), [this, generation] { pollScrollCaptureFrame(generation); });
#endif
}

void SnipOverlay::pollScrollCaptureFrame(quint64 generation)
{
    if (!m_scroll || generation != m_scroll->generation || !m_scrollPanel)
        return;
    const QImage frame = captureScrollViewport();
#ifdef Q_OS_WIN
    const QVector<QImage> windows = m_scroll->windowCapture
        ? m_scroll->windowCapture->takeFrames() : QVector<QImage>{};
    bool streamedAdded = false;
    if (!m_scroll->stitcher.size().isEmpty()
        && !(m_scroll->inputPending && m_scroll->pendingDirection != m_scroll->frameDirection)) {
        for (const QImage &window : windows) {
            const QImage viewport = cropScrollViewport(window, m_scroll->window, m_scroll->screen,
                                                       m_scroll->globalSelection);
            if (viewport.isNull())
                continue;
            const auto result = m_scroll->stitcher.append(
                viewport, m_scroll->frameDirection < 0
                    ? core::VerticalScrollStitcher::ScrollDirection::Up
                    : core::VerticalScrollStitcher::ScrollDirection::Down);
            if (result) {
                m_scroll->streamAdded = true;
                streamedAdded = true;
            }
        }
        if (streamedAdded && m_scrollPreview) {
            m_scrollPreview->setCapture(m_scroll->stitcher);
            updateScrollCaptureLayout();
        }
    }
#endif
    if (!m_scroll->settleElapsed.isValid())
        m_scroll->settleElapsed.start();
    const qint64 elapsed = m_scroll->settleElapsed.elapsed();
    if (frame.isNull() || m_scroll->stability.observe(frame, elapsed)) {
        completeScrollCaptureFrame(frame, true);
    } else if (elapsed >= 1000) {
        completeScrollCaptureFrame({}, false);
    } else {
        QTimer::singleShot(16, m_scroll.get(), [this, generation] { pollScrollCaptureFrame(generation); });
    }
}

void SnipOverlay::completeScrollCaptureFrame(const QImage &frame, bool settled)
{
    if (!m_scroll || !m_scrollPanel)
        return;
    const bool streamed = m_scroll->streamAdded;
    m_scroll->streamAdded = false;
    m_scroll->busy = false;
#ifdef Q_OS_MACOS
    // A wheel gesture can arrive while ScreenCaptureKit is settling. Service it
    // even on error or timeout, before allowing output of a stale viewport.
    const auto refresh = qScopeGuard([this] {
        if (!m_scroll || !m_scrollPanel)
            return;
        if (!m_scroll->autoRunning && m_scroll->inputPending && !m_scroll->manualTimer.isActive())
            m_scroll->manualTimer.start(24);
        m_scrollPanel->setBusy(!m_scroll->outputReady());
    });
#else
    m_scrollPanel->setBusy(false);
#endif
    m_scroll->stability.reset();
    if (!settled || frame.isNull()) {
        m_scroll->matchRetryCount = 0;
        if (streamed) {
            m_scrollPanel->setStatus(captureStatus(m_scroll->stitcher));
            if (!m_scroll->autoRunning && m_scroll->inputPending
                && !m_scroll->manualTimer.isActive())
                m_scroll->manualTimer.start(24);
            return;
        }
        requestAutoScroll(false);
#ifdef Q_OS_MACOS
        m_scrollPanel->setStatus(settled ? QStringLiteral("采集失败，点左侧按钮重新采集。")
                                        : QStringLiteral("画面仍在变化，停稳后点左侧按钮补采。"));
#else
        m_scrollPanel->setStatus(settled ? QStringLiteral("采集画面失败，请重试。")
                                        : QStringLiteral("画面仍在滚动或变化，请停稳后重试；已有长图已保留。"));
#endif
        return;
    }
    ++m_scroll->frameCount;
    const bool added = m_scroll->stitcher.append(
        frame, m_scroll->frameDirection < 0
            ? core::VerticalScrollStitcher::ScrollDirection::Up
            : core::VerticalScrollStitcher::ScrollDirection::Down);
    if (added && m_scrollPreview) {
        m_scrollPreview->setCapture(m_scroll->stitcher);
        updateScrollCaptureLayout();
    }
    m_scrollPanel->setStatus(captureStatus(m_scroll->stitcher));

    using Result = core::VerticalScrollStitcher::AppendResult;
    auto result = m_scroll->stitcher.lastResult();
    // A streamed batch can contain valid frames before the final settled
    // frame. Keep an unchanged result coalesced, but preserve NoMatch so a
    // viewport that leaves the already captured area can be reported.
    if (streamed && result == Result::Unchanged)
        result = Result::Added;
    if (result == Result::Added) {
        m_scroll->unchangedAttempts = 0;
        m_scroll->matchRetryCount = 0;
    } else if (result == Result::Unchanged) {
        ++m_scroll->unchangedAttempts;
        m_scroll->matchRetryCount = 0;
        if (m_scroll->autoRunning && m_scroll->unchangedAttempts >= 3) {
            requestAutoScroll(false);
            m_scrollPanel->setStatus(QStringLiteral("内容连续未变化，已暂停；若页面继续加载，可再次开启自动滚动。"));
        }
    } else {
        if ((result == Result::NoMatch || result == Result::Ambiguous)
            && m_scroll->matchRetryCount < 2) {
            ++m_scroll->matchRetryCount;
            const quint64 generation = m_scroll->generation;
            QTimer::singleShot(60, m_scroll.get(), [this, generation] {
                if (!m_scroll || generation != m_scroll->generation)
                    return;
                captureScrollFrame();
            });
            return;
        }
        m_scroll->matchRetryCount = 0;
        requestAutoScroll(false);
        if (result == Result::HeightLimit) {
            m_scrollPanel->setStatus(QStringLiteral("已达到长图高度上限，请完成或保存。"));
        } else if (result == Result::SizeChanged) {
            m_scrollPanel->setStatus(QStringLiteral("采集区域尺寸发生变化，请重新开始滚动截图。"));
        } else if (result == Result::Ambiguous) {
            m_scrollPanel->setStatus(QStringLiteral("内容重复或特征不足，无法可靠拼接；已有长图已保留。"));
        } else {
            m_scrollPanel->setStatus(QStringLiteral("视图已离开已捕获区域，返回中断位置继续滚动。"));
        }
    }
    if (!m_scroll->autoRunning)
    {
        if (m_scroll->inputPending && !m_scroll->manualTimer.isActive())
            m_scroll->manualTimer.start(24);
        return;
    }
    const quint64 generation = m_scroll->generation;
    const bool retryViewport = result == Result::Unchanged;
    QTimer::singleShot(140, m_scroll.get(), [this, generation, retryViewport] {
        if (!m_scroll || generation != m_scroll->generation || !m_scroll->autoRunning)
            return;
        // At the bottom, re-sample without sending more wheel input. This
        // allows a short scroll animation or delayed repaint to complete.
        if (retryViewport)
            captureScrollFrame();
        else
            autoScrollStep();
    });
}

void SnipOverlay::requestAutoScroll(bool enabled)
{
#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
    Q_UNUSED(enabled)
#else
    if (!m_scroll || !m_scrollPanel)
        return;
    m_scroll->autoRunning = enabled;
    if (enabled)
        m_scroll->unchangedAttempts = 0;
    if (enabled)
        m_scroll->pendingDirection = 1;
    if (enabled)
        m_scroll->manualTimer.stop();
    m_scrollPanel->setAutoRunning(enabled);
    if (enabled) {
        m_scrollPanel->setStatus(QStringLiteral("自动滚动中。"));
        if (!m_scroll->busy) {
            if (m_scroll->stitcher.size().isEmpty())
                captureScrollFrame();
            else
                autoScrollStep();
        }
    } else if (!m_scroll->busy) {
        m_scrollPanel->setStatus(captureStatus(m_scroll->stitcher));
    }
#endif
}

void SnipOverlay::autoScrollStep()
{
#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
    return;
#else
    if (!m_scroll || !m_scroll->autoRunning || m_scroll->busy)
        return;
    if (m_scroll->frameCount >= 80) {
        requestAutoScroll(false);
        m_scrollPanel->setStatus(QStringLiteral("已达到自动滚动上限，请手动完成。"));
        return;
    }
    if (!sendScrollStep()) {
        requestAutoScroll(false);
        m_scrollPanel->setStatus(QStringLiteral("无法向目标窗口发送滚动操作。"));
        return;
    }
    captureScrollFrame();
#endif
}

bool SnipOverlay::sendScrollStep() const
{
#ifdef Q_OS_WIN
    return sendScrollStep(-WHEEL_DELTA);
#else
    return sendScrollStep(0);
#endif
}

bool SnipOverlay::sendScrollStep(int wheelDelta) const
{
#ifdef Q_OS_WIN
    const HWND target = reinterpret_cast<HWND>(m_scroll->window);
    if (!IsWindow(target))
        return false;
    SetForegroundWindow(target);
    BringWindowToTop(target);
    const QPoint point = m_scroll->globalSelection.center();
    SetCursorPos(point.x(), point.y());
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = MOUSEEVENTF_WHEEL;
    input.mi.mouseData = static_cast<DWORD>(wheelDelta);
    return SendInput(1, &input, sizeof(INPUT)) == 1;
#elif defined(Q_OS_MACOS)
    return platform::postMacScrollStep(m_scroll->window, m_scroll->globalSelection.center());
#else
    return false;
#endif
}

void SnipOverlay::cleanupScrollCapture()
{
    const QPoint cursor = m_scroll->originalCursor;
    if (m_scrollPreview)
        m_scrollPreview->clear();
    m_scroll.reset();
#ifdef Q_OS_WIN
    uninstallScrollInputHook(this);
#elif defined(Q_OS_MACOS)
    platform::stopMacScrollInputMonitor(this);
#endif
    restoreWindowRegion();

    if (m_scrollPanel) {
        disconnect(m_scrollPanel, nullptr, this, nullptr);
        m_scrollPanel->hide();
        m_scrollPanel->deleteLater();
        m_scrollPanel = nullptr;
    }
    if (m_scrollPreview) {
        m_scrollPreview->hide();
        m_scrollPreview->deleteLater();
        m_scrollPreview = nullptr;
    }
#ifdef Q_OS_MACOS
    if (m_scrollOverlay) {
        m_scrollOverlay->hide();
        m_scrollOverlay->deleteLater();
        m_scrollOverlay = nullptr;
    }
#endif
#ifdef Q_OS_WIN
    if (!cursor.isNull())
        SetCursorPos(cursor.x(), cursor.y());
#elif defined(Q_OS_MACOS)
    QCursor::setPos(cursor);
#else
    Q_UNUSED(cursor)
#endif
}

void SnipOverlay::finishScrollCapture()
{
    if (!m_scroll)
        return;
#ifdef Q_OS_MACOS
    if (!m_scroll->outputReady())
        return;
#endif
    if (m_scrollPreview)
        m_scrollPreview->clear();
    const QImage result = m_scroll->stitcher.takeImage();
    if (result.isNull()) {
        cancelScrollCapture();
        return;
    }

    const QRect savedSelection = m_scroll->globalSelection;
    cleanupScrollCapture();

    completeOutput(result, savedSelection, {});
#ifdef Q_OS_MACOS
    if (!m_clipboardOutputHandled)
        copyImageToClipboard(result, m_copyAsFileMode);
#else
    QApplication::clipboard()->setImage(result);
#endif
    close();
}

void SnipOverlay::editScrollCapture()
{
    if (!m_scroll)
        return;
#ifdef Q_OS_MACOS
    if (!m_scroll->outputReady())
        return;
#endif
    if (m_scroll->busy || m_scroll->stitcher.size().isEmpty()) {
        if (m_scrollPanel)
            m_scrollPanel->setStatus(QStringLiteral("长图仍在生成，请稍候。"));
        return;
    }
    if (m_scrollPreview)
        m_scrollPreview->clear();
    const QImage result = m_scroll->stitcher.takeImage();
    if (result.isNull()) {
        if (m_scrollPanel)
            m_scrollPanel->setStatus(QStringLiteral("长图仍在生成，请稍候。"));
        return;
    }

    const QRect savedSelection = m_scroll->globalSelection;
    cleanupScrollCapture();

    // Hide the topmost overlay before opening the editor. Close the session
    // after the receiver has handled the image so the next capture can start.
    emit selectionCaptured(savedSelection);
    hide();
    QPointer<SnipOverlay> overlay(this);
    emit annotateRequested(result);
    if (overlay)
        overlay->close();
}

void SnipOverlay::saveScrollCapture()
{
    if (!m_scroll)
        return;
#ifdef Q_OS_MACOS
    if (!m_scroll->outputReady())
        return;
#endif
    // Keep the session alive while the native save dialog is open. Cancelling
    // or failing to save should return to the same stitched preview instead
    // of closing the capture and losing the accumulated image.
    const QImage result = m_scroll->stitcher.image();
    if (result.isNull()) {
        cancelScrollCapture();
        return;
    }

    const QPointer<ScrollCaptureSession> session(m_scroll.get());
    QString path = QFileDialog::getSaveFileName(
        nullptr,
        QStringLiteral("保存长截图"),
        outputFileName(),
        QStringLiteral("PNG 图片 (*.png);;JPEG 图片 (*.jpg *.jpeg);;所有文件 (*.*)"));
    if (!session)
        return;
    const auto saved = saveCaptureImage(result, path, m_outputImageQuality);
    if (saved != OutputResult::Success) {
        if (m_scrollPanel)
            m_scrollPanel->setStatus(saved == OutputResult::Cancelled ? captureStatus(m_scroll->stitcher)
                                                                      : QStringLiteral("保存失败，请重试。"));
        return;
    }

    const QRect savedSelection = m_scroll->globalSelection;
    cleanupScrollCapture();
    emit fileSaved(path);
    completeOutput(result, savedSelection, {});
#ifdef Q_OS_MACOS
    if (!m_clipboardOutputHandled)
        copyImageToClipboard(result, m_copyAsFileMode);
#else
    QApplication::clipboard()->setImage(result);
#endif
    close();
}

void SnipOverlay::cancelScrollCapture()
{
    if (!m_scroll)
        return;
    cleanupScrollCapture();

    show();
    raise();
    activateWindow();
    setFocus();
    if (m_selectionBorder)
        m_selectionBorder->show();
    m_toolbar->show();
    updateToolbarGeometry();
    update();
}

} // namespace snipin::ui
