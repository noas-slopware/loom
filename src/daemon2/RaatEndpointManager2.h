// The embedded RAAT endpoint (libraat-endpoint.so) for loomd without Qt
// (src/daemon/RaatEndpointManager.cpp): settings raat/{enabled,backend,name,raatflectorServer,
// raatflectorToken}, command setRaatEndpoint {patch}, status prop raatEndpoint.
//
// Threads: raat_endpoint_start() runs the endpoint on its own thread (lib.c bg_thread: init, run,
// shutdown) and waits for its init; raat_endpoint_stop() stops and joins it. The only callback is
// the log one, called on that thread (and, through log_*, on any thread the library logs from):
// warnings are written from there (Log is thread-safe), errors are posted onto the loop with
// Loop::post, like the Qt code's QueuedConnection.
#pragma once

#include "DaemonState.h"

#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"

#include <string>
#include <vector>

namespace loom::daemon2 {

class RaatEndpointManager2 {
public:
    explicit RaatEndpointManager2(DaemonState &state);
    ~RaatEndpointManager2();
    RaatEndpointManager2(const RaatEndpointManager2 &) = delete;
    RaatEndpointManager2 &operator=(const RaatEndpointManager2 &) = delete;

    // Start on boot if enabled in the settings (skipped in --dry-run).
    void startIfEnabled();
    void stop();
    void configure(const Json &patch);

    bool isRunning() const { return m_running; }
    Json state() const;

    // Called by libraat-endpoint's log callback (any thread).
    void logFromLibrary(int level, const char *msg);

private:
    void applyState();
    void publish();
    static std::string defaultName();

    DaemonState &m_state;
    loom::base::Loop &m_loop;
    bool m_enabled = false;
    bool m_running = false;
    std::string m_backend;
    std::string m_name;
    std::string m_raatflectorServer;
    std::string m_raatflectorToken;
    int m_managerPort = 0;
    int m_soodPort = 0;
    std::string m_uniqueId;
    std::string m_error;
    std::vector<loom::base::ScopedConnection> m_conns;
};

} // namespace loom::daemon2
