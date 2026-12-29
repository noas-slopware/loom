// Request/response correlation, DEFMETHOD/DEFTYPE bookkeeping, PING handling.
// Ported from roon-internal-api/src/proto/remoting.ts (MIT), itself a port of
// Sooloos.Broker.Remoting.RemotingClientV2.
#pragma once

#include "Frame.h"

#include "base/Loop.h"
#include "base/Signal.h"

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace loom::intern2 {

class Connection;

struct CallResult {
    std::string status;        // "Success" or "" means OK
    bool success = false;
    Bytes payload;             // the return value, after the status string
    bool transportError = false;
    bool unanswered = false;   // the time ran out: whether the Core did it is not known
};

struct TypeMemberDecl {
    std::string name;          // full member name as the Core knows it
    int propType = 0;
};

class Remoting {
public:
    using Callback = std::function<void(const CallResult &)>;

    explicit Remoting(Connection &conn, loom::base::Loop &loop = loom::base::Loop::instance());
    ~Remoting();
    Remoting(const Remoting &) = delete;
    Remoting &operator=(const Remoting &) = delete;

    void getService(const Bytes &guid16, std::function<void(bool ok, uint64_t oid, const std::string &status)> cb);
    void call(uint64_t oid, const std::string &signature, const Bytes &args, Callback cb, int timeoutMs = 15000);
    void callNoReply(uint64_t oid, const std::string &signature, const Bytes &args);
    void ping(Callback cb);
    // GCOBJS: tell the Core we dropped these proxies. No rid, like the official client.
    void gcObjects(const std::vector<uint64_t> &oids);
    // SENDMSG without a rid: a Sooloos.Msg message the Core needs no answer to (RemoteUpdates'
    // CheckForUpdatesRequest and friends while the Core refuses our version).
    void sendMessage(const Bytes &fseMessage);

    // One immutable schema per type name for the whole session.
    int defineType(const std::string &typeName, const std::vector<TypeMemberDecl> &members);

    // Fail every in-flight request (connection is gone).
    void failAll(const std::string &reason);

    int pendingCount() const { return int(m_pending.size()); }

    loom::base::Signal<const Frame &> pushed;   // every inbound request frame except PING
    // Every answer to the replayed ConnectRequest (rid 1): ConnectResponse, InvalidVersionResponse,
    // UpdatesChangedResponse, DisconnectedResponse, as FSE message bytes (FseMessage.h).
    loom::base::Signal<const Bytes &> connectReply;
    loom::base::Signal<> pingReceived;

private:
    struct Pending {
        Bytes chunks;
        Callback cb;
        std::unique_ptr<loom::base::Timer> timer;
    };

    uint32_t sendRequest(uint8_t cmd, const Bytes &body, Callback cb, int timeoutMs);
    int methodId(const std::string &signature);
    void onData(const Bytes &bytes);
    void handleFrame(const Frame &frame);
    static CallResult parseResult(const Bytes &body);
    void sendRaw(const Bytes &bytes);

    Connection &m_conn;
    loom::base::Loop &m_loop;
    FrameParser m_parser;
    // The replayed ConnectRequest goes out as a SENDMSG with request id 1, so our own
    // ids start after it; reusing 1 would hand its (empty) answer to our first call.
    uint32_t m_rid = 1;
    std::unordered_map<uint32_t, Pending> m_pending;
    std::unordered_map<std::string, int> m_methodIds;
    std::unordered_map<std::string, std::pair<int, std::vector<TypeMemberDecl>>> m_types;
    int m_nextTypeId = 1;
    loom::base::ScopedConnection m_dataConn;
    loom::base::ScopedConnection m_closedConn;
    loom::base::Lifetime m_life;
};

} // namespace loom::intern2
