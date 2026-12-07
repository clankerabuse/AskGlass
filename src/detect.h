#pragma once

// Multi-cue object / text / region detection for AskGlass.
// Prefers rectangular on-screen images/cards, detects distinct icons/objects,
// recognizes text blocks, and snaps a loose lasso without over-reaching.
// Requires OpenCV 5 (core/imgproc/imgcodecs).

#include <QImage>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QVector>

enum class DetectKind {
    None,
    CardOrImage,
    Object,
    UiRegion,
    TextBlock,
    Freehand
};

struct ObjectDetectResult {
    QRect bounds;             // image-pixel space
    QVector<QPointF> contour; // image-pixel space polygon (rectangular if empty)
    QString error;
    DetectKind kind = DetectKind::None;
    double confidence = 0.0;  // 0..1, higher is better
    QString label;            // e.g. "Image", "Object", "Region", "Text"
    QVector<QRect> alternatives; // sorted tightest/best first, deduplicated with IoU < 0.75

    bool hasUsableBounds() const
    {
        return bounds.isValid() && bounds.width() >= 12 && bounds.height() >= 12;
    }

    bool ok() const
    {
        return error.isEmpty() && hasUsableBounds();
    }
};

// Segment the object / image / text block under `click` (image coordinates).
ObjectDetectResult detectObjectAt(const QImage &image, QPoint click);

// Snap a rough freehand lasso to the image/object the user was aiming at.
// Returns !ok() when nothing confident was found (caller should keep the raw lasso).
ObjectDetectResult detectFromLasso(const QImage &image, const QVector<QPointF> &lassoImagePoints);

// Downgrade a failed detection to the user's raw freehand lasso (image-pixel
// space). Clears the stale detection error only when the fallback region is
// usable, so a genuinely unusable lasso still reports why it failed.
void applyFreehandFallback(ObjectDetectResult &result, const QVector<QPointF> &lassoImagePoints);

// Downgrade a failed click detection to the window rect under the cursor
// (monitor-relative image-pixel space). Same error-clearing rule as above.
void applyWindowFallback(ObjectDetectResult &result, const QRectF &windowRect);
