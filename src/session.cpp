#include "session.h"

#include <QProcessEnvironment>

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
