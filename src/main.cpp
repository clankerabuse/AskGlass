// glassask — circle a screen region on Omarchy and ask your own model about it.

#include "backend.h"
#include "theme.h"
#include "translator.h"

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QGuiApplication>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickImageProvider>
#include <QQuickStyle>
#include <QUrl>

namespace {

class GlassAskAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.glassask")

public:
    explicit GlassAskAdaptor(Backend *backend) : QDBusAbstractAdaptor(backend), m_backend(backend) {}

public slots:
    Q_SCRIPTABLE void circle() { m_backend->startCircle(); }

private:
    Backend *m_backend = nullptr;
};

class FreezeImageProvider : public QQuickImageProvider {
public:
    explicit FreezeImageProvider(Backend *backend)
        : QQuickImageProvider(QQuickImageProvider::Image), m_backend(backend)
    {
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &) override
    {
        const QImage image = id.startsWith(QLatin1String("preview"))
                                 ? m_backend->previewImage()
                                 : m_backend->freezeImage();
        if (size)
            *size = image.size();
        return image;
    }

private:
    Backend *m_backend = nullptr;
};

bool sendToRunning(const QString &command)
{
    QLocalSocket socket;
    socket.connectToServer(QStringLiteral("glassask.sock"));
    if (!socket.waitForConnected(200))
        return false;
    socket.write(command.toUtf8() + '\n');
    socket.flush();
    socket.waitForBytesWritten(200);
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    // Pre-parse argv before QGuiApplication so `check`/`help` stay headless-friendly.
    QString command = QStringLiteral("daemon");
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == "circle" || arg == "settings" || arg == "check" || arg == "daemon") {
            command = arg;
            break;
        }
        if (arg == "--help" || arg == "-h") {
            command = QStringLiteral("help");
            break;
        }
    }

    if (command == "help") {
        fprintf(stdout,
                "glassask — circle-to-ask for Omarchy\n\n"
                "Usage:\n"
                "  glassask              Start the tray daemon\n"
                "  glassask circle       Freeze the screen and circle a region\n"
                "  glassask settings     Open settings\n"
                "  glassask check --json Print dependency status as JSON\n");
        return 0;
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("glassask");
    app.setApplicationVersion("0.1.0");
    app.setOrganizationName("glassask");
    app.setDesktopFileName("glassask");
    app.setWindowIcon(QIcon::fromTheme("glassask"));
    app.setQuitOnLastWindowClosed(false);
    QQuickStyle::setStyle("Material");

    Backend backend;

    if (command == "check") {
        fprintf(stdout, "%s\n", qPrintable(backend.checkJson()));
        return 0;
    }

    if (command == "circle" || command == "settings") {
        if (sendToRunning(command))
            return 0;
        // No daemon yet — fall through and become it, then run the command.
    } else if (sendToRunning(QStringLiteral("ping"))) {
        return 0;
    }

    QLocalServer::removeServer(QStringLiteral("glassask.sock"));
    QLocalServer server;
    if (!server.listen(QStringLiteral("glassask.sock"))) {
        fprintf(stderr, "glassask: could not start single-instance server: %s\n",
                qPrintable(server.errorString()));
    } else {
        QObject::connect(&server, &QLocalServer::newConnection, &backend, [&] {
            while (QLocalSocket *socket = server.nextPendingConnection()) {
                QObject::connect(socket, &QLocalSocket::readyRead, &backend, [socket, &backend] {
                    const QString line = QString::fromUtf8(socket->readAll()).trimmed();
                    if (line == "circle")
                        backend.startCircle();
                    else if (line == "settings")
                        backend.setSettingsVisible(true);
                    socket->disconnectFromServer();
                    socket->deleteLater();
                });
            }
        });
    }

    new GlassAskAdaptor(&backend);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        if (!bus.registerService(QStringLiteral("org.glassask")))
            fprintf(stderr, "glassask: could not register D-Bus service org.glassask\n");
        if (!bus.registerObject(QStringLiteral("/glassask"), &backend, QDBusConnection::ExportAdaptors))
            fprintf(stderr, "glassask: could not register D-Bus object /glassask\n");
    }

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.addImageProvider(QStringLiteral("glassask"), new FreezeImageProvider(&backend));
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;

    // Quit must not depend on our windows accepting a close event:
    // QGuiApplication::quit() first asks every top-level window to close and is
    // cancelled if one refuses. The settings window intentionally refuses
    // (SettingsWindow.qml hides itself in onClosing), so quit() silently became a
    // no-op once that window had been shown — the tray's Quit then left the daemon
    // running. exit() ends the event loop without window close handling, which is
    // what a tray Quit wants; requestQuit() has already dismissed the windows.
    QObject::connect(&backend, &Backend::quitRequested, &app, [] { QCoreApplication::exit(0); });

    if (command == "circle")
        backend.startCircle();
    else if (command == "settings")
        backend.setSettingsVisible(true);

    return app.exec();
}

#include "main.moc"
