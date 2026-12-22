#include "WorkPage.h"

#include "AlbumPage.h"
#include "Rows.h"

#include "base/Strings.h"

#include <algorithm>
#include <format>

namespace arc::loomapi {

using namespace loom::base;

namespace {
// Roon's defaults: Recordings, by popularity, only complete recordings.
Json defaultView() { return {{"view", "recordings"}, {"ordering", "Popularity"}, {"complete", true}}; }
} // namespace

WorkPage::WorkPage(LoomApi &api, Library &library, Markers &markers)
    : m_api(api), m_markers(markers), m_recordings(api, library, markers, "track", 24), m_albums(api, library, markers, "album", 40)
{
    api.on("openWork", [this](const Json &a, Reply reply) { open(jstr(a, "key"), std::move(reply)); });
    api.on("workView", [this](const Json &a, Reply reply) {
        m_view = a.is_object() ? a : defaultView();
        if (tab().setView(m_view))
            load();
        render();
        reply(true, Json::object());
    });
    api.on("workMore", [this](const Json &, Reply reply) {
        tab().more();
        reply(true, Json::object());
    });
    for (BrowseTab *t : {&m_recordings, &m_albums})
        t->changed.connect(m_life, [this] { render(); });
    api.follow({"page:composition"}, [this] { render(); });
    markers.changed.connect(m_life, [this] { render(); });
}

void WorkPage::open(const std::string &id, Reply reply)
{
    if (id.empty())
        return reply(false, "no composition");
    m_id = id;
    m_view = defaultView();
    m_count = -1;
    m_recordings.clear();
    m_albums.clear();
    m_api.native("openPage", {{"page", "composition"}, {"compositionId", id}}, [reply](bool ok, const Json &r) { reply(ok, ok ? Json::object() : r); });
    m_recordings.setView(m_view);
    load();
}

void WorkPage::load()
{
    const std::string sort = textOr(m_view, "ordering", "Popularity");
    // Without a direction the Core's own default: Popularity descending, the others ascending.
    Json args = {{"compositionId", m_id}, {"ascending", jboolOr(m_view, "ascending", sort != "Popularity")},
                 {"ordering", sort == "Popularity" ? "popularity" : sort == "ReleaseDate" ? "originalReleaseDate" : sort == "Title" ? "title"
                              : sort == "AlbumTitle" ? (albums() ? "title" : "albumTitle") : albums() ? "originalReleaseDate" : "date"}};
    if (!albums())
        args["requireIsComplete"] = jboolOr(m_view, "complete", true);
    tab().load(albums() ? "composition/albums" : "composition/recordings", args);
}

void WorkPage::render()
{
    const Json &page = m_api.arc("page:composition");
    if (m_id.empty() || jstr(jget(page, "request"), "compositionId") != m_id || jbool(page, "cancelled"))
        return;
    if (m_count < 0 && m_recordings.loaded())
        m_count = int(m_recordings.groups().size());
    Json w = overview(page);
    addStatus(w, "work", page);
    if (jstr(w, "status") == "NotFound")
        w["error"] = "Roon doesn't know this composition.";
    addPerformances(w);
    m_api.controller().setWork(w);
}

Json WorkPage::overview(const Json &page) const
{
    const Json &frags = jget(page, "fragments"), &objects = jget(page, "objects"), &prefs = m_api.state().props.get("prefs");
    const Json &o = jget(objects, m_id), &info = jget(frags, "page.composition.info");
    if (!o.is_object())
        return {{"key", m_id}, {"oid", m_id}};
    const auto rows = [&](const Json &list) { return rowsOf(list, objects, m_markers, prefs); };
    const auto artists = [&](const char *type) { return rows(jget(jget(frags, type), "artists")); };

    Json w = workRow(o);
    m_markers.mark(w, "composition", m_id);
    const int from = yearOf(jget(info, "compositionStartDate")), to = yearOf(jget(info, "compositionEndDate")), length = jint(info, "lengthSeconds");
    const std::string start = from ? std::to_string(from) : "", end = to ? std::to_string(to) : "";
    w["compositionDates"] = !from && !to ? "" : from == to ? start : start + " - " + end;
    w["year"] = w["years"];
    w["period"] = jstr(info, "period");
    w["form"] = jstr(info, "form");
    w["minutes"] = length > 0 ? std::max(1, int(length / 60.0 + 0.5)) : 0;
    w["tags"] = Json::array();
    for (const Json &t : jget(info, "tags"))
        w["tags"].push_back({{"key", jget(t, "tagId")}, {"oid", jget(t, "tagId")}, {"name", jget(t, "name")}});
    w["texts"] = editorialTexts(frags, "page.composition.description", m_api.controller().editorialList());
    w["blurb"] = "";
    // Sections hold their parts; loomd's list is flat, each part with its section's title.
    w["parts"] = Json::array();
    const auto add = [&w](const auto &self, const Json &parts, const std::string &section) -> void {
        for (const Json &p : parts) {
            const std::string title = jstr(p, "title");
            if (const Json &inside = jget(p, "parts"); inside.is_array() && !inside.empty()) {
                self(self, inside, title);
                continue;
            }
            w["parts"].push_back({{"title", title}, {"role", jstr(p, "role")}, {"firstLine", jstr(p, "firstLine")}, {"sequence", jint(p, "sequenceNumber")},
                                  {"alternate", false}, {"section", section}});
        }
    };
    add(add, jget(jget(frags, "page.composition.parts"), "parts"), {});
    w["topPerformers"] = artists("page.composition.top_performers");
    w["topConductors"] = artists("page.composition.top_conductors");
    w["topEnsembles"] = artists("page.composition.top_ensembles");
    const Json &more = jget(frags, "page.composition.popular_form_by_composer");
    Json works = Json::array();
    for (const Json &row : rows(jget(more, "compositions")))
        if (jstr(row, "key") != m_id)
            works.push_back(row);
    w["moreForm"] = {{"form", jstr(more, "form")}, {"works", works}};
    return w;
}

void WorkPage::addPerformances(Json &w) const
{
    const BrowseTab &tab = albums() ? m_albums : m_recordings;
    const Json &prefs = m_api.state().props.get("prefs");
    const std::string sort = textOr(m_view, "ordering", "Popularity");
    const std::vector<Json> groups = tab.shown();
    Json rows = Json::array();
    size_t total = 0;
    if (albums()) {
        for (const Json &g : groups)
            for (const Json &i : jget(g, "items")) {
                if (total++ >= tab.limit())
                    continue;
                const std::string id = BrowseTab::idOf(i);
                const Json o = tab.object(id);
                if (!o.is_object())
                    continue;
                Json row = albumRow(o, prefs);
                m_markers.mark(row, "album", id);
                const int year = yearOf(jget(o, "originalReleaseDate"));
                const int shown = year ? year : yearOf(jget(o, "releaseDate"));
                row["year"] = shown ? std::to_string(shown) : std::string();
                rows.push_back(std::move(row));
            }
    } else {
        total = groups.size();
        for (size_t i = 0; i < std::min(total, tab.limit()); ++i) {
            Json row = tab.recordingRow(groups[i], sort);
            if (row.empty())
                break;   // still loading: Roon's order, up to the first missing one
            row["index"] = i;
            rows.push_back(std::move(row));
        }
    }
    w["view"] = m_view;
    w["rows"] = albums() ? Json::array() : rows;
    w["albums"] = albums() ? rows : Json::array();
    w["total"] = tab.loaded() || !tab.error().empty() ? Json(total) : Json(-1);
    w["more"] = total > tab.limit();
    w["loading"] = tab.loading();
    if (m_count >= 0)
        w["recordings"] = m_count;
}

} // namespace arc::loomapi
