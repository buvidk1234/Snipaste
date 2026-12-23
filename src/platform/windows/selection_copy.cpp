#include "platform/windows/selection_monitor.h"

#ifdef Q_OS_WIN
#include <QScopeGuard>
#include <mutex>
#include <vector>
#include <windows.h>
#endif

namespace snipaste::platform
{
#ifdef Q_OS_WIN
namespace
{
bool shortcutBusy()
{
    for (int key : {VK_CONTROL, VK_SHIFT, VK_MENU, VK_LWIN, VK_RWIN, int('C'), VK_INSERT})
        if (GetAsyncKeyState(key) & 0x8000)
            return true;
    return false;
}

bool conflictingInput(DWORD sent)
{
    LASTINPUTINFO last{sizeof(last)};
    if (!GetLastInputInfo(&last) || shortcutBusy())
        return true;
    if (LONG(last.dwTime - sent) <= 0)
        return false;

    // Hovering over the bubble can produce more mouse movement during Ctrl+C.
    // Only accept a matching Windows move event, never a time-based grace period.
    POINT cursor{};
    if (!GetCursorPos(&cursor) || (GetAsyncKeyState(VK_LBUTTON) & 0x8000) ||
        (GetAsyncKeyState(VK_RBUTTON) & 0x8000))
        return true;
    MOUSEMOVEPOINT point{cursor.x & 0xffff, cursor.y & 0xffff};
    MOUSEMOVEPOINT move{};
    return GetMouseMovePointsEx(sizeof(point), &point, &move, 1, GMMP_USE_DISPLAY_POINTS) != 1 ||
           move.time != last.dwTime;
}

// Keep only formats that can be restored independently of the original owner.
// If any format cannot be backed up safely, do not send a copy shortcut.
struct ClipboardSnapshot
{
    std::vector<std::pair<UINT, HGLOBAL>> formats;
    DWORD sequence = 0;

    ~ClipboardSnapshot()
    {
        for (const auto &[format, data] : formats)
            if (data)
                GlobalFree(data);
    }

    bool save(HWND owner, std::stop_token token)
    {
        // Let the pointer settle before sending Ctrl+C.
        const DWORD started = GetTickCount();
        const DWORD initialSequence = GetClipboardSequenceNumber();
        for (;;)
        {
            LASTINPUTINFO last{sizeof(last)};
            if (token.stop_requested() || !GetLastInputInfo(&last))
                return false;
            const DWORD now = GetTickCount();
            if (now - started >= 600)
                return false;
            if (LONG(now - last.dwTime) >= 80 && OpenClipboard(owner))
                break;
            Sleep(5);
        }
        const auto close = qScopeGuard([] { CloseClipboard(); });
        if (GetClipboardSequenceNumber() != initialSequence)
            return false;
        SIZE_T remaining = 32 * 1024 * 1024;
        UINT format = 0;
        for (;;)
        {
            SetLastError(ERROR_SUCCESS);
            format = EnumClipboardFormats(format);
            if (!format)
            {
                if (GetLastError() != ERROR_SUCCESS)
                    return false;
                sequence = GetClipboardSequenceNumber();
                return true;
            }
            // Windows can synthesize a bitmap from a saved DIB.
            if (format == CF_BITMAP && (IsClipboardFormatAvailable(CF_DIB) || IsClipboardFormatAvailable(CF_DIBV5)))
                continue;
            if (format < 0xc000 && format != CF_UNICODETEXT && format != CF_TEXT && format != CF_OEMTEXT &&
                format != CF_LOCALE && format != CF_DIB && format != CF_DIBV5 && format != CF_HDROP)
                return false;
            const auto data = GetClipboardData(format);
            const SIZE_T size = data ? GlobalSize(data) : 0;
            if (!size || size > remaining)
                return false;
            const auto duplicate = OleDuplicateData(data, format, GMEM_MOVEABLE);
            if (!duplicate)
                return false;
            formats.emplace_back(format, duplicate);
            remaining -= size;
        }
    }

    void restore()
    {
        if (!EmptyClipboard())
            return;
        for (auto &[format, data] : formats)
            if (SetClipboardData(format, data))
                data = nullptr; // Windows now owns this handle.
    }
};

QString clipboardText(HANDLE data)
{
    const auto *text = static_cast<const wchar_t *>(GlobalLock(data));
    if (!text)
        return {};
    const auto unlock = qScopeGuard([data] { GlobalUnlock(data); });
    const auto length = wcsnlen(text, qMin<SIZE_T>(GlobalSize(data) / sizeof(wchar_t), 2001));
    return length <= 2000 ? QString::fromWCharArray(text, int(length)).trimmed() : QString();
}
} // namespace
#endif

SelectionTarget SelectionTarget::foreground()
{
#ifdef Q_OS_WIN
    const HWND window = GetForegroundWindow();
    DWORD pid = 0;
    const DWORD thread = GetWindowThreadProcessId(window, &pid);
    GUITHREADINFO info{sizeof(info)};
    if (thread && pid != GetCurrentProcessId() && GetGUIThreadInfo(thread, &info) && info.hwndFocus)
        return {quintptr(window), quintptr(info.hwndFocus), pid};
#endif
    return {};
}

QString SelectionTarget::copyText(quintptr clipboardOwner, std::stop_token token) const
{
#ifdef Q_OS_WIN
    static std::mutex activeCopy;
    std::unique_lock lock(activeCopy, std::try_to_lock);
    if (!lock || !window || !clipboardOwner || token.stop_requested() || foreground() != *this || shortcutBusy())
        return {};

    const auto owner = reinterpret_cast<HWND>(clipboardOwner);
    ClipboardSnapshot before;
    if (!before.save(owner, token) || token.stop_requested() || foreground() != *this || shortcutBusy() ||
        GetClipboardSequenceNumber() != before.sequence)
        return {};

    // Submit the whole chord in one batch. Never install a keyboard hook or block user input.
    INPUT keys[4]{};
    for (int i = 0; i < 4; ++i)
    {
        keys[i].type = INPUT_KEYBOARD;
        keys[i].ki.wVk = i == 0 || i == 3 ? VK_CONTROL : 'C';
        keys[i].ki.wScan = WORD(MapVirtualKeyW(keys[i].ki.wVk, MAPVK_VK_TO_VSC));
        keys[i].ki.dwFlags = i >= 2 ? KEYEVENTF_KEYUP : 0;
    }
    if (SendInput(4, keys, sizeof(INPUT)) != 4)
        return {};
    // Dispatch can span a clock tick. The final key-up belongs to our chord,
    // so only input newer than the completed SendInput call can supersede it.
    const DWORD sent = GetTickCount();

    // Once sent, finish the clipboard transaction even if the popup closes.
    constexpr DWORD timeout = 1000;
    DWORD elapsed = 0;
    while (elapsed < timeout)
    {
        Sleep(elapsed < 100 ? 5 : 20);
        elapsed = GetTickCount() - sent;
        const DWORD sequence = GetClipboardSequenceNumber();
        if (sequence == before.sequence || !OpenClipboard(owner))
        {
            if (conflictingInput(sent))
                return {};
            continue;
        }
        const auto close = qScopeGuard([] { CloseClipboard(); });
        // Some editors use OpenClipboard(nullptr), so the owner can be null.
        // A known foreign writer always wins, even if the window did not change.
        DWORD writer = 0;
        if (const HWND source = GetClipboardOwner())
        {
            GetWindowThreadProcessId(source, &writer);
            if (writer != process)
                return {};
        }
        if (foreground() != *this)
            return {};
        if (sequence != GetClipboardSequenceNumber())
            continue;
        const auto data = GetClipboardData(CF_UNICODETEXT);
        QString text;
        if (data)
            text = clipboardText(data);
        else if (IsClipboardFormatAvailable(CF_DIB))
            text = QStringLiteral(""); // An image-only copy succeeded but has no text.

        // Check and restore while holding the same clipboard lock. A manual
        // copy in the meantime, even from the same application, takes priority.
        if (conflictingInput(sent) || sequence != GetClipboardSequenceNumber())
            return {};
        // An editor may clear the clipboard and publish text in separate steps.
        // Release the lock between reads and never send a second Ctrl+C.
        if (!data && text.isNull() && elapsed < timeout)
            continue;
        before.restore();
        return text;
    }
#else
    Q_UNUSED(clipboardOwner)
    Q_UNUSED(token)
#endif
    return {};
}
} // namespace snipaste::platform
