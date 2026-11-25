#include "bridge.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

BridgeProcess::BridgeProcess(QObject *parent) : QObject(parent)
{
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &BridgeProcess::onReadyRead);
    connect(&m_process, &QProcess::readyReadStandardError, this, [this] {
        const QByteArray err = m_process.readAllStandardError();
        if (!err.trimmed().isEmpty())
            emit failed(QString::fromUtf8(err).trimmed());
    });
    connect(&m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus status) {
                if (!m_buffer.isEmpty()) {
                    // Flush last incomplete line if it's valid JSON.
                    const QJsonObject object = QJsonDocument::fromJson(m_buffer).object();
                    if (!object.isEmpty())
                        emit ndjson(object);
                    m_buffer.clear();
                }
                if (status != QProcess::NormalExit || code != 0) {
                    // Prefer prior failed() messages when present.
                }
                emit finished(code);
            });
}

QString BridgeProcess::helpersDir() const
{
    // Dev tree: <repo>/build/glassask → <repo>/helpers
    const QDir appDir(QCoreApplication::applicationDirPath());
    const QString sibling = appDir.absoluteFilePath(QStringLiteral("../helpers"));
    if (QFileInfo::exists(sibling + "/cursor-bridge.mjs"))
        return QFileInfo(sibling).absoluteFilePath();
    // Installed beside binary or under /usr/share/glassask/helpers
    const QString share = QStringLiteral("/usr/share/glassask/helpers");
    if (QFileInfo::exists(share + "/cursor-bridge.mjs"))
        return share;
    const QString local = QDir::homePath() + "/.local/share/glassask/helpers";
    if (QFileInfo::exists(local + "/cursor-bridge.mjs"))
        return local;
    return sibling;
}

QString BridgeProcess::nodeBinary() const
{
    const QString node = QStandardPaths::findExecutable(QStringLiteral("node"));
    return node.isEmpty() ? QStringLiteral("node") : node;
}

void BridgeProcess::start(const QString &scriptRelative, const QStringList &args)
{
    cancel();
    m_buffer.clear();
    const QString script = helpersDir() + "/" + scriptRelative;
    if (!QFileInfo::exists(script)) {
        emit failed(tr("Helper script missing: %1").arg(script));
        emit finished(1);
        return;
    }
    m_process.setWorkingDirectory(helpersDir());
    m_process.setProcessChannelMode(QProcess::SeparateChannels);
    QStringList fullArgs{script};
    fullArgs.append(args);
    m_process.start(nodeBinary(), fullArgs);
    if (!m_process.waitForStarted(5000)) {
        emit failed(tr("Could not start Node helper. Is Node.js installed?"));
        emit finished(1);
    }
}

void BridgeProcess::cancel()
{
    if (m_process.state() == QProcess::NotRunning)
        return;
    m_process.terminate();
    if (!m_process.waitForFinished(1500))
        m_process.kill();
}

bool BridgeProcess::isRunning() const
{
    return m_process.state() != QProcess::NotRunning;
}

void BridgeProcess::onReadyRead()
{
    m_buffer.append(m_process.readAllStandardOutput());
    while (true) {
        const int idx = m_buffer.indexOf('\n');
        if (idx < 0)
            break;
        const QByteArray line = m_buffer.left(idx).trimmed();
        m_buffer.remove(0, idx + 1);
        if (line.isEmpty())
            continue;
        const QJsonObject object = QJsonDocument::fromJson(line).object();
        if (object.isEmpty())
            continue;
        if (object.value(QStringLiteral("type")).toString() == QLatin1String("error"))
            emit failed(object.value(QStringLiteral("message")).toString());
        emit ndjson(object);
    }
}
