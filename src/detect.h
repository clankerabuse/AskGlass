#pragma once

// EXPERIMENT (experiment/object-detection): click/lasso snap via OpenCV.
// Prefers rectangular on-screen images/photos; GrabCut is fallback.
// Delete detect.h/cpp + OpenCV LIBS in glassask.pro to remove this cleanly.

#include <QImage>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QString>
#include <QVector>

struct ObjectDetectResult {
    QRect bounds;             // image-pixel space
    QVector<QPointF> contour; // image-pixel space polygon (may be empty → use bounds)
    QString error;
    bool ok() const
    {
        return error.isEmpty() && bounds.isValid() && bounds.width() >= 12 && bounds.height() >= 12;
    }
};

// Segment the object / image under `click` (image coordinates).
ObjectDetectResult detectObjectAt(const QImage &image, QPoint click);

// Snap a rough freehand lasso to the image/object the user was aiming at.
// Returns !ok() when nothing confident was found (caller should keep the raw lasso).
ObjectDetectResult detectFromLasso(const QImage &image, const QVector<QPointF> &lassoImagePoints);
