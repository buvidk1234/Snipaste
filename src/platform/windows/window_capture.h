#pragma once

#include <QImage>
#include <QVector>

#include <memory>

namespace snipaste::platform {

// Owns a Windows Graphics Capture frame pool for one top-level HWND. Frames
// are copied to CPU-readable QImages on the frame-arrival callback thread.
// The class is deliberately independent of the scroll UI so the capture
// backend can be tested and stopped without touching QWidget state.
class WindowsGraphicsCapture final
{
public:
    WindowsGraphicsCapture();
    ~WindowsGraphicsCapture();

    WindowsGraphicsCapture(const WindowsGraphicsCapture &) = delete;
    WindowsGraphicsCapture &operator=(const WindowsGraphicsCapture &) = delete;

    bool start(quintptr window);
    void stop();
    bool isActive() const;
    QImage latestFrame() const;
    // Returns frames received since the previous call. The capture backend
    // keeps a short queue so a fast scroll can be stitched from compositor
    // frames instead of only the final viewport.
    QVector<QImage> takeFrames();
    void discardFrames();

private:
    struct Impl;
    std::shared_ptr<Impl> m_impl;
};

} // namespace snipaste::platform
