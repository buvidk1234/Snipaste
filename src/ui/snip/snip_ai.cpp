#include "ui/snip/snip_overlay.h"
#include "ui/ai/ai_dialog.h"
#include "ui/translation/translation_popup.h"
#include "ui/annotation/annotation_options.h"

#include <QEvent>
#include <QFrame>

namespace snipaste::ui
{
namespace
{
class DialogLayer final : public QWidget
{
  public:
    using QWidget::QWidget;

  protected:
    bool event(QEvent *event) override
    {
        switch (event->type())
        {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseMove:
        case QEvent::Wheel:
        case QEvent::ContextMenu:
            event->accept();
            return true;
        default:
            return QWidget::event(event);
        }
    }
};
} // namespace

bool SnipOverlay::openDialogLayer(QWidget *dialog)
{
    if (m_dialogLayer)
    {
        delete dialog;
        return false;
    }
    m_dialogLayer = new DialogLayer(this);
    m_dialogLayer->setCursor(Qt::ArrowCursor);
    m_dialogLayer->setGeometry(rect());
    dialog->setParent(m_dialogLayer);
    if (m_annotationOptions)
        m_annotationOptions->closePopups();
    m_dialogLayer->show();
    m_dialogLayer->raise();
    updateToolbarGeometry();
    update();
    return true;
}

void SnipOverlay::closeDialogLayer()
{
    auto *layer = m_dialogLayer;
    if (!layer)
        return;
    m_dialogLayer = nullptr;
    m_aiDialog = nullptr;
    layer->hide();
    layer->deleteLater();
    updateToolbarGeometry();
    setFocus(Qt::OtherFocusReason);
    refreshAnnotationCursor();
    update();
}

void SnipOverlay::showAiDialog(AiDialog *dialog)
{
    if (!openDialogLayer(dialog))
        return;
    m_dialogLayer->setObjectName(QStringLiteral("aiLayer"));
    m_aiDialog = dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->placeNear(m_selection, rect());
    connect(dialog, &AiDialog::closed, this, &SnipOverlay::closeDialogLayer);
    dialog->show();
    dialog->setFocus(Qt::OtherFocusReason);
}

void SnipOverlay::showTranslationPopup(TranslationPopup *popup)
{
    if (!openDialogLayer(popup))
        return;
    connect(popup, &TranslationPopup::dismissed, this, &SnipOverlay::closeDialogLayer);
    popup->showScreenshot(m_selection);
    popup->setFocus(Qt::OtherFocusReason);
}
} // namespace snipaste::ui
