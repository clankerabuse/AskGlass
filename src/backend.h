#pragma once

#include "settingsstore.h"

#include <QImage>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QStringList>
#include <QVariantList>
#include <QVector>

class BridgeProcess;
class ProviderClient;

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool overlayVisible READ overlayVisible NOTIFY overlayChanged)
    Q_PROPERTY(bool settingsVisible READ settingsVisible WRITE setSettingsVisible NOTIFY settingsChanged)
    Q_PROPERTY(bool helpVisible READ helpVisible WRITE setHelpVisible NOTIFY helpChanged)
    Q_PROPERTY(bool streaming READ streaming NOTIFY answerChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY strokeChanged)
    Q_PROPERTY(bool hasPreview READ hasPreview NOTIFY selectionChanged)
    Q_PROPERTY(bool drawing READ drawing NOTIFY strokeChanged)
    Q_PROPERTY(bool capturing READ capturing NOTIFY capturingChanged)
    Q_PROPERTY(qreal panelX READ panelX NOTIFY selectionChanged)
    Q_PROPERTY(qreal panelY READ panelY NOTIFY selectionChanged)
    Q_PROPERTY(QString previewUrl READ previewUrl NOTIFY selectionChanged)
    Q_PROPERTY(bool keySet READ keySet NOTIFY settingsChanged)
    Q_PROPERTY(bool signingIn READ signingIn NOTIFY settingsChanged)
    Q_PROPERTY(bool supportsOAuth READ supportsOAuth NOTIFY settingsChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString answer READ answer NOTIFY answerChanged)
    Q_PROPERTY(QVariantList chatMessages READ chatMessages NOTIFY chatChanged)
    Q_PROPERTY(bool chatOpen READ chatOpen NOTIFY chatChanged)
    Q_PROPERTY(QString provider READ provider WRITE setProvider NOTIFY settingsChanged)
    Q_PROPERTY(QString model READ model WRITE setModel NOTIFY settingsChanged)
    Q_PROPERTY(QString customBaseUrl READ customBaseUrl WRITE setCustomBaseUrl NOTIFY settingsChanged)
    Q_PROPERTY(QString authMode READ authMode WRITE setAuthMode NOTIFY settingsChanged)
    Q_PROPERTY(QString accountLabel READ accountLabel NOTIFY settingsChanged)
    Q_PROPERTY(QStringList models READ models NOTIFY modelsChanged)
    Q_PROPERTY(QVariantList providerOptions READ providerOptions CONSTANT)
    Q_PROPERTY(QVariantList strokePoints READ strokePoints NOTIFY strokeChanged)
    Q_PROPERTY(QString freezeUrl READ freezeUrl NOTIFY overlayChanged)
    Q_PROPERTY(int freezeToken READ freezeToken NOTIFY overlayChanged)

public:
    explicit Backend(QObject *parent = nullptr);

    bool overlayVisible() const { return m_overlayVisible; }
    bool settingsVisible() const { return m_settingsVisible; }
    bool helpVisible() const { return m_helpVisible; }
    bool streaming() const { return m_streaming; }
    bool hasSelection() const { return m_points.size() >= 3; }
    bool hasPreview() const { return !m_preview.isNull(); }
    bool drawing() const { return m_drawing; }
    bool capturing() const { return m_capturing; }
    qreal panelX() const { return m_panelX; }
    qreal panelY() const { return m_panelY; }
    QString previewUrl() const
    {
        return hasPreview() ? QStringLiteral("image://glassask/preview/%1").arg(m_previewToken) : QString();
    }
    bool keySet() const { return m_keySet; }
    bool signingIn() const { return m_signingIn; }
    bool supportsOAuth() const { return m_settings.supportsOAuth(); }
    QString error() const { return m_error; }
    QString answer() const { return m_answer; }
    QVariantList chatMessages() const { return m_chat; }
    bool chatOpen() const { return !m_chat.isEmpty() || !m_answer.isEmpty() || m_streaming; }
    QString provider() const { return m_settings.provider; }
    QString model() const { return m_settings.model; }
    QString customBaseUrl() const { return m_settings.customBaseUrl; }
    QString authMode() const { return m_settings.authMode; }
    QString accountLabel() const { return m_accountLabel; }
    QStringList models() const { return m_models; }
    QVariantList providerOptions() const;
    QVariantList strokePoints() const;
    QString freezeUrl() const
    {
        return !m_freeze.isNull() ? QStringLiteral("image://glassask/freeze/%1").arg(m_freezeToken) : QString();
    }
    int freezeToken() const { return m_freezeToken; }

    QImage freezeImage() const { return m_freeze; }
    QImage previewImage() const { return m_preview; }

    void setSettingsVisible(bool visible);
    void setHelpVisible(bool visible);
    void setProvider(const QString &provider);
    void setModel(const QString &model);
    void setCustomBaseUrl(const QString &url);
    void setAuthMode(const QString &mode);

    Q_INVOKABLE void startCircle();
    Q_INVOKABLE void dismiss();
    Q_INVOKABLE void beginStroke(qreal x, qreal y);
    Q_INVOKABLE void addStrokePoint(qreal x, qreal y);
    Q_INVOKABLE void endStroke(qreal overlayWidth = 0, qreal overlayHeight = 0);
    Q_INVOKABLE void clearStroke();
    Q_INVOKABLE void submitAsk(const QString &prompt);
    Q_INVOKABLE void cancelStream();
    Q_INVOKABLE void saveApiKey(const QString &apiKey);
    Q_INVOKABLE void clearApiKey();
    Q_INVOKABLE void signInWithProvider();
    Q_INVOKABLE void refreshModels();
    Q_INVOKABLE void savePreferences();
    Q_INVOKABLE void copyAnswer();
    Q_INVOKABLE QString checkJson() const;
    Q_INVOKABLE void configureOverlayWindow(QObject *windowObject, bool exclusiveKeyboard = true);
    Q_INVOKABLE void setOverlayInputRegion(QObject *windowObject, bool clipToRect, qreal x = 0, qreal y = 0,
                                           qreal w = 0, qreal h = 0);
    Q_INVOKABLE void requestQuit();

signals:
    void overlayChanged();
    void settingsChanged();
    void helpChanged();
    void errorChanged();
    void answerChanged();
    void chatChanged();
    void modelsChanged();
    void strokeChanged();
    void selectionChanged();
    void capturingChanged();
    void quitRequested();

private:
    void setError(const QString &message);
    void reloadKeyStatus();
    void clearPreview();
    void finalizeSelection(qreal overlayWidth, qreal overlayHeight);
    void captureAndFinalize(qreal overlayWidth, qreal overlayHeight);
    bool applySmartClickSelection(qreal overlayWidth, qreal overlayHeight);
    void refineLassoSelection(qreal overlayWidth, qreal overlayHeight);
    QString credentialForRequests(QString *error = nullptr) const;

    AppSettings m_settings;
    QNetworkAccessManager m_nam;
    ProviderClient *m_client = nullptr;
    BridgeProcess *m_authBridge = nullptr;
    QImage m_freeze;
    QImage m_preview;
    QVector<QPointF> m_points;
    QString m_error;
    QString m_answer;
    QVariantList m_chat;
    QString m_accountLabel;
    QStringList m_models;
    bool m_overlayVisible = false;
    bool m_settingsVisible = false;
    bool m_helpVisible = false;
    bool m_streaming = false;
    bool m_keySet = false;
    bool m_signingIn = false;
    bool m_drawing = false;
    bool m_capturing = false;
    bool m_smartClick = false; // EXPERIMENT: click → object detect
    int m_freezeToken = 0;
    int m_previewToken = 0;
    qreal m_panelX = 0;
    qreal m_panelY = 0;
    qreal m_pendingOverlayWidth = 0;
    qreal m_pendingOverlayHeight = 0;
    QPointF m_clickOverlay;
};
