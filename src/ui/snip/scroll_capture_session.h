#pragma once

#include "core/scroll_stitcher.h"
#include "core/scroll_capture_stability.h"
#ifdef Q_OS_WIN
#include "platform/windows/window_capture.h"
#endif

#include <QElapsedTimer>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <memory>

namespace snipin::ui {

// Queued frame polls and retries use this object as their Qt context.
// Destroying the session also cancels callbacks on a reused overlay.
struct ScrollCaptureSession final : QObject
{
    ScrollCaptureSession()
    {
        manualTimer.setSingleShot(true);
        manualTimer.setInterval(24);
    }

    void scheduleManualFrame(int direction)
    {
        if (direction)
            pendingDirection = direction < 0 ? -1 : 1;
        if (busy) {
            // A gesture while sampling invalidates the current stability window.
            stability.reset();
            inputPending = true;
        } else if (!manualTimer.isActive()) {
            manualTimer.start();
        }
    }

#ifdef Q_OS_MACOS
    bool outputReady() const
    {
        return !stitcher.size().isEmpty() && !busy && !inputPending
            && !manualTimer.isActive() && !matchRetryCount;
    }
#endif

    core::VerticalScrollStitcher stitcher;
    QPointer<QScreen> screen;
    QRect globalSelection;
    quintptr window = 0;
#ifdef Q_OS_WIN
    std::unique_ptr<platform::WindowsGraphicsCapture> windowCapture;
#endif
    QPoint originalCursor;
    bool autoRunning = false;
    bool busy = false;
    int frameCount = 0;
    int unchangedAttempts = 0;
    int matchRetryCount = 0;
    int pendingDirection = 1;
    int frameDirection = 1;
    bool inputPending = false;
    bool streamAdded = false;
    quint64 generation = 0;
    QElapsedTimer settleElapsed;
    core::ScrollCaptureStability stability;
    QTimer manualTimer;
};

} // namespace snipin::ui
