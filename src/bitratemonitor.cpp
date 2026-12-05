#include "bitratemonitor.h"

#include <QAbstractSocket>
#include <QCoreApplication>
#include <QHostInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

BitrateMonitor::BitrateMonitor(QObject *parent)
    : QObject(parent)
{
    m_clock.start();
    connect(&m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &BitrateMonitor::processFinished);
    connect(&m_timer, &QTimer::timeout, this, &BitrateMonitor::sample);
    m_timer.start(1000);
}

quint64 BitrateMonitor::revision() const
{
    return m_revision;
}

qreal BitrateMonitor::rateFor(const QString &url)
{
    if (url.isEmpty()) {
        return -1.0;
    }

    auto it = m_urls.find(url);
    if (it == m_urls.end()) {
        const QUrl parsed(url);
        if (!parsed.isValid() || parsed.host().isEmpty()) {
            return -1.0;
        }

        UrlState state;
        state.host = parsed.host();
        const QString scheme = parsed.scheme();
        const int defaultPort = scheme == QStringLiteral("https") ? 443
            : scheme == QStringLiteral("http") ? 80
            : scheme == QStringLiteral("rtmp") ? 1935
            : scheme == QStringLiteral("rtsp") ? 554
            : -1;
        if (defaultPort < 0) {
            return -1.0;
        }
        state.port = static_cast<quint16>(parsed.port(defaultPort));
        m_urls.insert(url, state);
        it = m_urls.find(url);
        resolveUrl(url, *it);
    }

    if (!it->ready || !m_sampled) {
        return -1.0;
    }

    for (const auto &address : it->addresses) {
        const qreal rate = m_rates.value(endpointKey(address.toString(), it->port), -1.0);
        if (rate >= 0.0) {
            return rate;
        }
    }
    return -1.0;
}

QHash<QString, qint64> BitrateMonitor::parseSsOutput(const QByteArray &output, qint64 pid)
{
    QHash<QString, qint64> bytes;
    const QRegularExpression socketPattern(
        QStringLiteral(R"(^\S+\s+\d+\s+\d+\s+\S+\s+(\S+)\s+.*pid=(\d+))"));
    const QRegularExpression bytesPattern(QStringLiteral("bytes_received:(\\d+)"));

    const QList<QByteArray> lines = output.split('\n');
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = QString::fromUtf8(lines.at(i));
        const auto socketMatch = socketPattern.match(line);
        if (!socketMatch.hasMatch() || socketMatch.captured(2).toLongLong() != pid) {
            continue;
        }

        QString address;
        quint16 port = 0;
        if (!splitEndpoint(socketMatch.captured(1), address, port)) {
            continue;
        }

        qint64 received = -1;
        const auto sameLine = bytesPattern.match(line);
        if (sameLine.hasMatch()) {
            received = sameLine.captured(1).toLongLong();
        } else {
            for (int j = i + 1; j < lines.size(); ++j) {
                const QByteArray next = lines.at(j);
                if (next.isEmpty() || (!next.startsWith(' ') && !next.startsWith('\t'))) {
                    break;
                }
                const auto match = bytesPattern.match(QString::fromUtf8(next));
                if (match.hasMatch()) {
                    received = match.captured(1).toLongLong();
                    break;
                }
            }
        }

        if (received >= 0) {
            const QString key = endpointKey(normalizeAddress(address), port);
            bytes[key] += received;
        }
    }

    return bytes;
}

void BitrateMonitor::sample()
{
    if (m_process.state() != QProcess::NotRunning) {
        return;
    }

    const QString ss = QStandardPaths::findExecutable(QStringLiteral("ss"));
    if (ss.isEmpty()) {
        return;
    }

    m_process.start(ss, {QStringLiteral("-H"), QStringLiteral("-tinp")});
}

void BitrateMonitor::processFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        return;
    }

    const QHash<QString, qint64> current = parseSsOutput(
        m_process.readAllStandardOutput(), QCoreApplication::applicationPid());
    const qint64 now = m_clock.elapsed();
    const qreal seconds = (m_lastSample > 0 && now > m_lastSample)
        ? (now - m_lastSample) / 1000.0
        : 0.0;

    QHash<QString, qreal> rates;
    for (auto it = current.cbegin(); it != current.cend(); ++it) {
        qreal rate = 0.0;
        if (seconds > 0.0 && m_previous.contains(it.key())) {
            const qint64 delta = it.value() - m_previous.value(it.key());
            if (delta > 0) {
                rate = delta * 8.0 / 1e6 / seconds;
            }
        }
        rates.insert(it.key(), rate);
    }

    m_previous = current;
    m_rates = rates;
    m_lastSample = now;
    m_sampled = true;
    ++m_revision;
    emit ratesChanged();
}

void BitrateMonitor::resolveUrl(const QString &url, UrlState &state)
{
    const QHostAddress address(state.host);
    if (!address.isNull()) {
        state.addresses = {address};
        state.ready = true;
        return;
    }

    state.resolving = true;
    QHostInfo::lookupHost(state.host, this, [this, url](const QHostInfo &info) {
        auto it = m_urls.find(url);
        if (it == m_urls.end()) {
            return;
        }
        it->resolving = false;
        it->addresses = info.addresses();
        it->ready = !it->addresses.isEmpty();
        emit ratesChanged();
    });
}

QString BitrateMonitor::normalizeAddress(const QString &address)
{
    QString value = address;
    if (value.startsWith(QStringLiteral("::ffff:"))) {
        const QString ipv4 = value.mid(7);
        const QHostAddress mapped(ipv4);
        if (!mapped.isNull() && mapped.protocol() == QAbstractSocket::IPv4Protocol) {
            return mapped.toString();
        }
    }

    const QHostAddress parsed(value);
    return parsed.isNull() ? value : parsed.toString();
}

QString BitrateMonitor::endpointKey(const QString &address, quint16 port)
{
    const QHostAddress parsed(address);
    const QString host = parsed.protocol() == QAbstractSocket::IPv6Protocol
        ? QStringLiteral("[%1]").arg(parsed.toString())
        : parsed.isNull() ? address : parsed.toString();
    return QStringLiteral("%1:%2").arg(host).arg(port);
}

bool BitrateMonitor::splitEndpoint(const QString &endpoint, QString &address, quint16 &port)
{
    QString portText;
    if (endpoint.startsWith('[')) {
        const int close = endpoint.indexOf(']');
        if (close < 0 || close + 1 >= endpoint.size() || endpoint.at(close + 1) != ':') {
            return false;
        }
        address = endpoint.mid(1, close - 1);
        portText = endpoint.mid(close + 2);
    } else {
        const int colon = endpoint.lastIndexOf(':');
        if (colon <= 0 || colon + 1 >= endpoint.size()) {
            return false;
        }
        address = endpoint.left(colon);
        portText = endpoint.mid(colon + 1);
    }

    bool ok = false;
    const uint parsed = portText.toUInt(&ok);
    if (!ok || parsed > 65535) {
        return false;
    }
    port = static_cast<quint16>(parsed);
    return true;
}
