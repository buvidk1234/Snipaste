#include "ui/snip/scroll_capture_preview.h"
#include "core/scroll_stitcher.h"

#include <QLabel>
#include <QPaintEvent>
#include <QPainter>
#include <QGuiApplication>
#include <QScreen>

namespace snipin::ui {

class ScrollCaptureImage final : public QWidget
{
public:
    explicit ScrollCaptureImage(QWidget *parent) : QWidget(parent) {}

    void setCapture(const core::VerticalScrollStitcher &capture, const QSize &bounds)
    {
        // Implicitly shared strip pixels; the preview owns a stable snapshot
        // without retaining a second contiguous copy of the long screenshot.
        m_capture = capture;
        const QSize source = m_capture.size();
        if (source.isEmpty() || bounds.isEmpty()) {
            m_scale = 1.0;
            setFixedSize(0, 0);
            update();
            return;
        }
        const qreal widthScale = qreal(bounds.width()) / source.width();
        const qreal heightScale = qreal(bounds.height()) / source.height();
        m_scale = qMin(1.0, qMin(widthScale, heightScale));
        setFixedSize(qMax(1, qRound(source.width() * m_scale)),
                     qMax(1, qRound(source.height() * m_scale)));
        update();
    }

    QSize imageSize() const { return m_capture.size(); }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        if (m_capture.size().isEmpty())
            return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.scale(m_scale, m_scale);
        const QRectF exposed = QRectF(QPointF(event->rect().topLeft()) / m_scale,
                                     QSizeF(event->rect().size()) / m_scale).adjusted(-1, -1, 1, 1);
        m_capture.draw(painter, exposed);
    }

private:
    core::VerticalScrollStitcher m_capture;
    qreal m_scale = 1.0;
};

ScrollCapturePreview::ScrollCapturePreview(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("scrollCapturePreviewPanel"));
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_DeleteOnClose, false);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
#if defined(Q_OS_MACOS)
    setAttribute(Qt::WA_MacAlwaysShowToolWindow, true);
    setWindowFlag(Qt::WindowTransparentForInput);
    setWindowFlag(Qt::WindowDoesNotAcceptFocus);
#endif
    setFocusPolicy(Qt::NoFocus);
    setStyleSheet(QStringLiteral("QWidget#scrollCapturePreviewPanel { background: transparent; border: none; }"));

    m_imageWidget = new ScrollCaptureImage(this);
    m_imageWidget->setObjectName(QStringLiteral("scrollCapturePreviewImage"));
    m_imageWidget->move(0, 0);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("scrollCaptureStatus"));
#ifdef Q_OS_MACOS
    m_status->setWordWrap(true);
    m_status->setAlignment(Qt::AlignCenter);
    m_status->setStyleSheet(QStringLiteral("background:#233041; color:white; padding:6px; border-radius:6px;"));
#endif
    m_status->hide();
    clear();
}

void ScrollCapturePreview::setCapture(const core::VerticalScrollStitcher &capture)
{
#ifdef Q_OS_MACOS
    m_status->hide();
    m_imageWidget->setCapture(capture, {m_previewBounds.width(), qMax(1, m_previewBounds.height() - 72)});
#else
    m_imageWidget->setCapture(capture, m_previewBounds);
#endif
    const QSize imageSize = m_imageWidget->size();
    setFixedSize(imageSize);
    m_imageWidget->move(0, 0);
}

void ScrollCapturePreview::setPreviewBounds(const QSize &bounds)
{
    m_previewBounds = QSize(qMax(1, bounds.width()), qMax(1, bounds.height()));
}

void ScrollCapturePreview::clear()
{
    m_imageWidget->setCapture(core::VerticalScrollStitcher{}, {});
    setFixedSize(0, 0);
    setStatus(QString());
}

void ScrollCapturePreview::setStatus(const QString &status)
{
    m_status->setText(status);
#ifdef Q_OS_MACOS
    const QSize image = m_imageWidget->size();
    if (status.isEmpty()) {
        m_status->hide();
        setFixedSize(image);
        return;
    }
    const int width = m_previewBounds.width();
    const int height = qMax(m_status->sizeHint().height(), m_status->heightForWidth(width));
    setFixedSize(width, image.height() + height + 4);
    m_imageWidget->move((width - image.width()) / 2, 0);
    m_status->setGeometry(0, image.height() + 4, width, height);
    m_status->show();
#endif
}

QSize ScrollCapturePreview::imageSize() const
{
    return m_imageWidget->imageSize();
}

void ScrollCapturePreview::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
}

} // namespace snipin::ui
