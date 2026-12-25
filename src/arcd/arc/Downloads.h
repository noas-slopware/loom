// Downloads and Smart Downloads (docs/arc-protocol.md 16, 17): albums and playlists downloaded track by track over
// ETDP, kept under $XDG_DATA_HOME/arc/downloads/<coreId>-<userId>/ with each track's playback info (offline gain and
// signal path), the album / playlist page and the cover, so they play and show without the Core. Completion and
// removal reach the Core as downloadCompleted / downloadRemoved /sync mutations. Smart Downloads asks the Core's
// POST /download/smart what to add and remove within the storage budget.
//
// Props: downloads; model: downloads (one row per album / playlist).
#pragma once

#include "Environment.h"
#include "Images.h"
#include "Library.h"
#include "Session.h"
#include "Store.h"
#include "Sync.h"

#include "base/Loop.h"
#include "base/Signal.h"
#include "ipc/Models.h"
#include "ipc/PropStore.h"
#include "ipc/Server.h"

#include <cstdio>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>

namespace arc {

// ETDP (16.3): "meta" | "data" | "end " + 32-bit big-endian length + payload. Feed the byte stream in any pieces.
class EtdpParser {
public:
    enum class Kind { Meta, Data, End };
    // false: a framing error (unknown type, a second meta, data before meta, bytes after end), or onPacket said stop.
    bool feed(std::string_view bytes, const std::function<bool(Kind, std::string_view payload)> &onPacket);
    bool ended() const { return m_end; }
    bool sawMeta() const { return m_meta; }

private:
    std::string m_buf;
    bool m_meta = false;
    bool m_end = false;
};

class Downloads {
public:
    Downloads(Config &config, Store &store, Session &session, Library &library, SyncManager &sync, Images &images,
              Environment &env, ipc::PropStore &props, ipc::ModelStore &models);
    ~Downloads();
    void registerCalls(ipc::Server &server);
    void start();

    // A completed download of the track: {path, playbackInfo, meta, track}, or null.
    Json localTrack(const std::string &trackId) const;
    // The downloaded item's tracks (TrackLites, completed ones), in order; empty when it is not downloaded.
    Json itemTracks(const std::string &objectType, const std::string &objectId) const;
    // Every completed item (objectType, objectId), newest download first.
    std::vector<std::pair<std::string, std::string>> completedItems() const;
    // The page cached with a downloaded album or playlist (the fragments as the Core sent them), for offline use.
    std::optional<Json> cachedPage(const std::string &kind, const Json &args) const;
    // The downloaded objects for an offline library browser ("albums": the downloaded albums).
    Json offlineObjects(const std::string &kind) const;

    loom::base::Signal<> changed;

private:
    struct Active;
    std::string root() const;
    void load();
    void offerObjects();
    void saveIndex();
    void publish();
    void schedulePump();
    void pump();
    std::string blockedReason(const Json &item) const;   // why the queue waits ("" = it may run)
    void prepare(const std::string &key);
    void fetchDetails(const std::string &key);   // the stored page, its cover, the tracks' TrackLites
    void cachePage(const std::string &key);
    void waitForDetails(const std::string &key);
    void detailDone(const std::string &key, bool ok, const std::string &error);
    void downloadTrack(const std::string &key, const std::string &trackId);
    void finishTrack(bool ok, bool permanent, const std::string &error);
    void completeItem(const std::string &key);
    void cancelActive();
    void request(const std::string &type, const std::string &id, const std::string &mode, bool force, ipc::Reply reply);
    void remove(const std::string &key, const std::string &reason, bool sendMutation = true);
    void removeFile(const std::string &trackId);
    Json storage() const;
    int64_t smartBytes() const;
    int64_t totalBytes() const;
    bool manualPending() const;

    // Smart Downloads (17)
    void smartRequest(bool force, bool retried = false);
    std::string smartBlocked() const;
    void armSmartTimer();
    void smartEstimate(ipc::Reply reply);
    void smartTurnOff();

    Config &m_config;
    Store &m_store;
    Session &m_session;
    Library &m_library;
    SyncManager &m_sync;
    Images &m_images;
    Environment &m_env;
    ipc::PropStore &m_props;
    ipc::ModelStore &m_models;
    std::string m_root;
    Json m_index = Json::object();   // {items: {key: item}, tracks: {trackId: track}, order: [key...]}
    std::unique_ptr<Active> m_active;
    std::set<std::string> m_fetching;   // "page <key>" | "tracks <key>": details on their way
    bool m_pumpQueued = false;
    bool m_paused = false;
    std::string m_state = "operational";
    Json m_estimate;                 // /download/library/estimatedsize
    bool m_smartRunning = false;
    int64_t m_smartAttemptMs = 0;
    int64_t m_progressAt = 0;
    std::string m_smartResult;
    loom::base::Timer m_smartTimer;
    loom::base::Timer m_retryTimer;
    loom::base::Lifetime m_life;
};

} // namespace arc
