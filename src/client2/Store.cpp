#include "Store.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::client2 {

namespace {
const Json kNull;
constexpr int kBlock = 100;
constexpr uint64_t kPendingMs = 5000;
} // namespace

const Json &Model::row(int i) const
{
    return i >= 0 && i < count() ? rows[size_t(i)] : kNull;
}

int Model::loadedCount() const
{
    int n = 0;
    for (int i = 0; i < count(); ++i)
        n += hasRow(i) ? 1 : 0;
    return n;
}

Json stripPositions(const Json &v)
{
    if (v.is_object()) {
        Json out = Json::object();
        for (auto it = v.begin(); it != v.end(); ++it) {
            if (it.key() == "position" || it.key() == "seek")
                continue;
            out[it.key()] = stripPositions(it.value());
        }
        return out;
    }
    if (v.is_array()) {
        Json out = Json::array();
        for (const auto &e : v)
            out.push_back(stripPositions(e));
        return out;
    }
    return v;
}

Store::Store(IpcClient &ipc)
    : m_ipc(ipc)
{
}

const Json &Store::prop(const std::string &name) const
{
    if (name == "currentZone")
        return m_currentZone;
    return base::jget(m_props, name);
}

const Json &Store::nowPlaying() const
{
    return base::jget(m_currentZone, "nowPlaying");
}

const Json &Store::findZone(const std::string &q, std::string *error) const
{
    const Json &zones = base::jget(m_props, "zones");
    if (!zones.is_array() || zones.empty()) {
        if (error)
            *error = "no zones";
        return kNull;
    }
    for (const auto &z : zones)
        if (base::jstr(z, "id") == q)
            return z;
    const std::string lq = base::toLowerAscii(q);
    for (const auto &z : zones)
        if (base::toLowerAscii(base::jstr(z, "name")) == lq)
            return z;
    const Json *hit = nullptr;
    int hits = 0;
    for (const auto &z : zones) {
        if (base::toLowerAscii(base::jstr(z, "name")).starts_with(lq)) {
            hit = &z;
            ++hits;
        }
    }
    if (hits == 1)
        return *hit;
    if (error)
        *error = hits ? "zone name \"" + q + "\" is ambiguous" : "no zone named \"" + q + "\"";
    return kNull;
}

Model *Store::model(const std::string &id)
{
    auto [it, inserted] = m_models.try_emplace(id);
    if (inserted)
        it->second.id = id;
    return &it->second;
}

const Model *Store::findModel(const std::string &id) const
{
    auto it = m_models.find(id);
    return it == m_models.end() ? nullptr : &it->second;
}

void Store::ensureRows(const std::string &id, int start, int count)
{
    // A block stays pending until all its rows are here (loomd answers fetchRows with the rows it
    // has, the others as {} that arrive later as modelRows), so redraws don't repeat the request;
    // a block still missing rows after kPendingMs is asked again.
    constexpr int block = kBlock;
    Model *m = model(id);
    const int end = std::min(start + count, m->count());
    const uint64_t now = base::Loop::nowUsec() / 1000;
    for (int i = std::max(0, start); i < end; ++i) {
        if (m->hasRow(i))
            continue;
        const int b = i / block;
        auto it = m->pendingBlocks.find(b);
        if (it == m->pendingBlocks.end() || now - it->second > kPendingMs) {
            m->pendingBlocks[b] = now;
            m_ipc.fetchRows(id, b * block, std::min(block, m->count() - b * block));
        }
        i = (b + 1) * block - 1;
    }
}

double Store::position() const
{
    if (!m_playing)
        return m_posAnchor;
    return m_posAnchor + double(base::Loop::nowUsec() - m_posStamp) / 1e6;
}

void Store::seekLocal(double sec)
{
    m_posAnchor = sec;
    m_posStamp = base::Loop::nowUsec();
}

void Store::setPosition(double sec, bool playing)
{
    m_posAnchor = sec;
    m_posStamp = base::Loop::nowUsec();
    m_playing = playing;
}

void Store::setProp(const std::string &name, const Json &value, std::vector<std::string> &changed)
{
    m_props[name] = value;
    changed.push_back(name);
}

void Store::derive(std::vector<std::string> &changed)
{
    const std::string cur = base::jstr(m_props, "currentZoneId");
    Json zone;
    const Json &zones = base::jget(m_props, "zones");
    if (zones.is_array())
        for (const auto &z : zones)
            if (base::jstr(z, "id") == cur)
                zone = z;
    const std::string zsig = base::dumpJson(stripPositions(zone));
    const std::string nsig = base::dumpJson(stripPositions(base::jget(zone, "nowPlaying")));
    m_currentZone = zone;
    if (zsig != m_zoneSig) {
        m_zoneSig = zsig;
        changed.push_back("currentZone");
    }
    if (nsig != m_npSig) {
        m_npSig = nsig;
        changed.push_back("nowPlaying");
    }
}

void Store::applyModel(const Json &m, bool withRows)
{
    const std::string id = base::jstr(m, "id");
    if (id.empty())
        return;
    Model *mod = model(id);
    mod->known = true;
    if (m.contains("roles")) {
        mod->roles.clear();
        for (const auto &r : base::jget(m, "roles"))
            mod->roles.push_back(base::jstr(r));
    }
    mod->total = base::jint(m, "total");
    mod->loading = base::jbool(m, "loading");
    const bool reset = withRows || base::jboolOr(m, "reset", true);
    const int count = m.contains("count") ? base::jint(m, "count") : mod->total;
    ModelChange c;
    if (withRows) {
        const Json &rows = base::jget(m, "rows");
        mod->rows.assign(size_t(std::max(count, int(rows.size()))), Json());
        for (size_t i = 0; i < rows.size(); ++i)
            if (!(rows[i].is_object() && rows[i].empty()))
                mod->rows[i] = rows[i];
        mod->pendingBlocks.clear();
        c.reset = true;
    } else if (reset) {
        mod->rows.assign(size_t(std::max(0, count)), Json());
        mod->pendingBlocks.clear();
        c.reset = true;
    } else if (count != mod->count()) {
        mod->rows.resize(size_t(std::max(0, count)));
        c.reset = true;
    }
    modelChanged.emit(id, c);
}

void Store::applyRows(const std::string &id, int start, const Json &rows)
{
    Model *m = model(id);
    if (!rows.is_array() || start < 0)
        return;
    const int need = start + int(rows.size());
    if (need > m->count())
        m->rows.resize(size_t(need));
    for (size_t i = 0; i < rows.size(); ++i) {
        // {} is a row loomd hasn't loaded yet: never let it replace one we have.
        if (rows[i].is_object() && rows[i].empty())
            continue;
        m->rows[size_t(start) + i] = rows[i];
    }
    if (!rows.empty())
        for (int b = start / kBlock; b <= (need - 1) / kBlock; ++b) {
            bool full = true;
            for (int i = b * kBlock; i < std::min(m->count(), (b + 1) * kBlock) && full; ++i)
                full = m->hasRow(i);
            if (full)
                m->pendingBlocks.erase(b);
        }
    modelChanged.emit(id, ModelChange{false, start, int(rows.size()), true});
}

void Store::handle(const std::string &ev, const Json &msg)
{
    if (ev == "snapshot") {
        std::vector<std::string> changed;
        const Json &props = base::jget(msg, "props");
        if (props.is_object())
            for (auto it = props.begin(); it != props.end(); ++it)
                setProp(it.key(), it.value(), changed);
        m_zoneSig.clear();
        m_npSig.clear();
        derive(changed);
        const Json &models = base::jget(msg, "models");
        if (models.is_object())
            for (auto it = models.begin(); it != models.end(); ++it) {
                Json m = it.value();
                if (!m.contains("id"))
                    m["id"] = it.key();
                applyModel(m, m.contains("rows"));
            }
        const Json &p = base::jget(msg, "position");
        setPosition(base::jdouble(p, "sec"), base::jbool(p, "playing"));
        const Json &l = base::jget(msg, "lyrics");
        m_lrc = base::jstr(l, "lrc");
        m_plain = base::jstr(l, "plain");
        m_lyricsSource = base::jstr(l, "source");
        m_haveSnapshot = true;
        for (const auto &n : changed)
            propChanged.emit(n);
        event.emit(ev, msg);
    } else if (ev == "props") {
        std::vector<std::string> changed;
        const Json &ch = base::jget(msg, "changes");
        if (!ch.is_object())
            return;
        bool zoneish = false;
        for (auto it = ch.begin(); it != ch.end(); ++it) {
            setProp(it.key(), it.value(), changed);
            if (it.key() == "zones" || it.key() == "currentZoneId")
                zoneish = true;
        }
        if (zoneish)
            derive(changed);
        for (const auto &n : changed)
            propChanged.emit(n);
    } else if (ev == "position") {
        setPosition(base::jdouble(msg, "sec"), base::jbool(msg, "playing"));
        event.emit(ev, msg);
    } else if (ev == "lyrics") {
        m_lrc = base::jstr(msg, "lrc");
        m_plain = base::jstr(msg, "plain");
        m_lyricsSource = base::jstr(msg, "source");
        event.emit(ev, msg);
    } else if (ev == "modelReset") {
        applyModel(msg, true);
    } else if (ev == "modelMeta") {
        applyModel(msg, false);
    } else if (ev == "modelRows") {
        applyRows(base::jstr(msg, "id"), base::jint(msg, "start"), base::jget(msg, "rows"));
    } else {
        event.emit(ev, msg);
    }
}

} // namespace loom::client2
