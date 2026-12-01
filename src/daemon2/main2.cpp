// loomd2: loomd without Qt. The services of phase 2a (IPC v1, MPRIS, the RAAT endpoint, the extension
// link) around the Roon source of phase 2b: Controller (RoonController's daemon half) and LiveSource2.
#include "daemon2/Controller.h"
#include "daemon2/Daemon2.h"
#include "daemon2/live/LiveSource2.h"

#include <memory>

#ifndef LOOM_VERSION
#define LOOM_VERSION "0.0.0"
#endif

namespace {

// main.cpp's RoonController + LiveSource pair: the controller first (it seeds every prop), then the
// source, which connects to the controller's signals before the RAAT, MPRIS and IPC services do.
class Source : public loom::daemon2::DaemonSource {
public:
    explicit Source(loom::daemon2::DaemonState &state)
        : m_controller(state)
        , m_live(state, m_controller)
    {
    }
    loom::daemon2::DaemonCommands &commands() override { return m_controller; }
    void start() override { m_live.start(); }
    void shutdown() override { m_live.shutdown(); }

private:
    loom::daemon2::Controller m_controller;
    loom::daemon2::LiveSource2 m_live;
};

} // namespace

int main(int argc, char **argv)
{
    return loom::daemon2::runDaemon(argc, argv, LOOM_VERSION, [](loom::daemon2::DaemonState &state) {
        return std::make_unique<Source>(state);
    });
}
