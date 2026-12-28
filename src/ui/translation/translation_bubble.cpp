#include "ui/translation/translation_bubble.h"

#include "core/config/config_store.h"

#include <QPainter>
#include <QPainterPath>
#include <QtMath>

namespace snipaste::ui
{
BubbleOptions BubbleOptions::load(const core::ConfigStore &config)
{
    BubbleOptions options;
    const auto style = config.value("translation/bubbleStyle").toString();
    if (style == "snowflake" || style == "ghost")
        options.style = style;
    options.size = qBound(0, config.value("translation/bubbleSize", options.size).toInt(), 2);
    options.animated = config.value("translation/bubbleAnimated", options.animated).toBool();
    options.fade = config.value("translation/bubbleFade", options.fade).toBool();
    return options;
}

TranslationBubble::TranslationBubble(QWidget *parent) : QToolButton(parent)
{
    setCursor(Qt::PointingHandCursor);
    if (parent) // Interactive style sample in preferences.
    {
        setCheckable(true);
        setStyleSheet("QToolButton { min-height: 56px; max-height: 56px; padding: 0; border: none; }");
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    else
    {
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                       Qt::NoDropShadowWindowHint | Qt::WindowDoesNotAcceptFocus);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TranslucentBackground);
        setFocusPolicy(Qt::NoFocus);
        setFixedSize(24, 24);
    }
    m_idle.setSingleShot(true);
    connect(&m_idle, &QTimer::timeout, this, [this] { transition(State::Dim); });
    m_motion.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        m_frame = value.toPointF();
        update();
    });
    connect(&m_motion, &QVariantAnimation::finished, this, [this] {
        if (m_state == State::Closing)
            hide();
    });
    m_spin.setStartValue(0.0);
    m_spin.setEndValue(1.0);
    m_spin.setDuration(1000);
    m_spin.setLoopCount(-1);
    connect(&m_spin, &QVariantAnimation::valueChanged, this, [this] { update(); });
}

void TranslationBubble::setOptions(const BubbleOptions &options)
{
    m_options = options;
    if (!isWindow() && isVisible())
        transition(underMouse() ? State::Hover : State::Ready);
}

void TranslationBubble::transition(State state)
{
    m_state = state;
    m_idle.stop();
    m_spin.stop();
    m_motion.stop();
    const bool active = state == State::Hover || state == State::Reading;
    const bool closing = state == State::Closing;
    const QPointF target(closing ? -1 : active ? 1 : 0,
                         closing ? 0 : state == State::Dim ? 0.65 : state == State::Empty ? 0.6 : 1);
    if (state == State::Ready && m_options.fade)
        m_idle.start(1400);
    if (state == State::Reading && m_options.animated)
        m_spin.start();
    if (m_options.animated && m_frame != target)
    {
        const int duration = state == State::Empty ? 100 : 160;
        m_motion.setDuration(closing ? 90 : state == State::Dim ? 300 : duration);
        m_motion.setStartValue(m_frame);
        m_motion.setEndValue(target);
        m_motion.start();
    }
    else
    {
        m_frame = target;
        if (closing)
            hide();
    }
    update();
}

void TranslationBubble::showEvent(QShowEvent *event)
{
    QToolButton::showEvent(event);
    m_frame = isWindow() ? QPointF(-1, 0) : QPointF(0, 1);
    transition(State::Ready);
}

void TranslationBubble::hideEvent(QHideEvent *event)
{
    m_idle.stop();
    m_spin.stop();
    m_motion.stop();
    QToolButton::hideEvent(event);
}

void TranslationBubble::enterEvent(QEnterEvent *event)
{
    QToolButton::enterEvent(event);
    if (m_state == State::Ready || m_state == State::Dim)
        transition(State::Hover);
}

void TranslationBubble::leaveEvent(QEvent *event)
{
    QToolButton::leaveEvent(event);
    if (m_state == State::Hover)
        transition(State::Ready);
}

void TranslationBubble::startReading()
{
    transition(State::Reading);
}

void TranslationBubble::finishReading(bool hasText)
{
    transition(hasText ? (underMouse() ? State::Hover : State::Ready) : State::Empty);
}

void TranslationBubble::dismiss()
{
    if (isVisible() && m_state != State::Closing)
        transition(State::Closing);
}

void TranslationBubble::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (isWindow())
    {
        // Fully transparent pixels of a layered Windows window pass clicks through.
        p.fillRect(rect(), QColor(0, 0, 0, 1));
        p.translate(12, 12);
    }
    else
    {
        const QColor accent("#3274ce");
        p.setPen(isChecked() || hasFocus() ? accent : QColor("#d9dfe6"));
        p.setBrush(isChecked() ? QColor("#edf5ff") : underMouse() ? QColor("#f4f8fc") : Qt::white);
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
        p.setPen(isChecked() ? QColor("#215eac") : QColor("#394452"));
        p.drawText(rect().adjusted(0, 28, 0, -3), Qt::AlignCenter, text());
        p.translate(width() / 2.0, 16);
    }
    const bool empty = m_state == State::Empty;
    const qreal hover = qMax(0.0, m_frame.x());
    const qreal spin = m_spin.state() == QAbstractAnimation::Running ? m_spin.currentValue().toReal() : 0;
    const qreal scale = (0.8 + 0.2 * m_options.size) * (1 + 0.15 * hover + 0.7 * qMin(0.0, m_frame.x()));
    p.scale(scale, scale);
    p.setOpacity(m_frame.y());
    const QColor muted("#8194aa");
    const QColor rim(255, 255, 255, 210);
    if (m_options.style == "dot")
    {
        p.setPen(QPen(rim, 0.8));
        p.setBrush(empty ? muted : QColor("#ff4d4f"));
        const qreal r = 4.5 + 3 * hover;
        p.drawEllipse(QPointF(), r, r);
        p.rotate(360 * spin);
        p.setPen(QPen(QColor(255, 255, 255, qRound(255 * hover)), 1.3, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(-0.8, -0.8), 2.7, 2.7);
        p.drawLine(QPointF(1.2, 1.2), QPointF(3.5, 3.5));
    }
    else if (m_options.style == "ghost")
    {
        p.translate(0, -hover - qSin(spin * 2 * M_PI));
        QPainterPath body;
        body.moveTo(-6.6, 5.8);
        body.lineTo(-6.6, -0.5);
        body.arcTo(-6.6, -7.1, 13.2, 13.2, 180, -180);
        body.lineTo(6.6, 5.8);
        body.cubicTo(6.6, 9, 3.4, 4, 2.1, 6);
        body.cubicTo(0.5, 8, -0.5, 8, -2.1, 6);
        body.cubicTo(-3.4, 4, -6.6, 9, -6.6, 5.8);
        p.setPen(QPen(empty ? muted : QColor("#7366cb"), 1.15));
        p.setBrush(QColor("#f5f2ff"));
        p.drawPath(body);
        for (int side : {-1, 1})
        {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#393560"));
            p.drawEllipse(QPointF(side * 2.45, 0), empty ? 1.3 : 0.95, empty ? 0.5 : 1.3 + 0.65 * hover);
            p.setBrush(QColor("#ff98ae"));
            p.drawEllipse(QPointF(side * 4, 2), 1.05, 0.65);
        }
    }
    else
    {
        p.rotate(30 * hover + 120 * spin);
        QPainterPath ice;
        for (int i = 0; i < 6; ++i)
        {
            QTransform arm;
            arm.rotate(i * 60);
            ice.moveTo(0, 0);
            ice.lineTo(arm.map(QPointF(0, -7.5)));
            ice.moveTo(arm.map(QPointF(-2.1, -5.6)));
            ice.lineTo(arm.map(QPointF(0, -3.6)));
            ice.lineTo(arm.map(QPointF(2.1, -5.6)));
        }
        if (!empty)
            p.strokePath(ice, QPen(rim, 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.strokePath(ice, QPen(empty ? muted : QColor("#148de4"), 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    }
}
} // namespace snipaste::ui
