#pragma once

#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QString>

struct CaptureTarget {
    QString screenName;     // QScreen::name()
    QRectF geometry;        // QScreen::geometry() (logical coords)
    qreal devicePixelRatio; // QScreen::devicePixelRatio()
    QPointF cursorGlobal;   // QCursor::pos()
};

struct CaptureResult {
    QImage image;
    QString monitorName;
    QString error;
    qreal monitorX = 0;
    qreal monitorY = 0;
    qreal monitorW = 0;
    qreal monitorH = 0;
    bool ok() const { return error.isEmpty() && !image.isNull(); }
};

struct WindowPick {
    QRectF rect; // coordinates in the active monitor / overlay space
    QString title;
    QString error;
    bool ok() const { return error.isEmpty() && rect.isValid() && rect.width() > 8 && rect.height() > 8; }
};

// Captures the monitor under the pointer with grim + hyprctl.
CaptureResult captureMonitorUnderCursor(const QString &hyprctl = {}, const QString &grim = {});

// Captures the monitor described by target with Spectacle (KDE Plasma / KWin).
CaptureResult captureKde(const CaptureTarget &target);

// Finds the most specific mapped window under the pointer (Hyprland clients).
WindowPick windowUnderCursor(const QString &hyprctl = {});
