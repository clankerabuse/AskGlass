#include "backend.h"

#include "bridge.h"
#include "capture.h"
#include "detect.h" // EXPERIMENT object-detection — remove with detect.* to drop feature
#include "lasso.h"
#include "provider.h"
#include "secrets.h"

#include <LayerShellQt/Window>

#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineF>
#include <QQuickWindow>
#include <QRegion>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QtConcurrent>

#include <algorithm>
#include <cmath>

Backend::Backend(QObject *parent) : QObject(parent)
{
    m_settings = loadSettings();
    m_client = new ProviderClient(&m_nam, this);
    m_authBridge = new BridgeProcess(this);
    connect(m_authBridge, &BridgeProcess::ndjson, this, [this](const QJsonObject &object) {
        const QString type = object.value(QStringLiteral("type")).toString();
        if (type == QLatin1String("login_url")) {
            const QUrl url(object.value(QStringLiteral("url")).toString());
            if (url.isValid())
                QDesktopServices::openUrl(url);
            return;
        }
        if (type != QLatin1String("login_ok"))
            return;

        QString error;
        if (m_settings.provider == QLatin1String("cursor")) {
            const QString apiKey = object.value(QStringLiteral("apiKey")).toString();
            if (!Secrets::store(QStringLiteral("cursor"), apiKey, &error)) {
                setError(error);
            } else {
                m_accountLabel = object.value(QStringLiteral("email")).toString();
                m_settings.authMode = QStringLiteral("oauth");
                saveSettings(m_settings);
                setError({});
            }
        } else if (m_settings.provider == QLatin1String("openai")) {
            QJsonObject cred;
            cred.insert(QStringLiteral("accessToken"), object.value(QStringLiteral("accessToken")).toString());
            cred.insert(QStringLiteral("refreshToken"), object.value(QStringLiteral("refreshToken")).toString());
            cred.insert(QStringLiteral("expiresAt"), object.value(QStringLiteral("expiresAt")).toVariant().toLongLong());
            cred.insert(QStringLiteral("clientId"), object.value(QStringLiteral("clientId")).toString());
            cred.insert(QStringLiteral("email"), object.value(QStringLiteral("email")).toString());
            if (!Secrets::store(QStringLiteral("openai_oauth"),
                                QString::fromUtf8(QJsonDocument(cred).toJson(QJsonDocument::Compact)), &error)) {
                setError(error);
            } else {
                m_accountLabel = object.value(QStringLiteral("email")).toString();
                m_settings.authMode = QStringLiteral("oauth");
                saveSettings(m_settings);
                setError({});
            }
        }
        m_signingIn = false;
        reloadKeyStatus();
        refreshModels();
    });
    connect(m_authBridge, &BridgeProcess::failed, this, [this](const QString &message) {
        m_signingIn = false;
        setError(message);
        emit settingsChanged();
    });
    connect(m_authBridge, &BridgeProcess::finished, this, [this](int) {
        if (m_signingIn) {
            m_signingIn = false;
            emit settingsChanged();
        }
    });
    connect(m_client, &ProviderClient::modelsReady, this, [this](const QStringList &models) {
        m_models = models;
        if (!m_models.isEmpty() && !m_models.contains(m_settings.model)) {
            m_settings.model = m_models.first();
            saveSettings(m_settings);
        }
        emit modelsChanged();
        emit settingsChanged();
    });
    connect(m_client, &ProviderClient::chunk, this, [this](const QString &text) {
        m_answer += text;
        emit answerChanged();
        emit chatChanged();
    });
    connect(m_client, &ProviderClient::finished, this, [this] {
        m_streaming = false;
        if (!m_answer.isEmpty()) {
            m_chat.append(QVariantMap{{QStringLiteral("role"), QStringLiteral("assistant")},
                                      {QStringLiteral("text"), m_answer}});
            m_answer.clear();
        }
        emit answerChanged();
        emit chatChanged();
    });
    connect(m_client, &ProviderClient::failed, this, [this](const QString &message) {
        m_streaming = false;
        setError(message);
        emit answerChanged();
        emit chatChanged();
    });
    reloadKeyStatus();
}

QVariantList Backend::providerOptions() const
{
    QVariantList list;
    for (const auto &endpoint : knownProviders()) {
        list.append(QVariantMap{{"id", endpoint.id}, {"label", endpoint.label}});
    }
    return list;
}

QVariantList Backend::strokePoints() const
{
    QVariantList list;
    for (const QPointF &point : m_points)
        list.append(QVariantMap{{"x", point.x()}, {"y", point.y()}});
    return list;
}

void Backend::setSettingsVisible(bool visible)
{
    if (visible)
        setError({});
    if (m_settingsVisible == visible) {
        // Re-emit so QML can raise an already-open settings window.
        if (visible)
            emit settingsChanged();
        return;
    }
    m_settingsVisible = visible;
    emit settingsChanged();
}

void Backend::setHelpVisible(bool visible)
{
    if (m_helpVisible == visible)
        return;
    m_helpVisible = visible;
    emit helpChanged();
}

void Backend::setProvider(const QString &provider)
{
    if (!m_settings.knownProviders().contains(provider) || m_settings.provider == provider)
        return;
    m_settings.provider = provider;
    m_settings.model.clear();
    m_models.clear();
    reloadKeyStatus();
    saveSettings(m_settings);
    emit modelsChanged();
    emit settingsChanged();
}

void Backend::setModel(const QString &model)
{
    if (m_settings.model == model)
        return;
    m_settings.model = model;
    saveSettings(m_settings);
    emit settingsChanged();
}

void Backend::setCustomBaseUrl(const QString &url)
{
    if (m_settings.customBaseUrl == url)
        return;
    m_settings.customBaseUrl = url;
    saveSettings(m_settings);
    emit settingsChanged();
}

void Backend::setAuthMode(const QString &mode)
{
    if ((mode != QLatin1String("apikey") && mode != QLatin1String("oauth")) || m_settings.authMode == mode)
        return;
    m_settings.authMode = mode;
    saveSettings(m_settings);
    reloadKeyStatus();
    emit settingsChanged();
}

QString Backend::credentialForRequests(QString *error) const
{
    if (m_settings.provider == QLatin1String("openai") && m_settings.authMode == QLatin1String("oauth")) {
        const QString raw = Secrets::lookup(QStringLiteral("openai_oauth"), error);
        if (raw.isEmpty())
            return {};
        const QJsonObject cred = QJsonDocument::fromJson(raw.toUtf8()).object();
        return cred.value(QStringLiteral("accessToken")).toString();
    }
    return Secrets::lookup(m_settings.provider, error);
}

void Backend::setError(const QString &message)
{
    if (m_error == message)
        return;
    m_error = message;
    emit errorChanged();
}

void Backend::reloadKeyStatus()
{
    if (m_settings.provider == QLatin1String("openai") && m_settings.authMode == QLatin1String("oauth")) {
        m_keySet = Secrets::hasKey(QStringLiteral("openai_oauth"));
        if (m_keySet && m_accountLabel.isEmpty()) {
            const QJsonObject cred = QJsonDocument::fromJson(Secrets::lookup(QStringLiteral("openai_oauth")).toUtf8()).object();
            m_accountLabel = cred.value(QStringLiteral("email")).toString();
        }
    } else {
        m_keySet = Secrets::hasKey(m_settings.provider);
    }
    emit settingsChanged();
}

void Backend::clearPreview()
{
    m_preview = QImage();
    m_panelX = 0;
    m_panelY = 0;
    m_chat.clear();
    m_answer.clear();
    emit selectionChanged();
    emit answerChanged();
    emit chatChanged();
}

void Backend::startCircle()
{
    setError({});
    m_answer.clear();
    m_points.clear();
    m_drawing = false;
    m_capturing = false;
    m_streaming = false;
    m_client->cancel();
    m_freeze = QImage();
    ++m_freezeToken;
    clearPreview();

    // Live overlay first — screenshot only happens when the circle is finished.
    m_overlayVisible = true;
    emit capturingChanged();
    emit overlayChanged();
    emit answerChanged();
    emit strokeChanged();
}

void Backend::dismiss()
{
    m_client->cancel();
    m_streaming = false;
    m_overlayVisible = false;
    m_freeze = QImage();
    m_points.clear();
    m_drawing = false;
    m_capturing = false;
    m_answer.clear();
    clearPreview();
    setError({});
    // Tear down everything Esc can leave hanging (settings + circle).
    if (m_settingsVisible) {
        m_settingsVisible = false;
        emit settingsChanged();
    }
    if (m_helpVisible) {
        m_helpVisible = false;
        emit helpChanged();
    }
    emit capturingChanged();
    emit overlayChanged();
    emit strokeChanged();
    emit answerChanged();
}

void Backend::beginStroke(qreal x, qreal y)
{
    if (!m_overlayVisible || m_streaming || m_capturing)
        return;
    m_points.clear();
    m_points.append(QPointF(x, y));
    m_drawing = true;
    m_answer.clear();
    m_freeze = QImage();
    ++m_freezeToken;
    clearPreview();
    setError({});
    emit overlayChanged();
    emit strokeChanged();
    emit answerChanged();
}

void Backend::addStrokePoint(qreal x, qreal y)
{
    if (!m_drawing)
        return;
    const QPointF point(x, y);
    if (!m_points.isEmpty() && QLineF(m_points.last(), point).length() < 2.0)
        return;
    m_points.append(point);
    emit strokeChanged();
}

static void setRectPoints(QVector<QPointF> *points, const QRectF &rect)
{
    points->clear();
    points->append(rect.topLeft());
    points->append(rect.topRight());
    points->append(rect.bottomRight());
    points->append(rect.bottomLeft());
    points->append(rect.topLeft());
}

void Backend::finalizeSelection(qreal overlayWidth, qreal overlayHeight)
{
    if (m_points.size() < 3 || m_freeze.isNull()) {
        clearPreview();
        return;
    }

    const qreal ow = overlayWidth > 0 ? overlayWidth : m_freeze.width();
    const qreal oh = overlayHeight > 0 ? overlayHeight : m_freeze.height();

    // Force an axis-aligned rectangle — never keep irregular freehand / blob shapes.
    const QRectF overlayBounds = Lasso::bounds(m_points);
    setRectPoints(&m_points, overlayBounds);
    emit strokeChanged();

    QVector<QPointF> imagePoints = m_points;
    if (ow > 1 && oh > 1
        && (qAbs(ow - m_freeze.width()) > 1.0 || qAbs(oh - m_freeze.height()) > 1.0)) {
        const qreal sx = m_freeze.width() / ow;
        const qreal sy = m_freeze.height() / oh;
        for (QPointF &point : imagePoints) {
            point.setX(point.x() * sx);
            point.setY(point.y() * sy);
        }
    }

    m_preview = Lasso::cropMasked(m_freeze, imagePoints);
    ++m_previewToken;

    const QRectF bounds = overlayBounds;
    constexpr qreal panelW = 340;
    constexpr qreal panelH = 280;
    constexpr qreal gap = 16;

    qreal x = bounds.right() + gap;
    qreal y = bounds.center().y() - panelH / 2.0;
    if (x + panelW > ow)
        x = bounds.left() - panelW - gap;
    if (x < gap)
        x = gap;
    if (y < gap)
        y = gap;
    if (y + panelH > oh)
        y = oh - panelH - gap;

    m_panelX = x;
    m_panelY = y;
    emit selectionChanged();
    emit overlayChanged();
}

void Backend::captureAndFinalize(qreal overlayWidth, qreal overlayHeight)
{
    if (!m_overlayVisible || !m_capturing || (!m_smartClick && m_points.size() < 3)) {
        m_capturing = false;
        m_smartClick = false;
        emit capturingChanged();
        clearPreview();
        return;
    }

    m_pendingOverlayWidth = overlayWidth;
    m_pendingOverlayHeight = overlayHeight;

    // grim off the GUI thread so Esc / dismiss stay responsive.
    (void)QtConcurrent::run([this] {
        const CaptureResult capture = captureMonitorUnderCursor();
        QMetaObject::invokeMethod(this, [this, capture] {
            if (!m_overlayVisible || !m_capturing) {
                m_capturing = false;
                emit capturingChanged();
                return;
            }
            if (!capture.ok()) {
                m_capturing = false;
                m_points.clear();
                emit capturingChanged();
                emit strokeChanged();
                setError(capture.error);
                clearPreview();
                return;
            }
            m_freeze = capture.image;
            ++m_freezeToken;

            if (m_smartClick) {
                // Run detection on the GUI thread (needs OpenCV mats); keep it after grim returns.
                if (!applySmartClickSelection(m_pendingOverlayWidth, m_pendingOverlayHeight)) {
                    m_capturing = false;
                    m_smartClick = false;
                    m_points.clear();
                    emit capturingChanged();
                    emit strokeChanged();
                    clearPreview();
                    return;
                }
                m_smartClick = false;
            } else {
                // Rough freehand circle → snap to the image/object they were aiming at.
                refineLassoSelection(m_pendingOverlayWidth, m_pendingOverlayHeight);
            }

            m_capturing = false;
            emit capturingChanged();
            finalizeSelection(m_pendingOverlayWidth, m_pendingOverlayHeight);
            emit strokeChanged();
        }, Qt::QueuedConnection);
    });
}

static qreal strokePathLength(const QVector<QPointF> &points)
{
    qreal length = 0;
    for (int i = 1; i < points.size(); ++i)
        length += QLineF(points.at(i - 1), points.at(i)).length();
    return length;
}

bool Backend::applySmartClickSelection(qreal overlayWidth, qreal overlayHeight)
{
    if (m_freeze.isNull())
        return false;

    const qreal ow = overlayWidth > 0 ? overlayWidth : m_freeze.width();
    const qreal oh = overlayHeight > 0 ? overlayHeight : m_freeze.height();
    const qreal sx = m_freeze.width() / std::max<qreal>(1.0, ow);
    const qreal sy = m_freeze.height() / std::max<qreal>(1.0, oh);
    const QPoint clickImage(qRound(m_clickOverlay.x() * sx), qRound(m_clickOverlay.y() * sy));

    // 1) Detect under the click, always as a rectangle.
    const ObjectDetectResult detected = detectObjectAt(m_freeze, clickImage);
    if (detected.ok()) {
        const QRectF overlayRect(detected.bounds.x() / sx, detected.bounds.y() / sy,
                                 detected.bounds.width() / sx, detected.bounds.height() / sy);
        setRectPoints(&m_points, overlayRect);
        emit strokeChanged();
        setError({});
        return true;
    }

    // 2) Fallback: Hyprland window under the pointer.
    const WindowPick pick = windowUnderCursor();
    if (pick.ok()) {
        QRectF rect = pick.rect;
        rect.adjust(4, 4, -4, -4);
        if (rect.width() < 24 || rect.height() < 24)
            rect = pick.rect;
        setRectPoints(&m_points, rect);
        emit strokeChanged();
        setError({});
        return true;
    }

    setError(detected.error.isEmpty()
                 ? (pick.error.isEmpty() ? tr("Circle something, or click an image.") : pick.error)
                 : detected.error);
    return false;
}

void Backend::refineLassoSelection(qreal overlayWidth, qreal overlayHeight)
{
    if (m_freeze.isNull() || m_points.size() < 3)
        return;

    const qreal ow = overlayWidth > 0 ? overlayWidth : m_freeze.width();
    const qreal oh = overlayHeight > 0 ? overlayHeight : m_freeze.height();
    const qreal sx = m_freeze.width() / std::max<qreal>(1.0, ow);
    const qreal sy = m_freeze.height() / std::max<qreal>(1.0, oh);

    QVector<QPointF> imagePoints;
    imagePoints.reserve(m_points.size());
    for (const QPointF &p : m_points)
        imagePoints.append(QPointF(p.x() * sx, p.y() * sy));

    const ObjectDetectResult detected = detectFromLasso(m_freeze, imagePoints);
    if (detected.ok()) {
        const QRectF overlayRect(detected.bounds.x() / sx, detected.bounds.y() / sy,
                                 detected.bounds.width() / sx, detected.bounds.height() / sy);
        setRectPoints(&m_points, overlayRect);
    } else {
        // No confident snap — still expand the freehand path to its bounding rectangle.
        setRectPoints(&m_points, Lasso::bounds(m_points));
    }
    setError({});
    emit strokeChanged();
}

void Backend::endStroke(qreal overlayWidth, qreal overlayHeight)
{
    m_drawing = false;
    emit strokeChanged();
    if (m_capturing)
        return;

    const QRectF bounds = Lasso::bounds(m_points);
    const bool clickLike = m_points.size() < 3
                           || strokePathLength(m_points) < 28.0
                           || (bounds.width() < 12.0 && bounds.height() < 12.0);

    m_smartClick = false;
    if (clickLike) {
        m_smartClick = true;
        m_clickOverlay = m_points.isEmpty() ? QPointF() : m_points.first();
    } else if (m_points.size() < 3) {
        clearPreview();
        return;
    }

    // Hide tip/stroke for a frame so grim doesn't photograph our UI, then snap.
    m_capturing = true;
    m_pendingOverlayWidth = overlayWidth;
    m_pendingOverlayHeight = overlayHeight;
    emit capturingChanged();
    QTimer::singleShot(48, this, [this] {
        captureAndFinalize(m_pendingOverlayWidth, m_pendingOverlayHeight);
    });
}

void Backend::clearStroke()
{
    m_points.clear();
    m_drawing = false;
    m_capturing = false;
    m_freeze = QImage();
    ++m_freezeToken;
    clearPreview();
    setError({});
    emit capturingChanged();
    emit overlayChanged();
    emit strokeChanged();
}

void Backend::submitAsk(const QString &prompt)
{
    if (!m_overlayVisible || m_streaming || m_preview.isNull())
        return;
    const QString trimmed = prompt.trimmed();
    if (trimmed.isEmpty())
        return;
    setError({});
    m_answer.clear();

    QString keyError;
    const QString apiKey = credentialForRequests(&keyError);
    if (apiKey.isEmpty()) {
        setSettingsVisible(true);
        return;
    }

    const QByteArray png = Lasso::toPng(m_preview);
    if (png.isEmpty()) {
        setError(tr("Could not encode the circled region."));
        return;
    }

    m_chat.append(QVariantMap{{QStringLiteral("role"), QStringLiteral("user")},
                              {QStringLiteral("text"), trimmed}});
    m_streaming = true;
    emit answerChanged();
    emit chatChanged();
    const bool useResponses = m_settings.provider == QLatin1String("openai")
                              && m_settings.authMode == QLatin1String("oauth");
    m_client->streamAsk(m_settings.provider, apiKey, m_settings.customBaseUrl, m_settings.model, trimmed, png,
                        useResponses);
}

void Backend::cancelStream()
{
    m_client->cancel();
    m_streaming = false;
    if (!m_answer.isEmpty()) {
        m_chat.append(QVariantMap{{QStringLiteral("role"), QStringLiteral("assistant")},
                                  {QStringLiteral("text"), m_answer}});
        m_answer.clear();
    }
    emit answerChanged();
    emit chatChanged();
}

void Backend::saveApiKey(const QString &apiKey)
{
    QString error;
    if (apiKey.trimmed().isEmpty()) {
        setError(tr("Paste an API key first."));
        return;
    }
    if (!Secrets::store(m_settings.provider, apiKey.trimmed(), &error)) {
        setError(error);
        return;
    }
    m_settings.authMode = QStringLiteral("apikey");
    m_accountLabel.clear();
    saveSettings(m_settings);
    setError({});
    reloadKeyStatus();
}

void Backend::clearApiKey()
{
    QString error;
    Secrets::clear(m_settings.provider, &error);
    Secrets::clear(QStringLiteral("openai_oauth"), &error);
    m_accountLabel.clear();
    reloadKeyStatus();
}

void Backend::signInWithProvider()
{
    if (m_signingIn || m_authBridge->isRunning())
        return;
    if (!m_settings.supportsOAuth()) {
        setError(tr("This provider only supports API keys."));
        return;
    }
    setError({});
    m_signingIn = true;
    emit settingsChanged();
    if (m_settings.provider == QLatin1String("cursor")) {
        m_authBridge->start(QStringLiteral("cursor-bridge.mjs"), {QStringLiteral("login")});
    } else if (m_settings.provider == QLatin1String("openai")) {
        m_authBridge->start(QStringLiteral("openai-oauth.mjs"),
                            {QStringLiteral("login"), QUuid::createUuid().toString(QUuid::WithoutBraces)});
    }
}

void Backend::refreshModels()
{
    QString error;
    const QString apiKey = credentialForRequests(&error);
    if (apiKey.isEmpty()) {
        // Quietly skip — Settings already shows "Not connected".
        m_models.clear();
        emit modelsChanged();
        return;
    }
    m_client->listModels(m_settings.provider, apiKey, m_settings.customBaseUrl);
}

void Backend::savePreferences()
{
    QString error;
    if (!saveSettings(m_settings, &error))
        setError(error);
    else
        setError({});
}

void Backend::copyAnswer()
{
    QString text = m_answer;
    if (text.isEmpty()) {
        for (int i = m_chat.size() - 1; i >= 0; --i) {
            const QVariantMap row = m_chat.at(i).toMap();
            if (row.value(QStringLiteral("role")).toString() == QLatin1String("assistant")) {
                text = row.value(QStringLiteral("text")).toString();
                break;
            }
        }
    }
    if (text.isEmpty())
        return;
    if (QClipboard *clipboard = QGuiApplication::clipboard())
        clipboard->setText(text);
}

QString Backend::checkJson() const
{
    QJsonObject object;
    object.insert("ok", true);
    object.insert("grim", !QStandardPaths::findExecutable("grim").isEmpty());
    object.insert("hyprctl", !QStandardPaths::findExecutable("hyprctl").isEmpty());
    object.insert("provider", m_settings.provider);
    object.insert("model", m_settings.model);
    object.insert("keySet", Secrets::hasKey(m_settings.provider));
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

void Backend::configureOverlayWindow(QObject *windowObject, bool exclusiveKeyboard)
{
    auto *quick = qobject_cast<QQuickWindow *>(windowObject);
    if (!quick)
        return;
    if (auto *layer = LayerShellQt::Window::get(quick)) {
        layer->setLayer(LayerShellQt::Window::LayerOverlay);
        layer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop
                                                        | LayerShellQt::Window::AnchorBottom
                                                        | LayerShellQt::Window::AnchorLeft
                                                        | LayerShellQt::Window::AnchorRight));
        layer->setKeyboardInteractivity(exclusiveKeyboard
                                            ? LayerShellQt::Window::KeyboardInteractivityExclusive
                                            : LayerShellQt::Window::KeyboardInteractivityOnDemand);
        layer->setScope(QStringLiteral("glassask"));
        layer->setExclusiveZone(-1);
    }
}

void Backend::setOverlayInputRegion(QObject *windowObject, bool clipToRect, qreal x, qreal y, qreal w, qreal h)
{
    auto *quick = qobject_cast<QQuickWindow *>(windowObject);
    if (!quick)
        return;
    if (!clipToRect || w < 8 || h < 8) {
        quick->setMask(QRegion()); // full-surface input (drawing mode)
        return;
    }
    // After selection: only the chat panel receives clicks; desktop is usable elsewhere.
    quick->setMask(QRegion(QRect(qRound(x), qRound(y), qRound(w), qRound(h))));
}

void Backend::requestQuit()
{
    dismiss();
    emit quitRequested();
}
