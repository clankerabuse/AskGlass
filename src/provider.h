#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QStringList>

struct ProviderEndpoint {
    QString id;
    QString label;
    QString defaultBaseUrl;
    // openai_chat | openai_responses | anthropic | gemini | opencode | cursor
    QString family;
    bool supportsOAuth = false;
};

QList<ProviderEndpoint> knownProviders();
ProviderEndpoint providerById(const QString &id);

class BridgeProcess;

class ProviderClient : public QObject {
    Q_OBJECT

public:
    explicit ProviderClient(QNetworkAccessManager *nam, QObject *parent = nullptr);

    void listModels(const QString &providerId, const QString &apiKey, const QString &customBaseUrl);
    void streamAsk(const QString &providerId, const QString &apiKey, const QString &customBaseUrl,
                   const QString &model, const QString &prompt, const QByteArray &pngImage,
                   bool useResponsesApi = false);
    void cancel();

signals:
    void modelsReady(const QStringList &models);
    void chunk(const QString &text);
    void finished();
    void failed(const QString &message);

private:
    void fail(const QString &message);
    QString baseUrl(const ProviderEndpoint &endpoint, const QString &customBaseUrl) const;
    void listOpenAiCompatible(const QUrl &url, const QString &apiKey, const QString &extraHeader = {},
                              const QString &extraValue = {});
    void streamOpenAiChat(const QUrl &url, const QString &apiKey, const QString &model, const QString &prompt,
                          const QByteArray &pngImage, const QString &extraHeader = {},
                          const QString &extraValue = {});
    void streamOpenAiResponses(const QString &apiKey, const QString &model, const QString &prompt,
                               const QByteArray &pngImage);
    void streamAnthropic(const QUrl &url, const QString &apiKey, const QString &model, const QString &prompt,
                         const QByteArray &pngImage);
    void streamGemini(const QUrl &url, const QString &apiKey, const QString &model, const QString &prompt,
                      const QByteArray &pngImage);
    void streamOpenCode(const QString &apiKey, const QString &model, const QString &prompt,
                        const QByteArray &pngImage);
    void streamCursor(const QString &apiKey, const QString &model, const QString &prompt,
                      const QByteArray &pngImage);
    void listOpenCode(const QString &apiKey);
    void listCursor(const QString &apiKey);
    void handleSse(QNetworkReply *reply, bool anthropicStyle);

    QNetworkAccessManager *m_nam = nullptr;
    QNetworkReply *m_reply = nullptr;
    BridgeProcess *m_bridge = nullptr;
    QByteArray m_sseBuffer;
    QString m_tempPng;
    QString m_sessionId;
};
