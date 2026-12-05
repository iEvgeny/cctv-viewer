#include "bitratemonitor.h"

#include <QTest>

class TestBitrateMonitor : public QObject
{
    Q_OBJECT

private slots:
    void parsesOnlyApplicationSockets();
    void addsSocketsWithTheSameEndpoint();
    void ignoresSocketsWithoutBytes();
};

void TestBitrateMonitor::parsesOnlyApplicationSockets()
{
    const QByteArray output = R"(
ESTAB 0 0 192.0.2.10:40000 198.51.100.2:554 users:(("cctv-viewer",pid=42,fd=21))
     cubic wscale:7,7 rto:200 bytes_received:1200 bytes_acked:900
ESTAB 0 0 192.0.2.10:40001 198.51.100.3:554 users:(("other-app",pid=99,fd=22))
     cubic wscale:7,7 rto:200 bytes_received:9999 bytes_acked:9999
)";

    const auto bytes = BitrateMonitor::parseSsOutput(output, 42);
    QCOMPARE(bytes.value(QStringLiteral("198.51.100.2:554")), qint64(1200));
    QVERIFY(!bytes.contains(QStringLiteral("198.51.100.3:554")));
}

void TestBitrateMonitor::addsSocketsWithTheSameEndpoint()
{
    const QByteArray output = R"(
ESTAB 0 0 192.0.2.10:40000 198.51.100.2:554 users:(("cctv-viewer",pid=42,fd=21))
     cubic bytes_received:1200
ESTAB 0 0 192.0.2.10:40002 198.51.100.2:554 users:(("cctv-viewer",pid=42,fd=23))
     cubic bytes_received:800
)";

    const auto bytes = BitrateMonitor::parseSsOutput(output, 42);
    QCOMPARE(bytes.value(QStringLiteral("198.51.100.2:554")), qint64(2000));
}

void TestBitrateMonitor::ignoresSocketsWithoutBytes()
{
    const QByteArray output = R"(
SYN-SENT 0 1 192.0.2.10:40003 198.51.100.4:554 users:(("cctv-viewer",pid=42,fd=24))
)";

    QVERIFY(BitrateMonitor::parseSsOutput(output, 42).isEmpty());
}

QTEST_GUILESS_MAIN(TestBitrateMonitor)
#include "tst_bitratemonitor.moc"
