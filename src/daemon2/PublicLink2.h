// The public Extension API half of the hybrid backend without Qt (src/daemon/PublicLink.cpp):
// zones, now playing, volume, seek and transport over MOO/1 (transport:2) through moo2::MooClient.
// The pairing file is the same (QStandardPaths::StateLocation/pairing.json, ~/.local/state/Loom),
// so a pairing made by either loomd works for the other. Phase 2b's LiveSource owns it and calls
// connectTo() with each Core it finds.
#pragma once

#include "DaemonState.h"

#include "roon2/Sood.h"
#include "roon2/moo/MooClient.h"

#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace loom::daemon2 {

class PublicLink2 {
public:
    // pairingFile: default loom::base::paths::pairingFile().
    explicit PublicLink2(DaemonState &state, std::string pairingFile = {});
    ~PublicLink2();
    PublicLink2(const PublicLink2 &) = delete;
    PublicLink2 &operator=(const PublicLink2 &) = delete;

    void connectTo(const loom::roon2::CoreInfo &core);
    void forgetPairing();
    // Quit: close the link without the reconnect machinery reacting.
    void shutdown();

    // Per-host extension_id ("codes.noa.loom.<host>[.<LOOM_INSTANCE>]") so several machines never
    // knock each other off the Core; display name "Loom (<host>[, <instance>])".
    static std::string extensionId();
    static std::string displayName();

    // The Core's zone as the UI sees it (PublicLink::toUi), public for tests.
    static Json toUi(const Json &zone);

private:
    void start();
    void onRegistered();
    void onZones(const loom::moo2::Message &m);
    void publishZones();
    void publishPlayback(bool exactTick = false);
    void handleCommand(const std::string &command, const Json &args);
    Json outputOf(const std::string &outputId) const;

    DaemonState &m_state;
    std::string m_pairingFile;
    std::unique_ptr<loom::moo2::MooClient> m_moo;
    loom::roon2::CoreInfo m_core;
    bool m_haveCore = false;
    std::map<std::string, Json> m_zones;   // zone_id -> zone as the Core sent it
    std::vector<std::string> m_order;      // zone order as first seen
    loom::base::Timer m_retry;
    int m_attempt = 0;
    std::vector<loom::base::ScopedConnection> m_conns;
    loom::base::Lifetime m_life;
};

} // namespace loom::daemon2
