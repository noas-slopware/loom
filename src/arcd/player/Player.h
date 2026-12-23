// arcd's own player: the queue (play now / next / end, shuffle, repeat), track resolution
// (Core /playback/info + cloud playbackuri), decoding and output, gapless prefetch of the next
// track, seeking, ReplayGain, play history (/sync playHistory with ranges) and Continue Listening
// reports, Roon Radio (sessions on arcd's own ARC zone only). Props: player, nowPlaying, continueListening, radio;
// model: queue; event: position.
#pragma once

#include "AudioQueue.h"
#include "Decoder.h"
#include "Outputs.h"
#include "Sink.h"

#include "arc/Config.h"
#include "arc/Downloads.h"
#include "arc/Environment.h"
#include "arc/Muse.h"
#include "arc/History.h"
#include "arc/Images.h"
#include "arc/Library.h"
#include "arc/Session.h"
#include "arc/Store.h"
#include "arc/Sync.h"
#include "base/Loop.h"
#include "base/Signal.h"
#include "ipc/Models.h"
#include "ipc/PropStore.h"
#include "ipc/Server.h"

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace arc::player {

using loom::base::Json;

// FFmpeg's codec name of a lossless format.
bool losslessCodec(const std::string &codec);

class Player {
public:
    Player(Config &config, Store &store, Session &session, Library &library, SyncManager &sync, Images &images,
           ipc::PropStore &props, ipc::ModelStore &models, ipc::Server &server);
    ~Player();
    void registerCalls(ipc::Server &server);
    // MUSE (the DSP plan per track), downloads (offline files) and the network (streaming quality).
    void attach(Muse *muse, Downloads *downloads, Environment *env, Outputs *outputs);
    Outputs *outputs() const { return m_outputs; }

    // Transport (also for MPRIS).
    void play(const Json &tracks, int index, double start, const Json &context);
    void next();
    void previous();
    void pause();
    void resume();
    void playPause();
    void stop();
    void seek(double seconds);
    void setShuffle(bool on);
    void setRepeat(const std::string &mode);

    std::string state() const { return m_state; }   // stopped, buffering, playing, paused
    double position() const;
    const Json &nowPlaying() const { return m_now; }
    bool shuffle() const { return m_shuffle; }
    std::string repeat() const { return m_repeat; }
    bool canNext() const;
    bool canPrevious() const { return !m_order.empty(); }
    // An image path for the current track's art (fetched in the background); "" until there.
    std::string artPath() const { return m_artPath; }

    loom::base::Signal<> changed;                // state, now playing, shuffle, repeat
    loom::base::Signal<double> seeked;

private:
    struct Item {
        uint64_t uid = 0;
        std::string trackId;
        Json meta;   // TrackLite when known
        bool fromRadio = false;   // came from a Roon Radio session (playedHow "radio")
        uint64_t radioGen = 0;    // the session it came from (Radio::gen)
    };
    struct Playing {
        uint64_t serial = 0;
        uint64_t uid = 0;
        int orderPos = -1;      // -1: a radio track not in the queue yet (it joins when it starts)
        TrackJob job;
        bool resolved = false;
        bool started = false;
        bool reported = false;
        bool failed = false;    // its stream ended in an error: play starts it again where it was
        PlayRanges ranges;
        double length = 0;      // seconds (meta, else decoded)
        std::string startedAt;
        Json info = Json::object();
        Json playbackInfo = Json::object();
    };

    void play(const Json &tracks, int index, double start, const Json &context, bool keepRadio);
    void startAt(int orderPos, double start, bool paused = false);
    void resolve(const Item &item, uint64_t serial, double start, std::function<void(bool ok, const std::string &err, bool unplayable)> done);
    // What a track plays from now: /playback/info and the cloud's playback URIs, asked together.
    struct Stream {
        std::string error;        // empty = fine
        bool unplayable = false;  // the error is the track's, not the network's
        Json info;
        std::string media;        // the file's URL, or the one __PLAYBACK_URI__ stands for
        HlsPlaylist playlist;     // when the Core transcodes
        std::vector<std::string> uris() const;
    };
    void fetchStream(const std::string &trackId, const std::string &playbackId, const std::string &quality, std::function<void(Stream)> done);
    void prefetchNext();
    std::optional<int> nextOrderPos() const;
    void onTrackStarted(uint64_t serial, double pos);
    void onTrackFinished(uint64_t serial);
    void onStreamFinished();
    void onDecodeError(uint64_t serial, const std::string &err, bool unplayable);
    uint64_t m_renewAfterMs = 20 * 60 * 1000;   // StreamLease
    void finishHistory(uint64_t serial, double endPos);
    void setState(const std::string &s);
    void publish();
    void publishQueue();
    void tick();
    void reportSession();
    void selectContinueListening(ipc::Reply reply);
    void continueFrom(ipc::Reply reply);
    void dismissContinueListening(ipc::Reply reply);
    void playFolder(const Json &args, ipc::Reply reply);
    void ensureMeta(const Item &item);
    void fillQueueMeta();
    void refreshQueueMeta();
    void saveQueue();
    void saveQueueSoon();
    void restoreQueue();

    // ---- Roon Radio (docs/arc-protocol.md 5.5 and 7.4)
    struct Radio {
        bool autoOn = true;            // the queue's "Roon Radio" switch (ARC's autoRadioEnabled, default on)
        bool limitToLibrary = false;
        bool filterExplicit = false;
        std::string state = "off";     // off, starting, active
        bool autoSession = false;      // started because the queue ran out
        std::string sessionId;
        bool feedback = false;         // the session takes thumbs and feedback
        Json seed;                     // {type, objectId} for Continue Listening's radioSeed
        Json description;
        std::deque<Json> buffer;       // TrackLites the session sent, not in the queue yet
        bool requesting = false;
        bool ended = false;            // the session has no more tracks
        uint64_t gen = 0;              // bumped per session; answers for an older one are dropped
        uint64_t failedFor = 0;        // queue uid whose auto radio failed (not tried again for it)
        std::string error;
    };
    void radioNew(const std::string &type, const std::string &objectId, bool preplay,
                  std::function<void(bool ok, const Json &reply, const std::string &error)> done);
    void radioOp(const std::string &sessionId, const std::string &op, const Json &body);
    void startRadio(const std::string &type, const std::string &objectId, ipc::Reply reply);
    void startAutoRadio();
    void radioRequestMore();
    void endRadio();
    void publishRadio();
    void saveRadioSettings();
    void radioTake(const std::string &trackId, ipc::Reply reply);
    void moveInQueue(const std::vector<std::string> &ids, const std::string &relativeTo, bool after);
    int orderOf(const std::string &uid) const;   // a queue row's place, by its id
    void settleOrder();
    void nextMayDiffer();
    bool radioCanContinue() const;
    Json radioTracks(const Json &reply) const;
    int takeRadioIntoQueue();
    void returnRadioPrefetch();
    bool dropPrefetched();
    bool prefetchedIsRadio() const;
    void addTracks(const Json &tracks, const std::string &mode);
    // A library list's header Play now / Shuffle (albums, tracks, downloads): the first album plays at once, the rest
    // follow album by album while nothing else replaced the queue.
    void playList(const std::string &kind, const std::vector<std::string> &view, bool shuffle, ipc::Reply reply);
    void playStation(const Json &args, ipc::Reply reply);
    void appendAlbums(std::shared_ptr<std::vector<std::string>> albums, size_t next, uint64_t job);
    uint64_t m_listJob = 0;
    std::vector<Item> itemsFrom(const Json &tracks) const;
    void rebuildOrder(int keepItem);
    void saveSettings();
    Playing *current();
    const Item *itemByUid(uint64_t uid) const;
    int itemIndex(uint64_t uid) const;

    Config &m_config;
    Store &m_store;
    Session &m_session;
    Library &m_library;
    SyncManager &m_sync;
    Images &m_images;
    ipc::PropStore &m_props;
    ipc::ModelStore &m_models;
    ipc::Server &m_server;
    loom::base::Loop &m_loop;

    AudioQueue m_queue;
    std::unique_ptr<Decoder> m_decoder;
    std::unique_ptr<Sink> m_sink;

    std::vector<Item> m_items;
    std::vector<int> m_order;   // play order: indices into m_items
    int m_cur = -1;             // position in m_order
    uint64_t m_nextUid = 0;
    Json m_context = Json::object();
    bool m_shuffle = false;
    std::string m_repeat = "off";
    // Streaming quality (Settings, PLAYBACK): "Automatically pick best quality", else per network.
    bool m_qualityAuto = true;
    std::string m_wifiQuality = "original";
    std::string m_volumeLeveling = "auto";   // Settings' Volume leveling (ARC's device preference)
    std::string m_cellularQuality = "lossyHigh";
    std::string quality() const;   // what the next track asks for
    void replan();                 // MUSE changed: the playing track again with the new chain
    bool planJob(Playing &p);
    Json pipeline(const Playing &p) const;
    Json outputStage(const Playing &p) const;
    Muse *m_muse = nullptr;
    Downloads *m_downloads = nullptr;
    Environment *m_env = nullptr;

    std::map<uint64_t, Playing> m_playing;   // by serial
    uint64_t m_serial = 0;
    uint64_t m_current = 0;      // serial on (or about to be on) the speaker
    uint64_t m_prefetched = 0;   // serial queued after the current one, 0 = none yet
    bool m_prefetchedEnd = false;
    std::string m_state = "stopped";
    Json m_now = Json::object();
    std::string m_artPath;
    double m_pausedPos = 0;
    void outputLost(const std::string &why);
    bool startSink();              // false: the picked output isn't there (said so, and paused)
    Outputs *m_outputs = nullptr;
    double m_restoredPos = -1;     // a queue restored at start: Play resumes it here
    bool m_queueSaveQueued = false;
    Radio m_radio;
    std::set<std::string> m_metaAsked;   // track ids whose TrackLite was fetched for nowPlaying
    loom::base::Timer m_tick;
    loom::base::Lifetime m_life;
};

} // namespace arc::player
