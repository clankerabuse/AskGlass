#pragma once

#include "settingsstore.h"

#include <QImage>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QRectF>
#include <QScreen>
#include <QStringList>
#include <QVariantList>
#include <QVector>

#include "detect.h"
#include "ocr.h"

class BridgeProcess;
class ImageSearch;
class ProviderClient;

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool overlayVisible READ overlayVisible NOTIFY overlayChanged)
    Q_PROPERTY(QScreen* overlayScreen READ overlayScreen NOTIFY overlayChanged)
    Q_PROPERTY(bool settingsVisible READ settingsVisible WRITE setSettingsVisible NOTIFY settingsChanged)
    Q_PROPERTY(bool streaming READ streaming NOTIFY answerChanged)
    Q_PROPERTY(bool keySet READ keySet NOTIFY settingsChanged)
    Q_PROPERTY(bool signingIn READ signingIn NOTIFY settingsChanged)
    Q_PROPERTY(bool supportsOAuth READ supportsOAuth NOTIFY settingsChanged)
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
    Q_PROPERTY(bool helpVisible READ helpVisible WRITE setHelpVisible NOTIFY helpChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(bool hasPreview READ hasPreview NOTIFY selectionChanged)
    Q_PROPERTY(bool drawing READ drawing NOTIFY dragChanged)
    Q_PROPERTY(bool capturing READ capturing NOTIFY capturingChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchingChanged)
    Q_PROPERTY(qreal panelX READ panelX NOTIFY selectionChanged)
    Q_PROPERTY(qreal panelY READ panelY NOTIFY selectionChanged)
    Q_PROPERTY(QString previewUrl READ previewUrl NOTIFY selectionChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString freezeUrl READ freezeUrl NOTIFY overlayChanged)
    Q_PROPERTY(int freezeToken READ freezeToken NOTIFY overlayChanged)

    Q_PROPERTY(int selectionMode READ selectionMode WRITE setSelectionMode NOTIFY selectionModeChanged)
    Q_PROPERTY(QVariantMap selectionRect READ selectionRect NOTIFY selectionChanged)
    Q_PROPERTY(QVariantMap marqueeRect READ marqueeRect NOTIFY dragChanged)
    Q_PROPERTY(QString selectionKind READ selectionKind NOTIFY selectionChanged)
    Q_PROPERTY(qreal selectionConfidence READ selectionConfidence NOTIFY selectionChanged)
    Q_PROPERTY(QVariantList alternatives READ alternatives NOTIFY selectionChanged)
    Q_PROPERTY(QVariantList wordBoxes READ wordBoxes NOTIFY wordBoxesChanged)
    Q_PROPERTY(QVariantList detectedWordBoxes READ detectedWordBoxes NOTIFY wordBoxesChanged)
    Q_PROPERTY(QVariantList highlightedWordBoxes READ highlightedWordBoxes NOTIFY wordBoxesChanged)
    Q_PROPERTY(QString highlightedText READ highlightedText NOTIFY highlightedTextChanged)
    Q_PROPERTY(bool hasHighlightedText READ hasHighlightedText NOTIFY highlightedTextChanged)
    Q_PROPERTY(bool ocrDetecting READ ocrDetecting NOTIFY ocrDetectingChanged)
    Q_PROPERTY(int candidateIndex READ candidateIndex WRITE setCandidateIndex NOTIFY candidateIndexChanged)
    Q_PROPERTY(int candidateCount READ candidateCount NOTIFY candidateIndexChanged)

public:
    enum SelectionMode {
        BoxMode = 0,
        HighlightMode = 1,
    };
    Q_ENUM(SelectionMode)

    explicit Backend(QObject *parent = nullptr);

    bool overlayVisible() const { return m_overlayVisible; }
    QScreen* overlayScreen() const { return m_overlayScreen.data(); }
    bool settingsVisible() const { return m_settingsVisible; }
    bool streaming() const { return m_streaming; }
    bool keySet() const { return m_keySet; }
    bool signingIn() const { return m_signingIn; }
    bool supportsOAuth() const { return m_settings.supportsOAuth(); }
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
    bool helpVisible() const { return m_helpVisible; }
    bool hasSelection() const { return m_selection.width() >= 4 && m_selection.height() >= 4; }
    bool hasPreview() const { return !m_preview.isNull(); }
    bool drawing() const { return m_drawing; }
    bool capturing() const { return m_capturing; }
    bool searching() const { return m_searching; }
    qreal panelX() const { return m_panelX; }
    qreal panelY() const { return m_panelY; }
    QString previewUrl() const
    {
        return hasPreview() ? QStringLiteral("image://askglass/preview/%1").arg(m_previewToken) : QString();
    }
    QString error() const { return m_error; }
    QString freezeUrl() const
    {
        return !m_freeze.isNull() ? QStringLiteral("image://askglass/freeze/%1").arg(m_freezeToken) : QString();
    }
    int freezeToken() const { return m_freezeToken; }

    QImage freezeImage() const { return m_freeze; }
    QImage previewImage() const { return m_preview; }

    int selectionMode() const { return m_selectionMode; }
    QVariantMap selectionRect() const;
    QVariantMap marqueeRect() const;
    QString selectionKind() const { return m_selectionKind; }
    qreal selectionConfidence() const { return m_selectionConfidence; }
    QVariantList alternatives() const { return m_alternatives; }
    QVariantList wordBoxes() const { return m_highlightedWordBoxes; }
    QVariantList detectedWordBoxes() const { return m_detectedWordBoxes; }
    QVariantList highlightedWordBoxes() const { return m_highlightedWordBoxes; }
    QString highlightedText() const { return m_highlightedText; }
    bool hasHighlightedText() const { return !m_highlightedText.isEmpty(); }
    bool ocrDetecting() const { return m_ocrDetecting; }
    int candidateIndex() const { return m_candidateIndex; }
    int candidateCount() const { return m_candidates.size(); }

    void setSettingsVisible(bool visible);
    void setHelpVisible(bool visible);
    void setProvider(const QString &provider);
    void setModel(const QString &model);
    void setCustomBaseUrl(const QString &url);
    void setAuthMode(const QString &mode);
    void setSelectionMode(int mode);
    void setCandidateIndex(int index);

    Q_INVOKABLE void startCircle();
    Q_INVOKABLE void dismiss();
    Q_INVOKABLE void beginSelection(qreal x, qreal y);
    Q_INVOKABLE void updateSelection(qreal x, qreal y);
    Q_INVOKABLE void endSelection(qreal overlayWidth = 0, qreal overlayHeight = 0);
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE void searchImage();
    Q_INVOKABLE void copyImage();
    Q_INVOKABLE void copyHighlightedText();
    Q_INVOKABLE void extractTextFromSelection();
    Q_INVOKABLE void submitAsk(const QString &prompt);
    Q_INVOKABLE void askHighlighted(const QString &prompt);
    Q_INVOKABLE void cancelStream();
    Q_INVOKABLE void saveApiKey(const QString &apiKey);
    Q_INVOKABLE void clearApiKey();
    Q_INVOKABLE void signInWithProvider();
    Q_INVOKABLE void refreshModels();
    Q_INVOKABLE void savePreferences();
    Q_INVOKABLE void copyAnswer();
    Q_INVOKABLE QString checkJson() const;
    Q_INVOKABLE void configureOverlayWindow(QObject *windowObject, bool exclusiveKeyboard = true,
                                            QScreen *screen = nullptr);
    Q_INVOKABLE void configureSettingsWindow(QObject *windowObject, QScreen *screen = nullptr);
    Q_INVOKABLE void setOverlayInputRegion(QObject *windowObject, bool clipToRect, qreal x = 0, qreal y = 0,
                                           qreal w = 0, qreal h = 0);
    Q_INVOKABLE void requestQuit();

    Q_INVOKABLE void cycleCandidate(int direction);
    Q_INVOKABLE void adjustSelection(qreal x, qreal y, qreal w, qreal h);
    Q_INVOKABLE void setOverlaySize(qreal w, qreal h);

signals:
    void overlayChanged();
    void settingsChanged();
    void helpChanged();
    void errorChanged();
    void answerChanged();
    void chatChanged();
    void modelsChanged();
    void dragChanged();
    void selectionChanged();
    void capturingChanged();
    void searchingChanged();
    void quitRequested();
    void selectionModeChanged();
    void wordBoxesChanged();
    void highlightedTextChanged();
    void ocrDetectingChanged();
    void candidateIndexChanged();

private:
    void setError(const QString &message);
    void reloadKeyStatus();
    QString credentialForRequests(QString *error = nullptr) const;
    void clearPreview();
    void finalizeSelection(qreal overlayWidth, qreal overlayHeight);
    void finalizeHighlightSelection(qreal overlayWidth, qreal overlayHeight);
    void runObjectDetection();
    void runOcr();
    void updateSelectionFromResult(const ObjectDetectResult &result);
    void updateDetectedWordBoxes();
    void updateHighlightedWordBoxes(const QVector<QRect> &imageBoxes);
    void resetCandidates();
    QVariantList boxesToOverlay(const QVector<QRect> &imageBoxes) const;
    QRect currentImageSelection() const;
    QRect imageRectFromOverlay(const QRectF &overlayRect, qreal overlayWidth, qreal overlayHeight) const;
    qreal overlayW() const;
    qreal overlayH() const;
    QRectF overlayRectFromImage(const QRect &imageRect, qreal overlayWidth, qreal overlayHeight) const;

    AppSettings m_settings;
    QNetworkAccessManager m_nam;
    ProviderClient *m_client = nullptr;
    BridgeProcess *m_authBridge = nullptr;
    ImageSearch *m_search = nullptr;
    QImage m_freeze;
    QImage m_preview;
    QRectF m_selection;
    QPointF m_dragStart;
    QPointF m_dragEnd;
    QString m_error;
    QString m_answer;
    QVariantList m_chat;
    QString m_accountLabel;
    QStringList m_models;
    bool m_overlayVisible = false;
    QPointer<QScreen> m_overlayScreen;
    bool m_settingsVisible = false;
    bool m_streaming = false;
    bool m_keySet = false;
    bool m_signingIn = false;
    bool m_helpVisible = false;
    bool m_drawing = false;
    bool m_capturing = false;
    bool m_searching = false;
    bool m_smartClick = false;
    int m_freezeToken = 0;
    int m_previewToken = 0;
    qreal m_panelX = 0;
    qreal m_panelY = 0;
    qreal m_pendingOverlayWidth = 0;
    qreal m_pendingOverlayHeight = 0;
    qreal m_overlayWidth = 0;
    qreal m_overlayHeight = 0;
    QPointF m_clickOverlay;
    int m_selectionMode = BoxMode;

    ObjectDetectResult m_lastDetectResult;
    OcrResult m_lastOcrResult;
    bool m_fullOcrReady = false;
    QString m_selectionKind;
    qreal m_selectionConfidence = 0.0;
    QVariantList m_candidates;       // index 0 = primary detection, 1..N = alternatives (overlay coords)
    QVariantList m_alternatives;     // broader alternatives only (kept for compatibility)
    QVariantList m_detectedWordBoxes;
    QVariantList m_highlightedWordBoxes;
    QString m_highlightedText;
    bool m_ocrDetecting = false;
    int m_candidateIndex = 0;
};
