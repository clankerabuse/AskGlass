#pragma once

#include <QString>
#include <QStringList>

struct AppSettings {
    QString provider = "opencode";
    QString model = "deepseek-v4.1-flash";
    QString customBaseUrl;
    // apikey | oauth  (oauth = Sign in with ChatGPT)
    QString authMode = "apikey";
    QStringList knownProviders() const
    {
        return {"opencode", "openai", "anthropic", "gemini", "openrouter", "custom"};
    }
    bool supportsOAuth() const { return provider == "openai"; }
};

AppSettings loadSettings();
bool saveSettings(const AppSettings &settings, QString *error = nullptr);
QString settingsPath();
