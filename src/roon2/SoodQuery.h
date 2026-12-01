// A SOOD query for something other than a Core: Roon's client asks the same UDP discovery (port 9003)
// for Roon Bridges (RoonBridgeDiscovery.Refresh: {service_id: 5a955bb8-...}) and Roon OS devices
// (RootBase.method_scan_for_roonboxes: {who_has_service_id: ecb37afa-...}). Every 'R' reply goes to
// `reply` with the address it came from; the caller filters (Sooloos.SOOD.Connection hands the client
// every response of its transaction the same way). Packet layout as Sood.h.
#pragma once

#include "base/Bytes.h"
#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"
#include "base/Socket.h"

#include <string>
#include <utility>
#include <vector>

namespace loom::roon2 {

class SoodQuery {
public:
    explicit SoodQuery(loom::base::Loop &loop = loom::base::Loop::instance());
    SoodQuery(const SoodQuery &) = delete;
    SoodQuery &operator=(const SoodQuery &) = delete;

    // Send {props..., _tid} to multicast, broadcast and every interface's broadcast; listen windowMs.
    void query(const std::vector<std::pair<std::string, std::string>> &props, int windowMs,
               const std::vector<std::string> &unicastIpv4 = {});
    bool running() const { return m_window.isActive(); }

    static loom::base::Bytes build(const std::vector<std::pair<std::string, std::string>> &props);

    loom::base::Signal<const loom::base::Json &, const std::string &> reply;   // props, sender IPv4
    loom::base::Signal<> finished;

private:
    loom::base::Loop &m_loop;
    loom::base::UdpSocket m_socket;
    loom::base::Timer m_window;
    loom::base::Lifetime m_life;
};

} // namespace loom::roon2
