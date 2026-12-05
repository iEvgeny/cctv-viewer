#include "credentialredaction.h"

#include <QTest>

class TestCredentialRedaction : public QObject
{
    Q_OBJECT

private slots:
    void redactsPassword();
    void redactsEveryUrlInText();
    void keepsUrlsWithoutPassword();
    void handlesPercentEncodedPassword();
    void handlesEmptyPassword();
    void doesNotMatchAtSignInPath();
    void keepsAlreadyRedactedValue();
};

void TestCredentialRedaction::redactsPassword()
{
    QCOMPARE(CredentialRedaction::redact(QStringLiteral("rtsp://user:secret@192.0.2.10:554/stream")),
             QStringLiteral("rtsp://user:***@192.0.2.10:554/stream"));
}

void TestCredentialRedaction::redactsEveryUrlInText()
{
    const QString text = QStringLiteral("from 'rtsp://alice:one@cam1/live' and 'https://bob:two@cam2/live'");
    QCOMPARE(CredentialRedaction::redact(text),
             QStringLiteral("from 'rtsp://alice:***@cam1/live' and 'https://bob:***@cam2/live'"));
}

void TestCredentialRedaction::keepsUrlsWithoutPassword()
{
    QCOMPARE(CredentialRedaction::redact(QStringLiteral("rtsp://user@192.0.2.10:554/stream")),
             QStringLiteral("rtsp://user@192.0.2.10:554/stream"));
    QCOMPARE(CredentialRedaction::redact(QStringLiteral("rtsp://192.0.2.10:554/stream")),
             QStringLiteral("rtsp://192.0.2.10:554/stream"));
}

void TestCredentialRedaction::handlesPercentEncodedPassword()
{
    QCOMPARE(CredentialRedaction::redact(QStringLiteral("rtsp://user:p%40ss%3Aword@cam/live")),
             QStringLiteral("rtsp://user:***@cam/live"));
}

void TestCredentialRedaction::handlesEmptyPassword()
{
    QCOMPARE(CredentialRedaction::redact(QStringLiteral("rtsp://user:@cam/live")),
             QStringLiteral("rtsp://user:***@cam/live"));
}

void TestCredentialRedaction::doesNotMatchAtSignInPath()
{
    QCOMPARE(CredentialRedaction::redact(QStringLiteral("https://example.com/path@image")),
             QStringLiteral("https://example.com/path@image"));
    QCOMPARE(CredentialRedaction::redact(QStringLiteral("https://example.com/?email=a@b")),
             QStringLiteral("https://example.com/?email=a@b"));
}

void TestCredentialRedaction::keepsAlreadyRedactedValue()
{
    QCOMPARE(CredentialRedaction::redact(QStringLiteral("rtsp://user:***@cam/live")),
             QStringLiteral("rtsp://user:***@cam/live"));
}

QTEST_GUILESS_MAIN(TestCredentialRedaction)
#include "tst_credentialredactor.moc"
