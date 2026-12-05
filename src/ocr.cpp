#include "ocr.h"

#include <QCoreApplication>
#include <QMap>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QRectF>
#include <QSet>

#include <tesseract/baseapi.h>
#include <tesseract/resultiterator.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

namespace {

struct ApiDeleter {
    void operator()(tesseract::TessBaseAPI *api) const
    {
        if (api) {
            api->End();
            delete api;
        }
    }
};
using TessApiPtr = std::unique_ptr<tesseract::TessBaseAPI, ApiDeleter>;

QImage preprocessForOcr(const QImage &source, const QRect &roi, double *scaleOut)
{
    QImage crop = roi.isValid() ? source.copy(roi) : source;
    if (crop.isNull())
        return {};

    crop = crop.convertToFormat(QImage::Format_Grayscale8);

    // Dark-mode text (Omarchy dark themes): Tesseract expects dark text on a
    // light background, so invert when the page is mostly dark.
    qint64 sum = 0;
    int count = 0;
    for (int y = 0; y < crop.height(); ++y) {
        const uchar *row = crop.constScanLine(y);
        for (int x = 0; x < crop.width(); ++x) {
            sum += row[x];
            ++count;
        }
    }
    const double luminance = count > 0 ? static_cast<double>(sum) / count : 128.0;
    if (luminance < 128) {
        crop.invertPixels();
    }

    // Upscale small UI text 2x for better recognition.
    const bool upscale = crop.height() < 160;
    *scaleOut = upscale ? 0.5 : 1.0; // boxes are scaled by this factor relative to the input crop
    if (upscale)
        crop = crop.scaled(crop.width() * 2, crop.height() * 2, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    return crop;
}

// Convert a QImage (Format_Grayscale8) into a Tesseract input image.
// Tesseract keeps only a pointer to the buffer, so the returned QImage owns it.
QImage setTesseractImage(tesseract::TessBaseAPI *api, const QImage &gray)
{
    api->SetImage(gray.constBits(), gray.width(), gray.height(), 1, gray.bytesPerLine());
    return gray;
}

} // namespace

OcrResult recognizeTextRegions(const QImage &image, const QRect &roi)
{
    OcrResult result;
    if (image.isNull()) {
        result.error = QCoreApplication::translate("Ocr", "No image to recognize.");
        return result;
    }

    TessApiPtr api(new tesseract::TessBaseAPI);
    if (api->Init(nullptr, "eng") != 0) {
        result.error = QCoreApplication::translate("Ocr", "Could not initialize the OCR engine.");
        return result;
    }

    const bool hasRoi = roi.isValid() && roi.width() > 8 && roi.height() > 8
                        && image.rect().intersects(roi);
    api->SetPageSegMode(hasRoi ? tesseract::PSM_AUTO : tesseract::PSM_SPARSE_TEXT);

    double scale = 1.0;
    QImage prepared = preprocessForOcr(image, hasRoi ? roi : QRect(), &scale);
    if (prepared.isNull()) {
        result.error = QCoreApplication::translate("Ocr", "Could not preprocess the image for OCR.");
        return result;
    }
    QImage buffer = setTesseractImage(api.get(), prepared);
    (void)buffer; // keeps the buffer alive while the API is in use

    if (api->Recognize(nullptr) != 0) {
        result.error = QCoreApplication::translate("Ocr", "OCR recognition failed.");
        return result;
    }

    const QPoint roiOffset = hasRoi ? roi.topLeft() : QPoint(0, 0);

    tesseract::ResultIterator *it = api->GetIterator();
    std::unique_ptr<tesseract::ResultIterator, void (*)(tesseract::ResultIterator *)> iterGuard(
        it, [](tesseract::ResultIterator *p) { delete p; });
    if (!it) {
        result.error = QCoreApplication::translate("Ocr", "No text was detected.");
        return result;
    }

    int lineCounter = 0;
    int blockCounter = 0;
    int currentLineId = 0;
    int lastLineCenterY = -10000;

    do {
        if (it->Empty(tesseract::RIL_WORD))
            continue;

        int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
        it->BoundingBox(tesseract::RIL_WORD, &x1, &y1, &x2, &y2);
        float conf = it->Confidence(tesseract::RIL_WORD);
        const std::unique_ptr<char[]> text(it->GetUTF8Text(tesseract::RIL_WORD));
        QString wordText = QString::fromUtf8(text.get()).trimmed();

        // Confidence filter: keep longer alphanumeric words even if confidence is low.
        const int alphaNum = static_cast<int>(
            std::count_if(wordText.begin(), wordText.end(), [](const QChar &c) { return c.isLetterOrNumber(); }));
        if (conf < 30.0f && alphaNum < 2)
            continue;

        // Map box back from the (possibly upscaled) preprocessed crop to original image coords.
        QRect wordBox;
        wordBox.setX(roiOffset.x() + qRound(x1 * scale));
        wordBox.setY(roiOffset.y() + qRound(y1 * scale));
        wordBox.setRight(roiOffset.x() + qRound(x2 * scale));
        wordBox.setBottom(roiOffset.y() + qRound(y2 * scale));
        wordBox = wordBox.intersected(image.rect());

        OcrWord w;
        w.box = wordBox;
        w.text = wordText;
        w.confidence = conf;

        int lX1, lY1, lX2, lY2;
        if (it->BoundingBox(tesseract::RIL_TEXTLINE, &lX1, &lY1, &lX2, &lY2)) {
            const int lineY = (lY1 + lY2) / 2;
            if (std::abs(lineY - lastLineCenterY) > 4) {
                lastLineCenterY = lineY;
                currentLineId = lineCounter++;
            }
            w.lineId = currentLineId;
        } else {
            w.lineId = currentLineId;
        }

        int bX1, bY1, bX2, bY2;
        if (it->BoundingBox(tesseract::RIL_BLOCK, &bX1, &bY1, &bX2, &bY2))
            w.blockId = blockCounter;
        else
            w.blockId = 0;

        result.words.append(w);
    } while (it->Next(tesseract::RIL_WORD));

    if (result.words.isEmpty()) {
        result.error = QCoreApplication::translate("Ocr", "No text was detected.");
        return result;
    }

    // Group words into lines by lineId, sorting left-to-right.
    std::sort(result.words.begin(), result.words.end(), [](const OcrWord &a, const OcrWord &b) {
        if (a.lineId != b.lineId)
            return a.lineId < b.lineId;
        return a.box.x() < b.box.x();
    });

    int lastLine = -1;
    OcrLine line;
    QStringList fullParts;
    for (const OcrWord &w : result.words) {
        if (w.lineId != lastLine) {
            if (lastLine >= 0) {
                line.text = line.text.trimmed();
                result.lines.append(line);
                fullParts.append(line.text);
            }
            line = OcrLine();
            lastLine = w.lineId;
        }
        if (!line.words.isEmpty())
            line.text += " ";
        line.text += w.text;
        line.words.append(w);
        line.box = line.box.isNull() ? w.box : line.box.united(w.box);
    }
    if (!line.words.isEmpty()) {
        line.text = line.text.trimmed();
        result.lines.append(line);
        fullParts.append(line.text);
    }

    result.fullText = fullParts.join("\n");
    return result;
}

namespace {

QVector<int> matchedWordIndices(const OcrResult &ocr, const QVector<QPointF> &strokeImagePoints, qreal brushRadiusPx)
{
    QVector<int> indices;
    if (ocr.words.isEmpty() || strokeImagePoints.size() < 2)
        return indices;

    QPainterPath stroke;
    stroke.moveTo(strokeImagePoints.first());
    for (int i = 1; i < strokeImagePoints.size(); ++i)
        stroke.lineTo(strokeImagePoints.at(i));

    QPainterPathStroker stroker;
    stroker.setWidth(brushRadiusPx * 2.0);
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    const QPainterPath thick = stroker.createStroke(stroke);

    for (int i = 0; i < ocr.words.size(); ++i) {
        QPainterPath wordPath;
        wordPath.addRect(QRectF(ocr.words.at(i).box));
        if (thick.intersects(wordPath))
            indices.append(i);
    }

    // Also support clicking a single word: a point/short stroke near the word center.
    if (indices.isEmpty() && strokeImagePoints.size() >= 1) {
        const QPointF p = strokeImagePoints.first();
        qreal bestDist = brushRadiusPx;
        int best = -1;
        for (int i = 0; i < ocr.words.size(); ++i) {
            const QRect r = ocr.words.at(i).box;
            const QPointF c = r.center();
            const qreal d = std::hypot(c.x() - p.x(), c.y() - p.y());
            if (d < bestDist) {
                bestDist = d;
                best = i;
            }
        }
        if (best >= 0)
            indices.append(best);
    }

    return indices;
}

QVector<int> highlightSpanIndices(const OcrResult &ocr, const QVector<int> &touched)
{
    if (touched.isEmpty())
        return {};

    QMap<int, int> firstX, lastX;
    int firstLine = std::numeric_limits<int>::max();
    int lastLine = -1;
    for (int i : touched) {
        const OcrWord &w = ocr.words.at(i);
        firstLine = std::min(firstLine, w.lineId);
        lastLine = std::max(lastLine, w.lineId);
        const int cx = w.box.center().x();
        if (!firstX.contains(w.lineId) || cx < firstX[w.lineId])
            firstX[w.lineId] = cx;
        if (!lastX.contains(w.lineId) || cx > lastX[w.lineId])
            lastX[w.lineId] = cx;
    }

    constexpr int tol = 6;
    QVector<int> span;
    for (int i = 0; i < ocr.words.size(); ++i) {
        const OcrWord &w = ocr.words.at(i);
        if (w.lineId < firstLine || w.lineId > lastLine)
            continue;
        const int cx = w.box.center().x();
        if (firstLine == lastLine) {
            if (cx >= firstX[w.lineId] - tol && cx <= lastX[w.lineId] + tol)
                span.append(i);
        } else if (w.lineId == firstLine) {
            if (cx >= firstX[w.lineId] - tol)
                span.append(i);
        } else if (w.lineId == lastLine) {
            if (cx <= lastX[w.lineId] + tol)
                span.append(i);
        } else {
            span.append(i);
        }
    }
    return span;
}

QString buildHighlightedText(const OcrResult &ocr, const QVector<int> &span)
{
    if (span.isEmpty())
        return {};

    QStringList lines;
    int lastLine = -1;
    QStringList words;
    for (int i : span) {
        const OcrWord &w = ocr.words.at(i);
        if (w.lineId != lastLine) {
            if (lastLine >= 0)
                lines.append(words.join(" "));
            words.clear();
            lastLine = w.lineId;
        }
        words.append(w.text);
    }
    if (!words.isEmpty())
        lines.append(words.join(" "));
    return lines.join("\n");
}

} // namespace

QString extractHighlightedText(const OcrResult &ocr, const QVector<QPointF> &strokeImagePoints, qreal brushRadiusPx)
{
    const QVector<int> touched = matchedWordIndices(ocr, strokeImagePoints, brushRadiusPx);
    return buildHighlightedText(ocr, highlightSpanIndices(ocr, touched));
}

QVector<QRect> matchedWordBoxes(const OcrResult &ocr, const QVector<QPointF> &strokeImagePoints, qreal brushRadiusPx)
{
    QVector<QRect> boxes;
    const QVector<int> touched = matchedWordIndices(ocr, strokeImagePoints, brushRadiusPx);
    const QVector<int> span = highlightSpanIndices(ocr, touched);
    boxes.reserve(span.size());
    for (int i : span)
        boxes.append(ocr.words.at(i).box);
    return boxes;
}

namespace {

QVector<int> matchedWordIndicesInRect(const OcrResult &ocr, const QRect &imageRect)
{
    QVector<int> indices;
    if (ocr.words.isEmpty() || !imageRect.isValid())
        return indices;
    const QRect rect = imageRect.normalized();
    for (int i = 0; i < ocr.words.size(); ++i) {
        const QRect &box = ocr.words.at(i).box;
        if (box.intersects(rect) || rect.contains(box.center()))
            indices.append(i);
    }
    return indices;
}

} // namespace

QString extractHighlightedTextInRect(const OcrResult &ocr, const QRect &imageRect)
{
    return buildHighlightedText(ocr, matchedWordIndicesInRect(ocr, imageRect));
}

QVector<QRect> matchedWordBoxesInRect(const OcrResult &ocr, const QRect &imageRect)
{
    QVector<QRect> boxes;
    const QVector<int> matched = matchedWordIndicesInRect(ocr, imageRect);
    boxes.reserve(matched.size());
    for (int i : matched)
        boxes.append(ocr.words.at(i).box);
    return boxes;
}
