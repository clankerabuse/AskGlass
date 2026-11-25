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
    if (points.size() < 3)
        return source.convertToFormat(QImage::Format_RGBA8888);

    const QPainterPath path = pathFromPoints(points);
    QRect bounds = path.boundingRect().toAlignedRect().intersected(source.rect());
    if (bounds.width() < 2 || bounds.height() < 2)
        return source.convertToFormat(QImage::Format_RGBA8888);

    // Cap huge crops so provider uploads stay reasonable.
    const int maxEdge = 2560;
    QImage cropped = source.copy(bounds).convertToFormat(QImage::Format_RGBA8888);
    QImage mask(cropped.size(), QImage::Format_ARGB32_Premultiplied);
    mask.fill(Qt::transparent);
    {
        QPainter painter(&mask);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.translate(-bounds.topLeft());
        painter.setBrush(Qt::white);
        painter.setPen(Qt::NoPen);
        painter.drawPath(path);
    }

    for (int y = 0; y < cropped.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(cropped.scanLine(y));
        const QRgb *maskLine = reinterpret_cast<const QRgb *>(mask.constScanLine(y));
        for (int x = 0; x < cropped.width(); ++x) {
            if (qAlpha(maskLine[x]) < 16)
                line[x] = qRgba(0, 0, 0, 0);
        }
    }

    if (cropped.width() > maxEdge || cropped.height() > maxEdge) {
        return cropped.scaled(maxEdge, maxEdge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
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
