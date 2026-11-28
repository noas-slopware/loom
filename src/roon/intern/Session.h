// One live session on the Core's internal protocol: connection, remoting,
// object graph, keepalive, optional raw stream recording.
#pragma once

#include "Args.h"
#include "Connection.h"
#include "ObjectGraph.h"
#include "Remoting.h"

#include <QElapsedTimer>
#include <QFile>
#include <QObject>
#include <QTimer>

namespace loom::intern {

class Session : public QObject {
    Q_OBJECT
public:
    enum class State { Idle, Connecting, Loading, Ready, Closed };
    Q_ENUM(State)

    explicit Session(QObject *parent = nullptr);
    ~Session() override;

    // coreId as SOOD unique_id / registry core_id.
    void open(const QString &host, const QString &coreId, quint16 port = 9332);
    void close();

    // Record every byte in and out: "<dir> <ms since open> <hex>\n" lines.
    bool startRecording(const QString &path);

    State state() const { return m_state; }
    ObjectGraph &graph() { return m_graph; }
    Remoting &remoting() { return *m_remoting; }
    quint64 rootOid() const { return m_rootOid; }

    // The profile Sooid library calls take as their first argument.
    QByteArray profileId() const;
    // The profile library calls use; empty = the first Profile in the graph.
    void setProfileOverride(const QByteArray &id) { m_profileOverride = id; }

    // Service singleton by short type name ("Library", "Transport", ...).
    quint64 serviceOid(const QString &shortName) const;

    // Test hook for renders that click through the UI (DUXROON_DRY_RUN=1, set by --dry-run): only
    // plainly read-only methods reach the Core; anything else is logged with its argument bytes and
    // answered with status "DryRun". Deny by default: a method not on the read list never goes out.
    static bool isReadOnlyMethod(const QString &method);
        void call(quint64 oid, const QString &service, const QString &method, const QStringList &paramTypes,
              const QByteArray &args, Remoting::Callback cb, int timeoutMs = 15000);
    void callNoReply(quint64 oid, const QString &service, const QString &method, const QStringList &paramTypes,
                     const QByteArray &args);

    // Object lifetime, mirroring the official client's _CompactTable: anything not
    // reachable from the root service or a retained oid gets released with GCOBJS.
    // retain/release are refcounted; a release schedules one sweep, nothing polls.
    void retain(quint64 oid);
    void release(quint64 oid);
    void sweepNow();
    int lastSweepReleased() const { return m_lastSweepReleased; }
    int totalReleased() const { return m_totalReleased; }
    qsizetype unreachableCount() const;

    qint64 elapsedMs() const { return m_clock.elapsed(); }
    int pingsReceived() const { return m_pingsReceived; }
    int pingsSent() const { return m_pingsSent; }

signals:
    void stateChanged(State state);
    void ready();                     // root service resolved and the initial push flushed
    void closed(const QString &reason);
    void frameIn(const Frame &frame); // every inbound push (diagnostics)

private:
    void setState(State s);
    void onEstablished();
    void armKeepalive();
    void record(char dir, const QByteArray &bytes);

    Connection *m_conn = nullptr;
    Remoting *m_remoting = nullptr;
    ObjectGraph m_graph;
    State m_state = State::Idle;
    quint64 m_rootOid = 0;
    bool m_rootResolved = false;
    bool m_flushedOnce = false;   // the initial push's FLUSH has landed
    QTimer m_keepalive;
    QTimer m_sweep;
    QHash<quint64, int> m_retained;
    int m_lastSweepReleased = 0;
    int m_totalReleased = 0;
    bool m_changedSinceFlush = false;
    QElapsedTimer m_clock;
    QFile m_recording;
    QByteArray m_profileOverride;
    int m_pingsReceived = 0;
    int m_pingsSent = 0;
};

} // namespace loom::intern
