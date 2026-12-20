#pragma once

#include <QObject>
#include <QPoint>
#include <QString>

namespace snipaste::platform
{

class SelectionMonitor final : public QObject
{
    Q_OBJECT

  public:
    explicit SelectionMonitor(QObject *parent = nullptr);
    ~SelectionMonitor() override;

    void start();
    void stop();
    bool isActive() const { return m_active; }
    void captureSelection(const QPoint &screenPosition);

  signals:
    void mousePressed(const QPoint &screenPosition);
    void selectionCaptured(const QString &text, const QPoint &screenPosition);

  private:
    bool m_active = false;
};

} // namespace snipaste::platform
