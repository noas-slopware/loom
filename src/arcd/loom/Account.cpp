#include "Account.h"

#include "Rows.h"

#include "base/Strings.h"

namespace arc::loomapi {

using namespace loom::base;

Account::Account(LoomApi &api) : m_api(api)
{
    api.follow({"session", "connection", "cores", "coreId", "profiles", "profileId", "offline"}, [this] { publish(); });
    api.on("chooseCore", [&api](const Json &a, Reply reply) { api.native("selectCore", {{"coreId", jget(a, "id")}}, reply); });
    api.alias("disconnectCore", "disconnectCore");
    api.alias("reconnect", "reconnect");
    api.on("profile", [&api](const Json &a, Reply reply) {
        const bool ok = api.setArcProp("profileId", jget(a, "id"));
        reply(ok, ok ? Json::object() : Json("no such profile"));
    });
    for (const char *name : {"languagesChanged", "editorialChanged"})
        api.on(name, [this](const Json &, Reply reply) {
            sendLanguages();
            reply(true, Json::object());
        });
    sendLanguages();   // what Settings shows is what the Core gets, also when it was picked in an earlier version
    // Preferences the pages read when they are built.
    api.on("prefsChanged", [](const Json &, Reply reply) { reply(true, Json::object()); });
}

void Account::publish()
{
    auto &props = m_api.state().props;
    const std::string coreId = jstr(m_api.arc("coreId"));
    Json cores = Json::array();
    std::string name, version;
    for (const Json &c : m_api.arc("cores")) {
        cores.push_back({{"id", jget(c, "coreId")}, {"name", jget(c, "name")}, {"host", ""}, {"version", jget(c, "displayVersion")}});
        if (jstr(c, "coreId") == coreId) {
            name = jstr(c, "name");
            version = jstr(c, "displayVersion");
        }
    }
    m_api.controller().setCores(cores, coreId, version);
    Json profiles = Json::array();
    for (const Json &p : m_api.arc("profiles"))
        profiles.push_back({{"id", jget(p, "profileId")}, {"oid", jget(p, "profileId")}, {"name", jget(p, "name")}, {"image", imageKey(jget(p, "imageUrl"))}});
    m_api.controller().setProfiles(profiles, jstr(m_api.arc("profileId")));

    const std::string session = jstr(m_api.arc("session"), "state"), connection = jstr(m_api.arc("connection"), "state");
    const std::string link = connection == "connected" ? "connected" : session == "loggedIn" && !coreId.empty() ? "connecting" : "searching";
    m_api.controller().setConnection(name, link, link);
    const bool offline = jbool(m_api.arc("offline"), "active");
    props.set("libraryStatus", {{"state", link == "connected" || offline ? "ready" : "loading"}, {"internetConnected", !offline},
                                {"supportsGlobalBans", true}, {"supportsListenLater", true}});
}

// "Languages" and the text sources go to the Core with every page (`browseSettings`).
void Account::sendLanguages()
{
    const Json &known = m_api.arc("browseSettings");
    const auto pick = [](const Json &available, const std::vector<std::string> &wanted) {
        Json out = Json::array();
        for (const std::string &w : wanted)
            for (const Json &a : available)
                if (toLowerAscii(jstr(a)) == toLowerAscii(w))
                    out.push_back(a);
        return out;
    };
    Json set = {{"localizationContentSources", pick(jget(known, "availableContentSources"), m_api.controller().editorialSources())}};
    const Json languages = pick(jget(known, "availableLanguages"), m_api.controller().enabledNameLanguages());
    if (!languages.empty())
        set["localizationLanguages"] = languages;
    m_api.native("setBrowseSettings", set);
}

} // namespace arc::loomapi
