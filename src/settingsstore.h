#pragma once

#include <QString>
#include <QStringList>

struct AppSettings {
    QString provider = "cursor";
    QString model;
    QString customBaseUrl;
    // apikey | oauth  (oauth = Sign in with Cursor / Sign in with ChatGPT)
    QString authMode = "oauth";
    QStringList knownProviders() const
    {
        return {"cursor", "openai", "anthropic", "gemini", "openrouter", "opencode", "custom"};
    }
    bool supportsOAuth() const { return provider == "cursor" || provider == "openai"; }
};

AppSettings loadSettings();
bool saveSettings(const AppSettings &settings, QString *error = nullptr);
QString settingsPath();
