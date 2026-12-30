#include "platform/windows/selection_monitor.h"
#include "platform/macos/system.h"
#include "platform/macos/vision_ocr.h"

#include <QCursor>
#include <QGuiApplication>
#include <QPixmap>
#include <QScreen>
#include <optional>
#include <QtConcurrent/QtConcurrentRun>
#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>
#import <Carbon/Carbon.h>

namespace snipin::platform {
namespace {

pid_t frontmostPid()
{
    return NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier;
}

id attribute(AXUIElementRef element, CFStringRef key)
{
    CFTypeRef value = nullptr;
    if (AXUIElementCopyAttributeValue(element, key, &value) != kAXErrorSuccess)
        return nil;
    return CFBridgingRelease(value);
}

// An empty string allows a local OCR fallback. A protected control must
// never be sampled, even if the system exposes no selected-text attribute.
std::optional<QString> selectedText(pid_t pid, QPoint point, bool hover)
{
    @autoreleasepool {
        if (!AXIsProcessTrusted())
            return QString();
        id app = CFBridgingRelease(AXUIElementCreateApplication(pid));
        AXUIElementRef application = (__bridge AXUIElementRef)app;
        AXUIElementSetMessagingTimeout(application, 0.12f);
        AXUIElementRef hit = nullptr;
        AXUIElementCopyElementAtPosition(application, point.x(), point.y(), &hit);
        id element = CFBridgingRelease(hit);
        if (!element && !hover)
            element = attribute(application, kAXFocusedUIElementAttribute);
        for (int depth = 0; element && depth < 5; ++depth) {
            auto node = (__bridge AXUIElementRef)element;
            AXUIElementSetMessagingTimeout(node, 0.12f);
            if ([attribute(node, kAXSubroleAttribute) isEqual:(__bridge NSString *)kAXSecureTextFieldSubrole])
                return std::nullopt;
            if (!hover) {
                id text = attribute(node, kAXSelectedTextAttribute);
                if ([text isKindOfClass:[NSString class]] && [text length])
                    return QString::fromNSString(text).trimmed();
            }
            element = attribute(node, kAXParentAttribute);
        }
        return QString();
    }
}

} // namespace

SelectionMonitor::SelectionMonitor(QObject *parent) : QObject(parent)
{
    m_hoverTimer.setSingleShot(true);
    m_hoverTimer.setInterval(600);
    connect(&m_hoverTimer, &QTimer::timeout, this, [this] {
        if (m_hover && !m_dragging && QCursor::pos() == m_lastPos)
            captureSelection(true, m_lastPos);
    });
}

SelectionMonitor::~SelectionMonitor()
{
    stop();
}

void SelectionMonitor::start(bool selection, bool hover)
{
    stop();
    if (!selection && !hover)
        return;
    m_selection = selection;
    m_hover = hover;
    NSEventMask mask = NSEventMaskLeftMouseDown | NSEventMaskLeftMouseUp
        | NSEventMaskRightMouseDown | NSEventMaskOtherMouseDown | NSEventMaskScrollWheel;
    if (hover)
        mask |= NSEventMaskMouseMoved;
    id observer = [NSEvent addGlobalMonitorForEventsMatchingMask:mask handler:^(NSEvent *event) {
        if (!m_active || QGuiApplication::platformName() != QStringLiteral("cocoa"))
            return;
        const QPoint point = QCursor::pos();
        if (event.type == NSEventTypeMouseMoved) {
            m_lastPos = point;
            m_hoverTimer.start();
        } else if (event.type == NSEventTypeScrollWheel) {
            m_hoverTimer.stop();
            ++m_request;
        } else {
            const bool up = event.type == NSEventTypeLeftMouseUp;
            handleButton(event.type == NSEventTypeLeftMouseDown || up, up, point, event.clickCount);
        }
    }];
    m_mouseMonitor = (__bridge_retained void *)observer;
    m_active = observer != nil;
}

void SelectionMonitor::stop()
{
    m_active = false;
    if (m_mouseMonitor) {
        [NSEvent removeMonitor:CFBridgingRelease(m_mouseMonitor)];
        m_mouseMonitor = nullptr;
    }
    m_hoverTimer.stop();
    m_dragging = false;
    ++m_request;
}

void SelectionMonitor::handleButton(bool left, bool release, QPoint point, quint32 clicks)
{
    m_hoverTimer.stop();
    if (!release) {
        ++m_request;
        m_start = point;
        m_dragging = left;
        m_doubleClick = left && clicks == 2;
        emit mousePressed(point);
        return;
    }
    const bool selected = m_dragging && (m_doubleClick || (point - m_start).manhattanLength() > 4);
    m_dragging = false;
    if (!m_selection || !selected)
        return;
    QTimer::singleShot(50, this, [this, point, request = m_request, pid = frontmostPid()] {
        if (request == m_request && pid == frontmostPid())
            captureSelection(false, point);
    });
}

void SelectionMonitor::captureSelection(bool hover, QPoint point, bool)
{
    const pid_t pid = frontmostPid();
    if (!m_active || pid <= 0 || pid == getpid() || IsSecureEventInputEnabled())
        return;
    const quint64 request = ++m_request;
    const auto current = [this, request, pid, point, hover] {
        return m_active && request == m_request && pid == frontmostPid()
            && !IsSecureEventInputEnabled() && (!hover || point == QCursor::pos());
    };
    const auto deliver = [this, point, hover, current](const QString &text) {
        if (!text.isEmpty() && current())
            emit selectionCaptured(text, point, hover, {});
    };
    const bool drag = !hover && !m_doubleClick;
    const QPoint center = drag ? (m_start + point) / 2 : point;
    QtConcurrent::run([=] { return selectedText(pid, center, hover); })
        .then(this, [=, this](const std::optional<QString> &selected) {
            if (!selected || !current())
                return;
            if (!selected->isEmpty())
                return deliver(*selected);
            auto *screen = QGuiApplication::screenAt(center);
            if (!screen || !macScreenCaptureAccessGranted())
                return;
            QRect region = drag ? QRect(m_start, point).normalized().adjusted(-3, -9, 3, 9)
                                : QRect(center - QPoint(220, 32), QSize(440, 64));
            if (drag && region.height() < 40)
                region.adjust(0, -12, 0, 12);
            region = region.intersected(screen->geometry());
            const QPoint local = region.topLeft() - screen->geometry().topLeft();
            QImage image = screen->grabWindow(0, local.x(), local.y(), region.width(), region.height()).toImage();
            if (image.isNull())
                return;
            const QPoint offset = center - region.topLeft();
            const QPointF cursor(qreal(offset.x()) * image.width() / region.width(),
                                 qreal(offset.y()) * image.height() / region.height());
            image.setDevicePixelRatio(1);
            QtConcurrent::run([image, cursor, drag] {
                const auto result = recognizeWithMacVision(image, {}, !drag);
                return drag ? result.text.trimmed() : result.textAt(cursor);
            }).then(this, deliver);
        });
}

} // namespace snipin::platform
