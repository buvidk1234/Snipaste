#include "ui/annotation/annotation_canvas.h"

namespace snipaste::ui
{
QVariantMap AnnotationCanvas::toolPreferences() const
{
    QVariantMap styles;
    auto toolStyles = m_toolStyles;
    toolStyles.insert(int(m_tool), ToolStyle{m_penColor, m_penWidth, m_penStyle});
    for (auto it = toolStyles.cbegin(); it != toolStyles.cend(); ++it)
        styles.insert(QString::number(it.key()), QVariantMap{
            {QStringLiteral("color"), it->color}, {QStringLiteral("width"), it->width},
            {QStringLiteral("penStyle"), int(it->penStyle)}});
    return {
        {QStringLiteral("tool"), int(m_tool)},
        {QStringLiteral("color"), m_penColor},
        {QStringLiteral("width"), m_penWidth},
        {QStringLiteral("penStyle"), int(m_penStyle)},
        {QStringLiteral("toolStyles"), styles},
        {QStringLiteral("filled"), m_shapeFilled},
        {QStringLiteral("cornerRadius"), m_cornerRadius},
        {QStringLiteral("startArrowHead"), int(m_startArrowHead)},
        {QStringLiteral("endArrowHead"), int(m_endArrowHead)},
        {QStringLiteral("fontFamily"), m_textFontFamily},
        {QStringLiteral("fontSize"), m_textFontSize},
        {QStringLiteral("textBold"), m_textBold},
        {QStringLiteral("textItalic"), m_textItalic},
        {QStringLiteral("textBackground"), m_textBackground},
        {QStringLiteral("textOutlineColor"), m_textOutlineColor},
        {QStringLiteral("textOutlineWidth"), m_textOutlineWidth},
        {QStringLiteral("effectSize"), m_effectSize},
        {QStringLiteral("effectShape"), int(m_effectShape)},
        {QStringLiteral("numberSize"), m_numberSize},
        {QStringLiteral("numberStyle"), m_numberStyle},
        {QStringLiteral("magnification"), m_magnification},
        {QStringLiteral("magnifierCutout"), m_magnifierCutout},
        {QStringLiteral("magnifierConnectorStyle"), m_magnifierConnectorStyle}
    };
}

void AnnotationCanvas::setToolPreferences(const QVariantMap &preferences)
{
    if (preferences.isEmpty())
        return;
    // Restore defaults directly: applying setters could edit a selected annotation.
    const auto value = [&preferences](const char *key, const QVariant &fallback) {
        return preferences.value(QString::fromLatin1(key), fallback);
    };
    m_tool = Tool(qBound(0, value("tool", int(m_tool)).toInt(), int(Tool::Magnifier)));
    m_penColor = value("color", m_penColor).value<QColor>();
    m_penWidth = qBound(1.0, value("width", m_penWidth).toDouble(), 64.0);
    m_penStyle = Qt::PenStyle(qBound(int(Qt::SolidLine), value("penStyle", int(m_penStyle)).toInt(),
                                    int(Qt::DashDotDotLine)));
    const auto styles = value("toolStyles", QVariantMap{}).toMap();
    for (auto it = styles.cbegin(); it != styles.cend(); ++it)
    {
        const auto style = it->toMap();
        m_toolStyles.insert(it.key().toInt(), ToolStyle{
            style.value(QStringLiteral("color")).value<QColor>(),
            qBound(1.0, style.value(QStringLiteral("width"), 2).toDouble(), 64.0),
            Qt::PenStyle(qBound(int(Qt::SolidLine), style.value(QStringLiteral("penStyle"), int(Qt::SolidLine)).toInt(),
                               int(Qt::DashDotDotLine)))});
    }
    m_shapeFilled = value("filled", m_shapeFilled).toBool();
    m_cornerRadius = qBound(0.0, value("cornerRadius", m_cornerRadius).toDouble(), 100.0);
    m_startArrowHead = core::ArrowHead(qBound(0, value("startArrowHead", int(m_startArrowHead)).toInt(),
                                            int(core::ArrowHead::Hollow)));
    m_endArrowHead = core::ArrowHead(qBound(0, value("endArrowHead", int(m_endArrowHead)).toInt(),
                                          int(core::ArrowHead::Hollow)));
    m_arrowStyle = core::combineArrowHeads(m_startArrowHead, m_endArrowHead);
    m_textFontFamily = value("fontFamily", m_textFontFamily).toString();
    m_textFontSize = qBound(6.0, value("fontSize", m_textFontSize).toDouble(), 96.0);
    m_textBold = value("textBold", m_textBold).toBool();
    m_textItalic = value("textItalic", m_textItalic).toBool();
    m_textBackground = value("textBackground", m_textBackground).toBool();
    m_textOutlineColor = value("textOutlineColor", m_textOutlineColor).value<QColor>();
    m_textOutlineWidth = qBound(0.0, value("textOutlineWidth", m_textOutlineWidth).toDouble(), 16.0);
    m_effectSize = qBound(2, value("effectSize", m_effectSize).toInt(), 40);
    m_effectShape = EffectShape(qBound(0, value("effectShape", int(m_effectShape)).toInt(), 2));
    m_numberSize = qBound(12.0, value("numberSize", m_numberSize).toDouble(), 96.0);
    m_numberStyle = qBound(0, value("numberStyle", m_numberStyle).toInt(), 2);
    m_magnification = qBound(1.1, value("magnification", m_magnification).toDouble(), 8.0);
    m_magnifierCutout = value("magnifierCutout", m_magnifierCutout).toBool();
    m_magnifierConnectorStyle = qBound(0, value("magnifierConnectorStyle", m_magnifierConnectorStyle).toInt(), 2);
    updateToolCursor();
    emit annotationStyleChanged();
}

bool AnnotationCanvas::editSelectedStyle(const std::function<void(Shape &)> &edit)
{
    if (m_textEditing)
    {
        edit(m_textShape);
        updateTextEditorStyle();
        updateTextEditorGeometry();
        emit annotationStyleChanged();
        emit textStyleChanged();
        return true;
    }
    if (m_selectedShape < 0 || m_selectedShape >= m_document.shapes().size())
        return false;
    Shape changed = m_document.shapes().at(m_selectedShape);
    edit(changed);
    if (changed == m_document.shapes().at(m_selectedShape))
        return false;
    m_document.editShape(m_selectedShape, [&](Shape &shape) { shape = changed; });
    invalidateRenderCache();
    recordHistory();
    emit annotationStyleChanged();
    update();
    return true;
}

void AnnotationCanvas::syncSelectedStyle()
{
    if (m_selectedShape < 0 || m_selectedShape >= m_document.shapes().size() || m_textEditing)
        return;
    const Shape &shape = m_document.shapes().at(m_selectedShape);
    if (m_tool != shape.tool && m_rememberToolColors)
        m_toolStyles.insert(int(m_tool), ToolStyle{m_penColor, m_penWidth, m_penStyle});
    m_tool = shape.tool;
    m_penColor = shape.color;
    m_penWidth = shape.width;
    m_penStyle = shape.penStyle;
    m_shapeFilled = shape.filled;
    m_cornerRadius = shape.cornerRadius;
    m_arrowStyle = shape.arrowStyle;
    m_startArrowHead = (shape.startArrowHead != core::ArrowHead::None || shape.endArrowHead != core::ArrowHead::None)
                           ? shape.startArrowHead
                           : core::startArrowHead(shape.arrowStyle);
    m_endArrowHead = (shape.startArrowHead != core::ArrowHead::None || shape.endArrowHead != core::ArrowHead::None)
                         ? shape.endArrowHead
                         : core::endArrowHead(shape.arrowStyle);
    m_textFontFamily = shape.fontFamily;
    m_textFontSize = shape.fontSize;
    m_textBold = shape.textBold;
    m_textItalic = shape.textItalic;
    m_textBackground = shape.textBackground;
    m_textOutlineWidth = shape.textOutlineWidth;
    m_textOutlineColor = shape.textOutlineColor;
    m_effectSize = shape.effectSize;
    m_effectShape = shape.effectShape;
    m_numberSize = shape.numberSize;
    m_numberStyle = shape.numberStyle;
    m_magnification = shape.magnification;
    m_magnifierCutout = shape.magnifierCutout;
    m_magnifierConnectorStyle = shape.magnifierConnectorStyle;
    updateToolCursor();
    emit penColorChanged(m_penColor);
    emit penWidthChanged(m_penWidth);
    emit penStyleChanged(m_penStyle);
    emit arrowStyleChanged(m_arrowStyle);
    emit annotationStyleChanged();
    if (m_tool == Tool::Text)
        emit textStyleChanged();
    emit selectionChanged();
}
} // namespace snipaste::ui
