#pragma once

#include <QIcon>

namespace snipaste::ui {

enum class CaptureIcon { Rectangle, Ellipse, Line, Arrow, Pen, Edit, Marker, Mosaic, Blur,
                         Text, Eraser, Undo, Redo, Cancel, Save, Paste, Finish,
                         Shapes, Number, Magnifier, Ocr, Translate, Ai, Share, More, RoundedCorners, StraightCorners,
                         SelectScreen, Refresh, Scroll, ScrollSave,
                         FillPattern, PatternRect, PatternEllipse,
                         ArrowHeadPlain, ArrowHeadFlat, ArrowHeadEnd, ArrowHeadStart,
                         ArrowHeadBoth, ArrowHeadHollowEnd, ArrowHeadHollowStart, ArrowHeadHollowBoth,
                         SwapDirection,
                         TextBold, TextItalic, TextOutline, TextBackground,
                         NumberFilled, NumberDoubleRing, NumberOutline,
                         MagnifierCutout, MagnifierBorder, FinishEditing, Dot };

int captureToolbarButtonSize(int availableWidth);
QIcon captureIcon(CaptureIcon kind, bool light = false);

} // namespace snipaste::ui
