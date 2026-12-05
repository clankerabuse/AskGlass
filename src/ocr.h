#pragma once

// Native Tesseract OCR + text highlighter matching.
// Links tesseract and leptonica.

#include <QImage>
#include <QPointF>
#include <QRect>
#include <QString>
#include <QVector>

struct OcrWord {
    QRect box;       // original image pixel coordinates
    QString text;
    float confidence = 0.0f;
    int lineId = 0;
    int blockId = 0;
};

struct OcrLine {
    QRect box;               // union of word boxes on the line
    QString text;            // joined text of the line
    QVector<OcrWord> words;  // left-to-right
};

struct OcrResult {
    QVector<OcrWord> words;
    QVector<OcrLine> lines;
    QString fullText;
    QString error;

    bool ok() const { return error.isEmpty(); }
};

// Recognize text in `image`. If `roi` is valid, recognition is scoped to that
// region and boxes are returned in original image coordinates.
OcrResult recognizeTextRegions(const QImage &image, const QRect &roi = {});

// Extract text from words intersected by a highlighter stroke.
// Words are returned in natural reading order (top-to-bottom, left-to-right).
QString extractHighlightedText(const OcrResult &ocr, const QVector<QPointF> &strokeImagePoints,
                               qreal brushRadiusPx = 14.0);

// Bounding boxes of the words matched by the stroke, in original image coordinates.
QVector<QRect> matchedWordBoxes(const OcrResult &ocr, const QVector<QPointF> &strokeImagePoints,
                                qreal brushRadiusPx = 14.0);

// Extract text from words touched by an axis-aligned box selection.
QString extractHighlightedTextInRect(const OcrResult &ocr, const QRect &imageRect);

// Bounding boxes of the words touched by an axis-aligned box selection.
QVector<QRect> matchedWordBoxesInRect(const OcrResult &ocr, const QRect &imageRect);
