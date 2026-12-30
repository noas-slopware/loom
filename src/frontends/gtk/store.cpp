#include "base/ApiLevel.h"
#include "store.h"

#include <cstdlib>
#include <ctime>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace loom::gtk {

namespace {
constexpr int kBlock = 125;   // rows per fetch (the daemon caps a request at 250)
bool traceCalls() { static const bool on = std::getenv("LOOM_GTK_TRACE") != nullptr; return on; }
} // namespace

// ============================================================================================
// LoomRow
// ============================================================================================
struct _LoomRow {
    GObject parent;
    JsonObject *obj;
    guint index;
};
G_DEFINE_FINAL_TYPE(LoomRow, loom_row, G_TYPE_OBJECT)

static void loom_row_finalize(GObject *o)
{
    auto *self = LOOM_ROW(o);
    if (self->obj)
        json_object_unref(self->obj);
    G_OBJECT_CLASS(loom_row_parent_class)->finalize(o);
}
static void loom_row_class_init(LoomRowClass *klass) { G_OBJECT_CLASS(klass)->finalize = loom_row_finalize; }
static void loom_row_init(LoomRow *self)
{
    self->obj = nullptr;
    self->index = 0;
}
static LoomRow *loom_row_new(JsonObject *obj, guint index)
{
    auto *r = LOOM_ROW(g_object_new(loom_row_get_type(), nullptr));
    r->obj = obj ? json_object_ref(obj) : nullptr;
    r->index = index;
    return r;
}
JsonObject *loom_row_get(LoomRow *row) { return row ? row->obj : nullptr; }
guint loom_row_index(LoomRow *row) { return row ? row->index : 0; }

// ============================================================================================
// LoomRowList
// ============================================================================================
struct _LoomRowList {
    GObject parent;
    Store *store;
    std::string *id;
    std::string *section;
    std::vector<LoomRow *> *cache;
};

static void loom_row_list_model_init(GListModelInterface *iface);
static void loom_row_list_section_init(GtkSectionModelInterface *iface);
G_DEFINE_FINAL_TYPE_WITH_CODE(LoomRowList, loom_row_list, G_TYPE_OBJECT,
                              G_IMPLEMENT_INTERFACE(G_TYPE_LIST_MODEL, loom_row_list_model_init)
                              G_IMPLEMENT_INTERFACE(GTK_TYPE_SECTION_MODEL, loom_row_list_section_init))

static void clearCache(LoomRowList *self)
{
    for (LoomRow *r : *self->cache)
        if (r)
            g_object_unref(r);
    self->cache->clear();
}

static void loom_row_list_finalize(GObject *o)
{
    auto *self = LOOM_ROW_LIST(o);
    clearCache(self);
    delete self->cache;
    delete self->id;
    delete self->section;
    G_OBJECT_CLASS(loom_row_list_parent_class)->finalize(o);
}
static void loom_row_list_class_init(LoomRowListClass *klass) { G_OBJECT_CLASS(klass)->finalize = loom_row_list_finalize; }
static void loom_row_list_init(LoomRowList *self)
{
    self->store = nullptr;
    self->id = new std::string;
    self->section = new std::string;
    self->cache = new std::vector<LoomRow *>;
}

static GType loom_row_list_item_type(GListModel *) { return loom_row_get_type(); }
static guint loom_row_list_n_items(GListModel *m) { return guint(LOOM_ROW_LIST(m)->cache->size()); }
static gpointer loom_row_list_get_item(GListModel *m, guint pos)
{
    auto *self = LOOM_ROW_LIST(m);
    if (pos >= self->cache->size())
        return nullptr;
    LoomRow *&slot = (*self->cache)[pos];
    if (!slot) {
        Model *mod = self->store->model(*self->id);
        JsonObject *o = mod->row(int(pos));
        slot = loom_row_new(o, pos);
        if (!o)
            self->store->ensureRows(*self->id, int(pos), 1);
    }
    return g_object_ref(slot);
}
static void loom_row_list_model_init(GListModelInterface *iface)
{
    iface->get_item_type = loom_row_list_item_type;
    iface->get_n_items = loom_row_list_n_items;
    iface->get_item = loom_row_list_get_item;
}

static std::string sectionValue(LoomRowList *self, guint pos)
{
    Model *mod = self->store->model(*self->id);
    return jstr(mod->row(int(pos)), self->section->c_str());
}
static void loom_row_list_get_section(GtkSectionModel *m, guint pos, guint *start, guint *end)
{
    auto *self = LOOM_ROW_LIST(m);
    const guint n = guint(self->cache->size());
    if (pos >= n) {
        *start = n;
        *end = G_MAXUINT;
        return;
    }
    if (self->section->empty()) {
        *start = 0;
        *end = n;
        return;
    }
    const std::string v = sectionValue(self, pos);
    guint a = pos, b = pos + 1;
    while (a > 0 && sectionValue(self, a - 1) == v)
        --a;
    while (b < n && sectionValue(self, b) == v)
        ++b;
    *start = a;
    *end = b;
}
static void loom_row_list_section_init(GtkSectionModelInterface *iface) { iface->get_section = loom_row_list_get_section; }

LoomRowList *loom_row_list_new(Store *store, const std::string &modelId, const std::string &sectionRole)
{
    auto *self = LOOM_ROW_LIST(g_object_new(loom_row_list_get_type(), nullptr));
    self->store = store;
    *self->id = modelId;
    *self->section = sectionRole;
    Model *mod = store->model(modelId);
    self->cache->assign(size_t(mod->count()), nullptr);
    store->watchModel(self, modelId, [self](const ModelChange &c) {
        Model *mod = self->store->model(*self->id);
        const guint oldN = guint(self->cache->size());
        const guint newN = guint(mod->count());
        if (c.reset || oldN != newN) {
            clearCache(self);
            self->cache->assign(newN, nullptr);
            g_list_model_items_changed(G_LIST_MODEL(self), 0, oldN, newN);
            return;
        }
        if (c.n <= 0)
            return;
        const guint s = guint(std::max(0, c.start));
        const guint e = std::min<guint>(newN, guint(c.start + c.n));
        for (guint i = s; i < e; ++i) {
            if ((*self->cache)[i]) {
                g_object_unref((*self->cache)[i]);
                (*self->cache)[i] = nullptr;
            }
        }
        if (e > s) {
            g_list_model_items_changed(G_LIST_MODEL(self), s, e - s, e - s);
            if (!self->section->empty())
                gtk_section_model_sections_changed(GTK_SECTION_MODEL(self), 0, newN);
        }
    });
    return self;
}

// ============================================================================================
// Model
// ============================================================================================
int Model::loadedCount() const
{
    return int(std::count_if(rows.begin(), rows.end(), [](JsonObject *o) { return o != nullptr; }));
}

// ============================================================================================
// Store
// ============================================================================================
Store::Store()
{
    m_ipc.setMessageCallback([this](const std::string &ev, JsonObject *msg) { onMessage(ev, msg); });
    m_ipc.setConnectionCallback([this](bool on) {
        m_connected = on;
        J msg{{"connected", on}};
        fireEvent("connection", msg.obj());
    });
    m_ipc.setWrongDaemonCallback([this](const std::string &why) {
        JsonNode *node = json_node_new(JSON_NODE_VALUE);
        json_node_set_string(node, why.c_str());
        setPropNode("wrongDaemon", node);
        json_node_unref(node);
        fire("wrongDaemon");
    });
    setFeatures(backend::expectedFeatures(backend::Kind::Loomd));
}

void Store::start() { m_ipc.start(); }

void Store::setArcMode()
{
    m_ipc.setKind(backend::Kind::Arcd);
    setFeatures(backend::expectedFeatures(backend::Kind::Arcd));
}

void Store::setFeatures(const std::vector<std::pair<std::string, bool>> &list)
{
    std::unordered_map<std::string, bool> next(list.begin(), list.end());
    if (next == m_features)
        return;
    m_features = std::move(next);
    fire("features");
}

bool Store::feature(const std::string &name) const
{
    const auto it = m_features.find(name);
    return it != m_features.end() && it->second;
}

void Store::request(const std::string &method, const J &args, LoomIpcClient::ReplyCallback done) { m_ipc.sendRequest(method, args.obj(), std::move(done)); }

JsonNode *Store::prop(const std::string &name) const
{
    auto it = m_props.find(name);
    if (it == m_props.end() || !it->second || JSON_NODE_HOLDS_NULL(it->second))
        return nullptr;
    return it->second;
}

bool Store::pref(const char *name, bool def) const { return jbool(jmember(propObj("prefs"), name), def); }

std::string Store::prefStr(const char *name, const std::string &def) const
{
    JsonNode *n = jmember(propObj("prefs"), name);
    return n ? jstr(n) : def;
}

JsonObject *Store::currentOutput() const { return jat(jarr(currentZone(), "outputs"), 0); }

// --- listeners ---
struct OwnerRef {
    Store *store;
    guint id;
};

guint Store::addListener(gpointer owner, Listener l)
{
    l.id = m_nextId++;
    const guint id = l.id;
    m_listeners.push_back(std::make_unique<Listener>(std::move(l)));
    if (owner)
        g_object_weak_ref(G_OBJECT(owner), &Store::onOwnerGone, new OwnerRef{this, id});
    return id;
}

void Store::onOwnerGone(gpointer data, GObject *)
{
    auto *ref = static_cast<OwnerRef *>(data);
    ref->store->removeListener(ref->id);
    delete ref;
}

void Store::removeListener(guint id)
{
    for (auto &l : m_listeners) {
        if (l->id == id) {
            l->dead = true;
            l->fn = nullptr;
            l->evfn = nullptr;
            l->mfn = nullptr;
            m_needCompact = true;
            break;
        }
    }
    compact();
}

void Store::compact()
{
    if (m_firing > 0 || !m_needCompact)
        return;
    m_listeners.erase(std::remove_if(m_listeners.begin(), m_listeners.end(), [](const auto &l) { return l->dead; }), m_listeners.end());
    m_needCompact = false;
}

void Store::watch(gpointer owner, const std::string &prop, std::function<void()> fn, bool callNow)
{
    Listener l;
    l.key = "prop:" + prop;
    l.fn = fn;
    addListener(owner, std::move(l));
    if (callNow && fn)
        fn();
}

// One message can change several of the watched props (a snapshot changes all of them): fn runs once per
// message, after every prop of that message is in, not once per prop. A page that rebuilds itself from fn would
// otherwise rebuild three times for one snapshot.
void Store::watchMany(gpointer owner, std::initializer_list<const char *> props, std::function<void()> fn, bool callNow)
{
    auto lastBatch = std::make_shared<guint64>(0);
    std::function<void()> once = [this, lastBatch, fn] {
        if (m_batch != 0 && *lastBatch == m_batch)
            return;
        *lastBatch = m_batch;
        fn();
    };
    for (const char *p : props)
        watch(owner, p, once, false);
    if (callNow && fn)
        fn();
}

void Store::onEvent(gpointer owner, const std::string &event, std::function<void(JsonObject *)> fn)
{
    Listener l;
    l.key = "event:" + event;
    l.evfn = std::move(fn);
    addListener(owner, std::move(l));
}

void Store::callAnswered(gpointer owner, const std::string &method, const J &args, std::function<void(bool ok, const std::string &text)> done)
{
    if (!connected()) {
        done(false, "");
        return;
    }
    // callResult keeps the last answer: only a newer one is this call's.
    const gint64 before = jint(propObj("callResult"), "seq", 0);
    auto ids = std::make_shared<std::vector<guint>>();
    auto finish = [this, ids, done = std::move(done)](bool ok, const std::string &text) {
        for (guint id : *ids)
            removeListener(id);
        done(ok, text);
    };
    Listener answer, lost;
    answer.key = "prop:callResult";
    answer.fn = [this, method, before, finish] {
        JsonObject *r = propObj("callResult");
        if (jstr(r, "call") == method && jint(r, "seq", 0) > before)
            finish(jbool(r, "ok"), jstr(r, "text"));
    };
    lost.key = "event:connection";
    lost.evfn = [this, finish](JsonObject *) {
        if (!connected())
            finish(false, "");
    };
    ids->push_back(addListener(owner, std::move(answer)));
    ids->push_back(addListener(owner, std::move(lost)));
    call(method, args);
}

void Store::watchModel(gpointer owner, const std::string &id, std::function<void(const ModelChange &)> fn)
{
    Listener l;
    l.key = "model:" + id;
    l.mfn = std::move(fn);
    addListener(owner, std::move(l));
}

void Store::fire(const std::string &prop)
{
    const std::string key = "prop:" + prop;
    ++m_firing;
    for (size_t i = 0; i < m_listeners.size(); ++i) {
        Listener *l = m_listeners[i].get();
        if (!l->dead && l->fn && l->key == key) {
            auto fn = l->fn;   // a listener may remove itself while running
            fn();
        }
    }
    --m_firing;
    compact();
}

void Store::fireEvent(const std::string &event, JsonObject *msg)
{
    const std::string key = "event:" + event;
    ++m_firing;
    for (size_t i = 0; i < m_listeners.size(); ++i) {
        Listener *l = m_listeners[i].get();
        if (!l->dead && l->evfn && l->key == key) {
            auto fn = l->evfn;
            fn(msg);
        }
    }
    --m_firing;
    compact();
}

void Store::fireModel(const std::string &id, const ModelChange &c)
{
    const std::string key = "model:" + id;
    ++m_firing;
    for (size_t i = 0; i < m_listeners.size(); ++i) {
        Listener *l = m_listeners[i].get();
        if (!l->dead && l->mfn && l->key == key) {
            auto fn = l->mfn;
            fn(c);
        }
    }
    --m_firing;
    compact();
}

// --- models ---
Model *Store::model(const std::string &id)
{
    auto &m = m_models[id];
    if (!m) {
        m = std::make_unique<Model>();
        m->id = id;
    }
    return m.get();
}

GListModel *Store::list(const std::string &id, const std::string &sectionRole)
{
    const std::string key = id + "|" + sectionRole;
    auto it = m_lists.find(key);
    if (it != m_lists.end())
        return it->second;
    GListModel *l = G_LIST_MODEL(loom_row_list_new(this, id, sectionRole));
    m_lists[key] = l;
    return l;
}

void Store::ensureRows(const std::string &id, int start, int count)
{
    Model *m = model(id);
    const int n = m->count();
    if (n == 0 || count <= 0)
        return;
    const int s = std::clamp(start, 0, n - 1);
    const int e = std::min(n, start + count);
    for (int b = (s / kBlock) * kBlock; b < e; b += kBlock) {
        if (m->pendingBlocks.count(b))
            continue;
        bool missing = false;
        const int be = std::min(n, b + kBlock);
        for (int i = b; i < be && !missing; ++i)
            missing = m->rows[size_t(i)] == nullptr;
        if (!missing)
            continue;
        m->pendingBlocks.insert(b);
        fetchRows(id, b, be - b);
    }
}

void Store::ensureAll(const std::string &id)
{
    Model *m = model(id);
    ensureRows(id, 0, m->count());
}

void Store::applyModel(JsonObject *msg, bool withRows)
{
    const std::string id = jstr(msg, "id");
    if (id.empty())
        return;
    Model *m = model(id);
    const int oldCount = m->count();
    m->known = true;
    m->total = int(jint(msg, "total", m->total));
    m->loading = jbool(msg, "loading", false);
    const bool reset = withRows || jbool(msg, "reset", false);
    if (!reset) {
        const int count = int(jint(msg, "count", oldCount));
        if (count != oldCount) {
            m->rows.resize(size_t(std::max(0, count)), nullptr);
            m->pendingBlocks.clear();
            fireModel(id, ModelChange{true, 0, count, oldCount});
        } else {
            fireModel(id, ModelChange{false, 0, 0, oldCount});
        }
        return;
    }
    for (JsonObject *o : m->rows)
        if (o)
            json_object_unref(o);
    m->rows.clear();
    m->pendingBlocks.clear();
    JsonArray *rows = withRows ? jarr(msg, "rows") : nullptr;
    if (rows) {
        const guint n = json_array_get_length(rows);
        m->rows.reserve(n);
        for (guint i = 0; i < n; ++i) {
            JsonObject *o = jat(rows, i);
            m->rows.push_back(o ? json_object_ref(o) : nullptr);
        }
    } else {
        m->rows.assign(size_t(std::max<gint64>(0, jint(msg, "count", 0))), nullptr);
    }
    fireModel(id, ModelChange{true, 0, m->count(), oldCount});
}

void Store::applyRows(const std::string &id, int start, JsonArray *rows)
{
    if (!rows)
        return;
    Model *m = model(id);
    const int n = int(json_array_get_length(rows));
    const int oldCount = m->count();
    if (start + n > oldCount)
        m->rows.resize(size_t(start + n), nullptr);
    for (int i = 0; i < n; ++i) {
        JsonObject *o = jat(rows, guint(i));
        JsonObject *&slot = m->rows[size_t(start + i)];
        if (slot)
            json_object_unref(slot);
        slot = (o && json_object_get_size(o) > 0) ? json_object_ref(o) : nullptr;
    }
    for (auto it = m->pendingBlocks.begin(); it != m->pendingBlocks.end();) {
        if (*it >= start && *it < start + n)
            it = m->pendingBlocks.erase(it);
        else
            ++it;
    }
    fireModel(id, ModelChange{false, start, n, oldCount});
}

// --- commands ---
void Store::call(const std::string &method, const J &args)
{
    if (traceCalls())
        std::fprintf(stderr, "loom-gtk call %s %s\n", method.c_str(), args.text().c_str());
    m_ipc.sendCall(method, args.obj());
    if (onCall)
        onCall(method, args.obj());
}

void Store::setProp(const std::string &name, const Jv &value)
{
    if (traceCalls())
        std::fprintf(stderr, "loom-gtk setProp %s %s\n", name.c_str(), jsonText(value.node()).c_str());
    m_ipc.sendSetProp(name, value.copy());
}

void Store::setSetting(const std::string &key, const Jv &value)
{
    call("setSetting", J{{"key", key}, {"value", value}});
}

void Store::fetchRows(const std::string &id, int start, int count)
{
    m_ipc.sendFetchRows(id, start, std::min(250, count));
}

// --- position ---
double Store::position() const
{
    double p = m_posAnchor;
    if (m_playing && m_posStamp)
        p += double(g_get_monotonic_time() - m_posStamp) / 1e6;
    const double len = jnum(nowPlaying(), "length", 0);
    if (len > 0)
        p = std::min(p, len);
    return std::max(0.0, p);
}

void Store::seekLocal(double seconds)
{
    m_posAnchor = seconds;
    m_posStamp = g_get_monotonic_time();
    fireEvent("position", nullptr);
}

void Store::setPosition(double sec, bool playing)
{
    m_posAnchor = sec;
    m_posStamp = g_get_monotonic_time();
    const bool changed = playing != m_playing;
    m_playing = playing;
    updateTick();
    fireEvent("position", nullptr);
    if (changed)
        fire("playing");
}

void Store::updateTick()
{
    if (m_playing && !m_tickId) {
        m_tickId = g_timeout_add(250, +[](gpointer ud) -> gboolean {
            static_cast<Store *>(ud)->fireEvent("tick", nullptr);
            return G_SOURCE_CONTINUE;
        }, this);
    } else if (!m_playing && m_tickId) {
        g_source_remove(m_tickId);
        m_tickId = 0;
    }
}

// --- props ---
void Store::setPropNode(const std::string &name, JsonNode *value)
{
    auto &slot = m_props[name];
    if (slot)
        json_node_unref(slot);
    slot = value ? json_node_copy(value) : nullptr;
}

// The zone list changes every second (each zone's position); the current zone, its now playing
// and the zone list without positions only fire when something else changed.
static JsonNode *stripPositions(JsonNode *n)
{
    JsonNode *c = jsonParse(jsonText(n));
    if (JsonArray *zs = jarr(c)) {
        for (guint i = 0; i < json_array_get_length(zs); ++i)
            if (JsonObject *np = jobj(jat(zs, i), "nowPlaying"))
                if (json_object_has_member(np, "position"))
                    json_object_remove_member(np, "position");
    } else if (JsonObject *z = jobj(c)) {
        if (JsonObject *np = jobj(z, "nowPlaying"))
            if (json_object_has_member(np, "position"))
                json_object_remove_member(np, "position");
        if (json_object_has_member(z, "position"))
            json_object_remove_member(z, "position");
    }
    return c;
}

void Store::deriveZone()
{
    const std::string cur = propStr("currentZoneId");
    JsonArray *zones = propArr("zones");
    JsonNode *zoneNode = nullptr;
    for (guint i = 0; i < jlen(zones); ++i)
        if (jstr(jat(zones, i), "id") == cur)
            zoneNode = json_array_get_element(zones, i);

    std::vector<std::string> changed;
    auto setDerived = [this, &changed](const std::string &name, JsonNode *node) {
        JsonNode *stable = node ? stripPositions(node) : nullptr;
        const std::string text = stable ? jsonText(stable) : "null";
        auto &prev = m_derivedText[name];
        if (prev == text && m_props.count(name)) {
            if (stable)
                json_node_unref(stable);
            return;
        }
        prev = text;
        setPropNode(name, stable);
        if (stable)
            json_node_unref(stable);
        changed.push_back(name);
    };
    setDerived("zonesStable", zones ? prop("zones") : nullptr);
    setDerived("currentZone", zoneNode);
    setDerived("nowPlaying", zoneNode ? jmember(jobj(zoneNode), "nowPlaying") : nullptr);
    for (const auto &name : changed)
        fire(name);
}

// --- IPC ---
static double cpuMs()
{
    timespec ts;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

void Store::onMessage(const std::string &ev, JsonObject *msg)
{
    ++m_batch;
    if (ev == "hello") {
        std::vector<std::string> names;
        JsonArray *listed = jarr(msg, "features");
        for (guint i = 0; listed && i < json_array_get_length(listed); ++i)
            names.push_back(jstr(json_array_get_element(listed, i)));
        setFeatures(backend::features(listed ? &names : nullptr));
        // A loomd older than this app (base/ApiLevel.h; a loomd without apiLevel is level 1): prop daemonOutdated
        // {outdated, daemonLevel, appLevel, text} for the shell's banner, null when it's current.
        const int daemonLevel = msg && json_object_has_member(msg, "apiLevel") ? int(json_object_get_int_member(msg, "apiLevel")) : 1;
        JsonNode *node = nullptr;
        if (daemonLevel < loom::kApiLevel) {
            JsonObject *o = json_object_new();
            json_object_set_boolean_member(o, "outdated", TRUE);
            json_object_set_int_member(o, "daemonLevel", daemonLevel);
            json_object_set_int_member(o, "appLevel", loom::kApiLevel);
            json_object_set_string_member(o, "text", loom::kOutdatedDaemonText);
            node = json_node_init_object(json_node_alloc(), o);
            json_object_unref(o);
        }
        setPropNode("daemonOutdated", node);
        if (node)
            json_node_unref(node);
        fire("daemonOutdated");
        return;
    }
    if (ev == "snapshot") {
        const double t0 = cpuMs();
        if (JsonObject *props = jobj(msg, "props")) {
            GList *members = json_object_get_members(props);
            std::vector<std::string> names;
            for (GList *it = members; it; it = it->next) {
                const char *k = static_cast<const char *>(it->data);
                setPropNode(k, json_object_get_member(props, k));
                names.emplace_back(k);
            }
            g_list_free(members);
            deriveZone();
            for (const auto &n : names)
                fire(n);
        }
        if (JsonObject *models = jobj(msg, "models")) {
            GList *members = json_object_get_members(models);
            for (GList *it = members; it; it = it->next) {
                JsonObject *m = jobj(json_object_get_member(models, static_cast<const char *>(it->data)));
                if (m)
                    applyModel(m, jhas(m, "rows"));
            }
            g_list_free(members);
        }
        if (JsonObject *p = jobj(msg, "position"))
            setPosition(jnum(p, "sec"), jbool(p, "playing"));
        if (JsonObject *l = jobj(msg, "lyrics")) {
            m_lrc = jstr(l, "lrc");
            m_plain = jstr(l, "plain");
            m_lyricsSource = jstr(l, "source");
            fireEvent("lyrics", l);
        }
        fireEvent("snapshot", msg);
        if (std::getenv("LOOM_GTK_FRAMES"))
            g_printerr("snapshot applied: %.0f ms CPU (process cpu at end %.0f ms)\n", cpuMs() - t0, cpuMs());
    } else if (ev == "props") {
        JsonObject *changes = jobj(msg, "changes");
        if (!changes)
            return;
        GList *members = json_object_get_members(changes);
        std::vector<std::string> names;
        bool zone = false;
        for (GList *it = members; it; it = it->next) {
            const char *k = static_cast<const char *>(it->data);
            setPropNode(k, json_object_get_member(changes, k));
            names.emplace_back(k);
            zone = zone || !std::strcmp(k, "zones") || !std::strcmp(k, "currentZoneId");
        }
        g_list_free(members);
        if (zone)
            deriveZone();
        for (const auto &n : names)
            fire(n);
    } else if (ev == "position") {
        setPosition(jnum(msg, "sec"), jbool(msg, "playing"));
    } else if (ev == "lyrics") {
        m_lrc = jstr(msg, "lrc");
        m_plain = jstr(msg, "plain");
        m_lyricsSource = jstr(msg, "source");
        fireEvent("lyrics", msg);
    } else if (ev == "modelReset") {
        applyModel(msg, true);
    } else if (ev == "modelMeta") {
        applyModel(msg, false);
    } else if (ev == "modelRows") {
        applyRows(jstr(msg, "id"), int(jint(msg, "start", 0)), jarr(msg, "rows"));
    } else {
        fireEvent(ev, msg);   // message, open, folderResolved, playlistDeleted, hello
    }
}

} // namespace loom::gtk
