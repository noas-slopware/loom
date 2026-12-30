// Store: the loomd IPC client plus the state it mirrors (props, row models, position, lyrics),
// with change listeners that disconnect themselves when the widget that owns them goes away.
#pragma once

#include "LoomIpcClient.h"
#include "json.h"

#include <gio/gio.h>
#include <gtk/gtk.h>

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace loom::gtk {

class Store;

// --- GListModel over a Store model (lazy rows) -----------------------------------------------
// Items are LoomRow objects; a row not fetched yet is a LoomRow with a null object and asking for
// it requests its block, after which the model emits items-changed for the rows that arrived.
G_DECLARE_FINAL_TYPE(LoomRow, loom_row, LOOM, ROW, GObject)
JsonObject *loom_row_get(LoomRow *row);   // nullptr while loading
guint loom_row_index(LoomRow *row);

G_DECLARE_FINAL_TYPE(LoomRowList, loom_row_list, LOOM, ROW_LIST, GObject)
// sectionRole: when set, consecutive rows with the same value of that role form a section
// (GtkSectionModel), e.g. the queue's "played".
LoomRowList *loom_row_list_new(Store *store, const std::string &modelId, const std::string &sectionRole = {});

struct Model {
    std::string id;
    int total = 0;
    bool loading = false;
    bool known = false;                      // the daemon announced it
    std::vector<JsonObject *> rows;          // nullptr = not fetched yet
    std::set<int> pendingBlocks;
    int loadedCount() const;
    JsonObject *row(int i) const { return i >= 0 && i < int(rows.size()) ? rows[size_t(i)] : nullptr; }
    int count() const { return int(rows.size()); }
};

// What changed in a model: reset (everything), or rows [start, start+n) arrived/changed,
// or only meta (loading/total) when n == 0 and !reset.
struct ModelChange {
    bool reset = false;
    int start = 0;
    int n = 0;
    int oldCount = 0;
};

class Store {
public:
    Store();

    LoomIpcClient &ipc() { return m_ipc; }
    void start();
    bool connected() const { return m_connected; }

    // --- which daemon (base/Backend.h) ---
    void setArcMode();                   // before start(): this frontend is Loom ARC and talks to arcd
    bool arcMode() const { return m_ipc.kind() == backend::Kind::Arcd; }
    // What the daemon can do (its hello; until then what its mode always has). Prop "features" fires when that changes.
    bool feature(const std::string &name) const;
    // A call with an answer: done(ok, result or reason).
    void request(const std::string &method, const J &args, LoomIpcClient::ReplyCallback done);

    // --- props ---
    JsonNode *prop(const std::string &name) const;   // nullptr when missing/null
    JsonObject *propObj(const std::string &name) const { return jobj(prop(name)); }
    JsonArray *propArr(const std::string &name) const { return jarr(prop(name)); }
    std::string propStr(const std::string &name) const { return jstr(prop(name)); }
    bool propBool(const std::string &name, bool def = false) const { return jbool(prop(name), def); }
    // `prefs.<name>` with a default.
    bool pref(const char *name, bool def) const;
    std::string prefStr(const char *name, const std::string &def) const;

    // Calls fn now (when callNow) and on every change of the prop; disconnected when owner is
    // finalized. owner may be nullptr for app-lifetime listeners.
    void watch(gpointer owner, const std::string &prop, std::function<void()> fn, bool callNow = true);
    void watchMany(gpointer owner, std::initializer_list<const char *> props, std::function<void()> fn, bool callNow = true);
    // Events: "message" "open" "folderResolved" "playlistDeleted" (msg object), "lyrics",
    // "connection", "tick" (position timer while playing), "position" (any position update).
    void onEvent(gpointer owner, const std::string &event, std::function<void(JsonObject *)> fn);
    void watchModel(gpointer owner, const std::string &id, std::function<void(const ModelChange &)> fn);

    // --- models ---
    Model *model(const std::string &id);   // created empty on first use
    void ensureRows(const std::string &id, int start, int count);
    void ensureAll(const std::string &id);
    GListModel *list(const std::string &id, const std::string &sectionRole = {});   // shared adapter (owned by Store)

    // --- commands ---
    void call(const std::string &method, const J &args = J());
    // A call whose outcome comes in prop callResult {call, seq, ok, text}: done runs once with it, or with (false, "") when loomd goes
    // away first; not at all once owner is gone.
    void callAnswered(gpointer owner, const std::string &method, const J &args, std::function<void(bool ok, const std::string &text)> done);
    std::function<void(const std::string &method, JsonObject *args)> onCall;   // sees every command sent (the "Added to ..." toasts)
    void setProp(const std::string &name, const Jv &value);
    void setSetting(const std::string &key, const Jv &value);
    void fetchRows(const std::string &id, int start, int count);

    // --- playback ---
    double position() const;            // seconds, interpolated while playing
    bool playing() const { return m_playing; }
    void seekLocal(double seconds);     // optimistic anchor after a seek
    const std::string &lyricsLrc() const { return m_lrc; }
    const std::string &lyricsPlain() const { return m_plain; }
    const std::string &lyricsSource() const { return m_lyricsSource; }

    // --- derived ---
    JsonObject *currentZone() const { return propObj("currentZone"); }
    JsonObject *nowPlaying() const { return propObj("nowPlaying"); }
    JsonObject *currentOutput() const;   // the zone's first output

private:
    struct Listener {
        guint id;
        std::string key;
        std::function<void()> fn;
        std::function<void(JsonObject *)> evfn;
        std::function<void(const ModelChange &)> mfn;
        bool dead = false;
    };
    guint addListener(gpointer owner, Listener l);
    void removeListener(guint id);
    void fire(const std::string &key);
    void fireEvent(const std::string &key, JsonObject *msg);
    void fireModel(const std::string &id, const ModelChange &c);
    void compact();
    static void onOwnerGone(gpointer data, GObject *where);

    void onMessage(const std::string &ev, JsonObject *msg);
    void setPropNode(const std::string &name, JsonNode *value);   // copies value
    void deriveZone();
    void applyModel(JsonObject *msg, bool withRows);
    void applyRows(const std::string &id, int start, JsonArray *rows);
    void setPosition(double sec, bool playing);
    void updateTick();

    LoomIpcClient m_ipc;
    std::unordered_map<std::string, bool> m_features;
    void setFeatures(const std::vector<std::pair<std::string, bool>> &list);
    bool m_connected = false;
    std::unordered_map<std::string, JsonNode *> m_props;
    std::unordered_map<std::string, std::string> m_derivedText;
    std::unordered_map<std::string, std::unique_ptr<Model>> m_models;
    std::unordered_map<std::string, GListModel *> m_lists;
    std::vector<std::unique_ptr<Listener>> m_listeners;
    guint m_nextId = 1;
    int m_firing = 0;
    guint64 m_batch = 0;   // the message being applied (watchMany runs once per message)
    bool m_needCompact = false;

    double m_posAnchor = 0;
    gint64 m_posStamp = 0;
    bool m_playing = false;
    guint m_tickId = 0;
    std::string m_lrc, m_plain, m_lyricsSource;
};

} // namespace loom::gtk
