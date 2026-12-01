// SOOD: Roon's UDP discovery (port 9003, multicast 239.255.90.90 + broadcast).
// Packet layout from deep-roon-mcp's src/core/discover.ts (Apache-2.0) and
// rust-roon-api's sood.rs (MIT).
#pragma once

#include "base/Bytes.h"
#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"
#include "base/Socket.h"

#include <optional>
#include <string>
#include <vector>

namespace loom::roon2 {

using loom::base::Bytes;
using loom::base::Json;

struct CoreInfo {
    std::string uniqueId;        // == registry core_id
    std::string name;
    std::string version;
    std::string host;            // IPv4 the reply came from
    uint16_t httpPort = 9330;
    Json props;                  // everything the Core said (strings, null for "no value")
};

class Sood {
public:
    explicit Sood(loom::base::Loop &loop = loom::base::Loop::instance());
    Sood(const Sood &) = delete;
    Sood &operator=(const Sood &) = delete;

    // Send one query (multicast + broadcast + optional unicast IPs/hostnames) and collect replies for windowMs.
    void query(int windowMs = 2500, const std::vector<std::string> &unicastHosts = {});
    const std::vector<CoreInfo> &cores() const { return m_cores; }

    static Bytes buildQuery(const std::string &tid);
    // The reply's properties as a JSON object, or nullopt for anything that isn't a SOOD reply.
    static std::optional<Json> parseReply(const Bytes &datagram);

    loom::base::Signal<const CoreInfo &> coreFound;
    loom::base::Signal<> finished;

private:
    void onDatagram(const Bytes &data, const std::string &sender);

    loom::base::Loop &m_loop;
    loom::base::UdpSocket m_socket;
    loom::base::Timer m_window;
    std::vector<CoreInfo> m_cores;
    loom::base::Lifetime m_life;
};

} // namespace loom::roon2
