// Request/response correlation, DEFMETHOD/DEFTYPE bookkeeping, PING handling.
// Ported from roon-internal-api/src/proto/remoting.ts (MIT), itself a port of
// Sooloos.Broker.Remoting.RemotingClientV2.
#pragma once

#include "Frame.h"

#include <QHash>
#include <QObject>
#include <QTimer>
#include <functional>

namespace loom::intern {

class Connection;

struct CallResult {
    QString status;            // "Success" or "" means OK
    bool success = false;
    QByteArray payload;        // the return value, after the status string
    bool transportError = false;
};

struct TypeMemberDecl {
    QString name;              // full member name as the Core knows it
    int propType = 0;
};

class Remoting : public QObject {
    Q_OBJECT
public:
    using Callback = std::function<void(const CallResult &)>;

    explicit Remoting(Connection *conn, QObject *parent = nullptr);

    void getService(const QByteArray &guid16, std::function<void(bool ok, quint64 oid, const QString &status)> cb);
    void call(quint64 oid, const QString &signature, const QByteArray &args, Callback cb, int timeoutMs = 15000);
    void callNoReply(quint64 oid, const QString &signature, const QByteArray &args);
    void ping(Callback cb);
    // GCOBJS: tell the Core we dropped these proxies. No rid, like the official client.
    void gcObjects(const QList<quint64> &oids);

    // One immutable schema per type name for the whole session.
    int defineType(const QString &typeName, const QList<TypeMemberDecl> &members);

    // Fail every in-flight request (connection is gone).
    void failAll(const QString &reason);

    int pendingCount() const { return int(m_pending.size()); }

signals:
    void pushed(const Frame &frame);   // every inbound request frame except PING
    void pingReceived();

private:
    struct Pending {
        QByteArray chunks;
        Callback cb;
        QTimer *timer = nullptr;
    };

    quint32 sendRequest(quint8 cmd, const QByteArray &body, Callback cb, int timeoutMs);
    int methodId(const QString &signature);
    void onData(const QByteArray &bytes);
    void handleFrame(const Frame &frame);
    static CallResult parseResult(const QByteArray &body);
    void sendRaw(const QByteArray &bytes);

    Connection *m_conn;
    FrameParser m_parser;
    // The replayed ConnectRequest goes out as a SENDMSG with request id 1, so our own
    // ids start after it; reusing 1 would hand its (empty) answer to our first call.
    quint32 m_rid = 1;
    QHash<quint32, Pending> m_pending;
    QHash<QString, int> m_methodIds;
    QHash<QString, std::pair<int, QList<TypeMemberDecl>>> m_types;
    int m_nextTypeId = 1;
};

} // namespace loom::intern
