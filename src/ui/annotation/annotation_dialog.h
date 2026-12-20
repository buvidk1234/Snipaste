#pragma once

#include <QDialog>
#include <QImage>

class QEvent;
class QLabel;
class QScrollArea;
class QWheelEvent;

namespace snipaste::ui {

class AnnotationCanvas;
class AnnotationOptions;

class AnnotationDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit AnnotationDialog(const QImage &image, QWidget *parent = nullptr);

#ifdef Q_OS_WIN
    void setVisible(bool visible) override;
#endif
    void setAnnotationOptions(bool rememberColors, bool freeSelect, bool disableEraserEditing);
    QImage resultImage() const;

private:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void setZoom(qreal zoom);

    AnnotationCanvas *m_canvas = nullptr;
    AnnotationOptions *m_annotationOptions = nullptr;
    QScrollArea *m_scrollArea = nullptr;
    QLabel *m_zoomLabel = nullptr;
    QSize m_imageSize;
    qreal m_zoom = 0.0;
    qreal m_appliedDevicePixelRatio = 0.0;
};

} // namespace snipaste::ui
