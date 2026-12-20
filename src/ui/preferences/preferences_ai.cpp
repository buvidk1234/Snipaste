#include "ui/preferences/preferences_dialog.h"
#include "core/ai/ai_client.h"
#include "core/config/config_store.h"
#include "ui/preferences/preference_widgets.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace snipaste::ui
{
QWidget *PreferencesDialog::createAiPage(QWidget *parent)
{
    auto *page = new QWidget(parent);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(10, 12, 10, 12);
    layout->setSpacing(12);
    auto *hint = preferences::makeHint(QStringLiteral("连接支持图片输入的 OpenAI 兼容服务。"), page);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    const auto settings = core::AiSettings::fromConfig(m_config);
    auto *form = new QFormLayout;
    auto *key = new QLineEdit(settings.apiKey, page);
    key->setObjectName(QStringLiteral("aiApiKey"));
    key->setEchoMode(QLineEdit::Password);
    key->setPlaceholderText(QStringLiteral("填写 API Key"));
    key->setToolTip(QStringLiteral("密钥保存在本机配置文件中。"));
    form->addRow(QStringLiteral("API Key:"), key);
    auto *baseUrl = new QLineEdit(settings.baseUrl, page);
    baseUrl->setObjectName(QStringLiteral("aiBaseUrl"));
    baseUrl->setPlaceholderText(QStringLiteral("https://api.openai.com/v1"));
    form->addRow(QStringLiteral("接口地址:"), baseUrl);
    auto *model = new QLineEdit(settings.model, page);
    model->setObjectName(QStringLiteral("aiModel"));
    model->setPlaceholderText(QStringLiteral("支持图片输入的模型名称"));
    form->addRow(QStringLiteral("模型:"), model);
    layout->addLayout(form);
    auto *test = new QPushButton(QStringLiteral("测试连接"), page);
    test->setObjectName(QStringLiteral("aiTestConnection"));
    auto *testStatus = new QLabel(page);
    testStatus->setObjectName(QStringLiteral("aiTestStatus"));
    testStatus->setWordWrap(true);
    auto *testRow = new QHBoxLayout;
    testRow->addWidget(test);
    testRow->addWidget(testStatus, 1);
    layout->addLayout(testRow);
    auto *saveConversation = new QCheckBox(QStringLiteral("保存 AI 会话，可从历史截图继续追问"), page);
    saveConversation->setObjectName(QStringLiteral("aiSaveConversations"));
    saveConversation->setChecked(m_config.value(QStringLiteral("ai/saveConversations"), true).toBool());
    layout->addWidget(saveConversation);
    connect(test, &QPushButton::clicked, page, [page, test, testStatus, key, baseUrl, model] {
        auto *client = new core::AiClient(
            core::AiSettings{key->text().trimmed(), baseUrl->text().trimmed(), model->text().trimmed()}, {}, page);
        test->setEnabled(false);
        testStatus->setStyleSheet(QString());
        testStatus->setText(QStringLiteral("正在测试…"));
        const auto finish = [test, testStatus, client](const QString &message, const QString &color) {
            test->setEnabled(true);
            testStatus->setStyleSheet(QStringLiteral("color: %1;").arg(color));
            testStatus->setText(message);
            client->deleteLater();
        };
        connect(client, &core::AiClient::answered, page,
                [finish](const QString &, const QList<QImage> &) { finish(QStringLiteral("连接成功"), QStringLiteral("#31834a")); });
        connect(client, &core::AiClient::failed, page,
                [finish](const QString &message) { finish(message, QStringLiteral("#b34a4a")); });
        client->send(QStringLiteral("hi"), false);
    });
    auto *protocol = preferences::makeHint(QStringLiteral("使用 Responses API，自动在地址后添加 /responses。\n生图需要接口和模型支持图片生成工具。"), page);
    protocol->setWordWrap(true);
    layout->addWidget(protocol);
    auto *usage = preferences::makeHint(QStringLiteral("框选截图后，点击下方工具栏的 AI 图标开始对话。\n仅在点击发送时提交当前选区图片。"), page);
    usage->setWordWrap(true);
    layout->addWidget(usage);
    layout->addStretch();
    m_pageSavers.append([this, key, baseUrl, model, saveConversation] {
        m_config.setValue(QStringLiteral("ai/apiKey"), key->text().trimmed());
        m_config.setValue(QStringLiteral("ai/baseUrl"), baseUrl->text().trimmed());
        m_config.setValue(QStringLiteral("ai/model"), model->text().trimmed());
        m_config.setValue(QStringLiteral("ai/saveConversations"), saveConversation->isChecked());
    });
    return page;
}
} // namespace snipaste::ui
