#pragma once

#include <QObject>
#include <QProcess>
#include <QString>

// Runs the Node helper scripts (Cursor SDK / ChatGPT OAuth) and streams NDJSON.
class BridgeProcess : public QObject {
    Q_OBJECT

public:
    explicit BridgeProcess(QObject *parent = nullptr);

    void start(const QString &scriptRelative, const QStringList &args);
    void cancel();
    bool isRunning() const;

signals:
    void ndjson(const QJsonObject &object);
    void failed(const QString &message);
    void finished(int exitCode);

private:
    void onReadyRead();
    QString helpersDir() const;
    QString nodeBinary() const;

    QProcess m_process;
    QByteArray m_buffer;
};
