// Pages and library browsers from the Core, exposed as props, models and streamed events
// (docs/ipc.md "Pages"). Shapes stay the Core's: fragments by type, objects by id. Also owns the
// browse settings (ARC's BROWSING preferences) that every Core request carries.
#pragma once

#include "Session.h"
#include "Store.h"

#include "base/Signal.h"

#include "ipc/Models.h"
#include "ipc/PropStore.h"
#include "ipc/Server.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace arc {

Json defaultBrowseSettings();
Json defaultFocusCriteria();
// The localization choices ARC offers (remote_config / translation_helpers defaults).
const std::vector<std::string> &browseLanguages();
const std::vector<std::string> &browseContentSources();
std::string localTimeIso();   // ISO 8601 with the local offset

class Library {
public:
    Library(Session &session, Store &store, ipc::PropStore &props, ipc::ModelStore &models, ipc::Server &server);
    void registerCalls(ipc::Server &server);

    // The browse settings changed (languages, text sources, sort names ...): what was read before is outdated. Whoever keeps
    // the Core's objects reads them again; the open pages are asked for again right after. Offline, once the Core is back.
    loom::base::Signal<> outdated;

    // The browseSettings object every Core request carries (the 8 keys ARC sends), from the stored preferences.
    Json browseSettings() const;

    struct Browser {
        std::string sort;
        Json sorted = Json::object();   // key -> {primarySort, fallbackSort, ascendingIndex, descendingIndex}
        Json filter = Json::object();
        Json extra = Json::object();    // focus_query_info, is_download_supported ...
        bool descending = false;
        std::vector<std::string> shown;   // the rows of the last render
    };
    // POST /pages/<kind>browser: every order the Core has, the text filter keys and the rest. A newer request with the same
    // `key` cancels it. Offline: what is downloaded, by title.
    void loadBrowser(const std::string &key, const std::string &kind, const Json &focus,
                     std::function<void(bool ok, const std::string &error, std::shared_ptr<Browser> browser)> done);

    // A page read aside, without its prop: {fragments, objects}.
    void readPage(const std::string &kind, const Json &args, std::function<void(bool ok, const Json &pageOrError)> done);
    // POST /metadata for ids; objects by id (images expanded).
    void fetchObjects(const std::vector<std::string> &ids, std::function<void(bool ok, const Json &objects)> done);
    // Lite tracks for ids in order (POST /tracks).
    void fetchTracks(const std::vector<std::string> &ids, std::function<void(bool ok, const Json &tracks)> done);
    // The ids an open browser shows, in its current sort and filter (empty when it is not open).
    std::vector<std::string> browserIds(const std::string &kind) const;
    // Lite objects seen in pages and fetches (null when unknown).
    Json cachedObject(const std::string &id) const;
    void rememberObject(const std::string &id, const Json &obj);
    // Offline: the downloaded objects a library browser shows (albums).
    std::function<Json(const std::string &kind)> offlineObjects;
    // Where pages loaded online are kept (one file per page and request) so Offline mode can show them again, like ARC
    // shows the Home and searches it loaded before. Empty: no cache.
    std::string pageCacheDir;
    // Offline: whether a track plays from a download (cached pages mark the others "unavailable").
    std::function<bool(const std::string &trackId)> trackDownloaded;
    // Offline: a page kept with a download (kind, openPage args) -> the fragments, or nothing.
    std::function<std::optional<Json>(const std::string &kind, const Json &args)> offlinePage;

private:
    struct Running {
        uint64_t handle = 0;
        uint64_t seq = 0;
        std::shared_ptr<bool> wentOffline;   // set when the session went offline while it waited
    };
    std::function<void(CoreReply &)> withObjects(const std::string &list, ipc::Reply reply);
    void openPage(const std::string &kind, const Json &args, ipc::Reply reply);
    // Ids an artist or album page refers to without carrying their objects (read with /metadata before it completes).
    std::vector<std::string> missingRefs(const std::string &kind, const Json &page) const;
    std::string pageCachePath(const std::string &kind, const Json &args) const;
    void openBrowser(const Json &args, ipc::Reply reply);
    void renderBrowser(const std::string &kind);
    std::pair<std::string, std::string> rowText(const std::string &kind, const std::string &id, const Json &keys) const;
    void fillBrowserObjects(const std::string &kind);
    std::set<std::string> m_filling;   // browsers with an object batch on the way
    void cancelRunning(const std::string &key);
    void setBrowseSettings(const Json &args, ipc::Reply reply);
    void publishBrowseSettings();
    void refresh();
    bool m_refreshLater = false;   // changed while offline

    Session &m_session;
    Store &m_store;
    ipc::PropStore &m_props;
    ipc::ModelStore &m_models;
    ipc::Server &m_server;
    std::map<std::string, Running> m_running;   // by page kind
    uint64_t m_seq = 0;
    std::map<std::string, uint64_t> m_latestSeq;   // the newest openPage per kind (a late /metadata fill checks it)
    // ARC's per-browser preferences (sort, ascending, requireIsClassical, randomSortSeed), kept in state.json.
    Json browserPref(const std::string &kind) const;
    void setBrowserPref(const std::string &kind, const Json &changes);
    std::map<std::string, Browser> m_browsers;
    void remember(const std::string &id, const Json &obj);
    std::map<std::string, Json> m_objects;
    loom::base::Lifetime m_life;
};

} // namespace arc
