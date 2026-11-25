#include "settingsstore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

QString settingsPath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);
    return dir + "/settings.json";
}

AppSettings loadSettings()
{
    AppSettings settings;
    QFile file(settingsPath());
    if (!file.open(QIODevice::ReadOnly))
        return settings;
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    const QString provider = object.value("provider").toString(settings.provider);
    if (settings.knownProviders().contains(provider))
        settings.provider = provider;
    settings.model = object.value("model").toString();
    settings.customBaseUrl = object.value("customBaseUrl").toString();
    const QString authMode = object.value("authMode").toString(settings.authMode);
    if (authMode == "apikey" || authMode == "oauth")
        settings.authMode = authMode;
    return settings;
}

bool saveSettings(const AppSettings &settings, QString *error)
{
    QJsonObject object;
    object.insert("provider", settings.provider);
    object.insert("model", settings.model);
    object.insert("customBaseUrl", settings.customBaseUrl);
    object.insert("authMode", settings.authMode);

    QSaveFile file(settingsPath());
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = QCoreApplication::translate("Settings", "Could not write settings.");
        return false;
    }
    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error)
            *error = QCoreApplication::translate("Settings", "Could not save settings.");
        return false;
    }
    return true;
}
