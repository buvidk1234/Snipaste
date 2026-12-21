#include "ui/preferences/preferences_dialog.h"
#include "core/config/config_store.h"
#include "platform/startup_integration.h"
#include "ui/preferences/preference_widgets.h"
#include <QApplication>
#include <QCheckBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace snipaste::ui
{
using preferences::compactLayoutTree;
PreferencesDialog::PreferencesDialog(core::ConfigStore &config, QWidget *parent)
    : QDialog(parent), m_config(config)
{
    setWindowTitle(QStringLiteral("Snipaste 首选项"));
    // Global capture hotkeys open independent windows that must still receive input.
    setModal(false);
    setAttribute(Qt::WA_QuitOnClose, false);
    // All pages share a fixed logical width; their height follows the active tab.
    setFixedWidth(508);
    setMinimumHeight(0);
    setMaximumHeight(QWIDGETSIZE_MAX);
    setWindowFlag(Qt::WindowStaysOnTopHint, true);
    QFont compactFont = QApplication::font();
    compactFont.setPointSize(9);
    setFont(compactFont);
    setStyleSheet(
        QStringLiteral(
            "QDialog { background: #f5f5f5; color: #222222; }"
            "QTabWidget::pane { background: #ffffff; border: 1px solid #d6d6d6; "
            "border-radius: 0; top: -1px; }"
            "QTabBar { qproperty-drawBase: 0; }"
            "QTabBar::tab { background: #eeeeee; color: #333333; border: 1px solid #d6d6d6; "
            "border-bottom-color: #c8c8c8; border-top-left-radius: 0; "
            "border-top-right-radius: 0; padding: 3px 8px; min-width: 32px; }"
            "QTabWidget#preferencesTabs > QTabBar::tab { min-width: 31px; }"
            "QTabBar::tab:hover { background: #f8f8f8; color: #111111; }"
            "QTabBar::tab:selected { background: #ffffff; color: #111111; "
            "border-color: #d6d6d6; border-bottom-color: #ffffff; }"
            "QGroupBox { color: #333333; font-weight: normal; margin-top: 8px; padding: 4px 6px; "
            "border: 1px solid #d6d6d6; border-radius: 0; background: #fafafa; }"
            "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; "
            "background: #fafafa; }"
            "QLabel { color: #222222; }"
            "QPushButton, QToolButton { color: #222222; background: #ffffff; border: 1px solid #cfcfcf; "
            "border-radius: 2px; min-height: 22px; padding: 2px 8px; }"
            "QPushButton:hover, QToolButton:hover { background: #f2f2f2; border-color: #aaaaaa; }"
            "QPushButton:pressed, QToolButton:pressed { background: #e8e8e8; border-color: #999999; }"
            "QPushButton:focus, QToolButton:focus { border-color: #888888; }"
            "QPushButton:disabled, QToolButton:disabled { color: #999999; background: #f3f3f3; "
            "border-color: #dddddd; }"
            "QLineEdit, QComboBox, QKeySequenceEdit { color: #222222; "
            "background: #ffffff; border: 1px solid #bdbdbd; border-radius: 0; "
            "min-height: 22px; padding: 1px 7px; }"
            "QLineEdit:focus, QComboBox:focus, QKeySequenceEdit:focus { "
            "border: 1px solid #777777; background: #ffffff; }"
            "QLineEdit:hover, QComboBox:hover, QKeySequenceEdit:hover { border-color: #999999; }"
            "QLineEdit:read-only { background: #f7f7f7; color: #444444; }"
            "QComboBox { padding: 0 0 0 8px; }"
            "QComboBox::drop-down { subcontrol-origin: border; subcontrol-position: top right; "
            "width: 12px; background: transparent; border: none; }"
            "QComboBox::drop-down:hover { background: transparent; }"
            "QComboBox::down-arrow { image: url(:/resources/preferences-arrow-down.svg); width: 8px; height: 8px; }"
            "QComboBox QAbstractItemView { color: #222222; background: #ffffff; "
            "border: 1px solid #bdbdbd; selection-background-color: #666666; "
            "selection-color: #ffffff; padding: 2px; }"
            "QSpinBox { color: #222222; background: #ffffff; border: 1px solid #bdbdbd; "
            "border-radius: 0; min-height: 22px; padding: 1px 0 1px 7px; }"
            "QSpinBox:focus { border: 1px solid #777777; background: #ffffff; }"
            "QSpinBox:hover { border-color: #999999; }"
            "QSpinBox::up-button, QSpinBox::down-button { subcontrol-origin: border; "
            "width: 18px; right: 0; background: #f1f1f1; border: 1px solid #9d9d9d; }"
            "QSpinBox::up-button { subcontrol-position: top right; height: 11px; "
            "border-bottom-color: #b6b6b6; }"
            "QSpinBox::down-button { subcontrol-position: bottom right; height: 11px; "
            "border-top-color: #b6b6b6; }"
            "QSpinBox::up-button:hover, QSpinBox::down-button:hover { background: #e5e5e5; "
            "border-color: #858585; }"
            "QSpinBox::up-button:pressed, QSpinBox::down-button:pressed { background: #d7d7d7; "
            "border-color: #707070; }"
            "QSpinBox::up-arrow { image: url(:/resources/preferences-arrow-up.svg); width: 8px; height: 8px; }"
            "QSpinBox::down-arrow { image: url(:/resources/preferences-arrow-down.svg); width: 8px; height: 8px; }"
            "QCheckBox, QRadioButton { spacing: 6px; padding: 0; color: #222222; }"
            // Use an even logical indicator size and no fractional margin so
            // the native indicator keeps equal pixels on all four sides at
            // fractional DPI scales.
            "QCheckBox::indicator, QRadioButton::indicator { width: 14px; height: 14px; margin: 0; }"
            "QCheckBox:disabled, QRadioButton:disabled { color: #999999; }"
            "QToolButton#preferencesHelp { color: #555555; background: transparent; border: 1px solid #777777; "
            "border-radius: 9px; min-height: 18px; padding: 0; font-weight: 600; }"
            "QToolButton#preferencesHelp:hover { color: #111111; background: #eeeeee; }"
            "QToolTip { color: #f5f5f5; background: #333333; border: 1px solid #555555; "
            "padding: 5px 7px; }"));

    auto *tabs = new QTabWidget(this);

    tabs->setObjectName(QStringLiteral("preferencesTabs"));
    auto *generalPage = createGeneralPage(tabs);
    tabs->addTab(generalPage, QStringLiteral("常规"));
    auto *interfacePage = createInterfacePage(tabs);
    auto *interfaceTabs = interfacePage->findChild<QTabWidget *>();
    tabs->addTab(interfacePage, QStringLiteral("界面"));

    auto *capturePage = createCapturePage(tabs);
    auto *captureTabs = capturePage->findChild<QTabWidget *>(QStringLiteral("captureTabs"));
    tabs->addTab(capturePage, QStringLiteral("截屏"));

    auto *pastePage = createPastePage(tabs);
    auto *pasteTabs = pastePage->findChild<QTabWidget *>(QStringLiteral("pasteTabs"));
    tabs->addTab(pastePage, QStringLiteral("贴图"));

    auto *outputPage = createOutputPage(tabs);
    auto *outputTabs = outputPage->findChild<QTabWidget *>(QStringLiteral("outputTabs"));
    tabs->addTab(outputPage, QStringLiteral("输出"));

    auto *controlPage = createControlPage(tabs);
    auto *controlTabs = controlPage->findChild<QTabWidget *>(QStringLiteral("controlTabs"));
    tabs->addTab(controlPage, QStringLiteral("控制"));

    auto *translationPage = createTranslationPage(tabs);
    tabs->addTab(translationPage, QStringLiteral("翻译"));

    // The update page follows the compact professional edition layout.  Keep
    // the old general/* keys as compatibility aliases while storing the
    // complete settings under update/* for future updater integration.
    auto *updatePage = createUpdatePage(tabs);
    tabs->addTab(updatePage, QStringLiteral("更新"));

    tabs->addTab(createAiPage(tabs), QStringLiteral("AI"));

    auto *aboutPage = createAboutPage(tabs);
    tabs->addTab(aboutPage, QStringLiteral("关于"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->addWidget(tabs);
    compactLayoutTree(layout);

    const auto resizeToCurrentPage = [this, tabs, layout] {
        QWidget *page = tabs->currentWidget();
        if (!page)
            return;

        const int pageReferenceHeight = page->property("referenceHeight").toInt();
        int pageHeight = pageReferenceHeight > 0 ? pageReferenceHeight : page->sizeHint().height();
        if (auto *nested = page->findChild<QTabWidget *>())
        {
            QWidget *current = nested->currentWidget();
            const int referenceHeight = current ? current->property("referenceHeight").toInt() : 0;
            const int currentHeight =
                referenceHeight > 0 ? referenceHeight : (current ? current->sizeHint().height() : 0);
            const int nestedHeight = currentHeight + nested->tabBar()->sizeHint().height() + 8;
            nested->setFixedHeight(nestedHeight);
            pageHeight = nestedHeight + 8;
        }

        const int outerTabHeight = tabs->tabBar()->sizeHint().height() + pageHeight + 8;
        tabs->setFixedHeight(outerTabHeight);
        const QMargins margins = layout->contentsMargins();
        const int totalHeight = margins.top() + margins.bottom() + outerTabHeight;
        setFixedHeight(totalHeight);
    };
    const auto queueResize = [this, resizeToCurrentPage] {
        QTimer::singleShot(0, this, resizeToCurrentPage);
    };
    QObject::connect(tabs, &QTabWidget::currentChanged, this, [queueResize](int) { queueResize(); });
    for (QTabWidget *nested : {interfaceTabs, captureTabs, pasteTabs, outputTabs, controlTabs})
    {
        QObject::connect(nested, &QTabWidget::currentChanged, this, [queueResize](int) { queueResize(); });
    }
    QTimer::singleShot(0, this, resizeToCurrentPage);
}

void PreferencesDialog::accept()
{
    const bool startup = m_startupCheck->isChecked();
    const bool startupChanged = startup != m_config.value(QStringLiteral("general/startup"), false).toBool();
    for (const auto &save : m_pageSavers)
        save();
    m_config.save();
    if (startupChanged && !platform::setLoginStartup(startup))
        qWarning() << "failed to update login startup";
    QDialog::accept();
}
void PreferencesDialog::reject()
{
    // Closing preferences applies changes and refreshes runtime settings.
    accept();
}
} // namespace snipaste::ui
