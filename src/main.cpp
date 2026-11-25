// glassask — circle a screen region on Omarchy and ask your own model about it.

#include "backend.h"
#include "theme.h"
#include "translator.h"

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

    QObject::connect(&backend, &Backend::quitRequested, &app, &QGuiApplication::quit);

    if (command == "circle")
        backend.startCircle();
    else if (command == "settings")
        backend.setSettingsVisible(true);

    return app.exec();
}
