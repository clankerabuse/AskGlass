#include "opencodeauth.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QProcess>
#include <QStandardPaths>

namespace {

QString expiredMessage()
{
    return QCoreApplication::translate(
        "OpenCodeAuth",
        "OpenCode CLI credentials have expired. Run `opencode auth login` again, or save an "
        "API key in Settings.");
}

qint64 expiryMillis(const QJsonObject &value)
{
    qint64 expires = value.value(QStringLiteral("expires")).toVariant().toLongLong();
    if (expires <= 0)
        expires = value.value(QStringLiteral("expiresAt")).toVariant().toLongLong();
    if (expires <= 0)
        expires = value.value(QStringLiteral("expiry")).toVariant().toLongLong();
    // OpenCode stores milliseconds, but accept second-based timestamps too.
    if (expires > 0 && expires < 100000000000LL)
        expires *= 1000;
    return expires;
}

} // namespace

namespace OpenCodeAuth {

QString accessTokenFromExport(const QByteArray &json, QString *error, qint64 nowMs)
{
    const qint64 now = nowMs >= 0 ? nowMs : QDateTime::currentMSecsSinceEpoch();

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (error)
            *error = QCoreApplication::translate("OpenCodeAuth",
                                                 "Could not parse `opencode auth export` output.");
        return {};
    }

    QJsonArray entries;
    if (document.isArray()) {
        entries = document.array();
    } else if (document.isObject()) {
        // Tolerate a provider-keyed object export as well as the usual array.
        const QJsonObject root = document.object();
        if (root.value(QStringLiteral("integrationID")).toString() == QLatin1String("opencode"))
            entries.append(root);
        else
            for (auto it = root.begin(); it != root.end(); ++it)
                if (it.value().isObject())
                    entries.append(it.value());
    }

    bool sawOpenCode = false;
    bool sawExpired = false;
    for (const QJsonValue &entryValue : entries) {
        const QJsonObject entry = entryValue.toObject();
        const QString integration = entry.value(QStringLiteral("integrationID")).toString(
            entry.value(QStringLiteral("integrationId")).toString());
        if (integration != QLatin1String("opencode"))
            continue;

        sawOpenCode = true;
        const QJsonObject value = entry.value(QStringLiteral("value")).toObject();
        QString access = value.value(QStringLiteral("access")).toString();
        if (access.isEmpty())
            access = value.value(QStringLiteral("accessToken")).toString();
        if (access.isEmpty())
            continue;

        const qint64 expires = expiryMillis(value);
        if (expires > 0 && expires <= now) {
            sawExpired = true;
            continue;
        }
        if (error)
            error->clear();
        return access;
    }

    if (error) {
        if (sawExpired)
            *error = expiredMessage();
        else if (sawOpenCode)
            *error = QCoreApplication::translate(
                "OpenCodeAuth",
                "OpenCode CLI credentials are missing an access token. Run `opencode auth login` again.");
        else
            *error = QCoreApplication::translate(
                "OpenCodeAuth",
                "No OpenCode credentials found. Run `opencode auth login` first, or save an API key in Settings.");
    }
    return {};
}

QString accessTokenFromCli(QString *error)
{
    const QString program = QStandardPaths::findExecutable(QStringLiteral("opencode"));
    if (program.isEmpty()) {
        if (error)
            *error = QCoreApplication::translate(
                "OpenCodeAuth",
                "The OpenCode CLI was not found. Install it and run `opencode auth login`, or "
                "save an API key in Settings.");
        return {};
    }

    QProcess process;
    process.start(program, {QStringLiteral("auth"), QStringLiteral("export")});
    if (!process.waitForStarted(3000)) {
        if (error)
            *error = QCoreApplication::translate("OpenCodeAuth", "Could not start the OpenCode CLI.");
        return {};
    }
    if (!process.waitForFinished(5000)) {
        process.kill();
        process.waitForFinished(1000);
        if (error)
            *error = QCoreApplication::translate("OpenCodeAuth",
                                                 "Timed out reading credentials from the OpenCode CLI.");
        return {};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
        if (error)
            *error = stderrText.isEmpty()
                         ? QCoreApplication::translate("OpenCodeAuth",
                                                       "`opencode auth export` failed. Run `opencode auth login` again.")
                         : stderrText;
        return {};
    }

    return accessTokenFromExport(process.readAllStandardOutput(), error);
}

} // namespace OpenCodeAuth
