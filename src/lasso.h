#pragma once

#include <QByteArray>
#include <QImage>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QVector>

// Rectangle crop helpers for the box-selection overlay.
namespace Lasso {

// Bounding box of a point set, kept for the object-detection snap helpers.
QRectF bounds(const QVector<QPointF> &points);

// Crop exactly `rect` (clamped to the image). An invalid or tiny rectangle
// returns the full image so callers keep a safe fallback.
QImage cropRect(const QImage &source, const QRect &rect);

QByteArray toPng(const QImage &image);

} // namespace Lasso
