#pragma once

#include "ui/annotation/annotation_canvas.h"
#include "ui/capture_icons.h"

namespace snipaste::ui {

struct AnnotationToolSpec
{
    int page; // Persisted group index. Numeric shortcuts are one-based.
    CaptureIcon icon;
    QString title;
    AnnotationCanvas::Tool tool;
    QString key;

    int number() const { return page + 1; }
};

inline const AnnotationToolSpec annotationTools[] = {
    {0, CaptureIcon::Shapes, QStringLiteral("形状"), AnnotationCanvas::Tool::Rectangle, QStringLiteral("")},
    {1, CaptureIcon::Arrow, QStringLiteral("线条"), AnnotationCanvas::Tool::Arrow, QStringLiteral("")},
    {2, CaptureIcon::Pen, QStringLiteral("画笔"), AnnotationCanvas::Tool::Pen, QStringLiteral("B")},
    {3, CaptureIcon::Marker, QStringLiteral("荧光笔"), AnnotationCanvas::Tool::Marker, QStringLiteral("")},
    {4, CaptureIcon::Mosaic, QStringLiteral("马赛克"), AnnotationCanvas::Tool::Mosaic, QStringLiteral("")},
    {5, CaptureIcon::Text, QStringLiteral("文字"), AnnotationCanvas::Tool::Text, QStringLiteral("T")},
    {6, CaptureIcon::Number, QStringLiteral("序号"), AnnotationCanvas::Tool::Number, QStringLiteral("N")},
    {7, CaptureIcon::Magnifier, QStringLiteral("放大镜标注"), AnnotationCanvas::Tool::Magnifier, QStringLiteral("")},
    {8, CaptureIcon::Eraser, QStringLiteral("橡皮擦"), AnnotationCanvas::Tool::Eraser, QStringLiteral("E")},
};

} // namespace snipaste::ui
