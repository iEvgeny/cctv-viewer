#ifndef BITRATEMONITOR_H
#define BITRATEMONITOR_H

#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QTimer>

class BitrateMonitor : public QObject
{
    Q_OBJECT
    Q_PROPERTY(quint64 revision READ revision NOTIFY ratesChanged)

public:
    explicit BitrateMonitor(QObject *parent = nullptr);

    quint64 revision() const;
    Q_INVOKABLE qreal rateFor(const QString &url);

    static QHash<QString, qint64> parseSsOutput(const QByteArray &output, qint64 pid);

signals:
    void ratesChanged();

private:
    struct UrlState {
        QString host;
        quint16 port = 554;
        QList<QHostAddress> addresses;
        bool resolving = false;
        bool ready = false;
    };

    void sample();
    void processFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void resolveUrl(const QString &url, UrlState &state);

    static QString normalizeAddress(const QString &address);
    static QString endpointKey(const QString &address, quint16 port);
    static bool splitEndpoint(const QString &endpoint, QString &address, quint16 &port);

    QTimer m_timer;
    QProcess m_process;
    QElapsedTimer m_clock;
    QHash<QString, UrlState> m_urls;
    QHash<QString, qint64> m_previous;
    QHash<QString, qreal> m_rates;
    qint64 m_lastSample = 0;
    quint64 m_revision = 0;
    bool m_sampled = false;
};

#endif // BITRATEMONITOR_H
