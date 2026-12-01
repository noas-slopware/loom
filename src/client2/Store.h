// The state a full-subscription client mirrors from loomd: props (plus the derived current zone and
// its now playing), row models (inline or paged through fetchRows), position and lyrics.
#pragma once

#include "Ipc.h"

#include "base/Signal.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace loom::client2 {

struct Model {
    std::string id;
    std::vector<std::string> roles;
    int total = 0;
    bool loading = false;
    bool known = false;               // announced by loomd (snapshot, modelReset or modelMeta)
    std::vector<Json> rows;           // null = not fetched yet
    std::map<int, uint64_t> pendingBlocks;   // block -> when asked (ms, monotonic)
    int count() const { return int(rows.size()); }
    const Json &row(int i) const;
    // Fetched: not null and not the {} loomd sends for a row it hasn't loaded.
    bool hasRow(int i) const
    {
        return i >= 0 && i < count() && !rows[size_t(i)].is_null() && !(rows[size_t(i)].is_object() && rows[size_t(i)].empty());
    }
    int loadedCount() const;
};

struct ModelChange {
    bool reset = false;   // everything may differ
    int start = 0;        // rows [start, start+n) arrived or changed
    int n = 0;            // 0 and !reset: only meta (total / loading), unless rowsEvent
    bool rowsEvent = false;   // a modelRows answer (n == 0: loomd had no rows there)
};

class Store {
public:
    explicit Store(IpcClient &ipc);

    IpcClient &ipc() { return m_ipc; }
    // Feed every IPC event here (IpcClient::onEvent).
    void handle(const std::string &event, const Json &msg);
    bool hasSnapshot() const { return m_haveSnapshot; }

    // --- props ---
    const Json &props() const { return m_props; }
    const Json &prop(const std::string &name) const;
    std::string propStr(const std::string &name) const { return base::jstr(prop(name)); }
    bool propBool(const std::string &name) const { return base::jbool(prop(name)); }
    const Json &currentZone() const { return m_currentZone; }
    const Json &nowPlaying() const;    // the current zone's nowPlaying, null when none
    // Zone by id, or by name (case-insensitive exact, then unique prefix). Null when none / ambiguous.
    const Json &findZone(const std::string &nameOrId, std::string *error = nullptr) const;

    // --- models ---
    Model *model(const std::string &id);            // created empty on first use
    const Model *findModel(const std::string &id) const;
    // Ask for the rows of [start, start+count) that are missing, in blocks of 100.
    void ensureRows(const std::string &id, int start, int count);

    // --- playback ---
    double position() const;          // interpolated while playing
    bool playing() const { return m_playing; }
    void seekLocal(double sec);
    const std::string &lyricsLrc() const { return m_lrc; }
    const std::string &lyricsPlain() const { return m_plain; }
    const std::string &lyricsSource() const { return m_lyricsSource; }

    // Change notifications. propChanged also fires for the derived "currentZone" and "nowPlaying"
    // (only when they really change, positions ignored).
    base::Signal<const std::string &> propChanged;
    base::Signal<const std::string &, const ModelChange &> modelChanged;
    // snapshot, position, lyrics, message, open, playlistDeleted, folderResolved, searchResult, state
    base::Signal<const std::string &, const Json &> event;

private:
    void setProp(const std::string &name, const Json &value, std::vector<std::string> &changed);
    void derive(std::vector<std::string> &changed);
    void applyModel(const Json &m, bool withRows);
    void applyRows(const std::string &id, int start, const Json &rows);
    void setPosition(double sec, bool playing);

    IpcClient &m_ipc;
    Json m_props = Json::object();
    Json m_currentZone;
    std::string m_zoneSig, m_npSig;
    std::map<std::string, Model> m_models;
    bool m_haveSnapshot = false;
    double m_posAnchor = 0;
    uint64_t m_posStamp = 0;
    bool m_playing = false;
    std::string m_lrc, m_plain, m_lyricsSource;
};

// A copy of v without the "position" members of zones / nowPlaying (they change every second).
Json stripPositions(const Json &v);

} // namespace loom::client2
