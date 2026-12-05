#include "imagesearch.h"

#include <QBuffer>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <QUrl>

namespace {

constexpr int pageLifetimeMs = 120000;

QString pagePath()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty())
        dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    dir += QStringLiteral("/glassask");
    QDir().mkpath(dir);
    return dir + QStringLiteral("/lens-") + QUuid::createUuid().toString(QUuid::WithoutBraces)
           + QStringLiteral(".html");
}

bool openInBrowser(const QString &path)
{
    // QDesktopServices on KDE hands URLs to Firefox over its D-Bus remote
    // interface, which can acknowledge the call without opening a tab.
    // xdg-open goes through the normal desktop URL handlers and does open one.
    const QString xdgOpen = QStandardPaths::findExecutable(QStringLiteral("xdg-open"));
    if (!xdgOpen.isEmpty() && QProcess::startDetached(xdgOpen, {path}))
        return true;
    return QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

} // namespace

ImageSearch::ImageSearch(QObject *parent) : QObject(parent)
{
    m_cleanup = new QTimer(this);
    m_cleanup->setSingleShot(true);
    m_cleanup->setInterval(pageLifetimeMs);
    connect(m_cleanup, &QTimer::timeout, this, &ImageSearch::cleanup);
}

ImageSearch::~ImageSearch()
{
    cleanup();
}

QImage ImageSearch::preparedImage(const QImage &image, int maxDimension)
{
    if (image.isNull() || maxDimension <= 0)
        return image;
    if (image.width() <= maxDimension && image.height() <= maxDimension)
        return image;
    return image.scaled(maxDimension, maxDimension, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

QByteArray ImageSearch::pageHtml(const QByteArray &png)
{
    QByteArray html;
    html.reserve(png.size() * 2 + 1024);
    html += "<!doctype html>\n"
            "<html><head><meta charset=\"utf-8\">\n"
            "<title>GlassAsk — Google Lens</title>\n"
            "<style>body{font:14px system-ui,sans-serif;margin:2rem;color:#222}</style>\n"
            "</head><body>\n"
            "<p>Opening Google Lens…</p>\n"
            "<noscript>JavaScript is required to send this selection to Google Lens.</noscript>\n"
            "<form id=\"lens-form\" action=\"https://lens.google.com/v3/upload?hl=en\" method=\"post\" "
            "enctype=\"multipart/form-data\">\n"
            "<input type=\"file\" name=\"encoded_image\" id=\"lens-image\">\n"
            "</form>\n"
            "<script>\n"
            "const data = \"";
    html += png.toBase64();
    html += "\";\n"
            "const bytes = Uint8Array.from(atob(data), c => c.charCodeAt(0));\n"
            "const file = new File([bytes], \"glassask-selection.png\", {type: \"image/png\"});\n"
            "const transfer = new DataTransfer();\n"
            "transfer.items.add(file);\n"
            "document.getElementById(\"lens-image\").files = transfer.files;\n"
            "document.getElementById(\"lens-form\").submit();\n"
            "</script>\n"
            "</body></html>\n";
    return html;
}

void ImageSearch::cleanup()
{
    m_cleanup->stop();
    if (m_pagePath.isEmpty())
        return;
    QFile::remove(m_pagePath);
    m_pagePath.clear();
}

void ImageSearch::cancel()
{
    cleanup();
}

void ImageSearch::search(const QImage &image)
{
    cleanup();

    const QImage prepared = preparedImage(image);
    if (prepared.isNull()) {
        emit failed(tr("The selection is empty."));
        return;
    }

    QByteArray png;
    {
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        if (!prepared.save(&buffer, "PNG")) {
            emit failed(tr("Could not encode the selected region."));
            return;
        }
    }

    m_pagePath = pagePath();
    QFile file(m_pagePath);
    if (!file.open(QIODevice::WriteOnly)) {
        m_pagePath.clear();
        emit failed(tr("Could not prepare the Google Lens page."));
        return;
    }
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    const QByteArray page = pageHtml(png);
    if (file.write(page) != page.size() || !file.flush()) {
        file.close();
        cleanup();
        emit failed(tr("Could not prepare the Google Lens page."));
        return;
    }
    file.close();

    qInfo() << "glassask: opening Google Lens page" << m_pagePath << page.size() << "bytes";
    if (!openInBrowser(m_pagePath)) {
        cleanup();
        emit failed(tr("Could not open the Google Lens page in your browser."));
        return;
    }

    m_cleanup->start();
    emit launched();
}
