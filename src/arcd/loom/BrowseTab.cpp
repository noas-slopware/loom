#include "BrowseTab.h"

#include "Rows.h"

#include "base/Strings.h"
#include "base/Unicode.h"

#include <algorithm>
#include <format>
#include <limits>

namespace arc::loomapi {

using namespace loom::base;

namespace {
std::string span(const std::string &from, const std::string &to) { return !from.empty() && !to.empty() && from != to ? from + " – " + to : from; }
} // namespace

BrowseTab::BrowseTab(LoomApi &api, Library &library, Markers &markers, std::string type, size_t step)
    : m_api(api), m_library(library), m_markers(markers), m_type(std::move(type)), m_step(step ? step : std::numeric_limits<size_t>::max()), m_limit(m_step)
{
    library.outdated.connect(m_life, [this] {
        m_objects.clear();
        if (!m_list.empty())
            load(m_list, Json(m_args));
    });
}

std::string BrowseTab::idOf(const Json &item)
{
    for (const char *k : {"trackId", "albumId", "compositionId"})
        if (const std::string id = jstr(item, k); !id.empty())
            return id;
    return {};
}

void BrowseTab::clear()
{
    ++m_seq;
    m_list.clear();
    m_view = m_info = Json::object();
    m_groups = Json::array();
    m_objects.clear();
    m_limit = m_step;
    m_loading = m_loaded = false;
    m_error.clear();
}

bool BrowseTab::setView(const Json &view)
{
    const auto core = [](Json v) {   // what the Core is asked for: everything arcd doesn't filter itself
        for (const char *k : {"text", "library", "favorites", "focus", "modes"})
            v.erase(k);
        return v;
    };
    const Json next = view.is_object() ? view : Json::object();
    const bool ask = !m_loaded || core(m_view) != core(next);
    m_view = next;
    m_limit = m_step;
    if (!ask)
        fetchShown();
    return ask;
}

void BrowseTab::load(const std::string &list, const Json &more)
{
    m_list = list;
    m_args = more;
    Json args = {{"list", list}, {"objects", false}};
    args.update(more);
    const uint64_t seq = ++m_seq;
    m_limit = m_step;
    m_loading = true;
    m_error.clear();
    changed.emit();
    m_api.native("browse", args, [this, guard = m_life.guard(), seq](bool ok, const Json &r) {
        if (!guard || seq != m_seq)
            return;
        m_loading = false;
        m_loaded = ok;
        m_error = ok ? std::string() : textOr(r, "error", "error");
        m_groups = ok && jget(r, "groups").is_array() ? r["groups"] : Json::array();
        m_info = ok ? jget(r, "filterInfo") : Json();
        fetchShown();
    });
}

void BrowseTab::more()
{
    if (m_limit <= std::numeric_limits<size_t>::max() - m_step)
        m_limit += m_step;
    fetchShown();
}

Json BrowseTab::object(const std::string &id) const
{
    const auto at = m_objects.find(id);
    return at == m_objects.end() ? Json() : at->second;
}

bool BrowseTab::filters() const { return !trimmed(jstr(m_view, "text")).empty() || jbool(m_view, "library") || jbool(m_view, "favorites"); }

// A filter needs the objects of the whole list; without one only what shows is read.
void BrowseTab::fetchShown()
{
    const size_t limit = filters() ? std::numeric_limits<size_t>::max() : m_limit;
    std::vector<std::string> missing;
    size_t n = 0;
    for (const Json &g : m_groups) {
        if (n >= limit)
            break;
        for (const Json &i : jget(g, "items")) {
            if (m_type != "track" && n++ >= limit)
                break;
            if (const std::string id = idOf(i); !id.empty() && !m_objects.contains(id))
                missing.push_back(id);
        }
        if (m_type == "track")
            ++n;
    }
    if (missing.empty())
        return changed.emit();
    const uint64_t seq = ++m_seq;
    m_loading = true;
    changed.emit();
    m_library.fetchObjects(missing, [this, guard = m_life.guard(), seq, missing](bool ok, const Json &objects) {
        if (!guard || seq != m_seq)
            return;
        m_loading = false;
        if (!ok && m_objects.empty())
            m_error = "error";
        if (ok)
            for (const std::string &id : missing)
                m_objects[id] = jget(objects, id);   // null: the Core doesn't know it, don't ask again
        changed.emit();
    });
}

std::vector<Json> BrowseTab::shown() const
{
    const std::string text = caseFolded(trimmed(jstr(m_view, "text")));
    const bool library = jbool(m_view, "library"), favorites = jbool(m_view, "favorites");
    const auto fits = [&](const Json &i) {
        const std::string id = idOf(i);
        if (library && !jbool(i, "isInLibrary"))
            return false;
        if (favorites && !m_markers.has("favorite", m_type, id))
            return false;
        if (text.empty())
            return true;
        const Json o = object(id);
        for (const std::string &s : {jstr(o, "title"), jstr(o, "albumArtist"), jstr(jget(o, "album"), "title"), jstr(jget(o, "album"), "albumArtist"),
                                     jstr(jget(o, "composition"), "title")})
            if (caseFolded(s).find(text) != std::string::npos)
                return true;
        for (const Json &c : jget(o, "credits"))
            if (caseFolded(jstr(jget(c, "artist"), "name")).find(text) != std::string::npos)
                return true;
        return false;
    };
    std::vector<Json> out;
    for (const Json &g : m_groups) {
        Json items = Json::array();
        const Json &all = jget(g, "items");
        if (m_type == "track") {   // a performance stays whole
            if (std::any_of(all.begin(), all.end(), fits))
                items = all;
        } else {
            std::copy_if(all.begin(), all.end(), std::back_inserter(items), fits);
        }
        if (items.empty())
            continue;
        Json group = g;
        group["items"] = std::move(items);
        out.push_back(std::move(group));
    }
    return out;
}

// One performance: "Performed by" is its ensembles, else its main performers, else the album's artist line; "Featuring" the main
// performers next to ensembles. The people are those of all its tracks.
Json BrowseTab::recordingRow(const Json &group, const std::string &sort) const
{
    Json oids = Json::array(), composers = Json::array(), conductors = Json::array(), ensembles = Json::array(), mains = Json::array(), performers = Json::array();
    Json first;
    int length = 0;
    const auto add = [](Json &to, const Json &p) {
        const Json who = person(p);
        if (std::find(to.begin(), to.end(), who) == to.end())
            to.push_back(who);
    };
    for (const Json &i : jget(group, "items")) {
        const std::string id = idOf(i);
        const Json o = object(id);
        if (!o.is_object())
            continue;
        if (first.is_null())
            first = o;
        oids.push_back(id);
        length += jint(o, "lengthSeconds");
        for (const Json &c : jget(jget(o, "composition"), "composers"))
            add(composers, c);
        for (const Json &c : jget(o, "credits")) {
            const std::string type = jstr(c, "type");
            if (oids.size() == 1 && (type == "Conductor" || type == "MainPerformer" || type == "Performer" || type == "Ensemble"))
                add(performers, jget(c, "artist"));
            if (type == "Conductor" || type == "Ensemble" || type == "MainPerformer")
                add(type == "Conductor" ? conductors : type == "Ensemble" ? ensembles : mains, jget(c, "artist"));
        }
    }
    if (first.is_null())
        return Json::object();
    const Json &album = jget(first, "album"), &work = jget(first, "composition");
    const std::string location = jstr(first, "performanceLocation"), id = jstr(first, "trackId");
    const std::string when = span(dateWords(jget(first, "performanceStartDate")), dateWords(jget(first, "performanceEndDate")));
    const Json &original = jget(album, "originalReleaseDate");
    const std::string released = dateWords(yearOf(original) ? original : jget(album, "releaseDate"));
    const int year = yearOf(original) ? yearOf(original) : yearOf(jget(album, "releaseDate"));
    std::vector<std::string> who, performed;
    for (const Json &p : performers)
        who.push_back(jstr(p, "name"));
    if (who.empty() && !jstr(album, "albumArtist").empty())
        who.push_back(jstr(album, "albumArtist"));
    for (const std::string &s : {when, location})
        if (!s.empty())
            performed.push_back(s);
    const size_t tracks = jget(group, "items").size();
    return {{"performers", join(who, ", ")}, {"performerLinks", performers}, {"performed", join(performed, ", ")},
            {"released", year ? std::format("Released {}", year) : std::string()},
            {"oid", id}, {"oids", oids}, {"trackKey", id}, {"performanceOid", id}, {"title", textOr(work, "title", jstr(first, "title"))}, {"tracks", tracks},
            {"length", length}, {"complete", jboolOr(first, "isCompletePerformance", true)}, {"image", imageKey(jget(album, "imageUri"))}, {"album", jstr(album, "title")},
            {"albumKey", jstr(album, "albumId")}, {"performedBy", jstr(album, "albumArtist")}, {"performedByPeople", ensembles.empty() ? mains : ensembles},
            {"composedBy", composers}, {"conductedBy", conductors}, {"featuring", ensembles.empty() ? Json::array() : mains}, {"ensembles", ensembles}, {"mainPerformers", mains},
            {"performedLabel", location.empty() ? "Performed" : "Performed at"}, {"performedText", location.empty() ? when : when.empty() ? location : location + ", " + when},
            {"recordingDate", when}, {"releaseDate", released}, {"dateText", sort == "ReleaseDate" ? released : when}, {"appearsOn", jstr(album, "title")}};
}

} // namespace arc::loomapi
