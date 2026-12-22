// MUSE (docs/arc-protocol.md 19): the DSP settings of the current preset, the presets and EQ presets (per profile,
// tied to outputs, synced through the cloud's POST /2/arc/sync with a 5 s debounce and a persisted queue), the output
// device and its device settings, and the OPRA headphone EQ database. The audio itself runs in player/Dsp.
//
// Prop: muse {output, presetId, preset, settings, presets, eqPresets, device, cloud}.
#pragma once

#include "Environment.h"
#include "Session.h"
#include "Store.h"

#include "base/Loop.h"
#include "base/Signal.h"
#include "ipc/PropStore.h"
#include "ipc/Server.h"
#include "player/Dsp.h"

#include <map>
#include <string>
#include <vector>

namespace arc {

class Muse {
public:
    Muse(Config &config, Store &store, Session &session, ipc::PropStore &props);
    void registerCalls(ipc::Server &server);
    void start();

    // The current preset's settings, every value filled.
    Json settings() const;
    // What the decoder runs for a track with this playback info (albumContext: played from its album, in order).
    player::DspPlan plan(const Json &playbackInfo, bool albumContext) const;

    // The output the audio goes to (the sink says when it knows): a new output selects its preset.
    // What the output in use gets for DSD ("dop": as it is, over PCM).
    std::string dsdStrategy() const;
    void setOutput(const std::string &id, const std::string &name, const std::string &icon);
    // The old Volume leveling setting (setReplayGain): off, track, album, auto.
    void setLeveling(const std::string &mode);
    std::string leveling() const;

    // The DSP output changed (settings, preset, output): what plays should be planned again.
    loom::base::Signal<> settingsChanged;

private:
    Json &state();
    const Json &cstate() const;
    std::string profile() const;
    Json *currentPreset();
    const Json *currentPresetC() const;
    Json *findPreset(const std::string &id);
    Json *findEq(const std::string &id);
    std::string selectFor(const std::string &outputId);
    void touch(Json &preset);
    void editSettings(const std::function<void(Json &settings)> &fn);
    void queueCloud(const std::string &type, const std::string &idKey, const std::string &id, const Json &data);
    void cloudSync();
    void applyCloud(const Json &reply, size_t sent);
    void publish();
    void save();
    std::string uniqueName(const std::string &base) const;

    // OPRA
    void withOpra(std::function<void(bool ok, const std::string &error)> fn);
    Json opraQuery(const Json &args) const;
    std::string opraUrl(const std::string &rel) const;

    Config &m_config;
    Store &m_store;
    Session &m_session;
    ipc::PropStore &m_props;
    Json m_output = {{"id", ""}, {"name", ""}, {"icon", "speaker"}};
    loom::base::Timer m_cloudTimer;
    bool m_syncing = false;
    bool m_startSynced = false;
    bool m_syncAgain = false;
    std::string m_cloudError;
    std::string m_cloudAt;

    struct Opra {
        std::map<std::string, Json> vendors, products, eqs;   // id -> line object
        int64_t loadedAt = 0;   // monotonic ms
        bool loading = false;
        std::vector<std::function<void(bool, const std::string &)>> waiters;
    } m_opra;
    loom::base::Lifetime m_life;
};

} // namespace arc
