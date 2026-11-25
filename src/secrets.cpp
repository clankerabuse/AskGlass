#include "secrets.h"

// GLib's gio headers define a member named `signals`, which clashes with Qt.
#undef signals
#include <libsecret/secret.h>
#define signals Q_SIGNALS

#include <QCoreApplication>

namespace {

const SecretSchema *schema()
{
    static SecretSchema s = {};
    s.name = "io.glassask.ApiKey";
    s.flags = SECRET_SCHEMA_NONE;
    s.attributes[0] = {"provider", SECRET_SCHEMA_ATTRIBUTE_STRING};
    s.attributes[1] = {nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING};
    return &s;
}

} // namespace

namespace Secrets {

bool store(const QString &providerId, const QString &apiKey, QString *error)
{
    GError *gerror = nullptr;
    const bool ok = secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, "GlassAsk API key",
                                               apiKey.toUtf8().constData(), nullptr, &gerror, "provider",
                                               providerId.toUtf8().constData(), nullptr);
    if (!ok) {
        if (error)
            *error = gerror ? QString::fromUtf8(gerror->message)
                            : QCoreApplication::translate("Secrets", "Could not store the API key.");
        if (gerror)
            g_error_free(gerror);
        return false;
    }
    return true;
}

QString lookup(const QString &providerId, QString *error)
{
    GError *gerror = nullptr;
    gchar *password = secret_password_lookup_sync(schema(), nullptr, &gerror, "provider",
                                                  providerId.toUtf8().constData(), nullptr);
    if (gerror) {
        if (error)
            *error = QString::fromUtf8(gerror->message);
        g_error_free(gerror);
        return {};
    }
    if (!password)
        return {};
    const QString key = QString::fromUtf8(password);
    secret_password_free(password);
    return key;
}

bool clear(const QString &providerId, QString *error)
{
    GError *gerror = nullptr;
    const bool ok = secret_password_clear_sync(schema(), nullptr, &gerror, "provider",
                                              providerId.toUtf8().constData(), nullptr);
    if (!ok && gerror) {
        if (error)
            *error = QString::fromUtf8(gerror->message);
        g_error_free(gerror);
        return false;
    }
    if (gerror)
        g_error_free(gerror);
    return true;
}

bool hasKey(const QString &providerId)
{
    return !lookup(providerId).isEmpty();
}

} // namespace Secrets
