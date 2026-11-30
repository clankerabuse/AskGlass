#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontMetrics>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QTimer>
#include <QWindow>
#include <QtTest>

#include "detect.h"
#include "lasso.h"
#include "ocr.h"
#include "provider.h"
#include "settingsstore.h"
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

} // namespace

class GlassAskTests : public QObject {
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

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void lassoCropsToBoundingBox()
    {
        QImage source(100, 100, QImage::Format_RGB32);
        source.fill(Qt::red);
        QVector<QPointF> points{{20, 20}, {60, 20}, {60, 60}, {20, 60}};
        const QImage cropped = Lasso::cropMasked(source, points);
        QVERIFY(!cropped.isNull());
        QVERIFY(cropped.width() <= 45);
        QVERIFY(cropped.height() <= 45);
        const QByteArray png = Lasso::toPng(cropped);
        QVERIFY(!png.isEmpty());
        QVERIFY(png.startsWith("\x89PNG"));
    }

    void lassoWithoutPointsReturnsFullImage()
    {
        QImage source(40, 30, QImage::Format_RGB32);
        source.fill(Qt::blue);
        const QImage cropped = Lasso::cropMasked(source, {});
        QCOMPARE(cropped.width(), 40);
        QCOMPARE(cropped.height(), 30);
    }

    void knownProvidersIncludeOpenCode()
    {
        const auto providers = knownProviders();
        QStringList ids;
        for (const auto &provider : providers)
            ids.append(provider.id);
        QVERIFY(ids.contains("cursor"));
        QVERIFY(ids.contains("openai"));
        QVERIFY(ids.contains("anthropic"));
        QVERIFY(ids.contains("gemini"));
        QVERIFY(ids.contains("openrouter"));
        QVERIFY(ids.contains("opencode"));
        QVERIFY(ids.contains("custom"));
        QCOMPARE(providerById("opencode").family, QString("opencode"));
        QCOMPARE(providerById("cursor").family, QString("cursor"));
        QVERIFY(providerById("cursor").supportsOAuth);
    }

    void settingsRoundTrip()
    {
        QTemporaryDir dir;
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        QCoreApplication::setApplicationName("glassask");
        QCoreApplication::setOrganizationName("glassask");
        AppSettings settings;
        settings.provider = "openrouter";
        settings.model = "test-model";
        settings.customBaseUrl = "http://localhost:9/v1";
        QVERIFY(saveSettings(settings));
        const AppSettings loaded = loadSettings();
        QCOMPARE(loaded.provider, QString("openrouter"));
        QCOMPARE(loaded.model, QString("test-model"));
        QCOMPARE(loaded.customBaseUrl, QString("http://localhost:9/v1"));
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
        QImage image = renderTextPage({"Hello GlassAsk World", "Second line here"}, Qt::white, Qt::black);
        const OcrResult r = recognizeTextRegions(image);
        QVERIFY(r.ok());
        QVERIFY(r.words.size() >= 4);
        QVERIFY(r.lines.size() >= 2);
        QVERIFY(r.fullText.contains("GlassAsk", Qt::CaseInsensitive));
        for (const OcrWord &w : r.words)
            QVERIFY(w.box.isValid());
    }

    void ocrDarkMode()
    {
        QImage image = renderTextPage({"Hello GlassAsk World", "Second line here"}, QColor("#141418"),
                                      QColor("#E8E8ED"));
        const OcrResult r = recognizeTextRegions(image);
        QVERIFY(r.ok());
        QVERIFY(r.fullText.contains("GlassAsk", Qt::CaseInsensitive));
    }

    void ocrHighlighterStroke()
    {
        const QString line1 = "Hello GlassAsk World";
        const QString line2 = "Second line here";
        QImage image = renderTextPage({line1, line2}, Qt::white, Qt::black);
        const OcrResult r = recognizeTextRegions(image);
        QVERIFY(r.ok());

        const QPointF start = wordCenter(image, line1, "GlassAsk");
        const QPointF end = wordCenter(image, line1, "World");
        QVERIFY(!start.isNull());
        QVERIFY(!end.isNull());
        const QVector<QPointF> stroke{start, end};

        const QString text = extractHighlightedText(r, stroke, 14.0);
        QCOMPARE(text, QString("GlassAsk World"));
        const QVector<QRect> boxes = matchedWordBoxes(r, stroke, 14.0);
        QCOMPARE(boxes.size(), 2);
    }

    void ocrMultiLineSpan()
    {
        const QString line1 = "Hello GlassAsk World";
        const QString line2 = "Second line here";
        QImage image = renderTextPage({line1, line2}, Qt::white, Qt::black);
        const OcrResult r = recognizeTextRegions(image);
        QVERIFY(r.ok());

        const QPointF start = wordCenter(image, line1, "GlassAsk");
        const QPointF end = wordCenter(image, line2, "here");
        QVERIFY(!start.isNull());
        QVERIFY(!end.isNull());
        const QVector<QPointF> stroke{start, QPointF((start.x() + end.x()) / 2, (start.y() + end.y()) / 2), end};

        const QString text = extractHighlightedText(r, stroke, 18.0);
        QVERIFY2(text.contains("GlassAsk", Qt::CaseInsensitive), qPrintable(text));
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
        const QString line1 = "Hello GlassAsk World";
        const QString line2 = "Second line here";
        QImage image = renderTextPage({line1, line2}, Qt::white, Qt::black);
        const OcrResult r = recognizeTextRegions(image);
        QVERIFY(r.ok());

        const QPointF start = wordCenter(image, line1, "GlassAsk");
        const QPointF end = wordCenter(image, line2, "line");
        const QVector<QPointF> stroke{start, end};

        const QString text = extractHighlightedText(r, stroke, 14.0);
        QCOMPARE(text, QString("GlassAsk World\nSecond line"));
        const QVector<QRect> boxes = matchedWordBoxes(r, stroke, 14.0);
        QCOMPARE(boxes.size(), 4);
    }

    void ocrRoiCoordinatesNotDoubleShifted()
    {
        QImage image = renderTextPage({"Hello GlassAsk World", "Second line here"}, Qt::white, Qt::black);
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
        const int lineIndex = (line == "Hello GlassAsk World" ? 0 : 1);
        const int y = 140 + lineIndex * 60;
        return QPointF(100 + before + w / 2.0, y - fm.ascent() / 2.0);
    }
};

QTEST_MAIN(GlassAskTests)
#include "glassask_tests.moc"
