#pragma once

#include "ui/capture_icons.h"

#include <QObject>
#include <QPointer>
#include <QVariantMap>
#include <functional>

class QButtonGroup;
class QFrame;
class QToolButton;

namespace snipaste::ui {

class AnnotationCanvas;
class AnnotationOptions;

// Each host keeps its own frame and output actions. Only the annotation controls
// and their connections follow the canvas across editing sessions.
class AnnotationToolbar final : public QObject
{
    Q_OBJECT
public:
    using AddButton = std::function<QToolButton *(CaptureIcon, const QString &, const QString &)>;
    enum class Mode { Toggle, Exclusive };

    AnnotationToolbar(AnnotationOptions *options, const AddButton &add, Mode mode = Mode::Toggle);
    static void styleFloatingFrame(QFrame *frame, QFrame *actions);
    void bindHistory(QToolButton *undo, QToolButton *redo);
    void setCanvas(AnnotationCanvas *canvas, const QVariantMap &groups = {});
    QVariantMap groups() const;

signals:
    void toolToggled(bool enabled);
    void optionsChanged();

private:
    void createMenus(QToolButton *shapes, QToolButton *lines, QToolButton *textTool);
    void updateHistory();
    void rememberTool();

    AnnotationOptions *m_options;
    QButtonGroup *m_group;
    QPointer<AnnotationCanvas> m_canvas;
    QToolButton *m_undo = nullptr;
    QToolButton *m_redo = nullptr;
};

} // namespace snipaste::ui
