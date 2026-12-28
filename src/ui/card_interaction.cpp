#include "ui/card_interaction.h"

#include <QMouseEvent>
#include <QWidget>
#include <QWindow>

namespace snipaste::ui
{
namespace
{
class CardInteraction final : public QObject
{
  public:
    CardInteraction(QWidget *card, QWidget *header)
        : QObject(card), m_window(card->parentWidget()), m_card(card), m_header(header)
    {
        card->installEventFilter(this);
        header->installEventFilter(this);
        // Fully transparent pixels in rounded corners pass clicks through on Windows.
        QPalette palette = card->palette();
        palette.setColor(QPalette::Window, QColor(0, 0, 0, 1));
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x)
            {
                if (!x && !y)
                    continue;
                auto *handle = new QWidget(m_window);
                handle->setPalette(palette);
                handle->setAutoFillBackground(true);
                if (x && y)
                    handle->setCursor(x == y ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
                else
                    handle->setCursor(x ? Qt::SizeHorCursor : Qt::SizeVerCursor);
                handle->installEventFilter(this);
                handle->hide();
                m_handles.append({handle, x, y});
            }
        for (const auto &[widget, x, y] : m_handles)
            if (x && y)
                widget->raise();
    }

  private:
    struct Handle
    {
        QWidget *widget;
        int x, y;
    };

    void layoutHandles()
    {
        const QRect r = m_card->geometry();
        const bool enabled = m_card->isVisible() && !m_window->isMaximized();
        // Use the shadow margin when present so the scrollbar remains accessible.
        const int outside = qMin(4, r.left());
        for (const auto &[widget, x, y] : m_handles)
        {
            const int corner = 13;
            const int border = 6;
            const int w = x && y ? corner : x ? border : r.width();
            // Leave the padding immediately below the top edge available for moving.
            const int h = x && y ? corner : !y ? r.height() : y < 0 ? 3 : border;
            const int left = x > 0 ? r.right() - w + 1 + outside : r.left() - (x ? outside : 0);
            const int top = y > 0 ? r.bottom() - h + 1 : r.top();
            widget->setGeometry(left, top, w, h);
            widget->setVisible(enabled);
        }
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        const auto type = event->type();
        if (watched == m_card && (type == QEvent::Show || type == QEvent::Hide ||
                                  type == QEvent::Move || type == QEvent::Resize))
        {
            if (type == QEvent::Hide)
                m_initial = {};
            layoutHandles();
            return false;
        }
        if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonDblClick &&
            type != QEvent::MouseMove && type != QEvent::MouseButtonRelease)
            return false;

        auto *mouse = static_cast<QMouseEvent *>(event);
        const QPoint global = mouse->globalPosition().toPoint();
        if (type == QEvent::MouseMove)
        {
            if (m_initial.isEmpty() || !mouse->buttons().testFlag(Qt::LeftButton))
                return false;
            drag(global - m_origin);
            return true;
        }
        if (mouse->button() != Qt::LeftButton)
            return false;
        if (type == QEvent::MouseButtonRelease)
        {
            m_initial = {};
            return false;
        }
        if (watched == m_card && mouse->position().y() > m_header->geometry().bottom())
            return false;
        m_edges = {};
        for (const auto &[widget, x, y] : m_handles)
            if (widget == watched)
            {
                if (x)
                    m_edges |= x < 0 ? Qt::LeftEdge : Qt::RightEdge;
                if (y)
                    m_edges |= y < 0 ? Qt::TopEdge : Qt::BottomEdge;
                break;
            }
        if (m_window->isWindow())
        {
            if (type == QEvent::MouseButtonDblClick && !m_edges)
            {
                if (m_window->isMaximized())
                    m_window->showNormal();
                else
                    m_window->showMaximized();
                return true;
            }
            auto *window = m_window->windowHandle();
            if (window && (m_edges ? window->startSystemResize(m_edges) : window->startSystemMove()))
                return true;
        }
        m_origin = global;
        m_initial = m_window->geometry();
        return true;
    }

    // Embedded screenshot cards cannot move or resize their host window.
    void drag(QPoint delta)
    {
        const auto *parent = m_window->parentWidget();
        QRect r = m_initial;
        if (!m_edges)
        {
            QPoint pos = r.topLeft() + delta;
            if (parent)
            {
                pos.setX(qBound(0, pos.x(), qMax(0, parent->width() - r.width())));
                pos.setY(qBound(0, pos.y(), qMax(0, parent->height() - r.height())));
            }
            m_window->move(pos);
            return;
        }
        const bool left = m_edges.testFlag(Qt::LeftEdge);
        const bool top = m_edges.testFlag(Qt::TopEdge);
        QSize size = r.size();
        if (left || m_edges.testFlag(Qt::RightEdge))
            size.rwidth() += left ? -delta.x() : delta.x();
        if (top || m_edges.testFlag(Qt::BottomEdge))
            size.rheight() += top ? -delta.y() : delta.y();
        size = size.expandedTo(m_window->minimumSize()).boundedTo(m_window->maximumSize());
        if (parent)
            size = size.boundedTo({left ? r.right() + 1 : parent->width() - r.left(),
                                   top ? r.bottom() + 1 : parent->height() - r.top()});
        if (left)
            r.setLeft(r.right() - size.width() + 1);
        if (top)
            r.setTop(r.bottom() - size.height() + 1);
        r.setSize(size);
        m_window->setGeometry(r);
    }

    QWidget *m_window;
    QWidget *m_card;
    QWidget *m_header;
    QList<Handle> m_handles;
    Qt::Edges m_edges;
    QPoint m_origin;
    QRect m_initial;
};
} // namespace

void installCardInteraction(QWidget *card, QWidget *header)
{
    new CardInteraction(card, header);
}
} // namespace snipaste::ui
