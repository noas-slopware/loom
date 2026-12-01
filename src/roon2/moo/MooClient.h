// Roon's public Extension API: MOO/1 over a WebSocket (ws://<core>:<http_port>/api).
// Message layout per rust-roon-api's moo.rs (MIT):
//   MOO/1 <VERB> <name>\nRequest-Id: <n>\n[Content-Length: <len>\nContent-Type: application/json\n]\n<body>
// VERB is REQUEST (name = service/method), CONTINUE or COMPLETE (name = status).
// Pairing: registry:1/info, then registry:1/register (with a saved token); the Core
// answers CONTINUE Registered {core_id, token} once the extension is enabled in
// Roon's Settings > Extensions. We provide ping:1 and status:1, require transport:2.
#pragma once

#include "base/Bytes.h"
#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"
#include "base/WebSocket.h"

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace loom::moo2 {

using loom::base::Bytes;
using loom::base::Json;

struct Message {
    std::string verb;      // REQUEST, CONTINUE, COMPLETE
    std::string name;      // "Success", "Changed", ... or "service/method" for REQUEST
    int requestId = -1;
    Json body = Json::object();
};

// body nullptr = no body (no Content-* headers).
Bytes encode(const std::string &verb, const std::string &name, int requestId, const Json *body);
std::optional<Message> decode(const Bytes &frame);

class MooClient {
public:
    enum class State { Idle, Connecting, WaitingForApproval, Registered, Closed };

    struct ExtensionInfo {
        std::string extensionId, displayName, displayVersion, publisher, email, website, description;
    };
    using Callback = std::function<void(const Message &)>;

    // statePath: the pairing file (tokens per core), e.g. loom::base::paths::pairingFile().
    MooClient(ExtensionInfo info, std::string statePath, loom::base::Loop &loop = loom::base::Loop::instance());
    ~MooClient();
    MooClient(const MooClient &) = delete;
    MooClient &operator=(const MooClient &) = delete;

    void open(const std::string &host, uint16_t port);
    void close();
    State state() const { return m_state; }
    std::string coreId() const { return m_coreId; }
    std::string coreName() const { return m_coreName; }

    // Every CONTINUE and the final COMPLETE for this request go to cb.
    int request(const std::string &name, const Json &body, Callback cb = {});
    void setStatus(const std::string &message, bool isError);

    loom::base::Signal<State> stateChanged;
    loom::base::Signal<const std::string &, const std::string &> registered;   // coreId, coreName
    loom::base::Signal<const std::string &> closed;

private:
    void onBinary(const Bytes &frame);
    void onServerRequest(const Message &m);
    void reply(int requestId, const std::string &verb, const std::string &name, const Json &body);
    void startRegistration();
    void setState(State s);
    std::string loadToken(const std::string &coreId) const;
    void saveToken(const std::string &coreId, const std::string &token);

    ExtensionInfo m_info;
    std::string m_statePath;
    loom::base::WsClient m_ws;
    State m_state = State::Idle;
    int m_nextId = 0;
    std::unordered_map<int, Callback> m_pending;
    std::string m_coreId, m_coreName;
    std::string m_statusMessage;
    bool m_statusError = false;
    std::vector<int> m_statusSubscriptions;
    loom::base::Lifetime m_life;
};

} // namespace loom::moo2
