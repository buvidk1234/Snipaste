#include "ui/annotation/toolbar_layout.h"

namespace snipaste::ui {

ToolbarLayout calculateToolbarLayout(QRect area, QRect target, QSize actions, int gap, QSize sizeBar)
{
    const int width = actions.width();
    const int height = actions.height();
    const int lastX = area.right() + 1 - width;
    const int lastY = area.bottom() + 1 - height;
    const bool withSize = !sizeBar.isEmpty();
    const int inset = withSize ? qBound(0, (area.width() - width) / 2, 8) : 0;
    int x = qBound(area.left() + inset, target.center().x() - (width + int(withSize)) / 2,
                   qMax(area.left() + inset, lastX - inset));
    QRect info;
    if (withSize) {
        const int above = target.top() - sizeBar.height() - 5;
        const int y = above >= area.top() ? above : target.bottom() + 5;
        info = QRect(QPoint(qBound(area.left(), target.left(), qMax(area.left(), area.right() + 1 - sizeBar.width())),
                             qBound(area.top(), y, qMax(area.top(), area.bottom() + 1 - sizeBar.height()))),
                     sizeBar);
    }

    const int below = target.bottom() + gap;
    const int above = target.top() - gap - height;
    int y = withSize && info.top() > target.bottom() ? info.bottom() + gap : below;
    if (y > lastY)
        y = withSize && info.bottom() < target.top() ? info.top() - gap - height : above;

    // Prefer a single row outside the selection before falling back to either side.
    if (withSize && y < area.top()) {
        if (below <= lastY)
            y = below;
        else if (above >= area.top())
            y = above;
        else {
            y = qMin(target.top() + gap, lastY);
            if (target.right() + gap <= lastX)
                x = target.right() + gap;
            else if (target.left() - width - gap >= area.left())
                x = target.left() - width - gap;
        }
    }
    const QRect bar(QPoint(x, qBound(area.top(), y, qMax(area.top(), lastY))), actions);
    if (bar.intersects(info)) {
        const int opposite = bar.top() < area.top() + area.height() / 2
            ? area.bottom() + 1 - sizeBar.height() - gap : area.top() + gap;
        info.moveTop(qBound(area.top(), opposite, qMax(area.top(), area.bottom() + 1 - info.height())));
    }
    return {bar, info};
}

} // namespace snipaste::ui
