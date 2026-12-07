#include "backend.h"

#include "capture.h"
#include "detect.h"
#include "imagesearch.h"
#include "lasso.h"
#include "ocr.h"
#include "session.h"

#include <LayerShellQt/Window>

#include <QClipboard>
#include <QCursor>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineF>
#include <QQuickWindow>
#include <QRegion>
#include <QScreen>
#include <QStandardPaths>
#include <QtConcurrent>

#include <algorithm>
#include <cmath>

Backend::Backend(QObject *parent) : QObject(parent)
{
    m_search = new ImageSearch(this);
    connect(m_search, &ImageSearch::launched, this, [this] {
        m_searching = false;
        emit searchingChanged();
        qInfo() << "askglass: opened Google Lens in the browser";
        // The glass is a layer-shell overlay, so it would otherwise stay on top
        // of the browser we just opened.
        dismiss();
    });
    connect(m_search, &ImageSearch::failed, this, [this](const QString &message) {
        m_searching = false;
        emit searchingChanged();
        qWarning() << "askglass: Google Lens search failed:" << message;
        setError(message);
    });
}

static QVariantMap rectToMap(const QRectF &rect)
{
    QVariantMap map;
    map.insert(QStringLiteral("x"), rect.x());
    map.insert(QStringLiteral("y"), rect.y());
    map.insert(QStringLiteral("width"), rect.width());
    map.insert(QStringLiteral("height"), rect.height());
    return map;
}

qreal Backend::overlayW() const
{
    if (m_overlayWidth > 0)
        return m_overlayWidth;
    if (m_pendingOverlayWidth > 0)
        return m_pendingOverlayWidth;
    return m_freeze.isNull() ? 1 : m_freeze.width();
}

qreal Backend::overlayH() const
{
    if (m_overlayHeight > 0)
        return m_overlayHeight;
    if (m_pendingOverlayHeight > 0)
        return m_pendingOverlayHeight;
    return m_freeze.isNull() ? 1 : m_freeze.height();
}

QVariantMap Backend::selectionRect() const
{
    QVariantMap map = rectToMap(m_selection);
    map.insert(QStringLiteral("valid"), m_selection.isValid() && m_selection.width() >= 4
                                              && m_selection.height() >= 4);
    return map;
}

QVariantMap Backend::marqueeRect() const
{
    return rectToMap(m_selection);
}

void Backend::setHelpVisible(bool visible)
{
    if (m_helpVisible == visible)
        return;
    m_helpVisible = visible;
    emit helpChanged();
}

void Backend::setSelectionMode(int mode)
{
    if (mode != BoxMode && mode != HighlightMode)
        return;
    if (m_selectionMode == mode)
        return;
    m_selectionMode = mode;
    emit selectionModeChanged();

    if (m_selectionMode == HighlightMode && !m_freeze.isNull() && !m_ocrDetecting && !m_fullOcrReady)
        runOcr();
}

void Backend::setCandidateIndex(int index)
{
    if (index < 0 || index >= m_candidates.size() || index == m_candidateIndex)
        return;
    m_candidateIndex = index;
    emit candidateIndexChanged();

    const QVariantMap m = m_candidates.at(index).toMap();
    const QRectF r(m.value("x").toReal(), m.value("y").toReal(),
                   m.value("width").toReal(), m.value("height").toReal());
    if (r.isValid() && r.width() >= 12 && r.height() >= 12) {
        m_selection = r;
        finalizeSelection(overlayW(), overlayH());
    }
}

void Backend::setOverlaySize(qreal w, qreal h)
{
    if (w <= 0 || h <= 0)
        return;
    m_overlayWidth = w;
    m_overlayHeight = h;
    m_pendingOverlayWidth = w;
    m_pendingOverlayHeight = h;
}

void Backend::setError(const QString &message)
{
    if (m_error == message)
        return;
    m_error = message;
    emit errorChanged();
}

void Backend::clearPreview()
{
    m_preview = QImage();
    m_selection = QRectF();
    m_panelX = 0;
    m_panelY = 0;
    m_selectionKind.clear();
    m_selectionConfidence = 0.0;
    resetCandidates();
    m_highlightedText.clear();
    m_detectedWordBoxes.clear();
    m_highlightedWordBoxes.clear();
    emit selectionChanged();
    emit highlightedTextChanged();
    emit wordBoxesChanged();
    emit candidateIndexChanged();
}

void Backend::startCircle()
{
    setError({});
    m_searching = false;
    emit searchingChanged();
    m_selection = QRectF();
    m_dragStart = QPointF();
    m_dragEnd = QPointF();
    m_drawing = false;
    m_capturing = false;
    m_smartClick = false;
    m_freeze = QImage();
    m_overlayScreen = nullptr;
    ++m_freezeToken;
    m_lastOcrResult = OcrResult();
    m_lastDetectResult = ObjectDetectResult();
    m_fullOcrReady = false;
    m_detectedWordBoxes.clear();
    m_highlightedWordBoxes.clear();
    clearPreview();

    const Desktop desktop = detectDesktop();
    if (desktop == Desktop::Unknown) {
        setError(tr("AskGlass supports Hyprland and KDE Plasma (Wayland)."));
        emit capturingChanged();
        emit overlayChanged();
        return;
    }

    // Qt screen/cursor APIs must be read here, on the GUI thread. Only plain
    // data crosses into the capture worker.
    CaptureTarget target;
    QScreen *cursorScreen = QGuiApplication::screenAt(QCursor::pos());
    if (!cursorScreen)
        cursorScreen = QGuiApplication::primaryScreen();
    if (cursorScreen) {
        target.screenName = cursorScreen->name();
        target.geometry = cursorScreen->geometry();
        target.devicePixelRatio = cursorScreen->devicePixelRatio();
    }
    target.cursorGlobal = QCursor::pos();
    const QPointer<QScreen> overlayScreen = cursorScreen;

    m_capturing = true;
    emit capturingChanged();
    emit overlayChanged();
    emit dragChanged();

    (void)QtConcurrent::run([this, desktop, target, overlayScreen] {
        const CaptureResult capture = desktop == Desktop::Kde ? captureKde(target)
                                                              : captureMonitorUnderCursor();
        QMetaObject::invokeMethod(this, [this, capture, overlayScreen] {
            if (!m_capturing)
                return;
            m_capturing = false;
            if (!capture.ok()) {
                setError(capture.error);
                emit capturingChanged();
                emit overlayChanged();
                return;
            }
            m_freeze = capture.image;
            m_overlayScreen = overlayScreen;
            ++m_freezeToken;
            m_overlayVisible = true;
            emit capturingChanged();
            emit overlayChanged();
        }, Qt::QueuedConnection);
    });
}

void Backend::dismiss()
{
    m_searching = false;
    emit searchingChanged();
    m_overlayVisible = false;
    m_overlayScreen = nullptr;
    m_freeze = QImage();
    m_selection = QRectF();
    m_dragStart = QPointF();
    m_dragEnd = QPointF();
    m_drawing = false;
    m_capturing = false;
    m_smartClick = false;
    m_lastOcrResult = OcrResult();
    m_lastDetectResult = ObjectDetectResult();
    m_fullOcrReady = false;
    clearPreview();
    setError({});
    if (m_helpVisible) {
        m_helpVisible = false;
        emit helpChanged();
    }
    emit capturingChanged();
    emit overlayChanged();
    emit dragChanged();
    emit selectionModeChanged();
}

void Backend::beginSelection(qreal x, qreal y)
{
    if (!m_overlayVisible || m_searching || m_capturing)
        return;
    m_dragStart = QPointF(x, y);
    m_dragEnd = m_dragStart;
    m_selection = QRectF();
    m_drawing = true;
    m_preview = QImage();
    m_highlightedText.clear();
    m_highlightedWordBoxes.clear();
    m_selectionKind.clear();
    m_selectionConfidence = 0.0;
    resetCandidates();
    m_smartClick = false;
    setError({});
    emit overlayChanged();
    emit dragChanged();
    emit selectionChanged();
    emit highlightedTextChanged();
    emit wordBoxesChanged();
    emit candidateIndexChanged();
}

void Backend::updateSelection(qreal x, qreal y)
{
    if (!m_drawing)
        return;
    m_dragEnd = QPointF(x, y);
    m_selection = selectionRectFromDrag(m_dragStart, m_dragEnd, QSizeF(overlayW(), overlayH()));
    emit dragChanged();
}

void Backend::endSelection(qreal overlayWidth, qreal overlayHeight)
{
    m_drawing = false;
    emit dragChanged();
    if (m_capturing)
        return;

    m_pendingOverlayWidth = overlayWidth;
    m_pendingOverlayHeight = overlayHeight;
    if (m_overlayWidth <= 0) {
        m_overlayWidth = overlayWidth;
        m_overlayHeight = overlayHeight;
    }
    m_selection = selectionRectFromDrag(m_dragStart, m_dragEnd, QSizeF(overlayW(), overlayH()));

    // A press without a meaningful drag keeps the classic click-to-snap path.
    const bool clickLike = QLineF(m_dragStart, m_dragEnd).length() < 6.0;
    m_smartClick = clickLike;
    if (clickLike)
        m_clickOverlay = m_dragStart;
    else if (m_selection.width() < 4 || m_selection.height() < 4) {
        clearPreview();
        return;
    }

    if (m_selectionMode == HighlightMode) {
        if (clickLike)
            return;
        finalizeHighlightSelection(overlayW(), overlayH());
        return;
    }

    if (clickLike) {
        m_capturing = true;
        emit capturingChanged();
        runObjectDetection();
        return;
    }

    // Drag selections crop exactly the box the user drew — no object snapping.
    m_selectionKind = QStringLiteral("Region");
    m_selectionConfidence = 1.0;
    finalizeSelection(overlayW(), overlayH());
}

QRect Backend::imageRectFromOverlay(const QRectF &overlayRect, qreal overlayWidth, qreal overlayHeight) const
{
    if (m_freeze.isNull())
        return overlayRect.toAlignedRect();
    const qreal ow = overlayWidth > 0 ? overlayWidth : overlayW();
    const qreal oh = overlayHeight > 0 ? overlayHeight : overlayH();
    const qreal sx = m_freeze.width() / std::max<qreal>(1.0, ow);
    const qreal sy = m_freeze.height() / std::max<qreal>(1.0, oh);
    return QRectF(overlayRect.x() * sx, overlayRect.y() * sy, overlayRect.width() * sx,
                  overlayRect.height() * sy)
        .toAlignedRect()
        .intersected(m_freeze.rect());
}

QRectF Backend::overlayRectFromImage(const QRect &imageRect, qreal overlayWidth, qreal overlayHeight) const
{
    if (m_freeze.isNull())
        return imageRect;
    const qreal ow = overlayWidth > 0 ? overlayWidth : overlayW();
    const qreal oh = overlayHeight > 0 ? overlayHeight : overlayH();
    const qreal sx = ow / std::max<qreal>(1.0, m_freeze.width());
    const qreal sy = oh / std::max<qreal>(1.0, m_freeze.height());
    return QRectF(imageRect.x() * sx, imageRect.y() * sy, imageRect.width() * sx, imageRect.height() * sy);
}

QRect Backend::currentImageSelection() const
{
    if (!m_selection.isValid())
        return {};
    return imageRectFromOverlay(m_selection, overlayW(), overlayH());
}

QVariantList Backend::boxesToOverlay(const QVector<QRect> &imageBoxes) const
{
    QVariantList list;
    list.reserve(imageBoxes.size());
    for (const QRect &r : imageBoxes) {
        const QRectF o = overlayRectFromImage(r, overlayW(), overlayH());
        QVariantMap m;
        m.insert(QStringLiteral("x"), o.x());
        m.insert(QStringLiteral("y"), o.y());
        m.insert(QStringLiteral("width"), o.width());
        m.insert(QStringLiteral("height"), o.height());
        list.append(m);
    }
    return list;
}

void Backend::updateDetectedWordBoxes()
{
    QVector<QRect> boxes;
    boxes.reserve(m_lastOcrResult.words.size());
    for (const OcrWord &w : m_lastOcrResult.words)
        boxes.append(w.box);
    m_detectedWordBoxes = boxesToOverlay(boxes);
}

void Backend::updateHighlightedWordBoxes(const QVector<QRect> &imageBoxes)
{
    m_highlightedWordBoxes = boxesToOverlay(imageBoxes);
}

void Backend::resetCandidates()
{
    m_candidates.clear();
    m_alternatives.clear();
    m_candidateIndex = 0;
}

void Backend::updateSelectionFromResult(const ObjectDetectResult &result)
{
    m_lastDetectResult = result;
    m_selectionKind = result.label;
    m_selectionConfidence = result.confidence;

    resetCandidates();
    const QRectF primary = overlayRectFromImage(result.bounds, overlayW(), overlayH());
    QVariantMap primaryMap;
    primaryMap.insert(QStringLiteral("x"), primary.x());
    primaryMap.insert(QStringLiteral("y"), primary.y());
    primaryMap.insert(QStringLiteral("width"), primary.width());
    primaryMap.insert(QStringLiteral("height"), primary.height());
    m_candidates.append(primaryMap);

    for (const QRect &a : result.alternatives) {
        const QRectF r = overlayRectFromImage(a, overlayW(), overlayH());
        QVariantMap m;
        m.insert(QStringLiteral("x"), r.x());
        m.insert(QStringLiteral("y"), r.y());
        m.insert(QStringLiteral("width"), r.width());
        m.insert(QStringLiteral("height"), r.height());
        m_candidates.append(m);
        m_alternatives.append(m);
    }
    emit candidateIndexChanged();
}

void Backend::runObjectDetection()
{
    const QPointF clickOverlay = m_clickOverlay;
    const QImage freeze = m_freeze;
    const qreal overlayWidth = overlayW();
    const qreal overlayHeight = overlayH();

    (void)QtConcurrent::run([this, clickOverlay, freeze, overlayWidth, overlayHeight] {
        const qreal sx = freeze.width() / std::max<qreal>(1.0, overlayWidth);
        const qreal sy = freeze.height() / std::max<qreal>(1.0, overlayHeight);
        const QPoint clickImage(qRound(clickOverlay.x() * sx), qRound(clickOverlay.y() * sy));
        ObjectDetectResult result = detectObjectAt(freeze, clickImage);

        if (!result.ok()) {
            const WindowPick pick = windowUnderCursor();
            if (pick.ok())
                applyWindowFallback(result, pick.rect);
        }

        QMetaObject::invokeMethod(this, [this, result, overlayWidth, overlayHeight] {
            if (!m_overlayVisible)
                return;

            m_capturing = false;
            emit capturingChanged();

            if (!result.ok() && result.error.isEmpty()) {
                setError(tr("Could not detect anything — try clicking an object or dragging a box."));
                clearPreview();
                return;
            }
            if (!result.ok()) {
                setError(result.error);
                clearPreview();
                return;
            }

            updateSelectionFromResult(result);
            m_candidateIndex = 0;
            emit candidateIndexChanged();

            m_selection = overlayRectFromImage(result.bounds, overlayWidth, overlayHeight);
            finalizeSelection(overlayWidth, overlayHeight);
        }, Qt::QueuedConnection);
    });
}

void Backend::cycleCandidate(int direction)
{
    if (m_candidates.isEmpty())
        return;
    int idx = m_candidateIndex + direction;
    idx = std::clamp(idx, 0, static_cast<int>(m_candidates.size()) - 1);
    setCandidateIndex(idx);
}

void Backend::adjustSelection(qreal x, qreal y, qreal w, qreal h)
{
    if (w < 8 || h < 8)
        return;
    m_selection = QRectF(x, y, w, h).normalized();
    finalizeSelection(overlayW(), overlayH());
}

void Backend::finalizeSelection(qreal overlayWidth, qreal overlayHeight)
{
    if (!m_selection.isValid() || m_selection.width() < 2 || m_selection.height() < 2
        || m_freeze.isNull()) {
        clearPreview();
        return;
    }

    const qreal ow = overlayWidth > 0 ? overlayWidth : overlayW();
    const qreal oh = overlayHeight > 0 ? overlayHeight : overlayH();

    m_selection = m_selection.normalized();
    const QRect imageRect = imageRectFromOverlay(m_selection, overlayWidth, overlayHeight);
    m_preview = Lasso::cropRect(m_freeze, imageRect);
    ++m_previewToken;

    const QRectF bounds = m_selection;
    constexpr qreal panelW = 360;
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

void Backend::clearSelection()
{
    m_selection = QRectF();
    m_dragStart = QPointF();
    m_dragEnd = QPointF();
    m_drawing = false;
    m_capturing = false;
    m_smartClick = false;
    m_preview = QImage();
    m_highlightedText.clear();
    m_highlightedWordBoxes.clear();
    m_selectionKind.clear();
    m_selectionConfidence = 0.0;
    resetCandidates();
    setError({});
    emit capturingChanged();
    emit overlayChanged();
    emit dragChanged();
    emit selectionChanged();
    emit highlightedTextChanged();
    emit wordBoxesChanged();
    emit candidateIndexChanged();
}

void Backend::runOcr()
{
    if (m_freeze.isNull() || m_ocrDetecting)
        return;
    m_ocrDetecting = true;
    m_fullOcrReady = false;
    emit ocrDetectingChanged();

    const QImage freeze = m_freeze;
    (void)QtConcurrent::run([this, freeze] {
        const OcrResult result = recognizeTextRegions(freeze);
        QMetaObject::invokeMethod(this, [this, result] {
            if (!m_overlayVisible)
                return;
            m_lastOcrResult = result;
            m_ocrDetecting = false;
            m_fullOcrReady = result.ok();
            if (result.ok())
                updateDetectedWordBoxes();
            else
                m_detectedWordBoxes.clear();
            emit ocrDetectingChanged();
            emit wordBoxesChanged();
        }, Qt::QueuedConnection);
    });
}

void Backend::finalizeHighlightSelection(qreal overlayWidth, qreal overlayHeight)
{
    if (m_freeze.isNull() || !m_selection.isValid())
        return;

    const QRect imageRect = imageRectFromOverlay(m_selection, overlayWidth, overlayHeight);
    if (imageRect.width() < 2 || imageRect.height() < 2)
        return;
    const QRectF overlayBounds = m_selection;
    const qreal ow = overlayWidth > 0 ? overlayWidth : overlayW();
    const qreal oh = overlayHeight > 0 ? overlayHeight : overlayH();

    auto applyResult = [this, overlayWidth, overlayHeight, overlayBounds, ow, oh](const OcrResult &ocr,
                                                                                  const QRect &selectionImageRect) {
        m_highlightedText = extractHighlightedTextInRect(ocr, selectionImageRect);

        QVector<QRect> boxes = matchedWordBoxesInRect(ocr, selectionImageRect);
        updateHighlightedWordBoxes(boxes);

        QRect unionBox;
        for (const QRect &r : boxes)
            unionBox = unionBox.isNull() ? r : unionBox.united(r);

        m_selection = unionBox.isNull() ? overlayBounds
                                        : overlayRectFromImage(unionBox, overlayWidth, overlayHeight);
        m_preview = Lasso::cropRect(m_freeze, imageRectFromOverlay(m_selection, overlayWidth, overlayHeight));
        ++m_previewToken;

        constexpr qreal panelW = 360;
        constexpr qreal panelH = 240;
        constexpr qreal gap = 16;
        const QRectF bounds = m_selection;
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
        m_selectionKind = QStringLiteral("Text");
        m_selectionConfidence = 0.9;

        emit selectionChanged();
        emit highlightedTextChanged();
        emit wordBoxesChanged();
        emit overlayChanged();
    };

    if (m_fullOcrReady) {
        applyResult(m_lastOcrResult, imageRect);
        return;
    }

    // ROI OCR fallback on the selected box.
    m_ocrDetecting = true;
    emit ocrDetectingChanged();
    const QImage freeze = m_freeze;
    QRect roi = imageRect;
    roi.adjust(-24, -24, 24, 24);
    roi = roi.intersected(freeze.rect());
    (void)QtConcurrent::run([this, freeze, roi, applyResult, imageRect]() mutable {
        const OcrResult result = recognizeTextRegions(freeze, roi);
        QMetaObject::invokeMethod(this, [this, result, applyResult, imageRect]() mutable {
            if (!m_overlayVisible)
                return;
            m_ocrDetecting = false;
            emit ocrDetectingChanged();
            if (result.ok())
                applyResult(result, imageRect);
            else {
                m_highlightedText.clear();
                m_highlightedWordBoxes.clear();
                setError(tr("No text was detected in the highlighted area."));
                emit highlightedTextChanged();
                emit wordBoxesChanged();
            }
        }, Qt::QueuedConnection);
    });
}

void Backend::extractTextFromSelection()
{
    if (m_freeze.isNull() || !m_selection.isValid())
        return;
    m_ocrDetecting = true;
    emit ocrDetectingChanged();

    const QImage freeze = m_freeze;
    const QRect roi = currentImageSelection();
    (void)QtConcurrent::run([this, freeze, roi] {
        const OcrResult result = recognizeTextRegions(freeze, roi);
        QMetaObject::invokeMethod(this, [this, result, roi] {
            if (!m_overlayVisible)
                return;
            m_ocrDetecting = false;
            emit ocrDetectingChanged();
            if (!result.ok()) {
                setError(tr("No text was found in the selection."));
                return;
            }

            m_highlightedText = result.fullText;
            QVector<QRect> boxes;
            boxes.reserve(result.words.size());
            for (const OcrWord &w : result.words)
                boxes.append(w.box);
            updateHighlightedWordBoxes(boxes);

            m_selectionKind = QStringLiteral("Text");
            m_selectionConfidence = 0.9;

            // Keep the existing selection rect/preview, just update the panel text.
            emit highlightedTextChanged();
            emit wordBoxesChanged();
            emit selectionChanged();
        }, Qt::QueuedConnection);
    });
}

void Backend::copyHighlightedText()
{
    if (m_highlightedText.isEmpty())
        return;
    if (QClipboard *clipboard = QGuiApplication::clipboard())
        clipboard->setText(m_highlightedText);
}

void Backend::copyImage()
{
    if (m_preview.isNull())
        return;
    if (QClipboard *clipboard = QGuiApplication::clipboard())
        clipboard->setImage(m_preview);
}

void Backend::searchImage()
{
    if (!m_overlayVisible || m_searching || m_capturing || m_preview.isNull())
        return;
    setError({});
    m_searching = true;
    emit searchingChanged();
    qInfo() << "askglass: searching selection" << m_preview.size();
    m_search->search(m_preview);
}

QString Backend::checkJson() const
{
    QJsonObject object;
    object.insert("ok", true);
    object.insert("grim", !QStandardPaths::findExecutable("grim").isEmpty());
    object.insert("hyprctl", !QStandardPaths::findExecutable("hyprctl").isEmpty());
    const Desktop desktop = detectDesktop();
    object.insert("desktop", desktop == Desktop::Hyprland ? QStringLiteral("hyprland")
                                  : desktop == Desktop::Kde    ? QStringLiteral("kde")
                                                               : QStringLiteral("unknown"));
    object.insert("spectacle", !QStandardPaths::findExecutable("spectacle").isEmpty());
    object.insert("tesseract", !QStandardPaths::findExecutable("tesseract").isEmpty());
    object.insert("tessdata", QFile::exists(QStringLiteral("/usr/share/tessdata/eng.traineddata")));
    object.insert("lens", true);
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

void Backend::configureOverlayWindow(QObject *windowObject, bool exclusiveKeyboard, QScreen *screen)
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
        layer->setScope(QStringLiteral("askglass"));
        layer->setExclusiveZone(-1);
        if (screen) {
            layer->setScreenConfiguration(LayerShellQt::Window::ScreenFromQWindow);
            layer->setScreen(screen);
        }
    }
}

void Backend::setOverlayInputRegion(QObject *windowObject, bool clipToRect, qreal x, qreal y, qreal w, qreal h)
{
    auto *quick = qobject_cast<QQuickWindow *>(windowObject);
    if (!quick)
        return;
    if (!clipToRect || w < 8 || h < 8) {
        quick->setMask(QRegion());
        return;
    }
    quick->setMask(QRegion(QRect(qRound(x), qRound(y), qRound(w), qRound(h))));
}

void Backend::requestQuit()
{
    dismiss();
    emit quitRequested();
}
