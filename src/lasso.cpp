#include "lasso.h"

#include <QBuffer>
#include <QPainter>
#include <QRect>
#include <QtMath>

namespace Lasso {

QPainterPath pathFromPoints(const QVector<QPointF> &points)
{
    QPainterPath path;
    if (points.size() < 2)
        return path;
    path.moveTo(points.first());
    for (int i = 1; i < points.size(); ++i)
        path.lineTo(points.at(i));
    path.closeSubpath();
    return path;
}

QRectF bounds(const QVector<QPointF> &points)
{
    if (points.isEmpty())
        return {};
    return pathFromPoints(points).boundingRect();
}

QImage cropMasked(const QImage &source, const QVector<QPointF> &points)
{
    if (source.isNull())
        return {};
    if (points.isEmpty())
        return source.convertToFormat(QImage::Format_RGBA8888);

    // Always crop an axis-aligned rectangle — no irregular / transparent masks.
    QRect bounds = pathFromPoints(points).boundingRect().toAlignedRect().intersected(source.rect());
    if (bounds.width() < 2 || bounds.height() < 2)
        return source.convertToFormat(QImage::Format_RGBA8888);

    const int maxEdge = 2560;
    QImage cropped = source.copy(bounds).convertToFormat(QImage::Format_RGBA8888);
    if (cropped.width() > maxEdge || cropped.height() > maxEdge)
        return cropped.scaled(maxEdge, maxEdge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return cropped;
}

QByteArray toPng(const QImage &image)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

} // namespace Lasso
