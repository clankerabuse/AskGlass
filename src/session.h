#pragma once

#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>

enum class Desktop { Hyprland, Kde, Unknown };

Desktop detectDesktop();

// Normalize a press-drag selection into an axis-aligned rectangle inside bounds.
QRectF selectionRectFromDrag(const QPointF &start, const QPointF &end, const QSizeF &bounds);
