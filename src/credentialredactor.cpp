#include "credentialredactor.h"

#include <cstdarg>
#include <cstdio>

#include <QByteArray>
#include <QMutex>
#include <QMutexLocker>
#include <QtGlobal>

extern "C" {
#include <libavutil/log.h>
}

#include "credentialredaction.h"

namespace {

QtMessageHandler previousMessageHandler = nullptr;
QMutex avLogMutex;
bool installed = false;

void messageHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    const QByteArray redacted = CredentialRedaction::redact(message).toUtf8();
    if (previousMessageHandler) {
        previousMessageHandler(type, context, redacted.constData());
        return;
    }

    const QByteArray line = qFormatLogMessage(type, context, QString::fromUtf8(redacted)).toUtf8();
    std::fwrite(line.constData(), 1, static_cast<size_t>(line.size()), stderr);
    std::fputc('\n', stderr);
    std::fflush(stderr);
}

void avLogHandler(void *ptr, int level, const char *format, va_list args)
{
    if (level > av_log_get_level()) {
        return;
    }

    char buffer[4096];
    int printPrefix = 1;
    const QMutexLocker locker(&avLogMutex);
    const int length = av_log_format_line2(ptr, level, format, args, buffer,
                                           static_cast<int>(sizeof(buffer)), &printPrefix);
    if (length <= 0) {
        return;
    }

    const QString message = QString::fromUtf8(buffer, qMin(length,
                                                           static_cast<int>(sizeof(buffer)) - 1));
    const QByteArray redacted = CredentialRedaction::redact(message).toUtf8();
    std::fwrite(redacted.constData(), 1, static_cast<size_t>(redacted.size()), stderr);
    std::fflush(stderr);
}

} // namespace

void CredentialRedactor::install()
{
    if (installed) {
        return;
    }
    installed = true;

    previousMessageHandler = qInstallMessageHandler(messageHandler);
    av_log_set_callback(avLogHandler);
}
