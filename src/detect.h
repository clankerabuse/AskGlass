#pragma once

// EXPERIMENT (experiment/object-detection): click-to-object via OpenCV GrabCut.
// Delete detect.h/cpp + GLASSASK_OBJECT_DETECT bits to remove this cleanly.

#include <QImage>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QVector>
#include <QPointF>

struct ObjectDetectResult {
    QRect bounds;                 // image-pixel space
    QVector<QPointF> contour;     // image-pixel space polygon (may be empty → use bounds)
    QString error;
    bool ok() const { return error.isEmpty() && bounds.isValid() && bounds.width() >= 12 && bounds.height() >= 12; }
};

// Grow a foreground region around `click` (image coordinates) and return its bounds.
ObjectDetectResult detectObjectAt(const QImage &image, QPoint click);
