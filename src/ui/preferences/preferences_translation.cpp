#include "ui/preferences/preferences_dialog.h"

#include "core/config/config_store.h"
#include "ui/preferences/preference_widgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardItemModel>
#include <QVBoxLayout>

namespace snipaste::ui
{
using namespace preferences;

QWidget *PreferencesDialog::createTranslationPage(QWidget *parent)
{
    auto *page = new QWidget(parent);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    auto *group = new QGroupBox(QStringLiteral("翻译"), page);
    auto *groupLayout = new QVBoxLayout(group);
    groupLayout->setContentsMargins(8, 8, 8, 8);
    auto *enabled = new QCheckBox(QStringLiteral("启用翻译功能"), group);
    enabled->setObjectName(QStringLiteral("translationEnabled"));
    enabled->setChecked(m_config.value(QStringLiteral("translation/enabled"), false).toBool());
    groupLayout->addWidget(enabled);
    groupLayout->addWidget(
        makeHint(QStringLiteral("开启后启用划词翻译，并在托盘显示单词本入口。"), group));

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
        combo->addItem(QStringLiteral("Français"), QStringLiteral("fr"));
        combo->addItem(QStringLiteral("Deutsch"), QStringLiteral("de"));
        combo->addItem(QStringLiteral("Español"), QStringLiteral("es"));
    };

    auto *provider = new QComboBox(group);
    provider->addItem(QStringLiteral("Google 翻译"), QStringLiteral("google"));
    provider->addItem(QStringLiteral("微软翻译"), QStringLiteral("bing"));
    provider->addItem(QStringLiteral("AI 翻译（即将接入）"), QStringLiteral("ai"));
    if (auto *providerModel = qobject_cast<QStandardItemModel *>(provider->model()))
        providerModel->item(provider->count() - 1)->setEnabled(false);
    const QString providerId =
        m_config.value(QStringLiteral("translation/provider"), QStringLiteral("google")).toString();
    const int providerIndex = provider->findData(providerId);
    provider->setCurrentIndex(providerIndex >= 0 ? providerIndex : 0);
    provider->setObjectName(QStringLiteral("translationProvider"));
    form->addRow(QStringLiteral("翻译引擎"), provider);

    auto *source = new QComboBox(group);
    addLanguages(source, true);
    const QString sourceCode =
        m_config.value(QStringLiteral("translation/sourceLanguage"), QString()).toString();
    const int sourceIndex = source->findData(sourceCode);
    source->setCurrentIndex(sourceIndex >= 0 ? sourceIndex : 0);
    source->setObjectName(QStringLiteral("translationSourceLanguage"));
    form->addRow(QStringLiteral("源语言"), source);

    auto *target = new QComboBox(group);
    addLanguages(target, false);
    const QString targetCode =
        m_config.value(QStringLiteral("translation/targetLanguage"), QStringLiteral("zh-Hans")).toString();
    const int targetIndex = target->findData(targetCode);
    target->setCurrentIndex(targetIndex >= 0 ? targetIndex : 0);
    target->setObjectName(QStringLiteral("translationTargetLanguage"));
    form->addRow(QStringLiteral("目标语言"), target);

    groupLayout->addLayout(form);
    groupLayout->addWidget(
        makeHint(QStringLiteral("Google 和微软使用各自的免费网页翻译入口，不要求用户填写 API 密钥。"), group));
    groupLayout->addWidget(
        makeHint(QStringLiteral("AI 翻译将在接入后开放，网页接口失败时可以切换引擎。"), group));
    layout->addWidget(group);
    layout->addStretch();

    m_pageSavers.append([this, enabled, provider, source, target] {
        m_config.setValue(QStringLiteral("translation/enabled"), enabled->isChecked());
        m_config.setValue(QStringLiteral("translation/provider"), provider->currentData().toString());
        m_config.setValue(QStringLiteral("translation/sourceLanguage"), source->currentData().toString());
        m_config.setValue(QStringLiteral("translation/targetLanguage"), target->currentData().toString());
    });
    return page;
}

} // namespace snipaste::ui
