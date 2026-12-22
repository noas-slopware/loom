// The Core's POST /sync (docs/arc-protocol.md 7.2, 9, 11.4): token-based incremental state
// (profiles, playlists, tags, recents, markers ...) and the way mutations reach the Core
// (playHistory, recent, markers ...). Pending mutations survive restarts until the Core took them.
#pragma once

#include "Session.h"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "ipc/Models.h"
#include "ipc/PropStore.h"
#include "ipc/Server.h"

namespace arc {

class SyncManager {
public:
    SyncManager(Session &session, Store &store, ipc::PropStore &props, ipc::ModelStore &models);
    void registerCalls(ipc::Server &server);

    // Queue a mutation (mutationType + fields; timestamp added when missing) and sync soon.
    void addMutation(Json mutation, int delayMs = 2000);
    void addMutations(Json list, int delayMs = 2000);
    void syncNow(std::function<void(bool ok, const std::string &error)> done = {});
    // Delete a recent (search history entry); a pending one is dropped before it reaches the Core.
    void deleteRecent(const std::string &recentId);
    // The sync token the Core keeps this client's state under (Smart Downloads sends it), "" before the first /sync.
    std::string token() const { return loom::base::jstr(m_state, "token"); }
    bool hasPending(const std::string &mutationType) const;
    // After a successful /sync with nothing left to send; reset = the Core did not know the token (it starts over).
    loom::base::Signal<bool> synced;
    // Reads objects (/metadata) for the search recents' pictures and names; set by main (Library::fetchObjects).
    std::function<void(const std::vector<std::string> &ids, std::function<void(bool ok, const Json &objects)> done)> fetchObjects;

private:
    void run();
    void apply(const Json &reply);
    void publish();
    void loadState();
    bool saveState();   // false: the file was not written
    Json &pendingFor(const std::string &coreId);
    const Json &pendingOf(const std::string &coreId) const;
    // What makes two search recents the same search: the text, or the tapped object.
    static std::string searchKey(const Json &recentOrMutation);
    // Fills a search recent's objectType, objectId, title, subtitle and imageUri. False: its object cannot be read
    // (ARC skips it). An object not read yet goes into `want` and the row stays without a title until it arrives.
    bool describeSearch(Json &row, std::vector<std::string> &want) const;

    Session &m_session;
    Store &m_store;
    ipc::PropStore &m_props;
    ipc::ModelStore &m_models;
    std::string m_coreId;
    Json m_state = Json::object();   // {token, sections: {name: {id: item}}, markers: [...], profileSettings}
    bool m_running = false;
    bool m_sawReset = false;
    bool m_again = false;
    size_t m_sending = 0;                     // pending mutations in the /sync that is out
    std::vector<std::string> m_dropSearches;  // searchKey()s deleted while their mutation was out
    std::vector<std::function<void(bool, const std::string &)>> m_waiters;
    std::map<std::string, Json> m_searchObjects;   // the search recents' objects, as read
    std::set<std::string> m_searchUnreadable;      // ids the Core answered without an object
    std::set<std::string> m_searchAsked;           // ids being read
    loom::base::Timer m_timer;
    loom::base::Lifetime m_life;
};

} // namespace arc
