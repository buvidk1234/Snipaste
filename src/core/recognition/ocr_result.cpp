#include "core/recognition/ocr_result.h"

#include <QRegularExpression>

namespace snipaste::core {

OcrResult parseTesseractTsv(const QByteArray &data)
{
    OcrResult result;
    QByteArray previousLine;
    int lineIndex = -1;
    for (const QByteArray &row : data.split('\n')) {
        const auto columns = row.trimmed().split('\t');
        if (columns.size() < 12 || columns[0] != "5")
            continue;
        const QString word = QString::fromUtf8(columns[11]).trimmed();
        bool xOk = false, yOk = false, widthOk = false, heightOk = false;
        const int x = columns[6].toInt(&xOk), y = columns[7].toInt(&yOk);
        const int width = columns[8].toInt(&widthOk), height = columns[9].toInt(&heightOk);
        if (word.isEmpty() || !xOk || !yOk || !widthOk || !heightOk || width <= 0 || height <= 0)
            continue;
        const QByteArray line = columns[1] + '/' + columns[2] + '/' + columns[3] + '/' + columns[4];
        if (line != previousLine) {
            if (!result.text.isEmpty())
                result.text += QChar('\n');
            previousLine = line;
            ++lineIndex;
        } else {
            // Tesseract separates CJK words too; those separators are not
            // spaces in the source language.
            const auto cjk = [](QChar ch) { return ch.unicode() >= 0x2e80 && ch.unicode() <= 0x9fff; };
            if (!cjk(result.text.back()) || !cjk(word.front()))
                result.text += QChar(' ');
        }
        const qsizetype start = result.text.size();
        result.text += word;
        result.boxes.append({QRectF(x, y, width, height), start, word.size(), lineIndex});
    }
    result.success = !result.text.isEmpty();
    if (!result.success)
        result.error = QStringLiteral("没有识别到文字");
    return result;
}

QString OcrResult::textAt(QPointF point, qreal selectionWidth) const
{
    qsizetype start = -1, end = 0;
    int line = -1;
    for (const auto &box : boxes) {
        const QRectF bounds = box.bounds.adjusted(0, -3, 0, 3);
        if (point.y() < bounds.top() || point.y() > bounds.bottom())
            continue;
        if (selectionWidth == 0) {
            if (bounds.contains(point))
                return text.mid(box.start, box.length).trimmed();
            continue;
        }
        if (bounds.center().x() < point.x() || bounds.center().x() > point.x() + selectionWidth)
            continue;
        if (start < 0) {
            start = box.start;
            line = box.line;
        }
        if (box.line != line)
            break;
        end = box.start + box.length;
    }
    if (start < 0)
        return {};
    // Windows OCR inserts spaces between individual Han character boxes.
    static const QRegularExpression hanGap(QStringLiteral(R"((?<=\p{Han}) +(?=\p{Han}))"));
    return text.mid(start, end - start).trimmed().remove(hanGap);
}

} // namespace snipaste::core
