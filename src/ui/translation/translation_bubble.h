#pragma once

#include <QTimer>
#include <QToolButton>
#include <QVariantAnimation>

namespace snipaste::core { class ConfigStore; }

namespace snipaste::ui
{
struct BubbleOptions
{
    QString style = "dot";
    int size = 1;
    bool animated = true;
    bool fade = true;

    static BubbleOptions load(const core::ConfigStore &config);
};

class TranslationBubble final : public QToolButton
{
  public:
    explicit TranslationBubble(QWidget *parent = nullptr);
    void setOptions(const BubbleOptions &options);
    void startReading();
    void finishReading(bool hasText);
    void dismiss();

  protected:
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
    void paintEvent(QPaintEvent *) override;

  private:
    enum class State { Ready, Dim, Hover, Reading, Empty, Closing };
    void transition(State state);
    BubbleOptions m_options;
    State m_state = State::Ready;
    QTimer m_idle;
    QVariantAnimation m_motion;
    QVariantAnimation m_spin;
    QPointF m_frame{0, 1}; // emphasis (collapsed, normal, highlighted), opacity
};
} // namespace snipaste::ui
