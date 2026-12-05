// Theme watching follows Omacut (MIT, David Heinemeier Hansson).
#include "theme.h"

#include "session.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <cmath>

Theme::Theme(const QString &directory, QObject *parent, const QString &hyprctl)
    : QObject(parent),
      m_directory(directory.isEmpty() ? QDir::homePath() + "/.local/state/omarchy/current" : directory)
{
    const QString omarchyDirectory = QDir::homePath() + "/.local/state/omarchy/current";
    m_kdeMode = detectDesktop() == Desktop::Kde && directory.isEmpty()
                && !QFileInfo::exists(omarchyDirectory);
    if (m_kdeMode)
        m_radius = 12;

    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

    // Corners follow Hyprland's effective rounding, which themes and personal
    // overrides can both set, so ask hyprctl rather than reading its config.
    m_hyprctl = !hyprctl.isEmpty() ? hyprctl
              : directory.isEmpty() && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")
                  ? QStandardPaths::findExecutable("hyprctl") : QString();
    m_roundingTimeout.setSingleShot(true);
    m_roundingTimeout.setInterval(500);
    connect(&m_roundingTimeout, &QTimer::timeout, &m_roundingProcess, &QProcess::kill);
    connect(&m_roundingProcess, &QProcess::errorOccurred, this, [this] { m_roundingTimeout.stop(); });
    connect(&m_roundingProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_roundingTimeout.stop();
        const auto value = QJsonDocument::fromJson(m_roundingProcess.readAllStandardOutput()).object().value("int");
        if (code != 0 || status != QProcess::NormalExit || !value.isDouble() || value.toInt(-1) < 0)
            return;
        if (value.toInt() != m_radius) {
            m_radius = value.toInt();
            emit changed();
        }
    });
    m_roundingPoll.setInterval(1000);
    connect(&m_roundingPoll, &QTimer::timeout, this, &Theme::refreshRounding);
    if (!m_hyprctl.isEmpty())
        m_roundingPoll.start();
    reload();
}

Theme::~Theme()
{
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingProcess.kill();
        m_roundingProcess.waitForFinished(1000);
    }
}

void Theme::refreshRounding()
{
    if (m_hyprctl.isEmpty() || m_roundingProcess.state() != QProcess::NotRunning)
        return;
    m_roundingProcess.start(m_hyprctl, {"-j", "getoption", "decoration:rounding"});
    m_roundingTimeout.start();
}

QString Theme::readAccent(const QString &path)
{
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        const QRegularExpression expression(R"re(^\s*accent\s*=\s*["'](#[0-9a-fA-F]{6})["'])re",
                                            QRegularExpression::MultilineOption);
        const auto match = expression.match(QString::fromUtf8(file.readAll()));
        if (match.hasMatch())
            return match.captured(1);
    }
    return "#FFD60A";
}

QString Theme::readKdeAccent(const QString &kdeglobalsPath, const QStringList &colorSchemeDirectories)
{
    auto normalizeColor = [](const QString &value) {
        const QString trimmed = value.trimmed();
        static const QRegularExpression hex("^#[0-9a-fA-F]{6}$");
        if (hex.match(trimmed).hasMatch())
            return trimmed;
        const QStringList parts = trimmed.split(',');
        if (parts.size() != 3)
            return QString();
        bool ok = false;
        const int red = parts.at(0).trimmed().toInt(&ok);
        if (!ok)
            return QString();
        const int green = parts.at(1).trimmed().toInt(&ok);
        if (!ok)
            return QString();
        const int blue = parts.at(2).trimmed().toInt(&ok);
        if (!ok)
            return QString();
        return QColor(red, green, blue).name(QColor::HexRgb);
    };

    QString scheme;
    auto readSettings = [&](const QString &path) {
        QSettings settings(path, QSettings::IniFormat);
        auto readString = [&](const QString &key) {
            const QVariant value = settings.value(key);
            if (value.typeId() == QMetaType::QStringList)
                return value.toStringList().join(',');
            return value.toString();
        };
        auto general = [&](const QString &key) {
            // QSettings maps the INI [General] section onto top-level keys.
            QString value = readString("General/" + key);
            if (value.isEmpty())
                value = readString(key);
            return value;
        };
        const QString accent = normalizeColor(general("AccentColor"));
        if (!accent.isEmpty())
            return accent;
        if (scheme.isEmpty())
            scheme = general("ColorScheme").trimmed();
        return QString();
    };

    QString accent = readSettings(kdeglobalsPath);
    if (!accent.isEmpty())
        return accent;

    // Plasma stores the default scheme in kdedefaults rather than the user's
    // kdeglobals on some installs.
    const QString defaultsPath = QFileInfo(kdeglobalsPath).absolutePath() + "/kdedefaults/kdeglobals";
    if (defaultsPath != kdeglobalsPath) {
        accent = readSettings(defaultsPath);
        if (!accent.isEmpty())
            return accent;
    }

    QStringList directories = colorSchemeDirectories;
    if (directories.isEmpty()) {
        directories << QDir::homePath() + "/.local/share/color-schemes"
                    << QStringLiteral("/usr/share/color-schemes");
    }
    if (!scheme.isEmpty()) {
        for (const QString &directory : directories) {
            QSettings colors(directory + "/" + scheme + ".colors", QSettings::IniFormat);
            const QVariant value = colors.value("Colors:Selection/BackgroundNormal");
            const QString normalized = value.typeId() == QMetaType::QStringList
                                           ? value.toStringList().join(',')
                                           : value.toString();
            accent = normalizeColor(normalized);
            if (!accent.isEmpty())
                return accent;
        }
    }
    return "#3DAEE9";
}

QString Theme::accentForeground() const
{
    const QColor c(m_accent);
    auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    const double luminance = .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
    return luminance > .179 ? "black" : "white";
}

void Theme::reload()
{
    refreshRounding();
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);

    if (m_kdeMode) {
        const QString config = QDir::homePath() + "/.config";
        const QStringList candidates{config + "/kdeglobals", config + "/kdedefaults/package",
                                     config + "/kdedefaults"};
        for (const auto &path : candidates)
            if (QFileInfo::exists(path))
                m_watcher.addPath(path);

        const auto accent = readKdeAccent(config + "/kdeglobals");
        if (accent != m_accent) {
            m_accent = accent;
            emit changed();
        }
        return;
    }

    QString ancestor = m_directory;
    while (!QFileInfo::exists(ancestor) && ancestor != "/")
        ancestor = QFileInfo(ancestor).absolutePath();
    QStringList candidates{ancestor, QFileInfo(ancestor).absolutePath(), m_directory,
                           m_directory + "/theme", m_directory + "/theme/colors.toml"};
    candidates.removeDuplicates();
    for (const auto &path : candidates)
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);

    const auto accent = readAccent(m_directory + "/theme/colors.toml");
    if (accent != m_accent) {
        m_accent = accent;
        emit changed();
    }
}
