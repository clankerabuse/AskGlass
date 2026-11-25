#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QtTest>

#include "lasso.h"
#include "provider.h"
#include "settingsstore.h"
#include "theme.h"
#include "translator.h"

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
};

QTEST_MAIN(GlassAskTests)
#include "glassask_tests.moc"
