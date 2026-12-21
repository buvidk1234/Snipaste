#include "ui/preferences/appearance_settings.h"
#include "core/config/config_store.h"

#include <QApplication>
#include <QFont>
#include <QPalette>

namespace snipaste::ui {

QStringList defaultAnnotationPalette()
{
    return {QStringLiteral("#000000"), QStringLiteral("#808080"), QStringLiteral("#800000"),
        QStringLiteral("#ed1c24"), QStringLiteral("#ff7f27"), QStringLiteral("#fff200"),
        QStringLiteral("#22b14c"), QStringLiteral("#00a2e8"), QStringLiteral("#3f48cc"), QStringLiteral("#a349a4"),
        QStringLiteral("#ffffff"), QStringLiteral("#c3c3c3"), QStringLiteral("#b97a57"),
        QStringLiteral("#ffaec9"), QStringLiteral("#ffc90e"), QStringLiteral("#efe4b0"),
        QStringLiteral("#b5e61d"), QStringLiteral("#99d9ea"), QStringLiteral("#7092be"), QStringLiteral("#c8bfe7")};
}

QIcon applicationIcon()
{
    return QIcon(QStringLiteral(":/resources/snipaste.svg"));
}

void applyApplicationAppearance(const core::ConfigStore &config)
{
    QFont font(QStringLiteral("Microsoft YaHei UI"), 9);
    const QString savedFont = config.value(QStringLiteral("interface/font")).toString();
    if (!savedFont.isEmpty()) font.fromString(savedFont);
    QApplication::setFont(font);
    // Leave unspecified roles to the platform. QStyle::standardPalette() uses classic Windows colors.
    QPalette palette;
    if (config.value(QStringLiteral("interface/theme")).toString() == QStringLiteral("深色")) {
        palette.setColor(QPalette::Window, QColor(45, 45, 48));
        palette.setColor(QPalette::WindowText, QColor(235, 235, 235));
        palette.setColor(QPalette::Base, QColor(30, 30, 30));
        palette.setColor(QPalette::AlternateBase, QColor(45, 45, 48));
        palette.setColor(QPalette::Text, QColor(235, 235, 235));
        palette.setColor(QPalette::Button, QColor(60, 60, 64));
        palette.setColor(QPalette::ButtonText, QColor(235, 235, 235));
        palette.setColor(QPalette::Highlight, QColor(42, 130, 218));
        palette.setColor(QPalette::HighlightedText, Qt::white);
    }
    if (!config.value(QStringLiteral("interface/followSystemColor"), false).toBool()) {
        const QColor color(config.value(QStringLiteral("interface/accentColor"), QStringLiteral("#2889ed")).toString());
        if (color.isValid()) {
            palette.setColor(QPalette::Highlight, color);
            palette.setColor(QPalette::HighlightedText, Qt::white);
        }
    }
    QApplication::setPalette(palette);
    // Keep ordinary action menus consistent across paste windows, capture
    // commands, and OCR context actions.  Menu-specific icon pickers can
    // still override these rules with their own fixed layouts.
    const QString menuStyle = QStringLiteral(
        "QMenu { background: #ffffff; color: #202124; border: 1px solid #d5dce5; "
        "border-radius: 8px; padding: 4px 0; font-family: 'Microsoft YaHei UI'; font-size: 9pt; }"
        "QMenu::item { padding: 5px 28px 5px 12px; margin: 1px 4px; border-radius: 4px; }"
        "QMenu::item:selected { background: #e9f2ff; color: #202124; }"
        "QMenu::item:disabled { color: #9aa3ad; }"
        "QMenu::separator { height: 1px; background: #e1e6ed; margin: 4px 8px; }"
        "QMenu::right-arrow { image: none; border: 4px solid transparent; "
        "border-left-color: #687078; width: 0; height: 0; margin-right: 4px; }");
    // Applying translation preferences must not repolish every open or closing window.
    if (auto *app = qobject_cast<QApplication *>(QApplication::instance()); app && app->styleSheet() != menuStyle)
        app->setStyleSheet(menuStyle);
    QApplication::setWindowIcon(applicationIcon());
}

CaptureAppearance CaptureAppearance::fromConfig(const core::ConfigStore &config)
{
    CaptureAppearance result;
    result.automaticMagnifier = config.value(QStringLiteral("interface/magnifier/automatic"), true).toBool();
    result.magnifierGrid = config.value(QStringLiteral("interface/magnifier/grid"), true).toBool();
    result.magnifierCoordinates = config.value(QStringLiteral("interface/magnifier/coordinates"), true).toBool();
    result.magnifierHints = config.value(QStringLiteral("interface/magnifier/hints"), true).toBool();
    result.hideHexPrefix = config.value(QStringLiteral("interface/magnifier/hideHash"), false).toBool();
    result.uppercaseHex = config.value(QStringLiteral("interface/magnifier/uppercase"), false).toBool();
    result.magnifierZoom = qBound(3, config.value(QStringLiteral("interface/magnifier/zoom"), 9).toInt(), 30);
    const QStringList formats = config.value(QStringLiteral("interface/magnifier/formats"), result.colorFormats).toStringList();
    result.colorFormats.clear();
    for (const QString &format : formats)
        if ((format == QStringLiteral("RGB") || format == QStringLiteral("HEX")) && !result.colorFormats.contains(format))
            result.colorFormats.append(format);
    if (result.colorFormats.isEmpty()) result.colorFormats.append(QStringLiteral("RGB"));
    result.rememberToolColors = config.value(QStringLiteral("interface/toolbar/rememberColors"), true).toBool();
    result.showShare = config.value(QStringLiteral("interface/toolbar/showShare"), true).toBool();
    result.penCount = qBound(1, config.value(QStringLiteral("interface/toolbar/penCount"), 3).toInt(), 5);
    const QStringList colors = config.value(QStringLiteral("interface/toolbar/palette"), result.palette).toStringList();
    result.palette.clear();
    for (const QString &color : colors)
        if (QColor(color).isValid() && result.palette.size() < 20) result.palette.append(QColor(color).name(QColor::HexArgb));
    if (result.palette.isEmpty()) result.palette = defaultAnnotationPalette();
    if (config.value(QStringLiteral("interface/followSystemColor"), false).toBool())
        result.accent = QApplication::palette().color(QPalette::Highlight);
    else {
        const QColor accent(config.value(QStringLiteral("interface/accentColor"), result.accent.name()).toString());
        if (accent.isValid()) result.accent = accent;
    }
    return result;
}

} // namespace snipaste::ui
