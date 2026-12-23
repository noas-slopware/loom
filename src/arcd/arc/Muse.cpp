#include "Muse.h"

#include "Cloud.h"

#include "base/Log.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <set>

namespace arc {

using namespace loom::base;
using player::dspDefaults;
using player::dspWithDefaults;
using player::dspAnyEnabled;
using player::levelingGain;
using player::headroomFor;

namespace {

const std::set<std::string> kIcons = {"headphones", "earbuds", "speaker", "smartSpeaker", "car1", "car2", "usbDAC",
                                      "genericBluetooth", "usbDrive", "phone", "tablet", "chromecast", "airplay", "hdmi", "custom"};

// Deep merge of a partial settings object: objects merge key by key, everything else (bands too) replaces.
void merge(Json &dst, const Json &src)
{
    if (!src.is_object() || !dst.is_object()) {
        dst = src;
        return;
    }
    for (auto it = src.begin(); it != src.end(); ++it) {
        if (it.value().is_object() && dst.contains(it.key()) && dst[it.key()].is_object() && it.key() != "vendor"
            && it.key() != "product" && it.key() != "equalizer")
            merge(dst[it.key()], it.value());
        else
            dst[it.key()] = it.value();
    }
}

bool validSettingsPatch(const Json &p, std::string *err)
{
    static const std::map<std::string, std::set<std::string>> kEnums = {
        {"dsd.dsd_to_pcm_filter", {"unfiltered", "lowpass_24KHz", "lowpass_30KHz", "lowpass_50KHz"}},
        {"dsd.modulator", {"5th_order", "7th_order", "5th_order_clans", "7th_order_clans"}},
        {"sample_rate_conversion.mode", {"for_compatibility_only", "max_pcm_rate", "max_pcm_rate_power_of_2", "fixed_rate"}},
        {"sample_rate_conversion.filter", {"minimum_phase_smooth", "minimum_phase_precise", "linear_phase_smooth", "linear_phase_precise"}},
        {"headroom_management.mode", {"off", "auto", "manual"}},
        {"volume_leveling.mode", {"auto", "track", "album"}},
    };
    static const std::set<std::string> kBlocks = {"dsd", "sample_rate_conversion", "balance", "headroom_management",
                                                  "volume_leveling", "crossfeed", "parametric_eq", "headphone_eq"};
    static const std::set<std::string> kBandTypes = {"peak_dip", "high_shelf", "low_shelf", "low_pass", "high_pass", "band_pass", "band_stop"};
    if (!p.is_object()) {
        *err = "settings is an object";
        return false;
    }
    for (auto b = p.begin(); b != p.end(); ++b) {
        if (!kBlocks.count(b.key()) || !b.value().is_object()) {
            *err = "unknown settings block " + b.key();
            return false;
        }
        for (auto f = b.value().begin(); f != b.value().end(); ++f) {
            const std::string path = b.key() + "." + f.key();
            if (auto e = kEnums.find(path); e != kEnums.end() && (!f.value().is_string() || !e->second.count(f.value().get<std::string>()))) {
                *err = path + " has no value " + dumpJson(f.value());
                return false;
            }
            if (f.key() == "bands") {
                if (!f.value().is_array()) {
                    *err = "bands is a list";
                    return false;
                }
                for (const auto &band : f.value())
                    if (!kBandTypes.count(jstr(band, "type"))) {
                        *err = "unknown band type " + jstr(band, "type");
                        return false;
                    }
            }
        }
    }
    return true;
}

double clampNum(const Json &v, double lo, double hi, double def)
{
    return v.is_number() ? std::clamp(v.get<double>(), lo, hi) : def;
}

// UI bounds (19.1): values outside are clamped, like ARC's drawers.
void clampSettings(Json &s)
{
    auto c = [&](const char *blk, const char *key, double lo, double hi) {
        if (s.contains(blk) && s[blk].is_object() && s[blk].contains(key) && s[blk][key].is_number())
            s[blk][key] = std::clamp(s[blk][key].get<double>(), lo, hi);
    };
    c("dsd", "dsd_to_pcm_gain_db", 0, 6);
    c("headroom_management", "manual_gain_db", -30, 0);
    c("volume_leveling", "target_level_db", -25, -14);
    c("volume_leveling", "default_gain_db", -15, -1);
    c("crossfeed", "frequency", 300, 2000);
    c("crossfeed", "feed_level_db", 1, 15);
    c("parametric_eq", "gain_db", -24, 24);
    if (s.contains("balance") && jget(s["balance"], "channel_gain_db").is_array())
        for (auto &g : s["balance"]["channel_gain_db"])
            g = clampNum(g, -15, 0, 0);
    if (s.contains("parametric_eq") && jget(s["parametric_eq"], "bands").is_array())
        for (auto &b : s["parametric_eq"]["bands"]) {
            if (b.contains("frequency"))
                b["frequency"] = int(clampNum(b["frequency"], 20, 22000, 1000));
            if (b.contains("gain_db"))
                b["gain_db"] = clampNum(b["gain_db"], -24, 24, 0);
            if (b.contains("q"))
                b["q"] = clampNum(b["q"], 0.01, 10, 1);
            if (b.contains("slope"))
                b["slope"] = int(clampNum(b["slope"], 6, 36, 6));
        }
}

Json presetSummary(const Json &p)
{
    return {{"dspPresetId", jget(p, "dspPresetId")}, {"name", jget(p, "name")}, {"icon", jget(p, "icon")},
            {"order", jget(p, "order")}, {"isVirtual", jbool(p, "isVirtual")}, {"createdForDeviceId", jget(p, "createdForDeviceId")},
            {"equalizerPreset", jget(p, "equalizerPreset")}};
}

} // namespace

Muse::Muse(Config &config, Store &store, Session &session, ipc::PropStore &props)
    : m_config(config), m_store(store), m_session(session), m_props(props)
{
    m_cloudTimer.setSingleShot(true);
    m_cloudTimer.setCallback([this] { cloudSync(); });
    m_session.profileChanged.connect(m_life, [this] {
        if (!jstr(m_output, "id").empty())
            selectFor(jstr(m_output, "id"));
        publish();
        settingsChanged.emit();
    });
    m_session.readyChanged.connect(m_life, [this] {
        // The start-up sync task (and queued changes once back online), when the Core is there.
        if (m_session.ready() && (!m_startSynced || !jget(cstate(), "pending").empty())) {
            m_startSynced = true;
            m_cloudTimer.start(0);
        }
    });
    m_session.loggedOut.connect(m_life, [this] {
        m_cloudTimer.stop();
        publish();
    });
}

Json &Muse::state()
{
    Json &m = m_store.data()["muse"];
    if (!m.is_object())
        m = Json::object();
    for (const char *k : {"presets", "eqPresets", "pending"})
        if (!m[k].is_array())
            m[k] = Json::array();
    for (const char *k : {"selected", "devices", "registry"})
        if (!m[k].is_object())
            m[k] = Json::object();
    return m;
}

const Json &Muse::cstate() const { return const_cast<Muse *>(this)->state(); }

std::string Muse::profile() const { return m_session.profileId(); }

void Muse::save() { m_store.save(); }

void Muse::start()
{
    if (jstr(m_output, "id").empty()) {
        // Until the sink tells which device plays: the configured output, or the device it played to last time.
        const std::string sink = m_config.audioSink;
        const Json &last = jget(cstate(), "output");
        if (sink.starts_with("file:") || sink == "null")
            setOutput("arcd:" + (sink == "null" ? std::string("null") : std::string("file")), "Test output", "speaker");
        else if (jstr(last, "id").starts_with("pipewire:"))
            setOutput(jstr(last, "id"), jstr(last, "name"), jstr(last, "icon"));
        else
            setOutput("pipewire:default", "Default output", "speaker");
    }
}

Json *Muse::findPreset(const std::string &id)
{
    for (auto &p : state()["presets"])
        if (jstr(p, "dspPresetId") == id)
            return &p;
    return nullptr;
}

Json *Muse::findEq(const std::string &id)
{
    for (auto &p : state()["eqPresets"])
        if (jstr(p, "equalizerPresetId") == id)
            return &p;
    return nullptr;
}

std::string Muse::uniqueName(const std::string &base) const
{
    std::set<std::string> names;
    for (const auto &p : cstate()["presets"])
        if (jstr(p, "profileId") == profile())
            names.insert(jstr(p, "name"));
    if (!names.count(base))
        return base;
    for (int i = 2;; ++i)
        if (!names.count(base + " " + std::to_string(i)))
            return base + " " + std::to_string(i);
}

// getPresetFor (19.4): the last one used with this output, one made for it, else a new virtual preset.
std::string Muse::selectFor(const std::string &outputId)
{
    Json &st = state();
    const std::string key = profile() + "|" + outputId;
    const std::string last = jstr(st["selected"], key);
    if (!last.empty() && findPreset(last))
        return last;
    for (const auto &p : st["presets"])
        if (jstr(p, "profileId") == profile() && jstr(p, "createdForDeviceId") == outputId) {
            st["selected"][key] = jstr(p, "dspPresetId");
            return jstr(p, "dspPresetId");
        }
    // A virtual preset: not listed or synced until it is edited or saved. Unused ones go when the output changes.
    auto &list = st["presets"];
    for (size_t i = list.size(); i-- > 0;)
        if (jbool(list[i], "isVirtual") && jstr(list[i], "profileId") == profile())
            list.erase(list.begin() + long(i));
    Json p = {{"dspPresetId", uuidV4()}, {"name", uniqueName(jstrOr(m_output, "name", "Loom ARC"))},
              {"icon", jstrOr(m_output, "icon", "speaker")}, {"modificationTime", isoNow()}, {"version", 1},
              {"profileId", profile()}, {"dspSettings", dspDefaults()}, {"restorePointSettings", nullptr},
              {"order", int(list.size())}, {"isVirtual", true}, {"createdForDeviceId", outputId},
              {"equalizerPreset", nullptr}, {"restorePointEqPreset", nullptr}};
    list.push_back(p);
    st["selected"][key] = jstr(p, "dspPresetId");
    return jstr(p, "dspPresetId");
}

Json *Muse::currentPreset()
{
    if (jstr(m_output, "id").empty() || profile().empty())
        return nullptr;
    const std::string id = jstr(state()["selected"], profile() + "|" + jstr(m_output, "id"));
    Json *p = id.empty() ? nullptr : findPreset(id);
    if (!p) {
        selectFor(jstr(m_output, "id"));
        p = findPreset(jstr(state()["selected"], profile() + "|" + jstr(m_output, "id")));
    }
    return p;
}

const Json *Muse::currentPresetC() const { return const_cast<Muse *>(this)->currentPreset(); }

Json Muse::settings() const
{
    const Json *p = currentPresetC();
    return dspWithDefaults(p ? jget(*p, "dspSettings") : Json());
}

player::DspPlan Muse::plan(const Json &playbackInfo, bool albumContext) const
{
    player::DspPlan plan;
    plan.settings = settings();
    const Json &s = plan.settings;
    const Json &vl = jget(s, "volume_leveling");
    plan.active = dspAnyEnabled(s);
    if (jbool(vl, "is_enabled")) {
        const std::string mode = jstrOr(vl, "mode", "auto");
        // auto [inf]: the album pair when the album plays in order, else the track pair (Roon's documented Auto).
        const bool album = mode == "album" || (mode == "auto" && albumContext);
        bool unknown = false;
        plan.leveling = true;
        plan.levelingDb = levelingGain(s, playbackInfo, album, &unknown);
        plan.levelingSource = unknown ? "unknown" : album ? "album" : "track";
    }
    if (plan.active)
        plan.headroomDb = headroomFor(s);
    const Json &dev = jget(jget(cstate(), "devices"), jstr(m_output, "id"));
    if (jget(dev, "max_pcm_sample_rate").is_number())
        plan.maxRate = jint(dev, "max_pcm_sample_rate");
    return plan;
}

std::string Muse::dsdStrategy() const
{
    return jstr(jget(jget(cstate(), "devices"), jstr(m_output, "id")), "dsd_playback_strategy");
}

void Muse::setOutput(const std::string &id, const std::string &name, const std::string &icon)
{
    if (id.empty() || (jstr(m_output, "id") == id && jstr(m_output, "name") == name))
        return;
    const std::string oldId = jstr(m_output, "id");
    const bool changed = oldId != id;
    m_output = {{"id", id}, {"name", name}, {"icon", kIcons.count(icon) ? icon : "speaker"}};
    if (id.starts_with("pipewire:") || id.starts_with("alsa:"))
        state()["output"] = m_output;   // the next start begins with this device
    if (changed && oldId == "pipewire:default") {
        // The placeholder before the first play was this device all along: its presets move over, not a new one.
        for (auto &p : state()["presets"])
            if (jstr(p, "createdForDeviceId") == oldId) {
                p["createdForDeviceId"] = id;
                if (jbool(p, "isVirtual")) {
                    p["name"] = name;
                    p["icon"] = jstr(m_output, "icon");
                }
            }
        Json moved = Json::object();
        for (auto it = state()["selected"].begin(); it != state()["selected"].end(); ++it) {
            std::string k = it.key();
            if (k.ends_with("|" + oldId))
                k = k.substr(0, k.size() - oldId.size()) + id;
            moved[k] = it.value();
        }
        state()["selected"] = moved;
        save();
        publish();
        return;
    }
    if (changed && !profile().empty()) {
        selectFor(id);
        save();
    }
    publish();
    if (changed)
        settingsChanged.emit();
}

void Muse::touch(Json &p)
{
    p["modificationTime"] = isoNow();
    if (jbool(p, "isVirtual"))
        p["isVirtual"] = false;   // edited: listed and synced from now on
}

void Muse::editSettings(const std::function<void(Json &)> &fn)
{
    Json *p = currentPreset();
    if (!p)
        return;
    Json s = dspWithDefaults(jget(*p, "dspSettings"));
    fn(s);
    clampSettings(s);
    (*p)["dspSettings"] = s;
    touch(*p);
    queueCloud("dspPreset.update", "dspPresetId", jstr(*p, "dspPresetId"), *p);
    save();
    publish();
    settingsChanged.emit();
}

void Muse::setLeveling(const std::string &mode)
{
    editSettings([&](Json &s) {
        s["volume_leveling"]["is_enabled"] = mode != "off";
        if (mode != "off")
            s["volume_leveling"]["mode"] = mode;
    });
}

std::string Muse::leveling() const
{
    const Json s = settings();
    const Json &vl = jget(s, "volume_leveling");
    return jbool(vl, "is_enabled") ? jstrOr(vl, "mode", "auto") : "off";
}

// ---- cloud sync (19.6) -------------------------------------------------------------------------------------------

void Muse::queueCloud(const std::string &type, const std::string &idKey, const std::string &id, const Json &data)
{
    Json &st = state();
    st["pending"].push_back({{"profileId", profile()}, {"timestamp", isoNow()}, {"type", type}, {idKey, id},
                             {"data", data.is_null() ? Json() : data}});
    m_cloudTimer.start(5000);   // debounced: 5 s after the last change
}

void Muse::cloudSync()
{
    if (m_syncing) {
        m_syncAgain = true;
        return;
    }
    if (!m_session.cloud().loggedIn() || m_session.offline())
        return;   // stays queued; the next change, start or return online sends it
    Json &st = state();
    const size_t sent = st["pending"].size();
    // One mutation per preset: the last change wins.
    std::vector<std::string> order;
    std::map<std::string, Json> last;
    for (const auto &m : st["pending"]) {
        const std::string k = jstr(m, "type").substr(0, jstr(m, "type").find('.')) + "|" + jstr(m, "dspPresetId") + jstr(m, "equalizerPresetId");
        if (!last.count(k))
            order.push_back(k);
        last[k] = m;
    }
    Json mutations = Json::array();
    for (const auto &k : order) {
        Json m = last[k];
        m.erase("profileId");
        mutations.push_back(m);
    }
    const Json token = jget(st, "token");
    Json body = {{"application", "arc"}, {"token", token.is_string() ? token : Json()}, {"registryPaths", {"arc/*"}},
                 {"mutations", mutations}};
    m_syncing = true;
    publish();
    m_session.cloud().arcSync(body, [this, sent, g = m_life.guard()](bool ok, const Json &r) {
        if (!g)
            return;
        m_syncing = false;
        m_cloudAt = isoNow();
        if (!ok) {
            m_cloudError = jstr(r);
            logWarning("arcd: preset sync: {}", m_cloudError);
        } else {
            m_cloudError.clear();
            applyCloud(r, sent);
        }
        publish();
        if (m_syncAgain || (ok && !state()["pending"].empty())) {
            m_syncAgain = false;
            // A change made meanwhile started its own 5 s: those stand.
            if (!state()["pending"].empty() && !m_cloudTimer.isActive())
                m_cloudTimer.start(ok ? 0 : 5000);
        }
    });
}

void Muse::applyCloud(const Json &r, size_t sent)
{
    Json &st = state();
    auto &pending = st["pending"];
    pending.erase(pending.begin(), pending.begin() + long(std::min(sent, pending.size())));
    const std::string before = dumpJson(settings());
    // Equalizer presets first (DSP presets link them), then DSP presets; updated = the whole object, removed = gone.
    for (const char *kind : {"equalizerPreset", "dspPreset"}) {
        const bool eq = std::string(kind) == "equalizerPreset";
        const char *idKey = eq ? "equalizerPresetId" : "dspPresetId";
        Json &list = st[eq ? "eqPresets" : "presets"];
        const Json &part = jget(r, kind);
        for (const auto &u : jget(part, "updated")) {
            const std::string id = jstr(u, idKey);
            Json data = jget(u, "data");
            if (id.empty() || !data.is_object())
                continue;
            data[idKey] = id;
            bool found = false;
            for (auto &x : list)
                if (jstr(x, idKey) == id) {
                    x = data;
                    found = true;
                }
            if (!found)
                list.push_back(data);
        }
        for (const auto &rm : jget(part, "removed")) {
            const std::string id = rm.is_string() ? rm.get<std::string>() : jstr(rm, idKey);
            for (size_t i = list.size(); i-- > 0;)
                if (jstr(list[i], idKey) == id)
                    list.erase(list.begin() + long(i));
        }
    }
    for (const auto &u : jget(jget(r, "registry"), "updated"))
        st["registry"][jstr(u, "path")] = jget(u, "value");
    for (const auto &p : jget(jget(r, "registry"), "removed"))
        st["registry"].erase(jstr(p));
    if (jget(r, "token").is_string())
        st["token"] = jget(r, "token");
    save();
    if (dumpJson(settings()) != before)
        settingsChanged.emit();
}

// ---- props ------------------------------------------------------------------------------------------------------

void Muse::publish()
{
    const Json *cur = currentPresetC();
    Json presets = Json::array();
    std::vector<Json> mine;
    for (const auto &p : cstate()["presets"])
        if (jstr(p, "profileId") == profile() && (!jbool(p, "isVirtual") || (cur && jstr(*cur, "dspPresetId") == jstr(p, "dspPresetId"))))
            mine.push_back(p);
    std::stable_sort(mine.begin(), mine.end(), [](const Json &a, const Json &b) { return jint(a, "order") < jint(b, "order"); });
    for (const auto &p : mine)
        presets.push_back(presetSummary(p));
    Json eqs = Json::array();
    for (const auto &e : cstate()["eqPresets"])
        if (jstr(e, "profileId") == profile() || jget(e, "profileId").is_null())
            eqs.push_back({{"equalizerPresetId", jget(e, "equalizerPresetId")}, {"name", jget(e, "name")},
                           {"equalizerSettings", jget(e, "equalizerSettings")}});
    Json dev = jget(jget(cstate(), "devices"), jstr(m_output, "id"));
    Json device = {{"max_pcm_sample_rate", jget(dev, "max_pcm_sample_rate").is_number() ? jget(dev, "max_pcm_sample_rate") : Json(192000)},
                   {"max_dsd_sample_rate", jget(dev, "max_dsd_sample_rate")},
                   {"mqa", {{"mqa_capabilities", "none"}, {"enable_mqa_decoder", true}}},
                   {"dsd_playback_strategy", jstrOr(dev, "dsd_playback_strategy", "convert_to_pcm")}};
    m_props.set("muse", {{"output", m_output},
                         {"presetId", cur ? jget(*cur, "dspPresetId") : Json()},
                         {"preset", cur ? presetSummary(*cur) : Json()},
                         {"settings", settings()},
                         {"presets", presets},
                         {"eqPresets", eqs},
                         {"device", device},
                         {"cloud", {{"state", m_syncing ? "syncing" : m_cloudError.empty() ? "idle" : "error"},
                                    {"pending", cstate()["pending"].size()},
                                    {"error", m_cloudError.empty() ? Json() : Json(m_cloudError)},
                                    {"at", m_cloudAt.empty() ? Json() : Json(m_cloudAt)}}}});
}

// ---- OPRA (19.5) ------------------------------------------------------------------------------------------------

std::string Muse::opraUrl(const std::string &rel) const
{
    if (rel.empty())
        return {};
    if (rel.starts_with("http://") || rel.starts_with("https://"))
        return rel;
    return m_config.bases.opra + "/" + (rel.starts_with("/") ? rel.substr(1) : rel);
}

void Muse::withOpra(std::function<void(bool, const std::string &)> fn)
{
    if (m_opra.loadedAt && Loop::nowMs() - m_opra.loadedAt < 5 * 60 * 1000)
        return fn(true, {});   // "OPRA database loading cache hit"
    if (m_session.offline())
        return fn(false, "Go online to browse the Roon Open Headphone Database");
    m_opra.waiters.push_back(std::move(fn));
    if (m_opra.loading)
        return;
    m_opra.loading = true;
    http::Request r;
    r.url = m_config.bases.opra + "/database_v1.jsonl";
    m_session.cloud().applyCloudTls(r);
    r.followRedirects = true;
    r.acceptGzip = true;
    r.timeoutMs = 5000;   // ARC's timeout
    http::Client::instance().send(r, [this, g = m_life.guard()](http::Response &resp) {
        if (!g)
            return;
        m_opra.loading = false;
        std::string err;
        if (!resp.ok()) {
            err = "OPRA: " + (resp.error.empty() ? "HTTP " + std::to_string(resp.status) : resp.error);
        } else {
            m_opra.vendors.clear();
            m_opra.products.clear();
            m_opra.eqs.clear();
            for (const auto &line : split(std::string_view(resp.body), '\n', true)) {
                bool ok = false;
                Json j = parseJson(line, &ok);
                if (!ok || !j.is_object())
                    continue;
                const std::string type = jstr(j, "type"), id = jstr(j, "id");
                if (id.empty())
                    continue;
                if (type == "vendor")
                    m_opra.vendors[id] = j;
                else if (type == "product")
                    m_opra.products[id] = j;
                else if (type == "eq")
                    m_opra.eqs[id] = j;
            }
            m_opra.loadedAt = Loop::nowMs();
        }
        auto w = std::move(m_opra.waiters);
        m_opra.waiters.clear();
        for (auto &f : w)
            f(err.empty(), err);
    });
}

Json Muse::opraQuery(const Json &args) const
{
    const std::string op = jstr(args, "op");
    auto vendorRow = [this](const Json &v) {
        const Json &d = jget(v, "data");
        int n = 0;
        for (const auto &[pid, p] : m_opra.products)
            if (jstr(jget(p, "data"), "vendor_id") == jstr(v, "id"))
                ++n;
        return Json {{"id", jget(v, "id")}, {"name", jget(d, "name")}, {"officialName", jget(d, "official_name")},
                     {"logo", jstr(d, "logo").empty() ? Json() : Json(opraUrl(jstr(d, "logo")))}, {"productCount", n}};
    };
    auto productRow = [this](const Json &p) {
        const Json &d = jget(p, "data");
        int n = 0;
        for (const auto &[eid, e] : m_opra.eqs)
            if (jstr(jget(e, "data"), "product_id") == jstr(p, "id"))
                ++n;
        const auto v = m_opra.vendors.find(jstr(d, "vendor_id"));
        return Json {{"id", jget(p, "id")}, {"name", jget(d, "name")}, {"vendorId", jget(d, "vendor_id")},
                     {"vendor", v == m_opra.vendors.end() ? Json() : jget(jget(v->second, "data"), "name")},
                     {"subtype", jget(d, "subtype")},
                     {"image", jstr(d, "line_art_96x64_png").empty() ? Json() : Json(opraUrl(jstr(d, "line_art_96x64_png")))},
                     {"eqCount", n}};
    };
    auto byName = [](Json &arr) {
        std::vector<Json> v(arr.begin(), arr.end());
        std::stable_sort(v.begin(), v.end(), [](const Json &a, const Json &b) {
            return toLowerAscii(jstr(a, "name")) < toLowerAscii(jstr(b, "name"));
        });
        arr = Json(v);
    };
    Json out = {{"vendors", Json::array()}, {"products", Json::array()}, {"eqs", Json::array()}};
    if (op == "vendors") {
        for (const auto &[id, v] : m_opra.vendors)
            out["vendors"].push_back(vendorRow(v));
        byName(out["vendors"]);
    } else if (op == "search") {
        // "Search by model name or manufacturer"
        const std::string q = toLowerAscii(trimmed(jstr(args, "q")));
        for (const auto &[id, v] : m_opra.vendors)
            if (!q.empty() && containsIgnoreCaseAscii(jstr(jget(v, "data"), "name"), q))
                out["vendors"].push_back(vendorRow(v));
        for (const auto &[id, p] : m_opra.products) {
            const auto v = m_opra.vendors.find(jstr(jget(p, "data"), "vendor_id"));
            const std::string vn = v == m_opra.vendors.end() ? "" : jstr(jget(v->second, "data"), "name");
            if (!q.empty() && (containsIgnoreCaseAscii(jstr(jget(p, "data"), "name"), q) || containsIgnoreCaseAscii(vn + " " + jstr(jget(p, "data"), "name"), q)))
                out["products"].push_back(productRow(p));
        }
        byName(out["vendors"]);
        byName(out["products"]);
    } else if (op == "products") {
        for (const auto &[id, p] : m_opra.products)
            if (jstr(jget(p, "data"), "vendor_id") == jstr(args, "vendorId"))
                out["products"].push_back(productRow(p));
        byName(out["products"]);
        if (auto v = m_opra.vendors.find(jstr(args, "vendorId")); v != m_opra.vendors.end())
            out["vendor"] = vendorRow(v->second);
    } else if (op == "eqs") {
        for (const auto &[id, e] : m_opra.eqs)
            if (jstr(jget(e, "data"), "product_id") == jstr(args, "productId")) {
                const Json &d = jget(e, "data");
                out["eqs"].push_back({{"id", id}, {"author", jget(d, "author")}, {"details", jget(d, "details")},
                                      {"link", jget(d, "link")}, {"parameters", jget(d, "parameters")}});
            }
        if (auto p = m_opra.products.find(jstr(args, "productId")); p != m_opra.products.end())
            out["product"] = productRow(p->second);
    }
    return out;
}

// ---- IPC --------------------------------------------------------------------------------------------------------

void Muse::registerCalls(ipc::Server &server)
{
    auto ok = [](ipc::Reply &r, Json v = Json::object()) { r(true, v); };
    server.addCall("setDspSettings", [this, ok](const Json &a, ipc::Reply r) {
        const Json &patch = jget(a, "settings");
        std::string err;
        if (!validSettingsPatch(patch, &err))
            return r(false, err);
        if (!currentPreset())
            return r(false, "no profile or output yet");
        editSettings([&](Json &s) { merge(s, patch); });
        ok(r, settings());
    });
    server.addCall("selectDspPreset", [this, ok](const Json &a, ipc::Reply r) {
        Json *p = findPreset(jstr(a, "dspPresetId"));
        if (!p || jstr(*p, "profileId") != profile())
            return r(false, "unknown preset");
        state()["selected"][profile() + "|" + jstr(m_output, "id")] = jstr(*p, "dspPresetId");
        save();
        publish();
        settingsChanged.emit();
        ok(r);
    });
    server.addCall("newDspPreset", [this, ok](const Json &a, ipc::Reply r) {
        if (profile().empty())
            return r(false, "no profile");
        const std::string icon = jstrOr(a, "icon", jstrOr(m_output, "icon", "custom"));
        if (!kIcons.count(icon))
            return r(false, "unknown icon");
        Json &list = state()["presets"];
        int order = 0;
        for (const auto &p : list)
            if (jstr(p, "profileId") == profile())
                order = std::max(order, jint(p, "order") + 1);
        const std::string name = trimmed(jstr(a, "name"));
        Json p = {{"dspPresetId", uuidV4()}, {"name", uniqueName(name.empty() ? "New preset" : name)}, {"icon", icon},
                  {"modificationTime", isoNow()}, {"version", 1}, {"profileId", profile()},
                  {"dspSettings", jbool(a, "copyCurrent") ? settings() : dspDefaults()}, {"restorePointSettings", nullptr},
                  {"order", order}, {"isVirtual", false}, {"createdForDeviceId", jget(m_output, "id")},
                  {"equalizerPreset", nullptr}, {"restorePointEqPreset", nullptr}};
        list.push_back(p);
        state()["selected"][profile() + "|" + jstr(m_output, "id")] = jstr(p, "dspPresetId");
        queueCloud("dspPreset.update", "dspPresetId", jstr(p, "dspPresetId"), p);
        save();
        publish();
        settingsChanged.emit();
        ok(r, {{"dspPresetId", p["dspPresetId"]}});
    });
    server.addCall("updateDspPreset", [this, ok](const Json &a, ipc::Reply r) {
        Json *p = findPreset(jstr(a, "dspPresetId"));
        if (!p || jstr(*p, "profileId") != profile())
            return r(false, "unknown preset");
        if (a.contains("icon") && !kIcons.count(jstr(a, "icon")))
            return r(false, "unknown icon");
        if (a.contains("name")) {
            const std::string n = trimmed(jstr(a, "name"));
            if (n.empty())
                return r(false, "a preset needs a name");
            (*p)["name"] = n;
        }
        if (a.contains("icon"))
            (*p)["icon"] = jstr(a, "icon");
        touch(*p);
        queueCloud("dspPreset.update", "dspPresetId", jstr(*p, "dspPresetId"), *p);
        save();
        publish();
        ok(r);
    });
    server.addCall("deleteDspPreset", [this, ok](const Json &a, ipc::Reply r) {
        const std::string id = jstr(a, "dspPresetId");
        Json &list = state()["presets"];
        bool found = false;
        for (size_t i = list.size(); i-- > 0;)
            if (jstr(list[i], "dspPresetId") == id && jstr(list[i], "profileId") == profile()) {
                if (!jbool(list[i], "isVirtual"))
                    queueCloud("dspPreset.remove", "dspPresetId", id, Json());
                list.erase(list.begin() + long(i));
                found = true;
            }
        if (!found)
            return r(false, "unknown preset");
        for (auto it = state()["selected"].begin(); it != state()["selected"].end();)
            it = jstr(it.value()) == id ? state()["selected"].erase(it) : std::next(it);
        save();
        publish();
        settingsChanged.emit();
        ok(r);
    });
    server.addCall("reorderDspPresets", [this, ok](const Json &a, ipc::Reply r) {
        const auto ids = jstringList(jget(a, "ids"));
        int order = 0;
        for (const auto &id : ids) {
            Json *p = findPreset(id);
            if (!p || jstr(*p, "profileId") != profile())
                return r(false, "unknown preset " + id);
            if (jint(*p, "order") != order) {
                (*p)["order"] = order;
                if (!jbool(*p, "isVirtual")) {
                    (*p)["modificationTime"] = isoNow();
                    queueCloud("dspPreset.update", "dspPresetId", id, *p);
                }
            }
            ++order;
        }
        save();
        publish();
        ok(r);
    });
    server.addCall("saveEqPreset", [this, ok](const Json &a, ipc::Reply r) {
        Json *cur = currentPreset();
        const std::string name = trimmed(jstr(a, "name"));
        if (!cur || name.empty())
            return r(false, "a name is needed");
        Json eq = {{"equalizerPresetId", uuidV4()}, {"name", name}, {"profileId", profile()}, {"version", 1},
                   {"equalizerSettings", jget(settings(), "parametric_eq")}, {"restorePointSettings", nullptr}};
        state()["eqPresets"].push_back(eq);
        queueCloud("equalizerPreset.update", "equalizerPresetId", jstr(eq, "equalizerPresetId"), eq);
        (*cur)["equalizerPreset"] = eq["equalizerPresetId"];
        touch(*cur);
        queueCloud("dspPreset.update", "dspPresetId", jstr(*cur, "dspPresetId"), *cur);
        save();
        publish();
        ok(r, {{"equalizerPresetId", eq["equalizerPresetId"]}});
    });
    server.addCall("applyEqPreset", [this, ok](const Json &a, ipc::Reply r) {
        Json *eq = findEq(jstr(a, "equalizerPresetId"));
        if (!eq)
            return r(false, "unknown EQ preset");
        const Json eqs = jget(*eq, "equalizerSettings");
        const std::string id = jstr(*eq, "equalizerPresetId");
        editSettings([&](Json &s) {
            const bool on = jbool(s["parametric_eq"], "is_enabled");
            s["parametric_eq"] = dspWithDefaults(Json {{"parametric_eq", eqs}})["parametric_eq"];
            s["parametric_eq"]["is_enabled"] = on || jbool(eqs, "is_enabled");
        });
        if (Json *cur = currentPreset()) {
            (*cur)["equalizerPreset"] = id;
            save();
            publish();
        }
        ok(r);
    });
    server.addCall("deleteEqPreset", [this, ok](const Json &a, ipc::Reply r) {
        const std::string id = jstr(a, "equalizerPresetId");
        Json &list = state()["eqPresets"];
        const size_t before = list.size();
        for (size_t i = list.size(); i-- > 0;)
            if (jstr(list[i], "equalizerPresetId") == id)
                list.erase(list.begin() + long(i));
        if (list.size() == before)
            return r(false, "unknown EQ preset");
        queueCloud("equalizerPreset.remove", "equalizerPresetId", id, Json());
        save();
        publish();
        ok(r);
    });
    server.addCall("setDeviceSettings", [this, ok](const Json &a, ipc::Reply r) {
        Json &dev = state()["devices"][jstr(m_output, "id")];
        if (!dev.is_object())
            dev = Json::object();
        if (a.contains("max_pcm_sample_rate")) {
            const Json &v = jget(a, "max_pcm_sample_rate");
            if (!v.is_null() && (!v.is_number_integer() || v.get<int>() < 8000))
                return r(false, "max_pcm_sample_rate is a rate in Hz");
            dev["max_pcm_sample_rate"] = v;
        }
        if (a.contains("dsd_playback_strategy")) {
            const std::string s = jstr(a, "dsd_playback_strategy");
            if (s != "convert_to_pcm" && s != "dop" && s != "dcs" && s != "native")
                return r(false, "dsd_playback_strategy is convert_to_pcm, dop, dcs or native");
            dev["dsd_playback_strategy"] = s;
        }
        save();
        publish();
        settingsChanged.emit();
        ok(r);
    });
    server.addCall("opra", [this](const Json &a, ipc::Reply r) {
        const std::string op = jstr(a, "op");
        if (op != "vendors" && op != "search" && op != "products" && op != "eqs" && op != "check")
            return r(false, "op is vendors, search, products, eqs or check");
        withOpra([this, a, op, r](bool ok, const std::string &err) {
            if (!ok)
                return r(false, err);
            if (op == "check") {
                // "There's an updated version of this preset": the chosen EQ differs from the database's.
                const Json s = settings();
                const Json &eq = jget(jget(s, "headphone_eq"), "equalizer");
                const auto it = m_opra.eqs.find(jstr(eq, "id"));
                return r(true, Json {{"updated", it != m_opra.eqs.end() && dumpJson(it->second) != dumpJson(eq)}});
            }
            r(true, opraQuery(a));
        });
    });
    server.addCall("selectHeadphoneEq", [this](const Json &a, ipc::Reply r) {
        withOpra([this, a, r](bool ok, const std::string &err) {
            if (!ok)
                return r(false, err);
            const auto e = m_opra.eqs.find(jstr(a, "eqId"));
            if (e == m_opra.eqs.end())
                return r(false, "unknown EQ");
            const auto p = m_opra.products.find(jstr(jget(e->second, "data"), "product_id"));
            if (p == m_opra.products.end())
                return r(false, "unknown product");
            const auto v = m_opra.vendors.find(jstr(jget(p->second, "data"), "vendor_id"));
            const Json vendor = v == m_opra.vendors.end() ? Json() : v->second, product = p->second, eq = e->second;
            editSettings([&](Json &s) {
                s["headphone_eq"] = {{"is_enabled", true}, {"repositoryUrl", m_config.bases.opra + "/"}, {"vendor", vendor},
                                     {"product", product}, {"equalizer", eq}};
            });
            r(true, Json::object());
        });
    });
    server.addCall("clearHeadphoneEq", [this, ok](const Json &, ipc::Reply r) {
        editSettings([&](Json &s) {
            s["headphone_eq"] = jget(dspDefaults(), "headphone_eq");
        });
        ok(r);
    });
    server.addCall("museSync", [this, ok](const Json &, ipc::Reply r) {
        m_cloudTimer.stop();
        cloudSync();
        ok(r);
    });
}

} // namespace arc
