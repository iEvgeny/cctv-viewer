#ifndef CONFIG_H
#define CONFIG_H

#include <QJsonObject>
#include <QObject>
#include <QUrl>

#include "qmlavpropertyhelpers.h"

class Config : public QObject
{
    Q_OBJECT

public:
    enum LogLevel {
        LogBeginRange = 0,
        LogCritical = LogBeginRange,
        LogWarning = LogCritical,
        LogInfo,
        LogDebug,
        LogEndRange = LogDebug
    };
    Q_ENUM(LogLevel)

    QMLAV_PROPERTY_CONST(QString, fileName);
    QMLAV_PROPERTY(int, currentIndex, setCurrentIndex, currentIndexChanged) = -1;
    QMLAV_PROPERTY(bool, fullScreen, setFullScreen, fullScreenChanged) = false;
    QMLAV_PROPERTY(bool, kioskMode, setKioskMode, kioskModeChanged) = false;
    QMLAV_PROPERTY(Config::LogLevel, logLevel, setLogLevel, logLevelChanged) = Config::LogInfo;

public:
    explicit Config(QObject *parent = nullptr);
    explicit Config(const QString &fileName, QObject *parent = nullptr);

    Q_INVOKABLE bool exportSettings(const QUrl &url);
    Q_INVOKABLE bool queueImportSettings(const QUrl &url);
    Q_INVOKABLE QString lastError() const;

protected slots:
    void reconfigureLoggingFilterRules();

private:
    void applyPendingImport();
    QString pendingImportFileName() const;
    static bool readImportFile(const QString &fileName, QJsonObject &settings, QString &error);
    static bool writePendingImport(const QString &fileName, const QJsonObject &settings, QString &error);
    static bool applyImportedSettings(const QString &fileName, const QJsonObject &settings, QString &error);

    QString m_lastError;
};

#endif // CONFIG_H
