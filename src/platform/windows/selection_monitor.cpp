#include "platform/windows/selection_monitor.h"

#include <QClipboard>
#include <QCursor>
#include <QDebug>
#include <QGuiApplication>
#include <QMimeData>
#include <QTimer>
#include <QUrl>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace snipaste::platform
{
namespace
{
#ifdef Q_OS_WIN
SelectionMonitor *g_monitor = nullptr;
HHOOK g_mouseHook = nullptr;
POINT g_dragStart{};
bool g_dragging = false;

struct ClipboardSnapshot
{
    QString text;
    QString html;
    QList<QUrl> urls;
    bool hasText = false;
    bool hasHtml = false;
    bool hasUrls = false;
    bool hasImage = false;
    bool restorable = true;
};

ClipboardSnapshot snapshotClipboard()
{
    ClipboardSnapshot snapshot;
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData(QClipboard::Clipboard);
    if (!mime)
        return snapshot;
    snapshot.hasText = mime->hasText();
    snapshot.hasHtml = mime->hasHtml();
    snapshot.hasUrls = mime->hasUrls();
    snapshot.hasImage = mime->hasImage();
    if (snapshot.hasText)
        snapshot.text = mime->text();
    if (snapshot.hasHtml)
        snapshot.html = mime->html();
    if (snapshot.hasUrls)
        snapshot.urls = mime->urls();
    // Restoring a large screenshot from the GUI thread can block the
    // application while another process owns the clipboard. Leave image
    // clipboard content alone and let the user's copy complete normally.
    if (snapshot.hasImage)
        snapshot.restorable = false;
    return snapshot;
}

void restoreClipboard(const ClipboardSnapshot &snapshot)
{
    if (!snapshot.restorable)
        return;
    if (!snapshot.hasText && !snapshot.hasHtml && !snapshot.hasUrls && !snapshot.hasImage)
    {
        QGuiApplication::clipboard()->clear(QClipboard::Clipboard);
        return;
    }
    auto *mime = new QMimeData;
    if (snapshot.hasText)
        mime->setText(snapshot.text);
    if (snapshot.hasHtml)
        mime->setHtml(snapshot.html);
    if (snapshot.hasUrls)
        mime->setUrls(snapshot.urls);
    QGuiApplication::clipboard()->setMimeData(mime, QClipboard::Clipboard);
}

void sendCopyShortcut()
{
    INPUT input[4]{};
    input[0].type = INPUT_KEYBOARD;
    input[0].ki.wVk = VK_CONTROL;
    input[1].type = INPUT_KEYBOARD;
    input[1].ki.wVk = 'C';
    input[2] = input[1];
    input[2].ki.dwFlags = KEYEVENTF_KEYUP;
    input[3] = input[0];
    input[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, input, sizeof(INPUT));
}

LRESULT CALLBACK lowLevelMouseProc(int code, WPARAM message, LPARAM data)
{
    if (code == HC_ACTION && g_monitor && g_monitor->isActive())
    {
        const auto *event = reinterpret_cast<const MSLLHOOKSTRUCT *>(data);
        if (message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN || message == WM_MBUTTONDOWN)
        {
            QMetaObject::invokeMethod(g_monitor, [] {
                if (g_monitor && g_monitor->isActive())
                    emit g_monitor->mousePressed(QCursor::pos());
            }, Qt::QueuedConnection);
        }
        if (message == WM_LBUTTONDOWN)
        {
            g_dragStart = event->pt;
            g_dragging = true;
        }
        else if (message == WM_LBUTTONUP && g_dragging)
        {
            g_dragging = false;
            const int dx = event->pt.x - g_dragStart.x;
            const int dy = event->pt.y - g_dragStart.y;
            if (dx * dx + dy * dy > 16)
            {
                const QPoint position(event->pt.x, event->pt.y);
                QMetaObject::invokeMethod(
                    g_monitor, [position] { g_monitor->captureSelection(position); }, Qt::QueuedConnection);
            }
        }
    }
    return CallNextHookEx(g_mouseHook, code, message, data);
}
#endif
} // namespace

SelectionMonitor::SelectionMonitor(QObject *parent) : QObject(parent) {}

SelectionMonitor::~SelectionMonitor()
{
    stop();
}

void SelectionMonitor::start()
{
#ifdef Q_OS_WIN
    if (m_active)
        return;
    g_monitor = this;
    g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, lowLevelMouseProc, GetModuleHandleW(nullptr), 0);
    if (!g_mouseHook)
    {
        qWarning() << "failed to install global selection mouse hook" << GetLastError();
        g_monitor = nullptr;
        return;
    }
    m_active = true;
    qInfo() << "global selection mouse hook enabled";
#endif
}

void SelectionMonitor::stop()
{
#ifdef Q_OS_WIN
    if (g_mouseHook)
    {
        UnhookWindowsHookEx(g_mouseHook);
        g_mouseHook = nullptr;
    }
    if (g_monitor == this)
        g_monitor = nullptr;
#endif
    m_active = false;
}

void SelectionMonitor::captureSelection(const QPoint &screenPosition)
{
#ifdef Q_OS_WIN
    if (!m_active)
        return;
    HWND foreground = GetForegroundWindow();
    if (!foreground)
        return;
    DWORD processId = 0;
    GetWindowThreadProcessId(foreground, &processId);
    if (processId == GetCurrentProcessId())
        return;

    // MSLLHOOKSTRUCT::pt is expressed in native screen pixels.  Qt window
    // geometry uses the current process' screen coordinate space, which can
    // be logical pixels on a scaled display.  Read the cursor position from
    // Qt on the GUI thread so the popup and QScreen use the same coordinates.
    const QPoint cursorPosition = QCursor::pos();
    const QPoint popupPosition = QGuiApplication::screenAt(cursorPosition) ? cursorPosition : screenPosition;

    const ClipboardSnapshot before = snapshotClipboard();
    const DWORD sequence = GetClipboardSequenceNumber();
    sendCopyShortcut();
    QTimer::singleShot(90, this, [this, before, sequence, popupPosition] {
        if (!m_active)
            return;
        const DWORD after = GetClipboardSequenceNumber();
        if (after == sequence)
            return;
        const QString text = QGuiApplication::clipboard()->text(QClipboard::Clipboard).trimmed();
        if (text.isEmpty() || text.size() > 2000)
            return;
        // A second clipboard update usually means the user pressed Ctrl+C
        // after the selection. Keep that newer copy operation intact.
        if (before.restorable && after == sequence + 1)
            restoreClipboard(before);
        emit selectionCaptured(text, popupPosition);
    });
#else
    Q_UNUSED(screenPosition)
#endif
}

} // namespace snipaste::platform
