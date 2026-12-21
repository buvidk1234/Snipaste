#include "ui/snip/capture_icons.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QHash>
#include <QGuiApplication>
#include <QScreen>
#include <QSvgRenderer>

#include <cmath>

namespace snipaste::ui {

namespace {
QString lucideBody(CaptureIcon kind)
{
    switch (kind)
    {
    case CaptureIcon::Rectangle:
        return QStringLiteral(R"(<rect width="18" height="18" x="3" y="3" rx="2"/>)");
    case CaptureIcon::Ellipse:
        return QStringLiteral(R"(<ellipse cx="12" cy="12" rx="10" ry="6"/>)");
    case CaptureIcon::Shapes:
        return QStringLiteral(R"(<rect width="14" height="14" x="3" y="3" rx="2"/><circle cx="16" cy="16" r="6" fill="#ffffff"/><circle cx="16" cy="16" r="6"/>)");
    case CaptureIcon::Arrow:
        return QStringLiteral(R"(<path d="M13 5h6v6"/><path d="M19 5 5 19"/>)");
    case CaptureIcon::Pen:
        return QStringLiteral(R"(<path d="M13 21h8"/><path d="m15 5 4 4"/><path d="M21.174 6.812a1 1 0 0 0-3.986-3.987L3.842 16.174a2 2 0 0 0-.5.83l-1.321 4.352a.5.5 0 0 0 .623.622l4.353-1.32a2 2 0 0 0 .83-.497z"/>)");
    case CaptureIcon::Edit:
        return QStringLiteral(R"(<path d="M12 3H5a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2v-7"/><path d="M18.375 2.625a1 1 0 0 1 3 3l-9.013 9.014a2 2 0 0 1-.853.505l-2.873.84a.5.5 0 0 1-.62-.62l.84-2.873a2 2 0 0 1 .506-.852z"/>)");
    case CaptureIcon::Marker:
        return QStringLiteral(R"(<path d="m9 11-6 6v3h9l3-3"/><path d="m22 12-4.6 4.6a2 2 0 0 1-2.8 0l-5.2-5.2a2 2 0 0 1 0-2.8L14 4"/>)");
    case CaptureIcon::Text:
        return QStringLiteral(R"(<path d="M12 4v16"/><path d="M4 7V5a1 1 0 0 1 1-1h14a1 1 0 0 1 1 1v2"/><path d="M9 20h6"/>)");
    case CaptureIcon::Magnifier:
        return QStringLiteral(R"(<circle cx="11" cy="11" r="8"/><line x1="21" x2="16.65" y1="21" y2="16.65"/><line x1="11" x2="11" y1="8" y2="14"/><line x1="8" x2="14" y1="11" y2="11"/>)");
    case CaptureIcon::Eraser:
        return QStringLiteral(R"(<path d="M21 21H8a2 2 0 0 1-1.42-.587l-3.994-3.999a2 2 0 0 1 0-2.828l10-10a2 2 0 0 1 2.829 0l5.999 6a2 2 0 0 1 0 2.828L12.834 21"/><path d="m5.082 11.09 8.828 8.828"/>)");
    case CaptureIcon::Translate:
        return QStringLiteral(R"(<path d="M2 5h12M8 3v2M12 5c-1 5-4 9-10 12M5 8c1 3 3 5 6 7M12 21l5-11 5 11M14 17h6"/>)");
    case CaptureIcon::Ocr:
        return QStringLiteral(R"(<path d="M3 7V5a2 2 0 0 1 2-2h2"/><path d="M17 3h2a2 2 0 0 1 2 2v2"/><path d="M21 17v2a2 2 0 0 1-2 2h-2"/><path d="M7 21H5a2 2 0 0 1-2-2v-2"/><path d="M7 8h8"/><path d="M7 12h10"/><path d="M7 16h6"/>)");
    case CaptureIcon::Ai:
        return QStringLiteral(R"(<path d="M12 8V4H8"/><rect width="16" height="12" x="4" y="8" rx="2"/><path d="M2 14h2"/><path d="M20 14h2"/><path d="M15 13v2"/><path d="M9 13v2"/>)");
    case CaptureIcon::Undo:
        return QStringLiteral(R"(<path d="M9 14 4 9l5-5"/><path d="M4 9h10.5a5.5 5.5 0 0 1 5.5 5.5 5.5 5.5 0 0 1-5.5 5.5H11"/>)");
    case CaptureIcon::Redo:
        return QStringLiteral(R"(<path d="m15 14 5-5-5-5"/><path d="M20 9H9.5A5.5 5.5 0 0 0 4 14.5 5.5 5.5 0 0 0 9.5 20H13"/>)");
    case CaptureIcon::Cancel:
        return QStringLiteral(R"(<path d="M18 6 6 18"/><path d="m6 6 12 12"/>)");
    case CaptureIcon::Share:
        return QStringLiteral(R"(<circle cx="18" cy="5" r="3"/><circle cx="6" cy="12" r="3"/><circle cx="18" cy="19" r="3"/><line x1="8.59" x2="15.42" y1="13.51" y2="17.49"/><line x1="15.41" x2="8.59" y1="6.51" y2="10.49"/>)");
    case CaptureIcon::Paste:
        return QStringLiteral(R"(<path d="M12 17v5"/><path d="M9 10.76a2 2 0 0 1-1.11 1.79l-1.78.9A2 2 0 0 0 5 15.24V16a1 1 0 0 0 1 1h12a1 1 0 0 0 1-1v-.76a2 2 0 0 0-1.11-1.79l-1.78-.9A2 2 0 0 1 15 10.76V7a1 1 0 0 1 1-1 2 2 0 0 0 0-4H8a2 2 0 0 0 0 4 1 1 0 0 1 1 1z"/>)");
    case CaptureIcon::Save:
        return QStringLiteral(R"(<path d="M15.2 3a2 2 0 0 1 1.4.6l3.8 3.8a2 2 0 0 1 .6 1.4V19a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2z"/><path d="M17 21v-7a1 1 0 0 0-1-1H8a1 1 0 0 0-1 1v7"/><path d="M7 3v4a1 1 0 0 0 1 1h7"/>)");
    case CaptureIcon::Finish:
        return QStringLiteral(R"(<rect width="14" height="14" x="8" y="8" rx="2" ry="2"/><path d="M4 16c-1.1 0-2-.9-2-2V4c0-1.1.9-2 2-2h10c1.1 0 2 .9 2 2"/>)");
    case CaptureIcon::More:
        return QStringLiteral(R"(<circle cx="12" cy="12" r="1"/><circle cx="12" cy="5" r="1"/><circle cx="12" cy="19" r="1"/>)");
    case CaptureIcon::FinishEditing:
        return QStringLiteral(R"(<path d="m5 12 4 4L19 6"/>)");
    case CaptureIcon::Mosaic:
        return QStringLiteral(R"(<g fill="none"><path d="M3 3h18v18H3z"/><path stroke="currentColor" stroke-width="2" d="M3 3h18v18H3z"/><path stroke="currentColor" stroke-width="2" d="M7 7h2v2H7zm4 4h2v2h-2zm-4 4h2v2H7zm8-8h2v2h-2zm0 8h2v2h-2z"/></g>)");
    case CaptureIcon::FillPattern:
        return QStringLiteral(R"(<circle cx="12" cy="5" r="1"/><circle cx="19" cy="5" r="1"/><circle cx="5" cy="5" r="1"/><circle cx="12" cy="12" r="1"/><circle cx="19" cy="12" r="1"/><circle cx="5" cy="12" r="1"/><circle cx="12" cy="19" r="1"/><circle cx="19" cy="19" r="1"/><circle cx="5" cy="19" r="1"/>)");
    case CaptureIcon::Dot:
        return QStringLiteral(R"(<circle cx="12" cy="12" r="1"/>)");
    case CaptureIcon::Scroll:
        return {};
    case CaptureIcon::ScrollSave:
        return QStringLiteral(R"(<path d="M12 3v10"/><path d="M16 3h3a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h3"/><path d="m8 9 4 4 4-4"/>)");
    case CaptureIcon::Number:
        return QStringLiteral(R"(<circle cx="12" cy="12" r="9" fill="currentColor" stroke="none"/><path d="M10.5 10.5 12 9v6M10.5 15h3" stroke="#ffffff" stroke-width="1.8"/>)");
    default:
        return {};
    }
}

QString lucideSvg(const QString &body, const QColor &color)
{
    return QStringLiteral(R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none" stroke="%1" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">%2</svg>)")
        .arg(color.name(QColor::HexRgb), body);
}

template <typename DrawFn>
void drawLucide(QPainter &painter, DrawFn draw)
{
    painter.save();
    painter.scale(20.0 / 24.0, 20.0 / 24.0);
    draw(painter);
    painter.restore();
}

qreal currentDevicePixelRatio()
{
    if (const auto *screen = QGuiApplication::primaryScreen())
        return screen->devicePixelRatio();
    return 1.0;
}
}

int captureToolbarButtonSize(int availableWidth)
{
    // Keep capture and paste controls aligned. The longer row has 21 actions,
    // two separators, 24 gaps and 44 pixels reserved for margins and padding.
    return qBound(16, (availableWidth - 44 - 24) / 21, 28);
}

QIcon captureIcon(CaptureIcon kind, bool light)
{
    static QHash<int, QIcon> cache;
    const int key = int(kind) * 2 + int(light);
    const auto cached = cache.constFind(key);
    if (cached != cache.cend())
        return cached.value();

    const QString svgBody = lucideBody(kind);
    // The toolbars use 16px and 20px icons, while the annotation controls may
    // request up to 22px. Keep one nearby 24px source for that case. Rendering
    // every historical size and every possible monitor scale multiplies the
    // cache without improving the current session.
    const qreal devicePixelRatio = currentDevicePixelRatio();
    if (!svgBody.isEmpty())
    {
        QIcon svgIcon;
        for (int size : {16, 20, 24})
        {
            const int pixelSize = qRound(size * devicePixelRatio);
            for (const auto mode : {QIcon::Normal, QIcon::Disabled})
            {
                for (const auto state : {QIcon::Off, QIcon::On})
                {
                    const QColor ink = mode == QIcon::Disabled ? QColor("#999999")
                        : light ? QColor(Qt::white)
                        : state == QIcon::On ? QColor("#2167c7") : QColor("#343b48");
                    QSvgRenderer renderer(lucideSvg(svgBody, ink).toUtf8());
                    QPixmap pixmap(pixelSize, pixelSize);
                    pixmap.setDevicePixelRatio(devicePixelRatio);
                    pixmap.fill(Qt::transparent);
                    QPainter painter(&pixmap);
                    painter.setRenderHint(QPainter::Antialiasing);
                    renderer.render(&painter, QRectF(0, 0, size, size));
                    svgIcon.addPixmap(pixmap, mode, state);
                }
            }
        }
        cache.insert(key, svgIcon);
        return svgIcon;
    }

    QIcon icon;
    for (int size : {16, 20, 24}) {
      const int pixelSize = qRound(size * devicePixelRatio);
      for (const auto mode : {QIcon::Normal, QIcon::Disabled}) {
       for (const auto state : {QIcon::Off, QIcon::On}) {
        QPixmap pixmap(pixelSize, pixelSize);
        pixmap.setDevicePixelRatio(devicePixelRatio);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(size / 20.0, size / 20.0);
        const QColor ink = mode == QIcon::Disabled ? QColor("#999999")
            : light ? QColor(Qt::white)
                    : state == QIcon::On ? QColor("#2167c7") : QColor("#343b48");
        p.setPen(QPen(ink, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        switch (kind) {
        case CaptureIcon::Shapes:
            p.drawRoundedRect(QRectF(3, 3, 14, 14), 1.5, 1.5);
            p.setBrush(Qt::white);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(16, 16), 6, 6);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(ink, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawEllipse(QPointF(16, 16), 6, 6);
            break;
        case CaptureIcon::Number: {
            p.setPen(Qt::NoPen);
            p.setBrush(ink);
            p.drawEllipse(QRectF(2, 2, 16, 16));
            p.setPen(Qt::white);
            QFont font = p.font(); font.setPixelSize(12); p.setFont(font);
            p.drawText(QRectF(2, 1, 16, 17), Qt::AlignCenter, QStringLiteral("1"));
            break;
        }
        case CaptureIcon::Magnifier:
            drawLucide(p, [&ink](QPainter &painter) {
                painter.drawEllipse(QPointF(11, 11), 8, 8);
                painter.drawLine(QPointF(21, 21), QPointF(16.65, 16.65));
                painter.drawLine(QPointF(11, 8), QPointF(11, 14));
                painter.drawLine(QPointF(8, 11), QPointF(14, 11));
            });
            break;
        case CaptureIcon::Translate:
            drawLucide(p, [](QPainter &painter) {
                painter.drawLine(2, 5, 14, 5);
                painter.drawLine(8, 3, 8, 5);
                painter.drawLine(12, 5, 2, 17);
                painter.drawLine(5, 8, 11, 15);
                painter.drawPolyline(QPolygonF{{12, 21}, {17, 10}, {22, 21}});
                painter.drawLine(14, 17, 20, 17);
            });
            break;
        case CaptureIcon::Ocr:
            drawLucide(p, [](QPainter &painter) {
                painter.drawPolyline(QPolygonF{QPointF(3, 7), QPointF(3, 5), QPointF(5, 3), QPointF(7, 3)});
                painter.drawPolyline(QPolygonF{QPointF(17, 3), QPointF(19, 3), QPointF(21, 5), QPointF(21, 7)});
                painter.drawPolyline(QPolygonF{QPointF(21, 17), QPointF(21, 19), QPointF(19, 21), QPointF(17, 21)});
                painter.drawPolyline(QPolygonF{QPointF(7, 21), QPointF(5, 21), QPointF(3, 19), QPointF(3, 17)});
                painter.drawLine(QPointF(7, 8), QPointF(15, 8));
                painter.drawLine(QPointF(7, 12), QPointF(17, 12));
                painter.drawLine(QPointF(7, 16), QPointF(13, 16));
            });
            break;
        case CaptureIcon::Ai:
            drawLucide(p, [](QPainter &painter) {
                painter.drawLine(QPointF(12, 8), QPointF(12, 4));
                painter.drawLine(QPointF(12, 4), QPointF(8, 4));
                painter.drawRoundedRect(QRectF(4, 8, 16, 12), 2, 2);
                painter.drawLine(QPointF(2, 14), QPointF(4, 14));
                painter.drawLine(QPointF(20, 14), QPointF(22, 14));
                painter.drawLine(QPointF(15, 13), QPointF(15, 15));
                painter.drawLine(QPointF(9, 13), QPointF(9, 15));
            });
            break;
        case CaptureIcon::Share:
            drawLucide(p, [&ink](QPainter &painter) {
                painter.drawEllipse(QPointF(18, 5), 3, 3);
                painter.drawEllipse(QPointF(6, 12), 3, 3);
                painter.drawEllipse(QPointF(18, 19), 3, 3);
                painter.drawLine(QPointF(8.59, 13.51), QPointF(15.42, 17.49));
                painter.drawLine(QPointF(15.41, 6.51), QPointF(8.59, 10.49));
            });
            break;
        case CaptureIcon::More:
            drawLucide(p, [&ink](QPainter &painter) {
                painter.setBrush(ink);
                painter.setPen(Qt::NoPen);
                for (int y : {5, 12, 19})
                    painter.drawEllipse(QPointF(12, y), 1, 1);
            });
            break;
        case CaptureIcon::RoundedCorners: {
            QPainterPath corner;
            corner.moveTo(2, 18); corner.lineTo(2, 6);
            corner.quadTo(2, 2, 6, 2); corner.lineTo(18, 2);
            p.drawPath(corner);
            break;
        }
        case CaptureIcon::StraightCorners: {
            QPainterPath corner;
            corner.moveTo(2, 18); corner.lineTo(2, 2); corner.lineTo(18, 2);
            p.drawPath(corner);
            break;
        }
        case CaptureIcon::SelectScreen:
            p.drawRect(QRectF(1, 2, 18, 15));
            p.drawRect(QRectF(4, 5, 12, 9));
            break;
        case CaptureIcon::Refresh:
            p.drawArc(QRectF(2, 2, 16, 16), 30 * 16, 145 * 16);
            p.drawArc(QRectF(2, 2, 16, 16), 210 * 16, 145 * 16);
            p.setBrush(ink);
            p.drawPolygon(QPolygonF{QPointF(17, 1), QPointF(18, 7), QPointF(12, 6)});
            p.drawPolygon(QPolygonF{QPointF(3, 19), QPointF(2, 13), QPointF(8, 14)});
            break;
        case CaptureIcon::Scroll:
            drawLucide(p, [&ink](QPainter &painter) {
                painter.setPen(QPen(ink, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                QPainterPath frame;
                frame.moveTo(6, 3);
                frame.lineTo(18, 3);
                frame.cubicTo(19.1, 3, 20, 3.9, 20, 5);
                frame.lineTo(20, 6);
                frame.moveTo(6, 3);
                frame.cubicTo(4.9, 3, 4, 3.9, 4, 5);
                frame.lineTo(4, 6);
                frame.moveTo(4, 11);
                frame.lineTo(4, 13);
                frame.moveTo(20, 11);
                frame.lineTo(20, 13);
                frame.moveTo(4, 17);
                frame.lineTo(4, 18);
                frame.cubicTo(4, 19.1, 4.9, 20, 6, 20);
                frame.lineTo(18, 20);
                frame.cubicTo(19.1, 20, 20, 19.1, 20, 18);
                frame.lineTo(20, 17);
                painter.drawPath(frame);

                painter.setPen(QPen(ink, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                painter.drawLine(QPointF(12, 7), QPointF(12, 17));
                painter.drawPolyline(QPolygonF{QPointF(9.5, 9.5), QPointF(12, 7), QPointF(14.5, 9.5)});
                painter.drawPolyline(QPolygonF{QPointF(9.5, 14.5), QPointF(12, 17), QPointF(14.5, 14.5)});
            });
            break;
        case CaptureIcon::Rectangle: {
            p.drawRect(QRectF(2.5, 4.0, 14, 10.5));
            p.setBrush(ink);
            p.setPen(Qt::NoPen);
            p.drawPolygon(QPolygonF{QPointF(13.5, 15.0), QPointF(17.5, 15.0), QPointF(15.5, 17.5)});
            break;
        }
        case CaptureIcon::Ellipse: p.drawEllipse(QRectF(2, 4.5, 16, 11)); break;
        case CaptureIcon::Line:
            p.drawPolyline(QPolygonF{QPointF(2, 14), QPointF(7, 9), QPointF(11, 12), QPointF(18, 5)});
            break;
        case CaptureIcon::Arrow:
            p.drawLine(QPointF(4, 16), QPointF(16, 4));
            p.drawPolyline(QPolygonF{QPointF(10, 4), QPointF(16, 4), QPointF(16, 10)});
            break;
        case CaptureIcon::Pen:
            drawLucide(p, [](QPainter &painter) {
                QPainterPath body;
                body.moveTo(21.17, 6.81);
                body.lineTo(8.35, 19.63);
                body.quadTo(7.85, 20.13, 7.02, 20.38);
                body.lineTo(2.67, 21.70);
                body.quadTo(2.05, 21.89, 2.24, 21.27);
                body.lineTo(3.56, 16.92);
                body.quadTo(3.81, 16.09, 4.31, 15.59);
                body.lineTo(17.19, 2.81);
                body.quadTo(18.60, 1.40, 20.01, 2.81);
                body.quadTo(21.42, 4.22, 21.17, 6.81);
                painter.drawPath(body);
                painter.drawLine(QPointF(13, 21), QPointF(21, 21));
                painter.drawLine(QPointF(15, 5), QPointF(19, 9));
            });
            break;
        case CaptureIcon::Marker:
            p.save();
            p.translate(-1.5, -1.5);
            p.scale(1.15, 1.15);
            drawLucide(p, [](QPainter &painter) {
                painter.drawPolyline(QPolygonF{QPointF(9, 11), QPointF(3, 17), QPointF(3, 20),
                                              QPointF(12, 20), QPointF(15, 17)});
                painter.drawPolyline(QPolygonF{QPointF(22, 12), QPointF(17.4, 16.6), QPointF(14.6, 16.6),
                                              QPointF(9.4, 11.4), QPointF(9.4, 8.6), QPointF(14, 4)});
            });
            p.restore();
            break;
        case CaptureIcon::Mosaic:
            p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(2.5, 2.5, 15, 15), 1, 1);
            p.setPen(Qt::NoPen);
            p.setBrush(ink);
            p.drawRoundedRect(QRectF(6, 5, 3, 3), .5, .5);
            p.drawRoundedRect(QRectF(12, 5, 3, 3), .5, .5);
            p.drawRoundedRect(QRectF(9, 8, 3, 3), .5, .5);
            p.drawRoundedRect(QRectF(6, 11, 3, 3), .5, .5);
            p.drawRoundedRect(QRectF(12, 11, 3, 3), .5, .5);
            break;
        case CaptureIcon::Blur:
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(ink.red(), ink.green(), ink.blue(), 90));
            p.drawEllipse(QRectF(2, 2, 16, 16));
            p.setBrush(QColor(ink.red(), ink.green(), ink.blue(), 150));
            p.drawEllipse(QRectF(6, 6, 8, 8));
            break;
        case CaptureIcon::Text:
            drawLucide(p, [](QPainter &painter) {
                painter.drawLine(QPointF(12, 4), QPointF(12, 20));
                painter.drawLine(QPointF(4, 7), QPointF(4, 5));
                painter.drawLine(QPointF(4, 5), QPointF(20, 5));
                painter.drawLine(QPointF(20, 5), QPointF(20, 7));
                painter.drawLine(QPointF(9, 20), QPointF(15, 20));
            });
            break;
        case CaptureIcon::Eraser:
            drawLucide(p, [](QPainter &painter) {
                QPainterPath eraser;
                eraser.moveTo(21, 21);
                eraser.lineTo(8, 21);
                eraser.cubicTo(7.44, 21, 6.91, 20.79, 6.52, 20.39);
                eraser.lineTo(2.53, 16.39);
                eraser.cubicTo(1.75, 15.61, 1.75, 14.34, 2.53, 13.56);
                eraser.lineTo(12.53, 3.56);
                eraser.cubicTo(13.31, 2.78, 14.58, 2.78, 15.36, 3.56);
                eraser.lineTo(21.36, 9.56);
                eraser.cubicTo(22.14, 10.34, 22.14, 11.61, 21.36, 12.39);
                eraser.lineTo(12.834, 21);
                painter.drawPath(eraser);
                painter.drawLine(QPointF(5.082, 11.09), QPointF(13.91, 19.918));
            });
            break;
        case CaptureIcon::Undo:
        case CaptureIcon::Redo: {
            drawLucide(p, [kind](QPainter &painter) {
                if (kind == CaptureIcon::Undo) {
                    painter.drawPolyline(QPolygonF{QPointF(9, 14), QPointF(4, 9), QPointF(9, 4)});
                    painter.drawPath([&] {
                        QPainterPath path;
                        path.moveTo(4, 9);
                        path.lineTo(14.5, 9);
                        path.cubicTo(17.54, 9, 20, 11.46, 20, 14.5);
                        path.cubicTo(20, 17.54, 17.54, 20, 14.5, 20);
                        path.lineTo(11, 20);
                        return path;
                    }());
                }
                else {
                    painter.drawPolyline(QPolygonF{QPointF(15, 14), QPointF(20, 9), QPointF(15, 4)});
                    painter.drawPath([&] {
                        QPainterPath path;
                        path.moveTo(20, 9);
                        path.lineTo(9.5, 9);
                        path.cubicTo(6.46, 9, 4, 11.46, 4, 14.5);
                        path.cubicTo(4, 17.54, 6.46, 20, 9.5, 20);
                        path.lineTo(13, 20);
                        return path;
                    }());
                }
            });
            break;
        }
        case CaptureIcon::Save:
            drawLucide(p, [](QPainter &painter) {
                QPainterPath body;
                body.moveTo(15.2, 3);
                body.lineTo(5, 3);
                body.quadTo(3, 3, 3, 5);
                body.lineTo(3, 19);
                body.quadTo(3, 21, 5, 21);
                body.lineTo(19, 21);
                body.quadTo(21, 21, 21, 19);
                body.lineTo(21, 8.8);
                body.quadTo(21, 8, 20.4, 7.4);
                body.lineTo(16.6, 3.6);
                body.quadTo(16, 3, 15.2, 3);
                painter.drawPath(body);
                painter.drawPath([&] {
                    QPainterPath path;
                    path.moveTo(17, 21);
                    path.lineTo(17, 14);
                    path.quadTo(17, 13, 16, 13);
                    path.lineTo(8, 13);
                    path.quadTo(7, 13, 7, 14);
                    path.lineTo(7, 21);
                    return path;
                }());
                painter.drawPolyline(QPolygonF{QPointF(7, 3), QPointF(7, 7), QPointF(8, 8), QPointF(15, 8)});
            });
            break;
        case CaptureIcon::Paste:
            p.save();
            p.translate(-1.0, -1.0);
            p.scale(1.1, 1.1);
            drawLucide(p, [](QPainter &painter) {
                painter.drawLine(QPointF(12, 17), QPointF(12, 22));
                painter.drawPolyline(QPolygonF{QPointF(9, 10.76), QPointF(7.89, 12.55), QPointF(6.11, 13.45),
                                              QPointF(5, 15.24), QPointF(5, 16), QPointF(6, 17), QPointF(18, 17),
                                              QPointF(19, 16), QPointF(19, 15.24), QPointF(17.89, 13.45),
                                              QPointF(16.11, 12.55), QPointF(15, 10.76), QPointF(15, 7)});
                painter.drawRoundedRect(QRectF(8, 2, 8, 5), 2, 2);
            });
            p.restore();
            break;
        case CaptureIcon::FinishEditing:
            p.setPen(QPen(ink, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF{QPointF(3, 10), QPointF(8, 15), QPointF(17, 4)});
            break;
        case CaptureIcon::Finish:
            drawLucide(p, [](QPainter &painter) {
                painter.drawRoundedRect(QRectF(8, 8, 14, 14), 2, 2);
                painter.drawPolyline(QPolygonF{QPointF(4, 16), QPointF(2, 14), QPointF(2, 4), QPointF(4, 2),
                                              QPointF(14, 2), QPointF(16, 4), QPointF(16, 6)});
            });
            break;
        case CaptureIcon::Cancel:
            drawLucide(p, [](QPainter &painter) {
                painter.drawLine(QPointF(18, 6), QPointF(6, 18));
                painter.drawLine(QPointF(6, 6), QPointF(18, 18));
            });
            break;
        case CaptureIcon::FillPattern:
            p.setPen(Qt::NoPen);
            p.setBrush(ink);
            for (int y = 3; y < 18; y += 3)
                for (int x = 3; x < 18; x += 3)
                    p.drawRect(QRectF(x, y, 1.5, 1.5));
            break;
        case CaptureIcon::PatternRect:
            p.setPen(QPen(ink, 1.0));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(2.5, 4.5, 15, 11));
            p.setBrush(ink);
            for (int y = 6; y < 15; y += 3)
                for (int x = 4; x < 17; x += 3)
                    p.drawRect(QRectF(x, y, 1.5, 1.5));
            break;
        case CaptureIcon::PatternEllipse:
            p.setPen(QPen(ink, 1.0));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QRectF(2, 4.5, 16, 11));
            p.setBrush(ink);
            for (int y = 6; y < 15; y += 3)
                for (int x = 4; x < 17; x += 3)
                    if (std::hypot((x - 10) / 7.0, (y - 10) / 4.5) < 0.9)
                        p.drawRect(QRectF(x, y, 1.5, 1.5));
            break;
        case CaptureIcon::ArrowHeadPlain:
            p.drawLine(QPointF(2, 10), QPointF(18, 10));
            break;
        case CaptureIcon::ArrowHeadFlat:
            p.drawLine(QPointF(2, 10), QPointF(16, 10));
            p.drawLine(QPointF(16, 5), QPointF(16, 15));
            break;
        case CaptureIcon::ArrowHeadEnd:
            p.drawLine(QPointF(2, 10), QPointF(15, 10));
            p.setBrush(ink);
            p.drawPolygon(QPolygonF{QPointF(18, 10), QPointF(12, 6), QPointF(12, 14)});
            break;
        case CaptureIcon::ArrowHeadStart:
            p.drawLine(QPointF(5, 10), QPointF(18, 10));
            p.setBrush(ink);
            p.drawPolygon(QPolygonF{QPointF(2, 10), QPointF(8, 6), QPointF(8, 14)});
            break;
        case CaptureIcon::ArrowHeadBoth:
            p.drawLine(QPointF(5, 10), QPointF(15, 10));
            p.setBrush(ink);
            p.drawPolygon(QPolygonF{QPointF(2, 10), QPointF(7, 6), QPointF(7, 14)});
            p.drawPolygon(QPolygonF{QPointF(18, 10), QPointF(13, 6), QPointF(13, 14)});
            break;
        case CaptureIcon::ArrowHeadHollowEnd:
            p.drawLine(QPointF(2, 10), QPointF(12, 10));
            p.setBrush(Qt::NoBrush);
            p.drawPolygon(QPolygonF{QPointF(18, 10), QPointF(12, 6), QPointF(12, 14)});
            break;
        case CaptureIcon::ArrowHeadHollowStart:
            p.drawLine(QPointF(8, 10), QPointF(18, 10));
            p.setBrush(Qt::NoBrush);
            p.drawPolygon(QPolygonF{QPointF(2, 10), QPointF(8, 6), QPointF(8, 14)});
            break;
        case CaptureIcon::ArrowHeadHollowBoth:
            p.drawLine(QPointF(7, 10), QPointF(13, 10));
            p.setBrush(Qt::NoBrush);
            p.drawPolygon(QPolygonF{QPointF(2, 10), QPointF(7, 6), QPointF(7, 14)});
            p.drawPolygon(QPolygonF{QPointF(18, 10), QPointF(13, 6), QPointF(13, 14)});
            break;
        case CaptureIcon::SwapDirection:
            p.drawLine(QPointF(4, 7), QPointF(16, 7));
            p.drawLine(QPointF(13, 4), QPointF(16, 7));
            p.drawLine(QPointF(13, 10), QPointF(16, 7));
            p.drawLine(QPointF(4, 13), QPointF(16, 13));
            p.drawLine(QPointF(7, 10), QPointF(4, 13));
            p.drawLine(QPointF(7, 16), QPointF(4, 13));
            break;
        case CaptureIcon::TextBold: {
            QFont f = p.font(); f.setPixelSize(13); f.setBold(true); p.setFont(f);
            p.setPen(ink);
            p.drawText(QRectF(0, 0, 20, 20), Qt::AlignCenter, QStringLiteral("B"));
            break;
        }
        case CaptureIcon::TextItalic: {
            QFont f = p.font(); f.setPixelSize(13); f.setItalic(true); p.setFont(f);
            p.setPen(ink);
            p.drawText(QRectF(0, 0, 20, 20), Qt::AlignCenter, QStringLiteral("I"));
            break;
        }
        case CaptureIcon::TextOutline: {
            QFont f = p.font(); f.setPixelSize(13); f.setBold(true); p.setFont(f);
            QPainterPath path;
            path.addText(QPointF(5, 15), f, QStringLiteral("A"));
            p.setPen(QPen(ink, 1.25));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
            break;
        }
        case CaptureIcon::TextBackground: {
            p.setPen(Qt::NoPen);
            p.setBrush(ink);
            p.drawRoundedRect(QRectF(2, 2, 16, 16), 3, 3);
            QFont f = p.font(); f.setPixelSize(12); f.setBold(true); p.setFont(f);
            p.setPen(state == QIcon::On ? QColor("#2889ed") : Qt::white);
            p.drawText(QRectF(2, 2, 16, 16), Qt::AlignCenter, QStringLiteral("A"));
            break;
        }
        case CaptureIcon::NumberFilled: {
            p.setPen(Qt::NoPen);
            p.setBrush(ink);
            p.drawEllipse(QRectF(2, 2, 16, 16));
            QFont f = p.font(); f.setPixelSize(11); f.setBold(true); p.setFont(f);
            p.setPen(state == QIcon::On ? QColor("#2889ed") : Qt::white);
            p.drawText(QRectF(2, 2, 16, 16), Qt::AlignCenter, QStringLiteral("1"));
            break;
        }
        case CaptureIcon::NumberDoubleRing: {
            p.setPen(QPen(ink, 1.25));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QRectF(2, 2, 16, 16));
            p.drawEllipse(QRectF(4.5, 4.5, 11, 11));
            QFont f = p.font(); f.setPixelSize(10); f.setBold(true); p.setFont(f);
            p.setPen(ink);
            p.drawText(QRectF(2, 2, 16, 16), Qt::AlignCenter, QStringLiteral("1"));
            break;
        }
        case CaptureIcon::NumberOutline: {
            p.setPen(QPen(ink, 1.5));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QRectF(2, 2, 16, 16));
            QFont f = p.font(); f.setPixelSize(11); f.setBold(true); p.setFont(f);
            p.setPen(ink);
            p.drawText(QRectF(2, 2, 16, 16), Qt::AlignCenter, QStringLiteral("1"));
            break;
        }
        case CaptureIcon::MagnifierCutout: {
            p.setPen(QPen(ink, 1.25));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(2.5, 2.5, 11.5, 11.5));
            p.save();
            p.translate(14, 14);
            p.rotate(-45);
            p.setPen(QPen(ink, 1.2));
            p.setBrush(state == QIcon::On ? QColor(QStringLiteral("#2889ed")) : Qt::white);
            p.drawRoundedRect(QRectF(-2.5, -4.5, 5, 9), 1, 1);
            p.drawLine(QPointF(-2.5, 0), QPointF(2.5, 0));
            p.restore();
            break;
        }
        case CaptureIcon::MagnifierBorder: {
            p.setPen(QPen(ink, 1.25));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(2, 4, 10, 12));
            p.drawLine(QPointF(12, 10), QPointF(18, 10));
            break;
        }
        }
        icon.addPixmap(pixmap, mode, state);
      }
      }
    }
    cache.insert(key, icon);
    return icon;
}

} // namespace snipaste::ui
