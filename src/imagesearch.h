#pragma once

#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QString>

class QTimer;

// Sends a selection to Google Lens without doing the upload ourselves.
//
// Google ties the Lens upload session to the browser's cookies and expires the
// results link quickly, so uploading from Qt and opening the redirect in the
// browser produces an "expired visual search" page. Instead this writes a tiny
// local HTML page containing the image and a form that POSTs it to Google Lens;
// the browser performs the upload, follows the redirect, and keeps the session
// in the same place it will be viewed.
class ImageSearch : public QObject {
    Q_OBJECT

public:
    explicit ImageSearch(QObject *parent = nullptr);
    ~ImageSearch() override;

    void search(const QImage &image);
    void cancel();

    // Downscale large screenshots before embedding them in the HTML page.
    static QImage preparedImage(const QImage &image, int maxDimension = 2048);
    static QByteArray pageHtml(const QByteArray &png);

signals:
    void launched();
    void failed(const QString &message);

private:
    void cleanup();

    QString m_pagePath;
    QTimer *m_cleanup = nullptr;
};
