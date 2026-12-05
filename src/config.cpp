#include "config.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QSettings>
#include <QStringList>

namespace {

constexpr auto SettingsFormat = "cctv-viewer-settings";
constexpr int SettingsVersion = 1;
constexpr qint64 MaxImportFileSize = 10 * 1024 * 1024;

void setError(QString &target, const QString &message)
{
    target = message;
}

QString pendingFileName(const QString &fileName)
{
    return fileName + QStringLiteral(".import");
}

} // namespace

Config::Config(QObject *parent)
    : Config(QSettings().fileName(), parent)
{
}

Config::Config(const QString &fileName, QObject *parent)
    : QObject(parent),
      m_fileName(fileName)
{
    qSetMessagePattern("%{message}");
    reconfigureLoggingFilterRules();
    applyPendingImport();

    connect(this, &Config::logLevelChanged, this, &Config::reconfigureLoggingFilterRules);
}

bool Config::exportSettings(const QUrl &url)
{
    m_lastError.clear();
    if (!url.isLocalFile()) {
        setError(m_lastError, tr("The settings file must be a local file."));
        return false;
    }

    QSettings settings(fileName(), QSettings::IniFormat);
    settings.sync();
    const QStringList keys = settings.allKeys();
    if (keys.isEmpty()) {
        setError(m_lastError, tr("There are no settings to export."));
        return false;
    }

    QJsonObject values;
    for (const QString &key : keys) {
        const QJsonValue value = QJsonValue::fromVariant(settings.value(key));
        if (!value.isNull() && !value.isUndefined()) {
            values.insert(key, value);
        }
    }

    QJsonObject root;
    root.insert(QStringLiteral("format"), QString::fromLatin1(SettingsFormat));
    root.insert(QStringLiteral("version"), SettingsVersion);
    root.insert(QStringLiteral("settings"), values);

    QSaveFile file(url.toLocalFile());
    if (!file.open(QIODevice::WriteOnly)) {
        setError(m_lastError, tr("Cannot open the export file for writing."));
        return false;
    }

    const QByteArray data = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size() || !file.commit()) {
        setError(m_lastError, tr("Cannot write the export file."));
        return false;
    }

#if defined(Q_OS_UNIX)
    QFile::setPermissions(url.toLocalFile(), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif

    return true;
}

bool Config::queueImportSettings(const QUrl &url)
{
    m_lastError.clear();
    if (!url.isLocalFile()) {
        setError(m_lastError, tr("The settings file must be a local file."));
        return false;
    }

    QJsonObject settings;
    if (!readImportFile(url.toLocalFile(), settings, m_lastError)) {
        return false;
    }

    const QString pending = pendingImportFileName();
    if (!writePendingImport(pending, settings, m_lastError)) {
        return false;
    }
    return true;
}

QString Config::lastError() const
{
    return m_lastError;
}

QString Config::pendingImportFileName() const
{
    return pendingFileName(fileName());
}

bool Config::readImportFile(const QString &fileName, QJsonObject &settings, QString &error)
{
    QFile file(fileName);
    const QFileInfo info(file);
    if (!info.exists() || !info.isFile()) {
        setError(error, tr("The settings file does not exist."));
        return false;
    }
    if (info.size() > MaxImportFileSize) {
        setError(error, tr("The settings file is too large."));
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        setError(error, tr("Cannot read the settings file."));
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setError(error, tr("The settings file is not valid JSON."));
        return false;
    }

    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("format")).toString() != QString::fromLatin1(SettingsFormat)
        || root.value(QStringLiteral("version")).toInt() != SettingsVersion) {
        setError(error, tr("Unsupported settings file format or version."));
        return false;
    }

    const QJsonValue values = root.value(QStringLiteral("settings"));
    if (!values.isObject() || values.toObject().isEmpty()) {
        setError(error, tr("The settings file does not contain any settings."));
        return false;
    }

    const QJsonObject object = values.toObject();
    QJsonObject filtered;
    for (auto it = object.begin(); it != object.end(); ++it) {
        const QJsonValue value = it.value();
        if (value.isNull() || value.isUndefined()) {
            continue;
        }
        if (value.isObject()) {
            setError(error, tr("The settings file contains an unsupported value."));
            return false;
        }
        if (value.isArray()) {
            for (const QJsonValue &item : value.toArray()) {
                if (!item.isString()) {
                    setError(error, tr("The settings file contains an unsupported value."));
                    return false;
                }
            }
        }
        filtered.insert(it.key(), value);
    }
    if (filtered.isEmpty()) {
        setError(error, tr("The settings file does not contain any settings."));
        return false;
    }

    settings = filtered;
    error.clear();
    return true;
}

bool Config::writePendingImport(const QString &fileName, const QJsonObject &settings, QString &error)
{
    QJsonObject root;
    root.insert(QStringLiteral("format"), QString::fromLatin1(SettingsFormat));
    root.insert(QStringLiteral("version"), SettingsVersion);
    root.insert(QStringLiteral("settings"), settings);

    QSaveFile file(fileName);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(error, tr("Cannot save the pending settings import."));
        return false;
    }

    const QByteArray data = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size() || !file.commit()) {
        setError(error, tr("Cannot save the pending settings import."));
        return false;
    }

#if defined(Q_OS_UNIX)
    QFile::setPermissions(fileName, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif

    error.clear();
    return true;
}

void Config::applyPendingImport()
{
    const QString pending = pendingImportFileName();
    if (!QFileInfo::exists(pending)) {
        return;
    }

    QJsonObject settings;
    QString error;
    if (!readImportFile(pending, settings, error)) {
        m_lastError = error;
        qWarning() << "Cannot apply pending settings import:" << error;
        QFile::rename(pending, pending + QStringLiteral(".failed"));
        return;
    }

    if (!applyImportedSettings(fileName(), settings, error)) {
        m_lastError = error;
        qWarning() << "Cannot apply pending settings import:" << error;
        return;
    }

    QFile::remove(pending);
    m_lastError.clear();
}

bool Config::applyImportedSettings(const QString &fileName, const QJsonObject &settings, QString &error)
{
    const QFileInfo targetInfo(fileName);
    QDir().mkpath(targetInfo.absolutePath());

    QString backup;
    if (targetInfo.exists()) {
        backup = fileName + QStringLiteral(".bak-")
            + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
        if (!QFile::copy(fileName, backup)) {
            setError(error, tr("Cannot back up the current settings."));
            return false;
        }
    }

    const QString temporary = fileName + QStringLiteral(".tmp-import");
    QFile::remove(temporary);
    {
        QSettings imported(temporary, QSettings::IniFormat);
        imported.clear();
        for (auto it = settings.begin(); it != settings.end(); ++it) {
            const QJsonValue value = it.value();
            if (value.isArray()) {
                QStringList list;
                for (const QJsonValue &item : value.toArray()) {
                    list.append(item.toString());
                }
                imported.setValue(it.key(), list);
            } else {
                imported.setValue(it.key(), value.toVariant());
            }
        }
        imported.sync();
        if (imported.status() != QSettings::NoError) {
            QFile::remove(temporary);
            setError(error, tr("Cannot write the imported settings."));
            return false;
        }
    }

#if defined(Q_OS_UNIX)
    QFile::setPermissions(temporary, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif

    if (targetInfo.exists() && !QFile::remove(fileName)) {
        QFile::remove(temporary);
        setError(error, tr("Cannot replace the current settings."));
        return false;
    }
    if (!QFile::rename(temporary, fileName)) {
        QFile::remove(temporary);
        if (!backup.isEmpty()) {
            QFile::copy(backup, fileName);
        }
        setError(error, tr("Cannot replace the current settings."));
        return false;
    }

    error.clear();
    return true;
}

void Config::reconfigureLoggingFilterRules()
{
    QLoggingCategory::setFilterRules(QString("%1.critical=%2\n"
                                             "%1.warning=%3\n"
                                             "%1.info=%4\n"
                                             "%1.debug=%5")
                                             .arg("qmlav")
                                             .arg(m_logLevel >= Config::LogCritical ? "true" : "false",
                                                  m_logLevel >= Config::LogWarning ? "true" : "false",
                                                  m_logLevel >= Config::LogInfo ? "true" : "false",
                                                  m_logLevel >= Config::LogDebug ? "true" : "false"));
}
