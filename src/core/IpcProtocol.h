// Shared IPC v1 constants and helpers for loomd <-> frontends (DMS, Kirigami, GTK4, CLI).
#pragma once

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QVariant>
#include <unistd.h>

namespace loom::ipc {

inline constexpr int kProtocolVersion = 1;

// Socket names without a directory live in /tmp. Qt would resolve them against $TMPDIR, so a
// frontend or daemon started with another TMPDIR (and the GTK client, which always uses /tmp)
// would miss each other and spawn a second loomd.
inline QString socketPath(const QString &name)
{
    return name.startsWith(QLatin1Char('/')) ? name : QStringLiteral("/tmp/") + name;
}

inline QString daemonSocketName()
{
    const QString env = qEnvironmentVariable("LOOM_DAEMON_SOCKET").trimmed();
    if (!env.isEmpty())
        return socketPath(env);
    return socketPath(QStringLiteral("codes.noa.Loomd-%1").arg(getuid()));
}

inline QString frontendSocketName()
{
    return socketPath(QStringLiteral("codes.noa.Loom-%1").arg(getuid()));
}

inline QByteArray encodeMessage(const QJsonObject &obj)
{
    return QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';
}

} // namespace loom::ipc
