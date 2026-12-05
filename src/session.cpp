#include "session.h"

#include <QProcessEnvironment>
#include <QtGlobal>

#include <algorithm>

Desktop detectDesktop()
{
    const QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    if (environment.contains(QStringLiteral("HYPRLAND_INSTANCE_SIGNATURE")))
        return Desktop::Hyprland;

    const QString desktop = environment.value(QStringLiteral("XDG_CURRENT_DESKTOP"));
    if (desktop.contains(QStringLiteral("KDE"), Qt::CaseInsensitive)
        || environment.contains(QStringLiteral("KDE_FULL_SESSION")))
        return Desktop::Kde;

    return Desktop::Unknown;
}

QRectF selectionRectFromDrag(const QPointF &start, const QPointF &end, const QSizeF &bounds)
{
    const qreal width = std::max<qreal>(0.0, bounds.width());
    const qreal height = std::max<qreal>(0.0, bounds.height());
    const auto clampPoint = [width, height](const QPointF &point) {
        return QPointF(qBound(0.0, point.x(), width), qBound(0.0, point.y(), height));
    };

    const QPointF a = clampPoint(start);
    const QPointF b = clampPoint(end);
    return QRectF(QPointF(std::min(a.x(), b.x()), std::min(a.y(), b.y())),
                  QPointF(std::max(a.x(), b.x()), std::max(a.y(), b.y())))
        .normalized();
}
