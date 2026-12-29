// One live session on the Core's internal protocol: connection, remoting,
// object graph, keepalive, optional raw stream recording.
#pragma once

#include "Args.h"
#include "Connection.h"
#include "ObjectGraph.h"
#include "Remoting.h"

#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"

#include <map>
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace loom::intern2 {

class Session {
public:
    enum class State { Idle, Connecting, Loading, Ready, Closed };

    explicit Session(loom::base::Loop &loop = loom::base::Loop::instance());
    ~Session();
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;

    // coreId as SOOD unique_id / registry core_id.
    void open(const std::string &host, const std::string &coreId, uint16_t port = 9332);
    void close();

    // Record every byte in and out: "<dir> <ms since open> <hex>\n" lines.
    bool startRecording(const std::string &path);

    State state() const { return m_state; }
    ObjectGraph &graph() { return m_graph; }
    const ObjectGraph &graph() const { return m_graph; }
    Remoting &remoting() { return *m_remoting; }
    uint64_t rootOid() const { return m_rootOid; }

    // The profile Sooid library calls take as their first argument.
    Bytes profileId() const;
    // The profile library calls use; empty = the first Profile in the graph.
    void setProfileOverride(const Bytes &id) { m_profileOverride = id; }

    // Service singleton by short type name ("Library", "Transport", ...).
    uint64_t serviceOid(const std::string &shortName) const;

    // Test hook for renders that click through the UI (LOOM_DRY_RUN=1 / DUXROON_DRY_RUN=1, set by
    // --dry-run): only plainly read-only methods reach the Core; anything else is logged with its
    // argument bytes and answered with status "DryRun". Deny by default. LOOM_TEST_ZONE lets one zone's calls out (TestZone.h).
    static bool isReadOnlyMethod(const std::string &method);
    void call(uint64_t oid, const std::string &service, const std::string &method,
              const std::vector<std::string> &paramTypes, const Bytes &args, Remoting::Callback cb,
              int timeoutMs = 15000);
    void callNoReply(uint64_t oid, const std::string &service, const std::string &method,
                     const std::vector<std::string> &paramTypes, const Bytes &args);

    // Object lifetime, mirroring the official client's _CompactTable: anything not
    // reachable from the root service or a retained oid gets released with GCOBJS.
    // retain/release are refcounted; a release schedules one sweep, nothing polls.
    void retain(uint64_t oid);
    void release(uint64_t oid);
    void sweepNow();
    int lastSweepReleased() const { return m_lastSweepReleased; }
    int totalReleased() const { return m_totalReleased; }
    size_t unreachableCount() const;

    // Expires when the Session starts being destroyed (QPointer<Session> for callers that keep a
    // pointer across the event loop).
    loom::base::Guard lifeGuard() const { return m_life.guard(); }

    int64_t elapsedMs() const;
    int pingsReceived() const { return m_pingsReceived; }
    int pingsSent() const { return m_pingsSent; }

    loom::base::Signal<State> stateChanged;
    loom::base::Signal<> ready;                      // root service resolved and the initial push flushed
    loom::base::Signal<const std::string &> closed;
    loom::base::Signal<const Frame &> frameIn;       // every inbound push (diagnostics)
    // The Core's answers to our ConnectRequest, decoded (FseMessage.h): InvalidVersionResponse
    // when it refuses our version, then UpdatesChangedResponse with its own update state.
    loom::base::Signal<const loom::base::Json &> connectMessage;
    // The Core answered InvalidVersionResponse: the link stays up (so its update state keeps coming
    // and the update requests can go out, as Roon's RemoteBrokerV2 does) but never gets Ready.
    bool invalidVersion() const { return m_invalidVersion; }
    // RemoteUpdates on a refused link: "CheckForUpdatesRequest", "DownloadAndInstallRequest",
    // "DownloadAndInstallAndRelaunchRequest", "RelaunchRequest" (Sooloos.Msg.DistributedBroker).
    void sendUpdateRequest(const std::string &shortTypeName);

private:
    void setState(State s);
    void onEstablished();
    void armKeepalive();
    void record(char dir, const Bytes &bytes);
    std::vector<uint64_t> retainedRoots() const;
    bool sweepSome(uint64_t untilUsec);
    void stopSweep();

    loom::base::Loop &m_loop;
    ObjectGraph m_graph;
    std::unique_ptr<Connection> m_conn;
    std::unique_ptr<Remoting> m_remoting;
    State m_state = State::Idle;
    uint64_t m_rootOid = 0;
    bool m_rootResolved = false;
    bool m_flushedOnce = false;   // the initial push's FLUSH has landed
    bool m_invalidVersion = false;
    loom::base::Timer m_keepalive;
    loom::base::Timer m_sweep;
    enum class SweepPhase { None, Mark, Drop };
    SweepPhase m_sweepPhase = SweepPhase::None;
    bool m_sweepAgain = false;
    std::map<uint32_t, std::vector<ObjectGraph::Read>> m_dead;   // by type
    std::unordered_map<uint64_t, int> m_retained;
    int m_lastSweepReleased = 0;
    int m_totalReleased = 0;
    bool m_changedSinceFlush = false;
    std::chrono::steady_clock::time_point m_clock = std::chrono::steady_clock::now();
    FILE *m_recording = nullptr;
    Bytes m_profileOverride;
    int m_pingsReceived = 0;
    int m_pingsSent = 0;
    std::vector<loom::base::ScopedConnection> m_connections;
    loom::base::Lifetime m_life;
};

} // namespace loom::intern2
