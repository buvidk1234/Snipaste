#pragma once

#include <QByteArray>
#include <QRectF>
#include <QString>
#include <QVector>

namespace snipaste::core {

struct OcrTextBox {
    QRectF bounds; // Original image pixels, independent of recognition scaling/DPR.
    qsizetype start = 0;
    qsizetype length = 0;
    int line = 0;
};

struct OcrResult {
    bool success = false;
    QString text;
    QString error;
    QVector<OcrTextBox> boxes{};
    QString textAt(QPointF point, qreal selectionWidth = 0) const;
};

OcrResult parseTesseractTsv(const QByteArray &data);

} // namespace snipaste::core
