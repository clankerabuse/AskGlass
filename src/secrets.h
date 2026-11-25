#pragma once

#include <QString>

// Stores API keys in the desktop Secret Service (libsecret).
namespace Secrets {

bool store(const QString &providerId, const QString &apiKey, QString *error = nullptr);
QString lookup(const QString &providerId, QString *error = nullptr);
bool clear(const QString &providerId, QString *error = nullptr);
bool hasKey(const QString &providerId);

} // namespace Secrets
