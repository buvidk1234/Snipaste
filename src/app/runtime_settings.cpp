#include "app/runtime_settings.h"

#include "app/logging.h"
#include "platform/desktop_integration.h"
#include "ui/clipboard_output.h"
#include "ui/preferences/appearance_settings.h"
#include <QApplication>
#include <QRegularExpression>

namespace snipin::app
{

bool isApplicationIgnored(const snipin::core::ConfigStore &config, const QString &key)
{
    QStringList ignored = config.value(key).toStringList();
    if (ignored.isEmpty())
        ignored = config.value(key).toString().split(QRegularExpression(QStringLiteral("[,;\\n]+")),
                                                     Qt::SkipEmptyParts);
    if (ignored.isEmpty())
        return false;
    return snipin::platform::foregroundApplicationMatches(ignored);
}

bool isHotkeyIgnored(const snipin::core::ConfigStore &config)
{
    return isApplicationIgnored(config, QStringLiteral("hotkeys/ignoreApplications"));
}

QStringList configuredProcessList(const snipin::core::ConfigStore &config, const QString &key,
                                  const QString &legacyKey)
{
    QVariant value = config.value(key);
    if (!value.isValid() && !legacyKey.isEmpty())
        value = config.value(legacyKey);
    QStringList entries = value.toStringList();
    if (entries.isEmpty())
        entries = value.toString().split(QRegularExpression(QStringLiteral("[,;\\n]+")), Qt::SkipEmptyParts);
    for (QString &entry : entries)
        entry = entry.trimmed();
    entries.removeAll(QString());
    return entries;
}

qreal configuredPasteOpacity(const snipin::core::ConfigStore &config)
{
    // Older development builds wrote the value as a normalized fraction
    // (0.1..1.0), while the preferences page writes a percentage
    // (10..100).  Accept both formats so an old 0.8 value cannot become
    // 0.008 and get clamped to a nearly invisible paste.
    const double raw = config.value(QStringLiteral("paste/opacity"), 100).toDouble();
    const double normalized = raw > 1.0 ? raw / 100.0 : raw;
    return qBound<qreal>(0.1, qreal(normalized), 1.0);
}

QColor parseColorSpec(const QString &value, const QColor &fallback)
{
    const QString text = value.trimmed();
    if (text.isEmpty())
        return fallback;
    QColor color(text);
    return color.isValid() ? color : fallback;
}

void applyPasteSettings(const snipin::core::ConfigStore &config, snipin::ui::PasteManager &pasteManager)
{
    const auto configuredPasteMouseActions = [&config] {
        QStringList actions;
        actions.reserve(18);
        for (int index = 0; index < 18; ++index)
            actions.append(config.value(QStringLiteral("control/mouseAction%1").arg(index)).toString());
        return actions;
    };
    pasteManager.setRestoreCount(config.value(QStringLiteral("paste/restoreCount"), 1).toInt());
    pasteManager.setUseCapturePosition(
        config.value(QStringLiteral("paste/useCapturePosition"), true).toBool());
    pasteManager.setDefaultOpacity(configuredPasteOpacity(config));
    ui::PasteWindowSettings windows;
    windows.shadowEnabled = config.value(QStringLiteral("paste/shadow"), true).toBool();
#ifdef Q_OS_MACOS
    windows.shadowColor = parseColorSpec(config.value("paste/shadowColor").toString(), windows.shadowColor);
#endif
    windows.resizeEnabled = !config.value(QStringLiteral("paste/disable_frame_resize"), false).toBool();
    pasteManager.setMagneticAttachThreshold(
        config
            .value(QStringLiteral("paste/magnetic_attach_threshold"),
                   config.value(QStringLiteral("magnetic_attach_threshold"), 50))
            .toInt());
    windows.exchangeNavigationKeys = config.value(QStringLiteral("hotkeys/exchange_wasd_and_arrow_keys"), false).toBool();
    const qreal maxDownloadMb =
        config
            .value(QStringLiteral("misc/auto_download_max_image_size_mb"),
                   config.value(QStringLiteral("auto_download_max_image_size_mb"), 20.0))
            .toDouble();
    windows.maxNetworkImageBytes = maxDownloadMb <= 0.0 ? 0 : qRound64(maxDownloadMb * 1024.0 * 1024.0);
    windows.maxSize = config.value(QStringLiteral("paste/maxSize"), 12000).toInt();
    windows.thumbnailSize = QSize(config.value(QStringLiteral("paste/thumbWidth"), 62).toInt(),
                                  config.value(QStringLiteral("paste/thumbHeight"), 62).toInt());
    windows.wheelCenter = config.value(QStringLiteral("paste/wheelCenter"), false).toBool();
    windows.resetTransform = config.value(QStringLiteral("paste/resetTransform"), true).toBool();
    windows.helpKeys = config.value(QStringLiteral("paste/helpKeys"), false).toBool();
    windows.disableDpiScaling = config.value(QStringLiteral("general/disablePasteDpiScaling"), false).toBool();
    windows.closeConfirm = config.value(QStringLiteral("paste/closeConfirm"), true).toBool();
    windows.destroyConfirm = config.value(QStringLiteral("paste/destroyConfirm"), true).toBool();
    windows.copyAsFileMode = config.value(QStringLiteral("output/copyAsFileMode"), 1).toInt();
    windows.backgroundMode = config.value(QStringLiteral("paste/backgroundMode"), QStringLiteral("伪透明")).toString();
    windows.smoothScale = config.value(QStringLiteral("paste/smoothScale"), true).toBool();
    windows.virtualDesktopPinned = config.value(QStringLiteral("paste/virtualDesktop"), false).toBool();
    pasteManager.setFlashNew(config.value(QStringLiteral("paste/flashNew"), true).toBool());
    pasteManager.setActivateNew(config.value(QStringLiteral("paste/activateNew"), true).toBool());
    windows.flashTransparency = config.value(QStringLiteral("paste/flashTransparency"), true).toBool();
    pasteManager.setFlashGroupSwitch(config.value(QStringLiteral("paste/flashGroupSwitch"), true).toBool());
    pasteManager.setHideAllOnPasteKey(
        config.value(QStringLiteral("paste/hideAllOnPasteKey"), false).toBool());
    windows.keepOnDrag = config.value(QStringLiteral("paste/keepOnDrag"), false).toBool();
    windows.escapeAction = config.value(QStringLiteral("paste/escapeAction"), QStringLiteral("关闭贴图")).toString();
    windows.shiftEscapeAction = config.value(QStringLiteral("paste/shiftEscapeAction"), QStringLiteral("销毁贴图")).toString();
    windows.mouseActions = configuredPasteMouseActions();
    pasteManager.applyWindowSettings(std::move(windows));
}

ApplicationSettings applyApplicationSettings(const core::ConfigStore &config, const ApplicationSettings *previous)
{
    const ApplicationSettings next{
        config.value("interface/font").toString(),
        config.value("interface/theme").toString() == QStringLiteral("深色"),
        config.value("interface/followSystemColor", false).toBool()
            ? QColor() : QColor(config.value("interface/accentColor", "#2889ed").toString()),
        config.value("interface/trayIconMode", 0).toInt(),
        config.value("interface/trayIconPath").toString().trimmed(),
        config.value("general/logLevel", 1).toInt(),
        config.value("output/clipboardWindowsBitmap", true).toBool(),
        config.value("output/clipboardScreenshot", true).toBool(),
        config.value("output/clipboardPaste", false).toBool(),
        qBound(0, config.value("general/process_priority", config.value("process_priority", 0)).toInt(), 3),
        qBound(100, config.value("misc/double_tap_interval", config.value("double_tap_interval", 500)).toInt(), 2000)};
    if (!previous || previous->logLevel != next.logLevel)
        setLoggingLevel(next.logLevel);
    if (!previous || previous->clipboardBitmap != next.clipboardBitmap ||
        previous->clipboardScreenshot != next.clipboardScreenshot || previous->clipboardPaste != next.clipboardPaste)
        ui::setClipboardOutputOptions(next.clipboardBitmap, next.clipboardScreenshot, next.clipboardPaste);
    if (!previous || previous->font != next.font || previous->dark != next.dark || previous->accent != next.accent)
        ui::applyApplicationAppearance(config);
    if (!previous || previous->priority != next.priority)
        platform::setProcessPriority(next.priority);
    if (!previous || previous->doubleClickInterval != next.doubleClickInterval)
        QApplication::setDoubleClickInterval(next.doubleClickInterval);
    return next;
}

} // namespace snipin::app
