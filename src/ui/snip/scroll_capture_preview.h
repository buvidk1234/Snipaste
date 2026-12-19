#pragma once

#include <QImage>
#include <QWidget>

class QLabel;

namespace snipaste::core { class VerticalScrollStitcher; }

namespace snipaste::ui {

class ScrollCaptureImage;

class ScrollCapturePreview final : public QWidget
{
    Q_OBJECT

public:
    explicit ScrollCapturePreview(QWidget *parent = nullptr);

    void setCapture(const core::VerticalScrollStitcher &capture);
    void setPreviewBounds(const QSize &bounds);
    void setStatus(const QString &status);
    void clear();
    QSize imageSize() const;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    ScrollCaptureImage *m_imageWidget = nullptr;
    QLabel *m_status = nullptr;
    QSize m_previewBounds = QSize(220, 720);
};

} // namespace snipaste::ui
