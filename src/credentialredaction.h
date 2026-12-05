#ifndef CREDENTIALREDACTION_H
#define CREDENTIALREDACTION_H

#include <QRegularExpression>
#include <QString>

namespace CredentialRedaction {

// Replaces the password in scheme://user:password@host with three asterisks.
// The user name is kept so the log stays useful for debugging.
inline QString redact(const QString &text)
{
    static const QRegularExpression credentials(
        QStringLiteral(R"(([A-Za-z][A-Za-z0-9+.-]*://)([^/\s@:]+):([^/\s@]*)@)"));

    QString result;
    int offset = 0;
    auto matches = credentials.globalMatch(text);
    while (matches.hasNext()) {
        const auto match = matches.next();
        result += text.mid(offset, match.capturedStart() - offset);
        result += match.captured(1) + match.captured(2) + QStringLiteral(":***@");
        offset = match.capturedEnd();
    }
    result += text.mid(offset);
    return result;
}

} // namespace CredentialRedaction

#endif // CREDENTIALREDACTION_H
