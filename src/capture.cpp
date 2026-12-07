#include "capture.h"

#include "session.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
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

CaptureResult captureMonitorUnderCursor(const QString &hyprctlPath, const QString &grimPath)
{
    CaptureResult result;
    const QString hyprctl = hyprctlPath.isEmpty() ? QStandardPaths::findExecutable("hyprctl") : hyprctlPath;
    const QString grim = grimPath.isEmpty() ? QStandardPaths::findExecutable("grim") : grimPath;
    if (hyprctl.isEmpty()) {
        result.error = QObject::tr("hyprctl was not found. AskGlass needs Hyprland.");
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

    QTemporaryFile file(QDir::tempPath() + "/askglass-XXXXXX.png");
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

CaptureResult captureKde(const CaptureTarget &target)
{
    CaptureResult result;
    const QString spectacle = QStandardPaths::findExecutable("spectacle");
    if (spectacle.isEmpty()) {
        result.error = QObject::tr("Spectacle was not found. Install KDE's Spectacle to capture the screen.");
        return result;
    }

    QTemporaryFile file(QDir::tempPath() + "/askglass-XXXXXX.png");
    file.setAutoRemove(true);
    if (!file.open()) {
        result.error = QObject::tr("Could not create a temporary capture file.");
        return result;
    }
    const QString path = file.fileName();
    file.close();

    QString error;
    run(spectacle, {"-b", "-n", "-f", "-o", path}, &error);
    if (!error.isEmpty()) {
        result.error = error;
        return result;
    }

    QImage image(path);
    if (image.isNull()) {
        result.error = QObject::tr("The screenshot could not be read.");
        return result;
    }

    const qreal ratio = target.devicePixelRatio > 0 ? target.devicePixelRatio : 1.0;
    const QRect crop(qRound(target.geometry.x() * ratio), qRound(target.geometry.y() * ratio),
                     qRound(target.geometry.width() * ratio), qRound(target.geometry.height() * ratio));
    const QRect bounded = crop.intersected(image.rect());
    if (bounded.isEmpty()) {
        result.error = QObject::tr("The screenshot did not include the monitor under the pointer.");
        return result;
    }

    result.image = image.copy(bounded);
    result.monitorName = target.screenName;
    result.monitorX = target.geometry.x();
    result.monitorY = target.geometry.y();
    result.monitorW = target.geometry.width();
    result.monitorH = target.geometry.height();
    return result;
}

WindowPick windowUnderCursor(const QString &hyprctlPath)
{
    WindowPick result;
    if (detectDesktop() != Desktop::Hyprland) {
        result.error = QObject::tr("Window snap is only supported on Hyprland.");
        return result;
    }
    const QString hyprctl = hyprctlPath.isEmpty() ? QStandardPaths::findExecutable("hyprctl") : hyprctlPath;
    if (hyprctl.isEmpty()) {
        result.error = QObject::tr("hyprctl was not found. AskGlass needs Hyprland.");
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
        result.error = QObject::tr("No window under the cursor — try dragging a box instead.");
        return result;
    }

    // Clamp to monitor bounds.
    result.rect = best.intersected(QRectF(0, 0, mw, mh));
    result.title = bestTitle;
    return result;
}
