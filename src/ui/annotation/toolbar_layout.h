#pragma once

#include <QRect>

namespace snipin::ui {

struct ToolbarLayout
{
    QRect actions;
    QRect sizeBar;
};

// All inputs and outputs use the caller's logical coordinate system.
ToolbarLayout calculateToolbarLayout(QRect area, QRect target, QSize actions, int gap,
                                     QSize sizeBar = {});

} // namespace snipin::ui
