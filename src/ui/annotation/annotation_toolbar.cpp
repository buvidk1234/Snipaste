#include "ui/annotation/annotation_toolbar.h"
#include "platform/keyboard.h"
#include "ui/annotation/annotation_options.h"
#include "ui/annotation/annotation_tools.h"

#include <QButtonGroup>
#include <QColorDialog>
#include <QInputDialog>
#include <QMenu>
#include <QSignalBlocker>
#include <QStackedLayout>
#include <QToolButton>

namespace snipaste::ui {

void AnnotationToolbar::styleFloatingFrame(QFrame *frame, QFrame *actions)
{
    frame->setStyleSheet(QStringLiteral(
        "QFrame#%1 { background: #ffffff; border: 1px solid #dfe6ef; border-radius: 14px; }"
        "QFrame#%2 { background: transparent; border: none; border-radius: 0; }"
        "QFrame#captureOptions { background: transparent; border: none; border-radius: 0; }"
        "QToolButton { color: #464c54; background: transparent; border: 1px solid transparent; border-radius: 8px; padding: 0; }"
        "QFrame#captureOptions QToolButton { icon-size: 20px; border-radius: 6px; }"
        "QToolButton:hover { background: #e9edf1; }"
        "QToolButton:checked { color: #2167c7; background: #e6f0ff; border: 1px solid transparent; }"
        "QToolButton:disabled { color: #aeb7c4; }"
        "QToolButton::menu-indicator { image: none; width: 0; }"
        "QToolTip { color: #2b3442; background: #ffffff; border: 1px solid #d4d9e1; padding: 4px 7px; font-size: 11px; }"
        "QSlider { background: transparent; height: 24px; }"
        "QSlider::groove:horizontal { height: 3px; background: #c4c9cf; border-radius: 1px; }"
        "QSlider::sub-page:horizontal { background: #2889ed; border-radius: 1px; }"
        "QSlider::add-page:horizontal { background: #c4c9cf; border-radius: 1px; }"
        "QSlider::handle:horizontal { width: 10px; height: 10px; margin: -4px 0; border-radius: 5px; "
        "background: #ffffff; border: 2px solid #2889ed; }"
        "QSlider::handle:horizontal:hover { border: 2px solid #1874cd; }"
        "QComboBox { border: 1px solid #c4c9cf; border-radius: 1px; padding: 1px 3px; font-size: 11px; "
        "background: white; }"
        "QComboBox::drop-down { width: 14px; border: none; }").arg(frame->objectName(), actions->objectName()));
}

AnnotationToolbar::AnnotationToolbar(AnnotationOptions *options, const AddButton &add, Mode mode)
    : QObject(options->parentWidget()), m_options(options), m_group(new QButtonGroup(this))
{
    m_group->setObjectName(QStringLiteral("annotationTools"));
    m_group->setExclusive(mode == Mode::Exclusive);
    for (const auto &spec : annotationTools) {
        auto *button = add(spec.icon, spec.title, spec.title);
        button->setCheckable(true);
        button->setProperty("pageIndex", spec.page);
        button->setProperty("toolNumber", spec.number());
        button->setProperty("toolKey", spec.key);
        m_group->addButton(button, spec.page);
        if (mode == Mode::Toggle) {
            QString keys = platform::primaryShortcutText(QString::number(spec.number()));
            if (!spec.key.isEmpty())
                keys += QStringLiteral(" / ") + spec.key;
            button->setToolTip(QStringLiteral("%1 (%2)").arg(spec.title, keys));
        }
    }
    if (mode == Mode::Toggle) {
        const auto button = [this](int page) { return qobject_cast<QToolButton *>(m_group->button(page)); };
        createMenus(button(0), button(1), button(5));
    }
    connect(m_group, &QButtonGroup::buttonClicked, this, [this](QAbstractButton *button) {
        if (!m_canvas)
            return;
        for (auto *other : m_group->buttons()) {
            if (other != button && other->isChecked()) {
                const QSignalBlocker blocker(other);
                other->setChecked(false);
            }
        }
        const bool enabled = button->isChecked();
        if (enabled) {
            const auto tool = static_cast<AnnotationCanvas::Tool>(button->property("annotationTool").toInt());
            m_options->showPage(m_group->id(button));
            m_canvas->setTool(tool);
            m_options->fitCurrentPage();
        }
        m_options->setVisible(enabled);
        emit toolToggled(enabled);
    });
}

void AnnotationToolbar::bindHistory(QToolButton *undo, QToolButton *redo)
{
    m_undo = undo;
    m_redo = redo;
    connect(undo, &QToolButton::clicked, this, [this] { if (m_canvas) m_canvas->undo(); });
    connect(redo, &QToolButton::clicked, this, [this] { if (m_canvas) m_canvas->redo(); });
    updateHistory();
}

void AnnotationToolbar::updateHistory()
{
    m_undo->setEnabled(m_canvas && m_canvas->canUndo());
    m_redo->setEnabled(m_canvas && m_canvas->canRedo());
}

QVariantMap AnnotationToolbar::groups() const
{
    QVariantMap result;
    for (auto *button : m_group->buttons())
        result.insert(QString::number(m_group->id(button)), button->property("annotationTool"));
    return result;
}

void AnnotationToolbar::rememberTool()
{
    if (auto *button = m_group->button(m_options->stack()->currentIndex()))
        button->setProperty("annotationTool", int(m_canvas->tool()));
}

void AnnotationToolbar::setCanvas(AnnotationCanvas *canvas, const QVariantMap &groups)
{
    if (m_canvas)
        disconnect(m_canvas, nullptr, this, nullptr);
    m_canvas = canvas;
    m_options->setCanvas(canvas);
    updateHistory();
    for (const auto &spec : annotationTools) {
        auto *button = m_group->button(spec.page);
        const QSignalBlocker blocker(button);
        button->setChecked(m_group->exclusive() && spec.page == 0);
        button->setProperty("annotationTool", groups.value(QString::number(spec.page), int(spec.tool)));
    }
    if (!canvas)
        return;
    connect(canvas, &AnnotationCanvas::historyChanged, this, &AnnotationToolbar::updateHistory);
    if (m_group->exclusive()) {
        m_options->showPage(0);
        m_options->show();
        return;
    }
    connect(canvas, &AnnotationCanvas::annotationStyleChanged, this, &AnnotationToolbar::rememberTool);
    connect(canvas, &AnnotationCanvas::arrowStyleChanged, this, &AnnotationToolbar::rememberTool);
    connect(canvas, &AnnotationCanvas::selectionChanged, this, [this] {
        for (auto *button : m_group->buttons()) {
            const QSignalBlocker blocker(button);
            button->setChecked(m_group->id(button) == m_options->stack()->currentIndex());
        }
        rememberTool();
        m_options->fitCurrentPage();
        m_options->show();
        emit optionsChanged();
    });
}

void AnnotationToolbar::createMenus(QToolButton *shapes, QToolButton *lines, QToolButton *textTool)
{
    const auto choices = [this](QToolButton *b, const QList<QPair<QString, AnnotationCanvas::Tool>> &items) {
        auto *menu = new QMenu(b);
        for (const auto &item : items)
        {
            auto *action = menu->addAction(item.first);
            action->setObjectName(item.first);
            connect(action, &QAction::triggered, this, [b, kind = item.second] {
                b->setProperty("annotationTool", int(kind));
                b->setChecked(false);
                b->click();
            });
        }
        b->setMenu(menu);
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(b, &QWidget::customContextMenuRequested, this,
                [b, menu] { menu->popup(b->mapToGlobal(QPoint(0, b->height()))); });
    };
    choices(shapes, {{QStringLiteral("矩形"), AnnotationCanvas::Tool::Rectangle},
                     {QStringLiteral("椭圆"), AnnotationCanvas::Tool::Ellipse},
                     {QStringLiteral("圆角矩形"), AnnotationCanvas::Tool::RoundedRectangle}});
    choices(lines, {{QStringLiteral("直线"), AnnotationCanvas::Tool::Line},
                    {QStringLiteral("箭头"), AnnotationCanvas::Tool::Arrow}});
    auto *arrowStyles = lines->menu()->addMenu(QStringLiteral("箭头样式"));
    const auto addArrowStyle = [this, arrowStyles](const QString &label, AnnotationCanvas::ArrowStyle style) {
        auto *action = arrowStyles->addAction(label);
        connect(action, &QAction::triggered, this, [this, style] {
            if (m_canvas)
                m_canvas->setArrowStyle(style);
        });
    };
    addArrowStyle(QStringLiteral("末端箭头"), AnnotationCanvas::ArrowStyle::End);
    addArrowStyle(QStringLiteral("起点箭头"), AnnotationCanvas::ArrowStyle::Start);
    addArrowStyle(QStringLiteral("双向箭头"), AnnotationCanvas::ArrowStyle::Both);
    addArrowStyle(QStringLiteral("空心末端"), AnnotationCanvas::ArrowStyle::HollowEnd);
    addArrowStyle(QStringLiteral("空心双向"), AnnotationCanvas::ArrowStyle::HollowBoth);

    textTool->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(textTool, &QWidget::customContextMenuRequested, this, [this, textTool](const QPoint &position) {
        QMenu menu;
        QAction *disable = menu.addAction(QStringLiteral("无描边"));
        QAction *colorAction = menu.addAction(QStringLiteral("描边颜色…"));
        QAction *widthAction = menu.addAction(QStringLiteral("描边宽度…"));
        QAction *chosen = menu.exec(textTool->mapToGlobal(position));
        if (!m_canvas)
            return;
        if (chosen == disable)
        {
            m_canvas->setTextOutlineWidth(0.0);
        }
        else if (chosen == colorAction)
        {
            const QColor color =
                QColorDialog::getColor(m_canvas->textOutlineColor(), textTool, QStringLiteral("文字描边颜色"),
                                       QColorDialog::ShowAlphaChannel);
            if (m_canvas && color.isValid())
            {
                m_canvas->setTextOutlineColor(color);
                if (m_canvas->textOutlineWidth() <= 0.0)
                    m_canvas->setTextOutlineWidth(1.0);
            }
        }
        else if (chosen == widthAction)
        {
            bool ok = false;
            const double width =
                QInputDialog::getDouble(textTool, QStringLiteral("文字描边宽度"), QStringLiteral("宽度 (px):"),
                                        m_canvas->textOutlineWidth(), 0.0, 16.0, 1, &ok);
            if (m_canvas && ok)
                m_canvas->setTextOutlineWidth(width);
        }
    });
}

} // namespace snipaste::ui
