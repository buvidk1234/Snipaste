#include "ui/tray/tray_controller.h"

#include "core/command/command_registry.h"
#include "core/config/config_store.h"
#include "platform/keyboard.h"
#include "ui/preferences/appearance_settings.h"

#include <QAction>
#include <QApplication>
#include <QCursor>
#include <QFileInfo>
#include <QKeySequence>
#include <QMenu>
#include <QScreen>
#include <QStyle>
#include <QSystemTrayIcon>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace snipin::ui {

TrayController::TrayController(core::CommandRegistry &commands, core::ConfigStore &config, QObject *parent)
    : QObject(parent)
    , m_commands(commands)
    , m_config(config)
    , m_tray(new QSystemTrayIcon(this))
{
#ifdef Q_OS_WIN
    connect(qApp, &QGuiApplication::primaryScreenChanged, this, &TrayController::refreshIcon);
#endif
    refreshIcon();
    m_tray->setToolTip(QCoreApplication::applicationName());

    m_menu = std::make_unique<QMenu>();
    auto *menu = m_menu.get();
    menu->setObjectName(QStringLiteral("trayContextMenu"));
    m_commands.registerCommand({QStringLiteral("tray.showMenu"), QStringLiteral("显示托盘菜单"),
                               [this] {
                                   setExtendedMenuEnabled(
                                       m_config.value(QStringLiteral("general/extendedTrayMenu"), true).toBool());
                                   m_menu->popup(QCursor::pos());
                               }});
    menu->setStyleSheet(QStringLiteral(
        "QMenu { background: #ffffff; color: #202124; border: 1px solid #aeb8c2; "
        "border-radius: 7px; padding: 2px 0; font-size: 9pt; }"
        "QMenu::item { padding: 3px 18px 3px 10px; margin: 0 2px; border-radius: 2px; }"
        "QMenu::item:selected { background: #86c1ea; color: #111111; }"
        "QMenu::separator { height: 1px; background: #d7d7d7; margin: 3px 6px; }"
        "QMenu::right-arrow { image: none; border: 4px solid transparent; "
        "border-left-color: #666666; width: 0; height: 0; margin-right: 2px; }"));
    const auto addCommand = [this](QMenu *target,
                                   const QString &label,
                                         const QString &command,
                                         const QKeySequence &shortcut = {}) {
        auto *action = target->addAction(label);
        if (!shortcut.isEmpty()) {
            action->setShortcut(shortcut);
            action->setShortcutVisibleInContextMenu(true);
        }
        QObject::connect(action, &QAction::triggered, this, [this, command] {
            m_commands.execute(command);
        });
        return action;
    };

    // Keep the primary menu identical in density and order to Snipin's
    // reference menu. Less common operations live under “更多功能”.
    addCommand(menu, QStringLiteral("截屏"), QStringLiteral("snip.start"), QKeySequence(Qt::Key_F1));
    addCommand(menu, QStringLiteral("截屏并自动复制"),
               QStringLiteral("snip.copy"),
               snipin::platform::primaryKeySequence(Qt::Key_F1));
    addCommand(menu, QStringLiteral("自定义截屏"),
               QStringLiteral("snip.custom"),
               QKeySequence(Qt::SHIFT | Qt::Key_F1));
    addCommand(menu, QStringLiteral("贴图"), QStringLiteral("paste.clipboard"), QKeySequence(Qt::Key_F3));
    addCommand(menu, QStringLiteral("隐藏/显示所有贴图"),
               QStringLiteral("paste.toggleAll"),
               QKeySequence(Qt::SHIFT | Qt::Key_F3));
    addCommand(menu, QStringLiteral("切换到另一贴图组"),
               QStringLiteral("paste.switchGroup"),
               snipin::platform::primaryKeySequence(Qt::Key_F3));
    m_extendedActions.append(addCommand(menu, QStringLiteral("清空截屏历史"), QStringLiteral("history.clear")));
    menu->addSeparator();

    m_extendedActions.append(addCommand(menu, QStringLiteral("禁用快捷键"), QStringLiteral("hotkeys.toggle")));
    menu->addSeparator();

    auto *pasteMenu = menu->addMenu(QStringLiteral("贴图"));
    m_extendedActions.append(pasteMenu->menuAction());
    addCommand(pasteMenu, QStringLiteral("从剪贴板贴图"), QStringLiteral("paste.clipboard"),
               QKeySequence(Qt::Key_F3));
    addCommand(pasteMenu, QStringLiteral("隐藏/显示所有贴图"), QStringLiteral("paste.toggleAll"),
               QKeySequence(Qt::SHIFT | Qt::Key_F3));
    addCommand(pasteMenu, QStringLiteral("切换到另一贴图组"), QStringLiteral("paste.switchGroup"),
               snipin::platform::primaryKeySequence(Qt::Key_F3));
    pasteMenu->addSeparator();
    addCommand(pasteMenu, QStringLiteral("管理贴图组"), QStringLiteral("paste.groupManager"));
    addCommand(pasteMenu, QStringLiteral("Solo 模式"), QStringLiteral("paste.solo"));
    addCommand(pasteMenu, QStringLiteral("清空当前贴图组"), QStringLiteral("paste.emptyGroup"));
    addCommand(pasteMenu, QStringLiteral("销毁所有贴图"), QStringLiteral("paste.destroyAll"));

    menu->addSeparator();

    m_wordbookAction = addCommand(menu, QStringLiteral("单词本"), QStringLiteral("translation.wordbook"));
    m_wordbookAction->setVisible(m_config.value(QStringLiteral("translation/enabled"), false).toBool());
    menu->addSeparator();
    addCommand(menu, QStringLiteral("首选项…"), QStringLiteral("preferences.open"));
    addCommand(menu, QStringLiteral("帮助"), QStringLiteral("help.open"));
    addCommand(menu, QStringLiteral("检查更新…"), QStringLiteral("update.checkNow"));
    menu->addSeparator();
    addCommand(menu, QStringLiteral("重新启动"), QStringLiteral("app.restart"));
    addCommand(menu, QStringLiteral("退出"), QStringLiteral("app.quit"));

    const auto executeTrayAction = [this](const QString &key, const QString &fallback) {
        const QString action = m_config.value(key, fallback).toString().trimmed();
        if (action.isEmpty())
            return;
        if (!m_commands.execute(action))
            m_tray->showMessage(QStringLiteral("托盘操作未执行"), QStringLiteral("未知命令：%1").arg(action));
    };
    QObject::connect(m_tray,
                     &QSystemTrayIcon::activated,
                     this,
                     [executeTrayAction](QSystemTrayIcon::ActivationReason reason) {
                         if (reason == QSystemTrayIcon::Trigger)
                             executeTrayAction(QStringLiteral("control/trayLeft"), QStringLiteral("snip"));
                         else if (reason == QSystemTrayIcon::MiddleClick)
                             executeTrayAction(QStringLiteral("control/trayMiddle"), QStringLiteral("paste"));
                         else if (reason == QSystemTrayIcon::Context)
                             executeTrayAction(QStringLiteral("control/trayRight"), QStringLiteral("show-tray-menu"));
                     });

    // Handle Context ourselves: Qt's automatic menu would otherwise open
    // even when the user bound the right button to a different command.
    setExtendedMenuEnabled(m_config.value(QStringLiteral("general/extendedTrayMenu"), true).toBool());
}

void TrayController::refreshIcon()
{
    QIcon trayIcon = applicationIcon();
    const int trayIconMode = m_config.value(QStringLiteral("interface/trayIconMode"), 0).toInt();
    const QString trayIconPath = m_config.value(QStringLiteral("interface/trayIconPath")).toString().trimmed();
    if (trayIconMode == 2 && !trayIconPath.isEmpty() && QFileInfo::exists(trayIconPath))
        trayIcon = QIcon(trayIconPath);
#ifdef Q_OS_WIN
    else if (auto *screen = QGuiApplication::primaryScreen()) {
        connect(screen, &QScreen::physicalDotsPerInchChanged, this, &TrayController::refreshIcon,
                Qt::UniqueConnection);
        // Windows already reports physical pixels. Avoid scaling the SVG a second time in Qt.
        const UINT dpi = qRound(USER_DEFAULT_SCREEN_DPI * screen->devicePixelRatio());
        const QSize size(GetSystemMetricsForDpi(SM_CXSMICON, dpi), GetSystemMetricsForDpi(SM_CYSMICON, dpi));
        trayIcon = QIcon(trayIcon.pixmap(size, 1.0));
    }
#endif
#ifdef Q_OS_MACOS
    // QIcon loads custom files lazily. A corrupt file otherwise leaves an empty status item.
    if (trayIconMode == 2 && trayIcon.pixmap(18, 18).isNull())
        trayIcon = applicationIcon();
#endif
    m_tray->setIcon(trayIcon);
}

TrayController::~TrayController() = default;

void TrayController::show()
{
    m_tray->show();
    if (!m_config.recordFirstLaunch())
        return;

    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        m_tray->showMessage(QCoreApplication::applicationName(), QStringLiteral("系统托盘不可用"));
        return;
    }
    m_tray->showMessage(QStringLiteral("%1 已启动").arg(QCoreApplication::applicationName()),
                        QStringLiteral("程序已驻留系统托盘：F1 截图，F3 贴图；右键托盘图标打开菜单。"),
                        QSystemTrayIcon::Information,
                        3500);
}

void TrayController::hide()
{
    m_tray->hide();
}

void TrayController::setExtendedMenuEnabled(bool enabled)
{
    for (QAction *action : m_extendedActions)
        if (action)
            action->setVisible(enabled);
}

void TrayController::setTranslationEnabled(bool enabled)
{
    if (m_wordbookAction)
        m_wordbookAction->setVisible(enabled);
}

QMenu *TrayController::contextMenu() const
{
    const_cast<TrayController *>(this)->setExtendedMenuEnabled(
        m_config.value(QStringLiteral("general/extendedTrayMenu"), true).toBool());
    const_cast<TrayController *>(this)->setTranslationEnabled(
        m_config.value(QStringLiteral("translation/enabled"), false).toBool());
    return m_menu.get();
}

} // namespace snipin::ui
