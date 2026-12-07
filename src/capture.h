#pragma once

#include <QImage>
#include <QRectF>
#include <QString>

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

// Screen capture backend available in this session: "hyprland" (hyprctl +
// grim), "spectacle" (KDE Plasma), or empty when neither is installed.
QString captureBackendName();

// Captures the monitor under the pointer. Hyprland uses grim + hyprctl; KDE
// Plasma uses spectacle (installed by default on Plasma).
CaptureResult captureMonitorUnderCursor(const QString &hyprctl = {}, const QString &grim = {},
                                        const QString &spectacle = {});

// Finds the most specific mapped window under the pointer (Hyprland clients).
WindowPick windowUnderCursor(const QString &hyprctl = {});
