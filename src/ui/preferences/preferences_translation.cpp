#include "ui/preferences/preferences_dialog.h"

#include "core/config/config_store.h"
#include "core/translation/translation_provider.h"
#include "ui/preferences/preference_widgets.h"
#include "ui/translation/translation_bubble.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace snipin::ui
{
using namespace preferences;

namespace
{
#ifdef Q_OS_WIN
class TranslationComboBox final : public QComboBox
{
  public:
    explicit TranslationComboBox(QWidget *parent) : QComboBox(parent)
    {
        // Use the item's font for the selected language as well as the popup row.
        setLabelDrawingMode(LabelDrawingMode::UseDelegate);
    }

    void showPopup() override
    {
        // Qt reads this application-wide flag synchronously when opening a combo.
        const bool animate = QApplication::isEffectEnabled(Qt::UI_AnimateCombo);
        if (animate)
            QApplication::setEffectEnabled(Qt::UI_AnimateCombo, false);
        QComboBox::showPopup();
        if (animate)
            QApplication::setEffectEnabled(Qt::UI_AnimateCombo, true);
    }
};
#else
using TranslationComboBox = QComboBox;
#endif
} // namespace

QWidget *PreferencesDialog::createTranslationPage(QWidget *parent)
{
    auto *page = new QWidget(parent);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    auto *group = new QGroupBox(QStringLiteral("翻译"), page);
    auto *groupLayout = new QVBoxLayout(group);
    groupLayout->setContentsMargins(8, 8, 8, 8);
    auto *enabled = new QCheckBox(QStringLiteral("启用取词翻译"), group);
    enabled->setObjectName(QStringLiteral("translationEnabled"));
    enabled->setChecked(m_config.value(QStringLiteral("translation/enabled"), false).toBool());
    groupLayout->addWidget(enabled);
    groupLayout->addWidget(
        makeHint(QStringLiteral("截图翻译可独立使用，开启取词后可从托盘打开单词本。"), group));

    auto *selection = new QCheckBox("划词翻译（拖选或双击文字）", group);
    selection->setObjectName("translationSelection");
    selection->setChecked(m_config.value("translation/selection", true).toBool());
    auto *hover = new QCheckBox("悬停取词（鼠标停留约 0.6 秒）", group);
    hover->setObjectName("translationHover");
    hover->setChecked(m_config.value("translation/hover", false).toBool());
    groupLayout->addWidget(selection);
    groupLayout->addWidget(hover);
#ifdef Q_OS_MACOS
    groupLayout->addWidget(makeHint("允许辅助功能后可直接读取选中文字。悬停或无法读取时改用本地 OCR，需要录屏权限。", group));
#else
    groupLayout->addWidget(makeHint("无法直接读取选区时，悬停或点击浮标才模拟复制。悬停取词可使用本地 OCR。", group));
#endif

    auto *form = new QFormLayout;
    form->setContentsMargins(0, 4, 0, 0);
    form->setHorizontalSpacing(10);

    const auto addLanguages = [](QComboBox *combo, bool includeAuto) {
        if (includeAuto)
            combo->addItem(QStringLiteral("自动检测"), QString());
        combo->addItem(QStringLiteral("简体中文"), QStringLiteral("zh-Hans"));
        combo->addItem(QStringLiteral("繁體中文"), QStringLiteral("zh-Hant"));
        combo->addItem(QStringLiteral("English"), QStringLiteral("en"));
        combo->addItem(QStringLiteral("日本語"), QStringLiteral("ja"));
        combo->addItem(QStringLiteral("한국어"), QStringLiteral("ko"));
#ifdef Q_OS_WIN
        // Avoid a system-wide font fallback search when Qt measures this hidden page.
        auto koreanFont = combo->font();
        koreanFont.setFamily(QStringLiteral("Malgun Gothic"));
        combo->setItemData(combo->count() - 1, koreanFont, Qt::FontRole);
        combo->setMinimumContentsLength(8);
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
#endif
        combo->addItem(QStringLiteral("Français"), QStringLiteral("fr"));
        combo->addItem(QStringLiteral("Deutsch"), QStringLiteral("de"));
        combo->addItem(QStringLiteral("Español"), QStringLiteral("es"));
    };

    auto *provider = new TranslationComboBox(group);
    for (const auto &[id, label] : core::translationProviders)
        provider->addItem(label, id);
    const int providerIndex = provider->findData(m_config.value("translation/provider"));
    provider->setCurrentIndex(providerIndex >= 0 ? providerIndex : provider->findData(core::defaultTranslationProvider));
    provider->setObjectName(QStringLiteral("translationProvider"));
    form->addRow(QStringLiteral("翻译引擎"), provider);

    auto *source = new TranslationComboBox(group);
    addLanguages(source, true);
    const QString sourceCode =
        m_config.value(QStringLiteral("translation/sourceLanguage"), QString()).toString();
    const int sourceIndex = source->findData(sourceCode);
    source->setCurrentIndex(sourceIndex >= 0 ? sourceIndex : 0);
    source->setObjectName(QStringLiteral("translationSourceLanguage"));
    form->addRow(QStringLiteral("源语言"), source);

    auto *target = new TranslationComboBox(group);
    target->addItem("中英互译", "zh-en");
    addLanguages(target, false);
    const QString targetCode =
        m_config.value(QStringLiteral("translation/targetLanguage"), QStringLiteral("zh-en")).toString();
    const int targetIndex = target->findData(targetCode);
    target->setCurrentIndex(targetIndex >= 0 ? targetIndex : 0);
    target->setObjectName(QStringLiteral("translationTargetLanguage"));
    form->addRow(QStringLiteral("目标语言"), target);

    auto *model = new QLineEdit(m_config.value("translation/model").toString(), group);
    model->setObjectName("translationModel");
    model->setPlaceholderText("跟随 AI 默认模型");
    form->addRow("AI 文本模型", model);
    groupLayout->addLayout(form);
    groupLayout->addWidget(makeHint("AI 翻译和详解沿用 AI 设置。AI 截图翻译会将选区图片发给默认视觉模型。", group));
    groupLayout->addWidget(makeHint("微软、Google 和有道只接收文字。有道支持中英互译、音标和释义。", group));
    layout->addWidget(group);

    auto *appearance = new QGroupBox("取词浮标", page);
    auto *options = new QVBoxLayout(appearance);
    auto *samples = new QHBoxLayout;
    auto *styles = new QButtonGroup(appearance);
    auto *size = new TranslationComboBox(appearance);
    size->setObjectName("bubbleSize");
    size->addItems({"小", "中", "大"});
    auto *animated = new QCheckBox("交互动画", appearance);
    animated->setObjectName("bubbleAnimated");
    auto *fade = new QCheckBox("闲置时淡化", appearance);
    fade->setObjectName("bubbleFade");
    const auto current = BubbleOptions::load(m_config);
    size->setCurrentIndex(current.size);
    animated->setChecked(current.animated);
    fade->setChecked(current.fade);
    const std::pair<QString, QString> choices[] = {
        {"dot", "经典红点"}, {"snowflake", "冰晶雪花"}, {"ghost", "小幽灵"}};
    for (const auto &[id, label] : choices)
    {
        auto *sample = new TranslationBubble(appearance);
        sample->setObjectName("bubble-" + id);
        sample->setProperty("bubbleStyle", id);
        sample->setText(label);
        styles->addButton(sample);
        sample->setChecked(id == current.style);
        samples->addWidget(sample);
        const auto preview = [sample, id, size, animated, fade] {
            sample->setOptions({id, size->currentIndex(), animated->isChecked(), fade->isChecked()});
        };
        preview();
        connect(size, &QComboBox::currentIndexChanged, sample, preview);
        connect(animated, &QCheckBox::toggled, sample, preview);
        connect(fade, &QCheckBox::toggled, sample, preview);
    }
    auto *controls = new QHBoxLayout;
    controls->addWidget(new QLabel("大小", appearance));
    controls->addWidget(size);
    controls->addStretch();
    controls->addWidget(animated);
    controls->addSpacing(12);
    controls->addWidget(fade);
    options->addLayout(samples);
    options->addLayout(controls);
    layout->addWidget(appearance);
    m_pageSavers.append([this, styles, size, animated, fade] {
        m_config.setValue("translation/bubbleStyle", styles->checkedButton()->property("bubbleStyle"));
        m_config.setValue("translation/bubbleSize", size->currentIndex());
        m_config.setValue("translation/bubbleAnimated", animated->isChecked());
        m_config.setValue("translation/bubbleFade", fade->isChecked());
    });
    layout->addStretch();

    m_pageSavers.append([this, enabled, selection, hover, provider, source, target, model] {
        m_config.setValue("translation/model", model->text().trimmed());
        m_config.setValue(QStringLiteral("translation/enabled"), enabled->isChecked());
        m_config.setValue("translation/selection", selection->isChecked());
        m_config.setValue("translation/hover", hover->isChecked());
        m_config.setValue(QStringLiteral("translation/provider"), provider->currentData().toString());
        m_config.setValue(QStringLiteral("translation/sourceLanguage"), source->currentData().toString());
        m_config.setValue(QStringLiteral("translation/targetLanguage"), target->currentData().toString());
    });
    return page;
}

} // namespace snipin::ui
