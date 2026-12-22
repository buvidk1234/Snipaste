#include "platform/windows/selection_monitor.h"

#include <QCursor>
#include <QDebug>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QRectF>
#include <QtConcurrent/QtConcurrentRun>

#ifdef Q_OS_WIN
#include "platform/ocr_service.h"
#include "platform/screen_capture.h"
#include <optional>
#include <windows.h>
#include <UIAutomation.h>
#include <wrl/client.h>
#endif

namespace snipaste::platform
{
#ifdef Q_OS_WIN
namespace
{
using Microsoft::WRL::ComPtr;
SelectionMonitor *g_monitor = nullptr;
HHOOK g_mouseHook = nullptr;

// No value means the selection was rejected, not merely absent on this element.
std::optional<QString> readRange(IUIAutomationTextPattern *pattern, POINT point, bool hover,
                                 bool requireHit = false)
{
    ComPtr<IUIAutomationTextRange> range;
    if (hover)
    {
        if (FAILED(pattern->RangeFromPoint(point, &range)) || !range ||
            FAILED(range->ExpandToEnclosingUnit(TextUnit_Word)))
            return {};
    }
    else
    {
        ComPtr<IUIAutomationTextRangeArray> ranges;
        int count = 0;
        if (FAILED(pattern->GetSelection(&ranges)) || !ranges ||
            FAILED(ranges->get_Length(&count)) || !count)
            return QString();
        if (count != 1 || FAILED(ranges->GetElement(0, &range)) || !range)
            return std::nullopt;
    }
    if (hover || requireHit)
    {
        // A focused document may still have an unrelated selection elsewhere.
        SAFEARRAY *bounds = nullptr;
        if (FAILED(range->GetBoundingRectangles(&bounds)) || !bounds)
            return QString();
        bool inside = false;
        double *values = nullptr;
        if (SUCCEEDED(SafeArrayAccessData(bounds, reinterpret_cast<void **>(&values))))
        {
            for (ULONG i = 0; i + 3 < bounds->rgsabound[0].cElements; i += 4)
                if (QRectF(values[i], values[i + 1], values[i + 2], values[i + 3]).contains(point.x, point.y))
                    inside = true;
            SafeArrayUnaccessData(bounds);
        }
        SafeArrayDestroy(bounds);
        if (!inside)
            return QString();
    }
    BSTR raw = nullptr;
    const int limit = hover ? 80 : 2000;
    if (FAILED(range->GetText(limit + 1, &raw)) || !raw)
        return QString();
    QString text = QString::fromWCharArray(raw, SysStringLen(raw));
    SysFreeString(raw);
    if (text.size() > limit)
        return std::nullopt;
    text = text.trimmed();
    if (hover)
    {
        static const QRegularExpression word(QStringLiteral(R"(^[\p{L}\p{M}]+(?:[-'’][\p{L}\p{M}]+)*$)"));
        if (!word.match(text).hasMatch())
            return {};
    }
    return text;
}

QString readHoveredWord(HWND window, QPoint point)
{
    const qreal scale = GetDpiForWindow(window) / 96.0;
    const int radius = qRound(18 * scale);
    const int margin = qRound(180 * scale);
    RECT client{};
    if (window != GetForegroundWindow() || !GetClientRect(window, &client))
        return {};
    MapWindowPoints(window, nullptr, reinterpret_cast<POINT *>(&client), 2);
    const QRect area = QRect(point.x() - margin, point.y() - radius, 2 * margin, radius * 2)
                           .intersected(QRect(client.left, client.top, client.right - client.left,
                                              client.bottom - client.top));
    if (!area.contains(point))
        return {};

    const QImage image = captureNativeRect(area);
    if (image.isNull())
        return {};
    const auto result = OcrService::recognizeScreenText(
        image.scaled(image.size() * 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    return result.textAt((point - area.topLeft()) * 2);
}

QString readText(POINT point, bool hover, HWND foreground, SelectionTarget &target)
{
    ComPtr<IUIAutomation> automation;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&automation))))
        return {};
    ComPtr<IUIAutomation2> options;
    if (SUCCEEDED(automation.As(&options)))
    {
        options->put_ConnectionTimeout(200);
        options->put_TransactionTimeout(200);
    }
    ComPtr<IUIAutomationElement> element;
    if (FAILED(automation->ElementFromPoint(point, &element)) || !element)
        return {};
    ComPtr<IUIAutomationTreeWalker> walker;
    automation->get_ControlViewWalker(&walker);
    bool canReadText = false;
    bool inTable = false;
    bool hasTextPattern = false;
    for (int depth = 0; element && depth < 12; ++depth)
    {
        BOOL password = FALSE;
        int pid = 0;
        if (FAILED(element->get_CurrentIsPassword(&password)) || password ||
            FAILED(element->get_CurrentProcessId(&pid)) || DWORD(pid) == GetCurrentProcessId())
            return {};
        CONTROLTYPEID type = 0;
        element->get_CurrentControlType(&type);
        if (depth == 0)
            canReadText = type == UIA_WindowControlTypeId || type == UIA_PaneControlTypeId ||
                            type == UIA_CustomControlTypeId || type == UIA_DocumentControlTypeId ||
                            type == UIA_TextControlTypeId;
        inTable = inTable || type == UIA_DataItemControlTypeId || type == UIA_TableControlTypeId ||
                  type == UIA_DataGridControlTypeId;
        ComPtr<IUIAutomationTextPattern> pattern;
        if (SUCCEEDED(element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&pattern))) && pattern)
        {
            hasTextPattern = true;
            // A cell can expose TextPattern while its parent document owns the selection.
            const auto text = readRange(pattern.Get(), point, hover);
            if (!text || hover || !text->isEmpty())
                return text.value_or(QString());
        }
        UIA_HWND handle = nullptr;
        if (SUCCEEDED(element->get_CurrentNativeWindowHandle(&handle)) && handle == foreground)
            break;
        ComPtr<IUIAutomationElement> parent;
        if (!walker || FAILED(walker->GetParentElement(element.Get(), &parent)))
            break;
        element = parent;
    }
    if (!hover)
    {
        ComPtr<IUIAutomationElement> focus;
        if (FAILED(automation->GetFocusedElement(&focus)) || !focus)
            return {};
        BOOL password = FALSE;
        int pid = 0;
        DWORD foregroundPid = 0;
        GetWindowThreadProcessId(foreground, &foregroundPid);
        if (FAILED(focus->get_CurrentIsPassword(&password)) || password ||
            FAILED(focus->get_CurrentProcessId(&pid)) || DWORD(pid) != foregroundPid)
            return {};
        ComPtr<IUIAutomationTextPattern> pattern;
        if (SUCCEEDED(focus->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&pattern))) && pattern)
        {
            hasTextPattern = true;
            const auto text = readRange(pattern.Get(), point, false, true);
            if (!text || !text->isEmpty())
                return text.value_or(QString());
        }
    }
    if (!inTable && (hasTextPattern || !canReadText))
        return {};
    if (hover)
        return readHoveredWord(foreground, {point.x, point.y});

    // Only offer the bubble here. Copying at mouse-up races a user's own Ctrl+C.
    const auto current = SelectionTarget::foreground();
    if (current.window == reinterpret_cast<quintptr>(foreground))
        target = current;
    return {};
}

LRESULT CALLBACK lowLevelMouseProc(int code, WPARAM message, LPARAM data)
{
    if (code == HC_ACTION && g_monitor && g_monitor->isActive() &&
        (message == WM_LBUTTONDOWN || message == WM_LBUTTONUP ||
         message == WM_RBUTTONDOWN || message == WM_MBUTTONDOWN))
    {
        const auto *event = reinterpret_cast<const MSLLHOOKSTRUCT *>(data);
        const QPoint native(event->pt.x, event->pt.y);
        const DWORD time = event->time;
        QMetaObject::invokeMethod(g_monitor, [message, native, time] {
            if (g_monitor && g_monitor->isActive())
                g_monitor->handleButton(message == WM_LBUTTONDOWN || message == WM_LBUTTONUP,
                                        message == WM_LBUTTONUP, native, time);
        }, Qt::QueuedConnection);
    }
    return CallNextHookEx(g_mouseHook, code, message, data);
}
} // namespace
#endif

SelectionMonitor::SelectionMonitor(QObject *parent) : QObject(parent)
{
    m_hoverTimer.setInterval(120);
    connect(&m_hoverTimer, &QTimer::timeout, this, [this] {
        const auto point = QCursor::pos();
        if (point != m_lastPos || QGuiApplication::mouseButtons() || m_dragging)
        {
            m_lastPos = point;
            m_ticks = 0;
        }
        else if (m_ticks < 5 && ++m_ticks == 5)
            captureSelection(true);
    });
}

SelectionMonitor::~SelectionMonitor()
{
    stop();
}

void SelectionMonitor::start(bool selection, bool hover)
{
#ifdef Q_OS_WIN
    ++m_request;
    m_selection = selection;
    if (!m_active)
    {
        g_monitor = this;
        g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, lowLevelMouseProc, GetModuleHandleW(nullptr), 0);
        if (!g_mouseHook)
        {
            qWarning() << "failed to install selection mouse hook" << GetLastError();
            g_monitor = nullptr;
            return;
        }
        m_active = true;
    }
    if (hover)
        m_hoverTimer.start();
    else
        m_hoverTimer.stop();
#else
    Q_UNUSED(selection)
    Q_UNUSED(hover)
#endif
}

void SelectionMonitor::stop()
{
#ifdef Q_OS_WIN
    if (g_monitor == this)
    {
        UnhookWindowsHookEx(g_mouseHook);
        g_mouseHook = nullptr;
        g_monitor = nullptr;
    }
#endif
    ++m_request;
    m_hoverTimer.stop();
    m_dragging = false;
    m_active = false;
}

void SelectionMonitor::handleButton(bool left, bool release, QPoint native, quint32 time)
{
#ifdef Q_OS_WIN
    m_ticks = 5;
    m_lastPos = QCursor::pos();
    if (!release)
    {
        ++m_request;
        emit mousePressed(m_lastPos);
        m_dragging = left;
        m_doubleClick = left && m_lastClick && time - m_lastClick <= GetDoubleClickTime() &&
                        qAbs(native.x() - m_start.x()) <= GetSystemMetrics(SM_CXDOUBLECLK) / 2 &&
                        qAbs(native.y() - m_start.y()) <= GetSystemMetrics(SM_CYDOUBLECLK) / 2;
        m_start = native;
        m_lastClick = left && !m_doubleClick ? time : 0;
        return;
    }
    const bool drag = m_dragging && (native - m_start).manhattanLength() > 4;
    m_dragging = false;
    if (m_selection && (drag || m_doubleClick))
    {
        // Sample before the delay. A double-click alone can be on empty window chrome.
        CURSORINFO cursor{sizeof(cursor)};
        const bool allowCopyFallback = drag || (GetCursorInfo(&cursor) && (cursor.flags & CURSOR_SHOWING) &&
                                                cursor.hCursor == LoadCursorW(nullptr, IDC_IBEAM));
        const auto request = m_request;
        QTimer::singleShot(35, this, [this, request, native, allowCopyFallback] {
            if (request == m_request)
                captureSelection(false, native, allowCopyFallback);
        });
    }
#else
    Q_UNUSED(left)
    Q_UNUSED(release)
    Q_UNUSED(native)
    Q_UNUSED(time)
#endif
}

void SelectionMonitor::captureSelection(bool hover, QPoint native, bool allowCopyFallback)
{
#ifdef Q_OS_WIN
    POINT point{native.x(), native.y()};
    if (!m_active || (hover && !GetCursorPos(&point)))
        return;
    const auto foreground = GetForegroundWindow();
    const QPoint end(point.x, point.y);
    const bool singleWord = hover || m_doubleClick;
    // The release point can be in cell padding or under another selection toolbar.
    if (!singleWord && qAbs(end.y() - m_start.y()) <= 16)
    {
        const QPoint middle = (m_start + end) / 2;
        point = {middle.x(), middle.y()};
    }
    const auto window = WindowFromPoint(point);
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (!pid || pid == GetCurrentProcessId() || GetAncestor(window, GA_ROOT) != foreground)
        return;
    const QPoint position = QCursor::pos();
    const auto request = ++m_request;
    QtConcurrent::run([point, hover, foreground] {
        std::pair<QString, SelectionTarget> result;
        if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
        {
            result.first = readText(point, hover, foreground, result.second);
            CoUninitialize();
        }
        return result;
    }).then(this, [this, request, hover, foreground, position, allowCopyFallback](
                     const std::pair<QString, SelectionTarget> &result) {
        const auto &[text, target] = result;
        if (request != m_request || !m_active || (text.isEmpty() && (!allowCopyFallback || !target.window)) ||
            foreground != GetForegroundWindow() || (hover && QCursor::pos() != position))
            return;
        emit selectionCaptured(text, position, hover, target);
    });
#else
    Q_UNUSED(hover)
    Q_UNUSED(native)
    Q_UNUSED(allowCopyFallback)
#endif
}

} // namespace snipaste::platform
