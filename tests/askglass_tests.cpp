#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontMetrics>
#include <QImage>
#include <QPainter>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTimer>
#include <QWindow>
#include <QtTest>

#include "backend.h"
#include "detect.h"
#include "imagesearch.h"
#include "lasso.h"
#include "ocr.h"
#include "session.h"
#include "theme.h"
#include "translator.h"

namespace {

// Mirrors SettingsWindow.qml's onClosing: refuse the close event so the window
// hides instead of being destroyed.
class RefusingWindow : public QWindow {
public:
    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::Close) {
            event->ignore();
            return true;
        }
        return QWindow::event(event);
    }
};

// 800x600 desktop with a window-like frame (light border, speckled content)
// and a small block of text-like noise inside it — the kind of small selection
// users circle, and the one that used to snap to the whole window.
QImage textBlockImage(QRect *blockRect = nullptr)
{
    QImage image(800, 600, QImage::Format_RGB32);
    image.fill(QColor(28, 30, 34));
    const QRect window(80, 60, 640, 480);
    QRandomGenerator rng(7);
    for (int y = window.top(); y <= window.bottom(); ++y) {
        for (int x = window.left(); x <= window.right(); ++x) {
            const bool border = x <= window.left() + 1 || x >= window.right() - 1
                                    || y <= window.top() + 1 || y >= window.bottom() - 1;
            if (border)
                image.setPixelColor(x, y, QColor(160, 164, 172));
            else if (rng.bounded(100) < 8)
                image.setPixelColor(x, y, QColor(96, 100, 110));
        }
    }
    const QRect block(300, 220, 240, 26);
    QRandomGenerator rngText(42);
    for (int y = block.top(); y <= block.bottom(); ++y) {
        for (int x = block.left(); x <= block.right(); ++x) {
            if (rngText.bounded(100) < 35)
                image.setPixelColor(x, y, QColor(200, 204, 212));
        }
    }
    if (blockRect)
        *blockRect = block;
    return image;
}

// 800x600 dark background with a distinct 300x200 "photo" (bright gradient
// interior, like a real thumbnail/card) at (250,200).
QImage photoImage(QRect *photoRect = nullptr)
{
    QImage image(800, 600, QImage::Format_RGB32);
    image.fill(QColor(12, 12, 14));
    const QRect photo(250, 200, 300, 200);
    for (int y = photo.top(); y <= photo.bottom(); ++y) {
        for (int x = photo.left(); x <= photo.right(); ++x) {
            const int t = ((x - photo.left()) * 255) / (photo.width() - 1);
            image.setPixelColor(x, y, QColor(100 + t / 2, 120 + t / 2, 150 + t / 3));
        }
    }
    if (photoRect)
        *photoRect = photo;
    return image;
}

// A hand-drawn-feeling closed loop `slack` px outside `rect`, with
// deterministic jitter so the detectors see a rough lasso, not a perfect box.
QVector<QPointF> roughLassoAround(const QRect &rect, qreal slack = 14.0)
{
    QRandomGenerator rng(0x5a5a);
    const qreal left = rect.left() - slack;
    const qreal right = rect.right() + 1.0 + slack;
    const qreal top = rect.top() - slack;
    const qreal bottom = rect.bottom() + 1.0 + slack;
    const int steps = 8;
    const auto jitter = [&rng] { return qreal(rng.bounded(7)) - 3.0; };
    QVector<QPointF> points;
    for (int i = 0; i <= steps; ++i)
        points.append(QPointF(left + (right - left) * i / steps, top + jitter()));
    for (int i = 1; i <= steps; ++i)
        points.append(QPointF(right + jitter(), top + (bottom - top) * i / steps));
    for (int i = 1; i <= steps; ++i)
        points.append(QPointF(right - (right - left) * i / steps, bottom + jitter()));
    for (int i = 1; i < steps; ++i)
        points.append(QPointF(left + jitter(), bottom - (bottom - top) * i / steps));
    return points;
}

QRectF lassoBoundingBox(const QVector<QPointF> &points)
{
    QRectF box(points.first(), points.first());
    for (const QPointF &p : points)
        box = box.united(QRectF(p, p));
    return box;
}

void assertNear(const QRect &bounds, const QRect &target)
{
    QVERIFY(qAbs(bounds.x() - target.x()) <= 20);
    QVERIFY(qAbs(bounds.y() - target.y()) <= 20);
    QVERIFY(qAbs(bounds.width() - target.width()) <= 20);
    QVERIFY(qAbs(bounds.height() - target.height()) <= 20);
}

} // namespace

class AskGlassTests : public QObject {
    Q_OBJECT

private slots:
    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void themeFollowsHyprlandRounding()
    {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        auto write = [](const QString &path, const QByteArray &data) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
        };
        QVERIFY(write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(write(response, "{\"int\":0}"));

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        QVERIFY(write(response, "{\"int\":6}"));
        QTRY_COMPARE(theme.radius(), 6);
    }

    void themeReadsKdeAccent()
    {
        QTemporaryDir dir;
        QFile kdeglobals(dir.filePath("kdeglobals"));
        QVERIFY(kdeglobals.open(QIODevice::WriteOnly));
        kdeglobals.write("[General]\nAccentColor=#112233\n");
        kdeglobals.close();

        QCOMPARE(Theme::readKdeAccent(kdeglobals.fileName()), QString("#112233"));
    }

    void themeReadsKdeColorScheme()
    {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("color-schemes"));
        QFile scheme(dir.filePath("color-schemes/Test.colors"));
        QVERIFY(scheme.open(QIODevice::WriteOnly));
        scheme.write("[Colors:Selection]\nBackgroundNormal=61,174,233\n");
        scheme.close();

        QFile kdeglobals(dir.filePath("kdeglobals"));
        QVERIFY(kdeglobals.open(QIODevice::WriteOnly));
        kdeglobals.write("[General]\nColorScheme=Test\n");
        kdeglobals.close();

        QCOMPARE(Theme::readKdeAccent(kdeglobals.fileName(), {dir.filePath("color-schemes")}),
                 QString("#3daee9"));
    }

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void boxCropUsesExactRectangle()
    {
        QImage source(100, 100, QImage::Format_RGB32);
        source.fill(Qt::red);
        const QImage cropped = Lasso::cropRect(source, QRect(20, 20, 40, 40));
        QVERIFY(!cropped.isNull());
        QCOMPARE(cropped.width(), 40);
        QCOMPARE(cropped.height(), 40);
        const QByteArray png = Lasso::toPng(cropped);
        QVERIFY(!png.isEmpty());
        QVERIFY(png.startsWith("\x89PNG"));
    }

    void boxCropWithoutRectReturnsFullImage()
    {
        QImage source(40, 30, QImage::Format_RGB32);
        source.fill(Qt::blue);
        const QImage cropped = Lasso::cropRect(source, {});
        QCOMPARE(cropped.width(), 40);
        QCOMPARE(cropped.height(), 30);
    }

    void boxCropClampsToImage()
    {
        QImage source(60, 50, QImage::Format_RGB32);
        source.fill(Qt::green);
        const QImage cropped = Lasso::cropRect(source, QRect(-10, -10, 40, 40));
        QCOMPARE(cropped.width(), 30);
        QCOMPARE(cropped.height(), 30);
    }

    void lensPageSubmitsPngToLens()
    {
        const QByteArray png("\x89PNG\r\n\x1a\nfake", 12);
        const QByteArray page = ImageSearch::pageHtml(png);
        QVERIFY(page.contains("https://lens.google.com/v3/upload"));
        QVERIFY(page.contains("name=\"encoded_image\""));
        QVERIFY(page.contains("multipart/form-data"));
        QVERIFY(page.contains(png.toBase64()));
    }

    void lensPreparedImageDownscalesLargeScreenshots()
    {
        QImage image(4000, 2000, QImage::Format_RGB32);
        image.fill(Qt::blue);
        const QImage prepared = ImageSearch::preparedImage(image, 1000);
        QCOMPARE(prepared.width(), 1000);
        QCOMPARE(prepared.height(), 500);
    }

    void lensPreparedImageKeepsSmallSelections()
    {
        QImage image(320, 240, QImage::Format_RGB32);
        image.fill(Qt::green);
        QCOMPARE(ImageSearch::preparedImage(image, 1000).size(), image.size());
    }

    void selectionRectNormalizesReverseDrag()
    {
        const QRectF rect = selectionRectFromDrag(QPointF(80, 70), QPointF(20, 10), QSizeF(100, 100));
        QCOMPARE(rect, QRectF(QPointF(20, 10), QPointF(80, 70)));
    }

    void selectionRectClampsToOverlay()
    {
        const QRectF rect = selectionRectFromDrag(QPointF(-10, 120), QPointF(50, 30), QSizeF(100, 100));
        QCOMPARE(rect, QRectF(QPointF(0, 30), QPointF(50, 100)));
    }

    void lassoMustNotSnapToWholeWindow()
    {
        QRect block;
        const QImage image = textBlockImage(&block);
        const QVector<QPointF> lasso = roughLassoAround(block);
        const qreal lassoArea = lassoBoundingBox(lasso).width() * lassoBoundingBox(lasso).height();

        const ObjectDetectResult result = detectFromLasso(image, lasso);
        const qreal snappedArea = result.bounds.width() * result.bounds.height();
        // The regression: this used to snap to 92% of the screen. Either the
        // detection finds nothing (caller keeps the raw lasso) or it snaps to
        // something near the circled block — never something wildly larger.
        QVERIFY2(!result.ok() || snappedArea <= 4.0 * lassoArea,
                 qPrintable(QStringLiteral("snapped to %1x%2")
                                .arg(result.bounds.width())
                                .arg(result.bounds.height())));
    }

    void lassoSnapsToPhotoRect()
    {
        QRect photo;
        const QImage image = photoImage(&photo);
        const QVector<QPointF> lasso = roughLassoAround(photo);

        const ObjectDetectResult result = detectFromLasso(image, lasso);
        QVERIFY2(result.ok(), qPrintable(result.error));
        assertNear(result.bounds, photo);
    }

    void clickSnapsToPhotoRect()
    {
        QRect photo;
        const QImage image = photoImage(&photo);

        const ObjectDetectResult result = detectObjectAt(image, photo.center());
        QVERIFY2(result.ok(), qPrintable(result.error));
        assertNear(result.bounds, photo);
    }

    void emptyLassoIsRejected()
    {
        QImage image(120, 90, QImage::Format_RGB32);
        image.fill(Qt::darkGray);
        const ObjectDetectResult result = detectFromLasso(image, {});
        QVERIFY(!result.ok());
    }

    void freehandFallbackKeepsRawLasso()
    {
        // A flat background has nothing to snap to: detectFromLasso fails with
        // "Could not refine the circle." — the message users kept seeing.
        QImage image(400, 300, QImage::Format_RGB32);
        image.fill(QColor(28, 30, 34));
        const QVector<QPointF> lasso = roughLassoAround(QRect(60, 50, 160, 120));
        ObjectDetectResult result = detectFromLasso(image, lasso);
        QVERIFY2(!result.ok(), "scenario requires a failed snap");
        QCOMPARE(result.error, QStringLiteral("Could not refine the circle."));

        // The caller keeps the raw lasso: the fallback must clear the stale
        // error (ok() demands an empty error), not surface it to the user.
        applyFreehandFallback(result, lasso);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QVERIFY(result.error.isEmpty());
        QCOMPARE(result.kind, DetectKind::Freehand);
        QCOMPARE(result.bounds, Lasso::bounds(lasso).toRect());
    }

    void freehandFallbackKeepsErrorForTinyLasso()
    {
        QImage image(300, 200, QImage::Format_RGB32);
        image.fill(QColor(28, 30, 34));
        const QVector<QPointF> lasso = roughLassoAround(QRect(4, 4, 4, 4), 0.0);
        ObjectDetectResult result = detectFromLasso(image, lasso);
        QVERIFY(!result.ok());
        applyFreehandFallback(result, lasso);
        // Unusable fallback (bounds < 12px): the original reason is kept.
        QVERIFY(!result.ok());
        QVERIFY2(!result.error.isEmpty(),
                 "unusable fallback must keep the original error message");
    }

    void windowFallbackClearsStaleError()
    {
        ObjectDetectResult result;
        result.error = QStringLiteral(
            "No image or object found under the click — try circling instead.");
        applyWindowFallback(result, QRectF(80, 60, 640, 480));
        QVERIFY2(result.ok(), qPrintable(result.error));
        QVERIFY(result.error.isEmpty());
        QCOMPARE(result.kind, DetectKind::UiRegion);
        QCOMPARE(result.bounds, QRect(84, 64, 632, 472));
    }

    void windowFallbackKeepsErrorForTinyWindow()
    {
        ObjectDetectResult result;
        result.error = QStringLiteral(
            "No image or object found under the click — try circling instead.");
        // 10x10 is below the 12px usability floor, so the error must survive.
        applyWindowFallback(result, QRectF(0, 0, 10, 10));
        QVERIFY(!result.ok());
        QVERIFY2(!result.error.isEmpty(),
                 "unusable window fallback must keep the original error");
    }

    // Why the daemon quits with QCoreApplication::exit() rather than quit():
    // quit() asks every top-level window to close and is cancelled when one
    // refuses. The settings window always refuses (it hides instead), so a tray
    // Quit used to leave the process running.
    void quitIsCancelledByWindowThatRefusesToClose()
    {
        RefusingWindow window;
        window.show();
        QVERIFY(!window.close()); // the veto, as SettingsWindow.qml does it
        window.hide();

        bool loopSurvivedQuitRequest = false;
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        QTimer::singleShot(200, qApp, [&loopSurvivedQuitRequest] {
            loopSurvivedQuitRequest = true;
            QCoreApplication::exit(0); // escape hatch so the test itself ends
        });
        QCOMPARE(QCoreApplication::exec(), 0);
        QVERIFY(loopSurvivedQuitRequest); // quit() was dropped by the vetoing window
    }

    void exitEndsLoopEvenWhenWindowRefusesToClose()
    {
        RefusingWindow window;
        window.show();
        QVERIFY(!window.close());
        window.hide();

        bool timedOut = false;
        QTimer::singleShot(0, qApp, [] { QCoreApplication::exit(0); });
        QTimer::singleShot(2000, qApp, [&timedOut] {
            timedOut = true;
            QCoreApplication::exit(1);
        });
        QCOMPARE(QCoreApplication::exec(), 0);
        QVERIFY(!timedOut);
    }
    // ---- Object detection ----

    void detectPhotoCardTight()
    {
        QImage image(1000, 700, QImage::Format_RGB32);
        image.fill(QColor(30, 32, 36));
        QPainter p(&image);
        // Outer window / panel
        p.fillRect(50, 50, 900, 600, QColor(45, 47, 52));
        p.fillRect(50, 50, 900, 44, QColor(60, 62, 68)); // toolbar
        // Inner photo card with gradient
        QLinearGradient grad(200, 200, 440, 380);
        grad.setColorAt(0, QColor(120, 140, 200));
        grad.setColorAt(1, QColor(80, 100, 160));
        p.fillRect(200, 200, 240, 180, grad);
        p.setPen(QPen(QColor(180, 180, 190), 3));
        p.drawRect(200, 200, 240, 180);
        p.end();

        const ObjectDetectResult r = detectObjectAt(image, QPoint(320, 290));
        QVERIFY(r.ok());
        const QRect expected(200, 200, 240, 180);
        const double iou = rectOverlap(r.bounds, expected);
        QVERIFY2(iou >= 0.80, qPrintable(QString("IoU %1").arg(iou)));
        QVERIFY(r.bounds.width() < image.width() * 0.5);
        QVERIFY(r.bounds.height() < image.height() * 0.5);
    }

    void detectNestedPrefersInner()
    {
        QImage image(900, 700, QImage::Format_RGB32);
        image.fill(QColor(20, 22, 26));
        QPainter p(&image);
        p.fillRect(120, 120, 560, 440, QColor(55, 57, 63));
        p.setPen(QPen(QColor(130, 130, 140), 3));
        p.drawRect(120, 120, 560, 440);
        QLinearGradient grad(250, 250, 470, 410);
        grad.setColorAt(0, QColor(160, 120, 120));
        grad.setColorAt(1, QColor(110, 80, 80));
        p.fillRect(250, 250, 220, 160, grad);
        p.setPen(QPen(QColor(200, 180, 180), 3));
        p.drawRect(250, 250, 220, 160);
        p.end();

        const ObjectDetectResult r = detectObjectAt(image, QPoint(360, 330));
        QVERIFY(r.ok());
        const QRect inner(250, 250, 220, 160);
        const double iou = rectOverlap(r.bounds, inner);
        QVERIFY2(iou >= 0.80, qPrintable(QString("inner IoU %1").arg(iou)));

        bool hasOuter = false;
        for (const QRect &a : r.alternatives) {
            const QRect outer(120, 120, 560, 440);
            if (rectOverlap(a, outer) >= 0.75)
                hasOuter = true;
        }
        QVERIFY(hasOuter);
    }

    void detectIconOnSolidBackground()
    {
        QImage image(400, 300, QImage::Format_RGB32);
        image.fill(QColor(44, 190, 120));
        QPainter p(&image);
        p.setBrush(QColor(255, 214, 10));
        p.setPen(Qt::NoPen);
        p.drawEllipse(150, 100, 90, 90);
        p.end();

        const ObjectDetectResult r = detectObjectAt(image, QPoint(195, 145));
        QVERIFY(r.ok());
        const QRect expected(150, 100, 90, 90);
        const double iou = rectOverlap(r.bounds, expected);
        QVERIFY2(iou >= 0.70, qPrintable(QString("IoU %1").arg(iou)));
    }

    void detectTextBlockTight()
    {
        QImage image(800, 600, QImage::Format_RGB32);
        image.fill(Qt::white);
        QPainter p(&image);
        QFont font("monospace", 22);
        p.setFont(font);
        p.setPen(Qt::black);
        const QStringList lines{"This is a paragraph of text.",
                                "It has multiple lines inside.",
                                "Detection should stop here."};
        int y = 140;
        QRect paragraph;
        for (const QString &line : lines) {
            p.drawText(100, y, line);
            const QRect br = QFontMetrics(font).boundingRect(line);
            paragraph |= QRect(100 + br.x(), y + br.y(), br.width(), br.height());
            y += 40;
        }
        p.end();

        const ObjectDetectResult r = detectObjectAt(image, QPoint(180, 150));
        QVERIFY(r.ok());
        QCOMPARE(r.kind, DetectKind::TextBlock);
        const double iou = rectOverlap(r.bounds, paragraph);
        QVERIFY2(iou >= 0.55, qPrintable(QString("text IoU %1 detected=%2 expected=%3")
                                              .arg(iou)
                                              .arg(r.bounds.x())
                                              .arg(paragraph.x())));
        QVERIFY(r.bounds.width() < image.width() * 0.85);
        QVERIFY(r.bounds.height() < image.height() * 0.6);
    }

    void lassoScalePreservation()
    {
        QImage image(1000, 700, QImage::Format_RGB32);
        image.fill(QColor(230, 230, 235));
        QPainter p(&image);
        p.fillRect(50, 50, 800, 600, QColor(210, 210, 215));
        p.end();

        const QVector<QPointF> lasso{QPointF(300, 300), QPointF(420, 300), QPointF(420, 400),
                                     QPointF(300, 400), QPointF(300, 300)};
        const ObjectDetectResult r = detectFromLasso(image, lasso);
        // Must not snap outward to the 800x600 window.
        if (r.ok()) {
            QVERIFY(r.bounds.width() < 600);
            QVERIFY(r.bounds.height() < 500);
        }
    }

    void lassoLooseAroundCard()
    {
        QImage image(800, 600, QImage::Format_RGB32);
        image.fill(QColor(30, 32, 36));
        QPainter p(&image);
        QLinearGradient grad(200, 150, 420, 310);
        grad.setColorAt(0, QColor(140, 120, 170));
        grad.setColorAt(1, QColor(90, 80, 120));
        p.fillRect(200, 150, 220, 160, grad);
        p.setPen(QPen(QColor(200, 200, 210), 3));
        p.drawRect(200, 150, 220, 160);
        p.end();

        // Loose lasso ~20% larger than the card.
        const QVector<QPointF> lasso{QPointF(180, 130), QPointF(450, 130), QPointF(450, 340),
                                     QPointF(180, 340), QPointF(180, 130)};
        const ObjectDetectResult r = detectFromLasso(image, lasso);
        QVERIFY(r.ok());
        const QRect expected(200, 150, 220, 160);
        const double iou = rectOverlap(r.bounds, expected);
        QVERIFY2(iou >= 0.75, qPrintable(QString("IoU %1").arg(iou)));
    }

    void emptyBackgroundClick()
    {
        QImage image(600, 400, QImage::Format_RGB32);
        image.fill(QColor(200, 200, 205));
        const ObjectDetectResult r = detectObjectAt(image, QPoint(300, 200));
        QVERIFY(!r.ok());
    }

    // ---- OCR & highlighter ----

    void ocrLightMode()
    {
        QImage image = renderTextPage({"Hello AskGlass World", "Second line here"}, Qt::white, Qt::black);
        const OcrResult r = recognizeTextRegions(image);
        QVERIFY(r.ok());
        QVERIFY(r.words.size() >= 4);
        QVERIFY(r.lines.size() >= 2);
        QVERIFY(r.fullText.contains("AskGlass", Qt::CaseInsensitive));
        for (const OcrWord &w : r.words)
            QVERIFY(w.box.isValid());
    }

    void ocrDarkMode()
    {
        QImage image = renderTextPage({"Hello AskGlass World", "Second line here"}, QColor("#141418"),
                                      QColor("#E8E8ED"));
        const OcrResult r = recognizeTextRegions(image);
        QVERIFY(r.ok());
        QVERIFY(r.fullText.contains("AskGlass", Qt::CaseInsensitive));
    }

    void ocrHighlighterStroke()
    {
        const QString line1 = "Hello AskGlass World";
        const QString line2 = "Second line here";
        QImage image = renderTextPage({line1, line2}, Qt::white, Qt::black);
        const OcrResult r = recognizeTextRegions(image);
        QVERIFY(r.ok());

        const QPointF start = wordCenter(image, line1, "AskGlass");
        const QPointF end = wordCenter(image, line1, "World");
        QVERIFY(!start.isNull());
        QVERIFY(!end.isNull());
        const QVector<QPointF> stroke{start, end};

        const QString text = extractHighlightedText(r, stroke, 14.0);
        QCOMPARE(text, QString("AskGlass World"));
        const QVector<QRect> boxes = matchedWordBoxes(r, stroke, 14.0);
        QCOMPARE(boxes.size(), 2);
    }

    void ocrBoxHighlighterSelection()
    {
        const QString line1 = "Hello AskGlass World";
        const QString line2 = "Second line here";
        QImage image = renderTextPage({line1, line2}, Qt::white, Qt::black);
        const OcrResult r = recognizeTextRegions(image);
        QVERIFY(r.ok());

        QRect selection;
        for (const OcrWord &word : r.words) {
            if (word.text == "AskGlass" || word.text == "World")
                selection = selection.isNull() ? word.box : selection.united(word.box);
        }
        QVERIFY(!selection.isNull());

        const QString text = extractHighlightedTextInRect(r, selection);
        QCOMPARE(text, QString("AskGlass World"));
        QCOMPARE(matchedWordBoxesInRect(r, selection).size(), 2);
    }

    void ocrMultiLineSpan()
    {
        const QString line1 = "Hello AskGlass World";
        const QString line2 = "Second line here";
        QImage image = renderTextPage({line1, line2}, Qt::white, Qt::black);
        const OcrResult r = recognizeTextRegions(image);
        QVERIFY(r.ok());

        const QPointF start = wordCenter(image, line1, "AskGlass");
        const QPointF end = wordCenter(image, line2, "here");
        QVERIFY(!start.isNull());
        QVERIFY(!end.isNull());
        const QVector<QPointF> stroke{start, QPointF((start.x() + end.x()) / 2, (start.y() + end.y()) / 2), end};

        const QString text = extractHighlightedText(r, stroke, 18.0);
        QVERIFY2(text.contains("AskGlass", Qt::CaseInsensitive), qPrintable(text));
        QVERIFY2(text.contains("line", Qt::CaseInsensitive), qPrintable(text));
    }

    void detectMultiColorObjectOnSolidBackground()
    {
        QImage image(600, 450, QImage::Format_RGB32);
        image.fill(QColor(245, 245, 248));
        QPainter p(&image);
        p.setPen(Qt::NoPen);
        // Two-tone circular/layered icon inside (240, 170, 110, 110)
        p.setBrush(QColor(220, 60, 60));
        p.drawEllipse(240, 170, 110, 110);
        p.setBrush(QColor(40, 120, 220));
        p.drawChord(240, 170, 110, 110, 0, 180 * 16);
        p.setBrush(QColor(250, 210, 40));
        p.drawEllipse(275, 205, 40, 40);
        p.end();

        // Click on the blue top half, not dead center.
        const ObjectDetectResult r = detectObjectAt(image, QPoint(295, 195));
        QVERIFY(r.ok());
        const QRect expected(240, 170, 110, 110);
        const double iou = rectOverlap(r.bounds, expected);
        QVERIFY2(iou >= 0.65, qPrintable(QString("multi-color IoU %1 bounds=%2,%3 %4x%5")
                                             .arg(iou)
                                             .arg(r.bounds.x())
                                             .arg(r.bounds.y())
                                             .arg(r.bounds.width())
                                             .arg(r.bounds.height())));
    }

    void detectOffCenterClickInCard()
    {
        QImage image(1000, 700, QImage::Format_RGB32);
        image.fill(QColor(26, 28, 32));
        QPainter p(&image);
        p.fillRect(40, 40, 920, 620, QColor(42, 44, 50));
        QLinearGradient grad(220, 180, 500, 380);
        grad.setColorAt(0, QColor(90, 150, 210));
        grad.setColorAt(1, QColor(50, 85, 145));
        p.fillRect(220, 180, 280, 200, grad);
        p.setPen(QPen(QColor(210, 215, 225), 3));
        p.drawRect(220, 180, 280, 200);
        p.end();

        // Click near top-left corner of the card, well off center.
        const ObjectDetectResult r = detectObjectAt(image, QPoint(255, 215));
        QVERIFY(r.ok());
        const QRect expected(220, 180, 280, 200);
        const double iou = rectOverlap(r.bounds, expected);
        QVERIFY2(iou >= 0.80, qPrintable(QString("off-center card IoU %1").arg(iou)));
    }

    void detectMixedLightDarkTextBlock()
    {
        // Dark desktop with a light document pane containing a text paragraph.
        QImage image(960, 640, QImage::Format_RGB32);
        image.fill(QColor(20, 22, 26));
        QPainter p(&image);
        p.fillRect(140, 80, 720, 480, Qt::white);
        QFont font("monospace", 20);
        p.setFont(font);
        p.setPen(Qt::black);
        const QStringList lines{"Mixed theme document text.",
                                "Clicking here selects words.",
                                "Not the blank right margin."};
        int y = 180;
        QRect paragraph;
        for (const QString &line : lines) {
            p.drawText(180, y, line);
            const QRect br = QFontMetrics(font).boundingRect(line);
            paragraph |= QRect(180 + br.x(), y + br.y(), br.width(), br.height());
            y += 38;
        }
        p.end();

        // Click directly on text: must detect the TextBlock tightly.
        const ObjectDetectResult onText = detectObjectAt(image, QPoint(280, 205));
        QVERIFY(onText.ok());
        QCOMPARE(onText.kind, DetectKind::TextBlock);
        const double iou = rectOverlap(onText.bounds, paragraph);
        QVERIFY2(iou >= 0.55, qPrintable(QString("mixed text IoU %1").arg(iou)));

        // Click on blank whitespace far to the right of the text: must NOT return TextBlock.
        const ObjectDetectResult onMargin = detectObjectAt(image, QPoint(780, 205));
        QVERIFY(onMargin.kind != DetectKind::TextBlock);
    }

    void ocrMultiLinePartialSpan()
    {
        const QString line1 = "Hello AskGlass World";
        const QString line2 = "Second line here";
        QImage image = renderTextPage({line1, line2}, Qt::white, Qt::black);
        const OcrResult r = recognizeTextRegions(image);
        QVERIFY(r.ok());

        const QPointF start = wordCenter(image, line1, "AskGlass");
        const QPointF end = wordCenter(image, line2, "line");
        const QVector<QPointF> stroke{start, end};

        const QString text = extractHighlightedText(r, stroke, 14.0);
        QCOMPARE(text, QString("AskGlass World\nSecond line"));
        const QVector<QRect> boxes = matchedWordBoxes(r, stroke, 14.0);
        QCOMPARE(boxes.size(), 4);
    }

    void ocrRoiCoordinatesNotDoubleShifted()
    {
        QImage image = renderTextPage({"Hello AskGlass World", "Second line here"}, Qt::white, Qt::black);
        const QRect roi(80, 90, 560, 160);
        const OcrResult r = recognizeTextRegions(image, roi);
        QVERIFY(r.ok());
        QVERIFY(!r.words.isEmpty());
        for (const OcrWord &w : r.words) {
            QVERIFY2(roi.contains(w.box.center()),
                     qPrintable(QString("word %1 center (%2,%3) outside ROI")
                                    .arg(w.text)
                                    .arg(w.box.center().x())
                                    .arg(w.box.center().y())));
        }
    }

private:
    static double rectOverlap(const QRect &a, const QRect &b)
    {
        const QRect inter = a.intersected(b);
        if (!inter.isValid())
            return 0.0;
        const double u = static_cast<double>(a.width()) * a.height()
                         + static_cast<double>(b.width()) * b.height() - inter.width() * inter.height();
        return u > 0 ? (static_cast<double>(inter.width()) * inter.height()) / u : 0.0;
    }

    static QImage renderTextPage(const QStringList &lines, const QColor &bg, const QColor &fg)
    {
        QImage image(900, 600, QImage::Format_RGB32);
        image.fill(bg);
        QPainter p(&image);
        QFont font("monospace", 28);
        p.setFont(font);
        p.setPen(fg);
        int y = 140;
        for (const QString &line : lines) {
            p.drawText(100, y, line);
            y += 60;
        }
        p.end();
        return image;
    }

    static QPointF wordCenter(const QImage &image, const QString &line, const QString &word)
    {
        Q_UNUSED(image)
        QFont font("monospace", 28);
        const QFontMetrics fm(font);
        const int before = fm.horizontalAdvance(line.left(line.indexOf(word)));
        const int w = fm.horizontalAdvance(word);
        const int lineIndex = (line == "Hello AskGlass World" ? 0 : 1);
        const int y = 140 + lineIndex * 60;
        return QPointF(100 + before + w / 2.0, y - fm.ascent() / 2.0);
    }
};

QTEST_MAIN(AskGlassTests)
#include "askglass_tests.moc"
