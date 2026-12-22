#include "Radio.h"

#include "Rows.h"

#include "base/Loop.h"
#include "base/Strings.h"

namespace arc::loomapi {

using namespace loom::base;

namespace {
std::string bandText(const Json &s) { return trimmed(jstr(s, "frequency") + " " + jstr(s, "band")); }

Json categoryRow(const Json &c)
{
    const std::string id = jstr(c, "categoryId");
    return {{"key", id}, {"oid", id}, {"kind", "category"}, {"title", jstr(c, "name")}, {"image", imageKey(jget(c, "imageUri"))}, {"description", jstr(c, "description")}};
}
} // namespace

Json stationRow(const Json &s)
{
    const std::string id = jstr(s, "stationId");
    return {{"key", id}, {"oid", id}, {"kind", "station"}, {"title", jstr(s, "name")}, {"subtitle", jstr(s, "location")}, {"detail", jstr(s, "frequency")}, {"image", imageKey(jget(s, "imageUri"))}};
}

Radio::Radio(LoomApi &api, Lists &lists) : m_api(api)
{
    const auto front = [this](const Json &a) {
        m_front.languages = jstringList(jget(a, "languages"));
        ask(m_front);
    };
    for (const char *name : {"liveradio", "recentradio", "radiocategories"})
        lists.add(name, front);
    lists.add("localradio", [this, front](const Json &a) {
        m_front.distance = jint(a, "radius");
        front(a);
    });
    for (const char *name : {"radiocategorychildren", "radiocategorylocal", "radiocategorystations"})
        lists.add(name, [this](const Json &a) {
            m_category.category = jstr(a, "category");
            m_category.languages = jstringList(jget(a, "languages"));
            ask(m_category);
        });
    lists.add("myliveradio", [this](const Json &) { m_api.native("openPage", {{"page", "stationbrowser"}}, [](bool, const Json &) {}); });

    api.on("liveRadioLanguages", [this](const Json &a, Reply reply) {
        if (jhas(a, "radius"))
            m_front.distance = jint(a, "radius");
        ask(m_front);
        reply(true, Json::object());
    });
    api.on("radioCategoryOpen", [this](const Json &a, Reply reply) {
        const std::string key = jstr(a, "key");
        if (key.empty())
            return reply(false, "no category");
        m_category = {key, {}, 0};
        m_api.state().props.set("radioCategory", {{"key", key}, {"loading", true}});
        ask(m_category);
        reply(true, Json::object());
    });
    api.on("radioCategoryClose", [this](const Json &, Reply reply) {
        m_category = {};
        m_api.state().props.set("radioCategory", Json::object());
        reply(true, Json::object());
    });
    api.on("radioStationOpen", [this](const Json &a, Reply reply) {
        m_station = jstr(a, "key");
        if (m_station.empty())
            return reply(false, "no station");
        m_api.state().props.set("radioStation", {{"key", m_station}, {"loading", true}});
        m_api.native("openPage", {{"page", "station"}, {"stationId", m_station}}, [reply](bool ok, const Json &r) { reply(ok, ok ? Json::object() : r); });
    });
    api.on("radioStationClose", [this](const Json &, Reply reply) {
        m_station.clear();
        m_api.state().props.set("radioStation", Json::object());
        reply(true, Json::object());
    });
    api.on("radioStreamPlay", [this](const Json &a, Reply reply) { m_api.native("playStation", {{"stationId", m_station}, {"streamId", jget(a, "oid")}}, std::move(reply)); });
    api.on("radioStreamDefault", [this](const Json &a, Reply reply) { m_api.native("setStationStream", {{"stationId", m_station}, {"streamId", jget(a, "oid")}}, std::move(reply)); });
    api.follow({"page:liveradio"}, [this] { renderPage(); });
    api.follow({"page:station", "page:stationbrowser", "stationStreams"}, [this] { renderStation(); });
    api.follow({"page:stationbrowser"}, [this] { renderLibrary(); });
}

Json Radio::requestOf(const Want &want) const
{
    Json r = {{"page", "liveradio"}};
    if (!want.category.empty())
        r["categoryId"] = want.category;
    if (!want.languages.empty())
        r["requireLanguages"] = want.languages;
    if (want.distance > 0)
        r["maxDistance"] = want.distance;
    return r;
}

void Radio::ask(Want &want)
{
    m_asked = &want;
    if (m_scheduled)
        return;   // the lists of a page are asked for together
    m_scheduled = true;
    Loop::instance().invokeLater([this] {
        m_scheduled = false;
        const Json args = requestOf(*m_asked), &page = m_api.arc("page:liveradio"), &running = jget(page, "request");
        if (jbool(page, "loading") && jget(running, "categoryId") == jget(args, "categoryId") && jget(running, "requireLanguages") == jget(args, "requireLanguages")
            && jget(running, "maxDistance") == jget(args, "maxDistance"))
            return;
        m_api.native("openPage", args, [](bool, const Json &) {});
    }, m_life.guard());
}

void Radio::failed(const std::vector<std::string> &lists, const Json &page)
{
    const bool bad = !jbool(page, "loading") && !jbool(page, "complete") && !jbool(page, "cancelled");
    Json all = m_api.state().props.get("modelStatus");
    if (!all.is_object())
        all = Json::object();
    for (const std::string &list : lists)
        if (bad)
            all["list:" + list] = {{"failed", true}, {"status", jbool(page, "notFound") ? "NotFound" : "NetworkError"}, {"network", !jbool(page, "notFound")}, {"text", ""}};
        else if (jbool(page, "complete"))
            all.erase("list:" + list);
    m_api.state().props.set("modelStatus", all);
}

void Radio::renderPage()
{
    const Json &page = m_api.arc("page:liveradio"), &frags = jget(page, "fragments");
    if (!page.is_object() || jbool(page, "cancelled"))
        return;
    const std::string category = jstr(jget(page, "request"), "categoryId");
    const bool front = category.empty();
    if (!front && category != m_category.category)
        return;
    failed(front ? std::vector<std::string> {"liveradio", "localradio", "recentradio", "radiocategories"}
                 : std::vector<std::string> {"radiocategorystations", "radiocategorylocal", "radiocategorychildren"}, page);
    // A part that hasn't arrived leaves its list as it is; one the Core has nothing for empties it.
    const auto fill = [&](const char *list, const std::string &part, const char *key, Json (*row)(const Json &)) {
        const std::string type = "page.liveradio." + part;
        if (!frags.contains(type) && !jbool(page, "complete"))
            return;
        Json rows = Json::array();
        for (const Json &o : jget(jget(frags, type), key))
            rows.push_back(row(o));
        m_api.controller().listModel(list)->setRows(rows);
    };
    fill(front ? "localradio" : "radiocategorylocal", "local_stations", "stations", stationRow);
    fill(front ? "liveradio" : "radiocategorystations", front ? "popular_stations" : "stations", "stations", stationRow);
    fill(front ? "radiocategories" : "radiocategorychildren", "categories", "categories", categoryRow);
    if (front) {
        fill("recentradio", "recently_played", "stations", stationRow);
        if (const Json &l = jget(jget(frags, "page.liveradio.languages"), "languages"); l.is_array()) {
            Json radio = m_api.controller().liveRadio();
            if (!radio.is_object())
                radio = Json::object();
            radio["languages"] = l;
            m_api.controller().setLiveRadio(radio);
        }
        return;
    }
    const Json &c = jget(jget(frags, "page.liveradio.category_info"), "category");
    const std::string name = jstr(c, "name");
    if (c.is_object())
        m_api.state().props.set("radioCategory", {{"key", category}, {"oid", category}, {"loading", false}, {"name", name}, {"description", jstr(c, "description")},
                                                  {"image", imageKey(jget(c, "imageUri"))}, {"locations", name == "Locations"}, {"stationsTitle", name + " stations"}});
    else if (!jbool(page, "loading"))
        m_api.state().props.set("radioCategory", {{"key", category}, {"loading", false}, {"failed", true}, {"status", jbool(page, "complete") ? "NotFound" : "NetworkError"}, {"network", !jbool(page, "complete")}});
}

void Radio::renderStation()
{
    const Json &page = m_api.arc("page:station");
    if (m_station.empty() || jstr(jget(page, "request"), "stationId") != m_station || jbool(page, "cancelled"))
        return;
    const Json &info = jget(jget(page, "fragments"), "page.station.info"), &s = jget(info, "station");
    if (!s.is_object()) {
        if (jbool(page, "loading"))
            return;
        const bool gone = jbool(page, "notFound");
        const Json error = gone ? Json {{"title", "Station no longer exists"}} : Json {{"title", "Station unavailable"}, {"text", "Please check your internet connection."}};
        m_api.state().props.set("radioStation", {{"key", m_station}, {"loading", false}, {"failed", true}, {"status", gone ? "NotFound" : "NetworkError"}, {"error", error}});
        return;
    }
    const std::string chosen = jstr(m_api.arc("stationStreams"), m_station);
    bool known = false;
    for (const Json &x : jget(info, "streams"))
        known = known || jstr(x, "streamId") == chosen;
    Json streams = Json::array(), categories = Json::array();
    for (const Json &x : jget(info, "streams")) {
        const std::string id = jstr(x, "streamId");
        const bool isDefault = known ? id == chosen : jbool(x, "isDefault"), available = jbool(x, "isAvailable");
        Json row = {{"oid", id}, {"id", id}, {"format", jstr(x, "format")}, {"url", jstr(x, "uri")}, {"available", available}, {"default", isDefault}, {"label", isDefault ? "Default stream" : "Make default"}};
        if (!available)
            row["unavailableText"] = "This stream is unavailable in your country";
        streams.push_back(std::move(row));
    }
    for (const Json &c : jget(info, "categories"))
        categories.push_back({{"key", jstr(c, "categoryId")}, {"title", jstr(c, "name")}, {"oid", jstr(c, "categoryId")}});
    bool mine = false;
    for (const Json &i : jget(jget(jget(m_api.arc("page:stationbrowser"), "fragments"), "page.stationbrowser.items"), "items"))
        mine = mine || jstr(jget(i, "station"), "stationId") == m_station;
    const Json &ads = jget(s, "hasAdvertising"), &isExplicit = jget(s, "isExplicit");
    m_api.state().props.set("radioStation",
        {{"key", m_station}, {"oid", m_station}, {"loading", false}, {"name", jstr(s, "name")}, {"image", imageKey(jget(s, "imageUri"))}, {"type", ""}, {"location", jstr(s, "location")},
         {"frequency", jstr(s, "frequency")}, {"band", jstr(s, "band")}, {"frequencyBand", bandText(s)}, {"description", jstr(info, "description")}, {"website", jstr(info, "website")},
         {"keywords", jstringList(jget(info, "keywords"))}, {"languages", Json::array()}, {"explicit", jbool(isExplicit)}, {"adFree", ads.is_boolean() && !jbool(ads)}, {"hasAdvertising", ads},
         {"isExplicit", isExplicit}, {"inLibrary", mine}, {"editable", false}, {"deletable", false}, {"categories", categories}, {"streams", streams}, {"complete", true}});
}

void Radio::renderLibrary()
{
    const Json &page = m_api.arc("page:stationbrowser"), &items = jget(jget(jget(page, "fragments"), "page.stationbrowser.items"), "items");
    failed({"myliveradio"}, page);
    if (!items.is_array())
        return;
    Json rows = Json::array();
    for (const Json &i : items)
        rows.push_back(stationRow(jget(i, "station")));
    m_api.controller().listModel("myliveradio")->setRows(rows);
}

} // namespace arc::loomapi
