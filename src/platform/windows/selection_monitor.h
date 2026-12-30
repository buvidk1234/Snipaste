#pragma once

#include <QObject>
#include <QPoint>
#include <QString>
#include <QTimer>
#include <functional>
#include <stop_token>

namespace snipin::platform
{

struct SelectionClipboardImage
{
    quint32 sequence = 0;
    std::function<void()> restore;
};

struct SelectionTarget
{
    quintptr window = 0;
    quintptr focus = 0;
    quint32 process = 0;

    bool operator==(const SelectionTarget &) const = default;
    static SelectionTarget foreground();
    QString copyText(quintptr clipboardOwner, std::stop_token token,
                     const SelectionClipboardImage &image = {}) const;
};

class SelectionMonitor final : public QObject
{
    Q_OBJECT

  public:
    explicit SelectionMonitor(QObject *parent = nullptr);
    ~SelectionMonitor() override;

    void start(bool selection, bool hover);
    void stop();
    bool isActive() const { return m_active; }
    void handleButton(bool left, bool release, QPoint native, quint32 time);

  signals:
    void mousePressed(const QPoint &screenPosition);
    void selectionCaptured(const QString &text, const QPoint &screenPosition, bool hover,
                           SelectionTarget target);

  private:
    void captureSelection(bool hover, QPoint native = {}, bool allowCopyFallback = false);
    QTimer m_hoverTimer;
    QPoint m_lastPos;
    QPoint m_start;
    quint32 m_lastClick = 0;
    quint64 m_request = 0;
    int m_ticks = 0;
    bool m_dragging = false;
    bool m_doubleClick = false;
    bool m_selection = true;
    bool m_active = false;
#ifdef Q_OS_MACOS
    void *m_mouseMonitor = nullptr;
    bool m_hover = false;
#endif
};

} // namespace snipin::platform
