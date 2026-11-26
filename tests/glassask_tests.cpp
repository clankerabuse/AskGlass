#include <QDir>
#include <QFile>
#include <QImage>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtTest>

#include "detect.h"
#include "lasso.h"
#include "provider.h"
#include "settingsstore.h"
#include "theme.h"
#include "translator.h"

namespace {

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
};

QTEST_MAIN(GlassAskTests)
#include "glassask_tests.moc"
