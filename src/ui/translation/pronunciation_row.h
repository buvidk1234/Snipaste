#pragma once

#include "core/translation/translation_provider.h"

#include <QWidget>

class QHBoxLayout;
class QToolButton;

namespace snipaste::ui
{

QToolButton *createSpeakButton(QWidget *parent, const QString &dialect = {});

class PronunciationRow final : public QWidget
{
    Q_OBJECT

  public:
    explicit PronunciationRow(QWidget *parent);
    void setPronunciations(const QString &source, const QList<core::TranslationPronunciation> &pronunciations);
    void fitToWidth(int available);

  signals:
    void heightChanged();

  protected:
    void resizeEvent(QResizeEvent *event) override;

  private:
    QHBoxLayout *m_row;
};

} // namespace snipaste::ui
