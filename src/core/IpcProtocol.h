// Shared IPC v1 constants and helpers for loomd <-> frontends (DMS, Kirigami, GTK4, CLI).
#pragma once

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QVariant>
#include <unistd.h>

#include "base/Backend.h"

namespace loom::ipc {

inline constexpr int kProtocolVersion = 1;

// Socket names without a directory live in /tmp. Qt would resolve them against $TMPDIR, so a
// frontend or daemon started with another TMPDIR (and the GTK client, which always uses /tmp)
// would miss each other and spawn a second loomd.
inline QString socketPath(const QString &name)
{
    return name.startsWith(QLatin1Char('/')) ? name : QStringLiteral("/tmp/") + name;
}

inline QString daemonSocketName(backend::Kind kind = backend::Kind::Loomd)
{
    return QString::fromStdString(backend::defaultSocket(kind));
}

inline QString frontendSocketName(backend::Kind kind = backend::Kind::Loomd)
{
    return socketPath((kind == backend::Kind::Arcd ? QStringLiteral("codes.noa.LoomArc-%1") : QStringLiteral("codes.noa.Loom-%1")).arg(getuid()));
}

inline QByteArray encodeMessage(const QJsonObject &obj)
{
    return QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';
}

} // namespace loom::ipc
