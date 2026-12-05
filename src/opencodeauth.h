#pragma once

#include <QByteArray>
#include <QString>

// Reads OpenCode credentials from the CLI's auth export so GlassAsk can reuse
// the login the user already has instead of asking for another API key.
namespace OpenCodeAuth {

// Parse `opencode auth export --json`-style output (a JSON array) and return
// value.access for the entry whose integrationID is "opencode".
QString accessTokenFromExport(const QByteArray &json, QString *error = nullptr,
                              qint64 nowMs = -1);

// Run `opencode auth export` and return the matching access token.
QString accessTokenFromCli(QString *error = nullptr);

} // namespace OpenCodeAuth
