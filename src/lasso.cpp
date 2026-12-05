#include "lasso.h"

#include <QBuffer>

#include <algorithm>
#include <limits>

namespace Lasso {

QRectF bounds(const QVector<QPointF> &points)
{
    if (points.isEmpty())
        return {};

    qreal minX = std::numeric_limits<qreal>::max();
    qreal minY = std::numeric_limits<qreal>::max();
    qreal maxX = std::numeric_limits<qreal>::lowest();
    qreal maxY = std::numeric_limits<qreal>::lowest();
    for (const QPointF &point : points) {
        minX = std::min(minX, point.x());
        minY = std::min(minY, point.y());
        maxX = std::max(maxX, point.x());
        maxY = std::max(maxY, point.y());
    }
    return QRectF(QPointF(minX, minY), QPointF(maxX, maxY)).normalized();
}

QImage cropRect(const QImage &source, const QRect &rect)
{
    if (source.isNull())
        return {};
    if (!rect.isValid() || rect.width() < 2 || rect.height() < 2)
        return source.convertToFormat(QImage::Format_RGBA8888);

    const QRect bounds = rect.normalized().intersected(source.rect());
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
