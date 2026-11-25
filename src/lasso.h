#pragma once

#include <QImage>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QVector>

// Freehand lasso helpers for cropping the circled region from a frozen frame.
namespace Lasso {

QPainterPath pathFromPoints(const QVector<QPointF> &points);
QRectF bounds(const QVector<QPointF> &points);
QImage cropMasked(const QImage &source, const QVector<QPointF> &points);
QByteArray toPng(const QImage &image);

} // namespace Lasso
