#include "capture.h"

#include <QCursor>
#include <QDir>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QScreen>
#include <QStandardPaths>
#include <QTemporaryFile>

#include <limits>

static QByteArray run(const QString &program, const QStringList &args, QString *error)
{
    QProcess process;
    process.start(program, args);
    if (!process.waitForFinished(8000)) {
        process.kill();
        *error = QObject::tr("Timed out running %1.").arg(program);
        return {};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
        *error = stderrText.isEmpty() ? QObject::tr("%1 failed.").arg(program) : stderrText;
        return {};
    }
    return process.readAllStandardOutput();
}

static bool resolveMonitor(const QString &hyprctl, double cx, double cy, QString *name, qreal *mx, qreal *my,
                           qreal *mw, qreal *mh, QString *error)
{
    const QByteArray monitorsJson = run(hyprctl, {"-j", "monitors"}, error);
    if (!error->isEmpty())
        return false;
    const QJsonArray monitors = QJsonDocument::fromJson(monitorsJson).array();
    QJsonObject chosen;
    for (const QJsonValue &value : monitors) {
        const QJsonObject monitor = value.toObject();
        const double x = monitor.value("x").toDouble();
        const double y = monitor.value("y").toDouble();
        const double w = monitor.value("width").toDouble();
        const double h = monitor.value("height").toDouble();
        if (cx >= x && cy >= y && cx < x + w && cy < y + h) {
            chosen = monitor;
            break;
        }
    }
    if (chosen.isEmpty() && !monitors.isEmpty())
        chosen = monitors.first().toObject();
    if (chosen.isEmpty()) {
        *error = QObject::tr("No monitor was found under the pointer.");
        return false;
    }
    *name = chosen.value("name").toString();
    *mx = chosen.value("x").toDouble();
    *my = chosen.value("y").toDouble();
    *mw = chosen.value("width").toDouble();
    *mh = chosen.value("height").toDouble();
    return true;
}

QString captureBackendName()
{
    const bool haveHyprctl = !QStandardPaths::findExecutable("hyprctl").isEmpty();
    const bool haveGrim = !QStandardPaths::findExecutable("grim").isEmpty();
    const bool haveSpectacle = !QStandardPaths::findExecutable("spectacle").isEmpty();
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
    const bool hyprlandSession = !qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE").isEmpty()
                                 || desktop.contains(QLatin1String("Hyprland"), Qt::CaseInsensitive);
    const bool kdeSession = desktop.contains(QLatin1String("KDE"), Qt::CaseInsensitive);

    if (hyprlandSession && haveHyprctl && haveGrim)
        return QStringLiteral("hyprland");
    if (kdeSession && haveSpectacle)
        return QStringLiteral("spectacle");
    if (haveHyprctl && haveGrim)
        return QStringLiteral("hyprland");
    if (haveSpectacle)
        return QStringLiteral("spectacle");
    return {};
}

CaptureResult captureMonitorUnderCursor(const QString &hyprctlPath, const QString &grimPath,
                                        const QString &spectaclePath)
{
    const QString backend = captureBackendName();
    CaptureResult result;

    if (backend == QLatin1String("spectacle")) {
        const QString spectacle =
            spectaclePath.isEmpty() ? QStandardPaths::findExecutable("spectacle") : spectaclePath;
        if (spectacle.isEmpty()) {
            result.error = QObject::tr("spectacle was not found. Install Spectacle to capture the screen.");
            return result;
        }

        QTemporaryFile file(QDir::tempPath() + "/glassask-XXXXXX.png");
        file.setAutoRemove(true);
        if (!file.open()) {
            result.error = QObject::tr("Could not create a temporary capture file.");
            return result;
        }
        const QString path = file.fileName();
        file.close();

        QString error;
        // -m follows the active/current monitor, matching the overlay's screen.
        // Fall back to the whole desktop where the compositor won't provide it.
        run(spectacle, {"-m", "-b", "-n", "-o", path}, &error);
        if (!error.isEmpty()) {
            error.clear();
            run(spectacle, {"-f", "-b", "-n", "-o", path}, &error);
        }
        if (!error.isEmpty()) {
            result.error = error;
            return result;
        }

        QImage image(path);
        if (image.isNull()) {
            result.error = QObject::tr("The screenshot could not be read.");
            return result;
        }
        result.image = image;

        // Spectacle gives no monitor metadata, so match the capture's pixel
        // size back to a QScreen (accounts for device pixel ratio).
        QScreen *screen = nullptr;
        for (QScreen *candidate : QGuiApplication::screens()) {
            const QSize pixels(qRound(candidate->geometry().width() * candidate->devicePixelRatio()),
                               qRound(candidate->geometry().height() * candidate->devicePixelRatio()));
            if (pixels == image.size()) {
                screen = candidate;
                break;
            }
        }
        if (!screen) {
            for (QScreen *candidate : QGuiApplication::screens()) {
                if (candidate->geometry().size() == image.size()) {
                    screen = candidate;
                    break;
                }
            }
        }
        if (!screen)
            screen = QGuiApplication::screenAt(QCursor::pos());
        if (!screen)
            screen = QGuiApplication::primaryScreen();
        if (screen) {
            const QRect geometry = screen->geometry();
            result.monitorName = screen->name();
            result.monitorX = geometry.x();
            result.monitorY = geometry.y();
            result.monitorW = geometry.width();
            result.monitorH = geometry.height();
        }
        return result;
    }

    if (backend != QLatin1String("hyprland")) {
        result.error = QObject::tr(
            "No supported screen capture was found. Install grim for Hyprland, or Spectacle for KDE Plasma.");
        return result;
    }

    const QString hyprctl = hyprctlPath.isEmpty() ? QStandardPaths::findExecutable("hyprctl") : hyprctlPath;
    const QString grim = grimPath.isEmpty() ? QStandardPaths::findExecutable("grim") : grimPath;
    if (hyprctl.isEmpty()) {
        result.error = QObject::tr("hyprctl was not found. GlassAsk needs Hyprland.");
        return result;
    }
    if (grim.isEmpty()) {
        result.error = QObject::tr("grim was not found. Install grim to capture the screen.");
        return result;
    }

    QString error;
    const QByteArray cursorJson = run(hyprctl, {"-j", "cursorpos"}, &error);
    if (!error.isEmpty()) {
        result.error = error;
        return result;
    }
    const QJsonObject cursor = QJsonDocument::fromJson(cursorJson).object();
    const double cx = cursor.value("x").toDouble();
    const double cy = cursor.value("y").toDouble();

    QString monitorName;
    if (!resolveMonitor(hyprctl, cx, cy, &monitorName, &result.monitorX, &result.monitorY, &result.monitorW,
                        &result.monitorH, &error)) {
        result.error = error;
        return result;
    }

    QTemporaryFile file(QDir::tempPath() + "/glassask-XXXXXX.png");
    file.setAutoRemove(true);
    if (!file.open()) {
        result.error = QObject::tr("Could not create a temporary capture file.");
        return result;
    }
    const QString path = file.fileName();
    file.close();

    run(grim, {"-o", monitorName, path}, &error);
    if (!error.isEmpty()) {
        result.error = error;
        return result;
    }

    QImage image(path);
    if (image.isNull()) {
        result.error = QObject::tr("The screenshot could not be read.");
        return result;
    }
    result.image = image;
    result.monitorName = monitorName;
    return result;
}

WindowPick windowUnderCursor(const QString &hyprctlPath)
{
    WindowPick result;
    const QString hyprctl = hyprctlPath.isEmpty() ? QStandardPaths::findExecutable("hyprctl") : hyprctlPath;
    if (hyprctl.isEmpty()) {
        result.error = QObject::tr("hyprctl was not found. GlassAsk needs Hyprland.");
        return result;
    }

    QString error;
    const QByteArray cursorJson = run(hyprctl, {"-j", "cursorpos"}, &error);
    if (!error.isEmpty()) {
        result.error = error;
        return result;
    }
    const QJsonObject cursor = QJsonDocument::fromJson(cursorJson).object();
    const double cx = cursor.value("x").toDouble();
    const double cy = cursor.value("y").toDouble();

    QString monitorName;
    qreal mx = 0, my = 0, mw = 0, mh = 0;
    if (!resolveMonitor(hyprctl, cx, cy, &monitorName, &mx, &my, &mw, &mh, &error)) {
        result.error = error;
        return result;
    }

    const QByteArray clientsJson = run(hyprctl, {"-j", "clients"}, &error);
    if (!error.isEmpty()) {
        result.error = error;
        return result;
    }

    // Prefer the smallest mapped window that contains the pointer (nested / precise).
    qreal bestArea = std::numeric_limits<qreal>::max();
    QRectF best;
    QString bestTitle;
    const QJsonArray clients = QJsonDocument::fromJson(clientsJson).array();
    for (const QJsonValue &value : clients) {
        const QJsonObject client = value.toObject();
        if (!client.value("mapped").toBool(true))
            continue;
        if (client.value("hidden").toBool(false))
            continue;
        const QJsonArray at = client.value("at").toArray();
        const QJsonArray size = client.value("size").toArray();
        if (at.size() < 2 || size.size() < 2)
            continue;
        const qreal x = at.at(0).toDouble();
        const qreal y = at.at(1).toDouble();
        const qreal w = size.at(0).toDouble();
        const qreal h = size.at(1).toDouble();
        if (w < 32 || h < 32)
            continue;
        if (cx < x || cy < y || cx >= x + w || cy >= y + h)
            continue;
        // Skip windows clearly on another monitor.
        if (x + w < mx || y + h < my || x > mx + mw || y > my + mh)
            continue;
        const qreal area = w * h;
        if (area >= bestArea)
            continue;
        bestArea = area;
        best = QRectF(x - mx, y - my, w, h);
        bestTitle = client.value("title").toString();
        if (bestTitle.isEmpty())
            bestTitle = client.value("class").toString();
    }

    if (!best.isValid()) {
        result.error = QObject::tr("No window under the cursor — try circling instead.");
        return result;
    }

    // Clamp to monitor bounds.
    result.rect = best.intersected(QRectF(0, 0, mw, mh));
    result.title = bestTitle;
    return result;
}
