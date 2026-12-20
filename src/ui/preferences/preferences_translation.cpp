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
    auto *provider = new QComboBox(group);
    provider->addItem(QStringLiteral("Google 翻译"), QStringLiteral("google"));
    provider->addItem(QStringLiteral("微软翻译"), QStringLiteral("bing"));
    const QString providerId =
        m_config.value(QStringLiteral("translation/provider"), QStringLiteral("google")).toString();
    const int providerIndex = provider->findData(providerId);
    provider->setCurrentIndex(providerIndex >= 0 ? providerIndex : 0);
    provider->setObjectName(QStringLiteral("translationProvider"));
    form->addRow(QStringLiteral("翻译服务:"), provider);

    auto *target = new QComboBox(group);
    target->addItem(QStringLiteral("简体中文"), QStringLiteral("zh-Hans"));
    target->addItem(QStringLiteral("繁體中文"), QStringLiteral("zh-Hant"));
    target->addItem(QStringLiteral("English"), QStringLiteral("en"));
    target->addItem(QStringLiteral("日本語"), QStringLiteral("ja"));
    const QString targetCode =
        m_config.value(QStringLiteral("translation/targetLanguage"), QStringLiteral("zh-Hans")).toString();
    const int targetIndex = target->findData(targetCode);
    target->setCurrentIndex(targetIndex >= 0 ? targetIndex : 0);
    target->setObjectName(QStringLiteral("translationTargetLanguage"));
    form->addRow(QStringLiteral("目标语言:"), target);

    groupLayout->addLayout(form);
    groupLayout->addWidget(
        makeHint(QStringLiteral("服务商使用各自的免费网页翻译入口，不要求用户填写 API 密钥。"), group));
    groupLayout->addWidget(
        makeHint(QStringLiteral("网页接口可能受频率限制，失败时可以切换服务。"), group));
    layout->addWidget(group);
    layout->addStretch();

    m_pageSavers.append([this, enabled, provider, target] {
        m_config.setValue(QStringLiteral("translation/enabled"), enabled->isChecked());
        m_config.setValue(QStringLiteral("translation/provider"), provider->currentData().toString());
        m_config.setValue(QStringLiteral("translation/targetLanguage"), target->currentData().toString());
    });
    return page;
}

} // namespace snipaste::ui
