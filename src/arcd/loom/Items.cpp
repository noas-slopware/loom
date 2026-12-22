#include "Items.h"

#include "Rows.h"

#include "base/Strings.h"

#include <algorithm>
#include <map>
#include <set>

namespace arc::loomapi {

using namespace loom::base;

std::string Item::title() const
{
    return trimmed(textOr(object, "title", jstr(object, "name")));
}

std::string Items::service(const Json &o)
{
    const std::string from = toLowerAscii(textOr(o, "contentSource", jstr(o, "source")));
    for (const char *s : {"tidal", "qobuz", "kkbox", "nugs"})
        if (from.find(s) != std::string::npos)
            return s;
    return from.find("local") != std::string::npos ? "local" : "";
}

std::string Items::open(const std::string &kind) const
{
    static const std::map<std::string, std::pair<const char *, const char *>> pages = {
        {"album", {"album", "key"}}, {"artist", {"artist", "key"}}, {"composer", {"artist", "key"}}, {"work", {"work", "key"}},
        {"playlist", {"playlistInfo", "oid"}}, {"tag", {"tagInfo", "id"}}, {"genre", {"genre", "name"}}, {"mix", {"mix", "oid"}}, {"station", {"radioStation", "oid"}}};
    const auto at = pages.find(kind);
    return at == pages.end() ? std::string() : jstr(m_api.state().props.get(at->second.first), at->second.second);
}

Item Items::item(const std::string &kind, const std::string &id) const
{
    static const std::map<std::string, std::string> types = {{"album", "album"}, {"track", "track"}, {"artist", "artist"}, {"composer", "artist"}, {"work", "composition"},
                                                             {"performance", "track"}, {"queue", "track"}, {"playlistItem", "track"}, {"mixItem", "track"}, {"playlist", "playlist"}, {"tag", "tag"}, {"genre", "genre"}};
    const auto type = types.find(kind);
    Item i {.kind = kind, .type = type == types.end() ? std::string() : type->second, .id = id, .row = {}, .tracks = {}, .object = {}};
    const auto row = [&](const Json &rows, const char *key) -> const Json & {
        static const Json none;
        const auto at = std::find_if(rows.begin(), rows.end(), [&](const Json &r) { return jstr(r, key) == id; });
        return at == rows.end() ? none : *at;
    };
    if (kind == "playlistItem" || kind == "mixItem") {
        i.kind = "track";
    } else if (kind == "queue") {
        i.kind = "track";
        i.row = id;
        i.id = jstr(row(Json(m_api.arcRows("queue")), "id"), "trackId");
    } else if (kind == "performance") {   // the recording by its own id or by its first track's
        const Json &rows = jget(m_api.state().props.get("work"), "rows");
        const Json &named = row(rows, "performanceOid"), &r = named.is_object() ? named : row(rows, "oid");
        i.tracks = jstringList(jget(r, "oids"));
        if (!i.tracks.empty())
            i.id = i.tracks.front();
        else
            i.tracks = {id};
    } else if (kind == "playlist") {
        i.object = m_api.playlist(id);
    } else if (kind == "tag") {
        i.object = row(Json(m_api.arcRows("tags")), "tagId");
    } else if (kind == "genre") {
        i.object = {{"name", id}};
    } else if (kind == "station") {
        i.object = {{"name", ""}};
        const auto *rows = m_api.controller().listModel("myliveradio");
        for (int n = 0; n < rows->count(); ++n)
            if (const Json r = rows->get(n); jstr(r, "oid") == id)
                i.object = r;
        if (const Json &station = m_api.state().props.get("radioStation"); jstr(station, "oid") == id)
            i.object = station;
    } else if (kind == "mix") {
        i.object = {{"title", ""}};
        for (const char *shelf : {"tidal/GetDailyMixes", "tidal/GetHistoryMixes"}) {
            const auto *rows = m_api.controller().shelfModel(shelf);
            for (int n = 0; n < rows->count(); ++n)
                if (const Json r = rows->get(n); jstr(r, "oid") == id)
                    i.object = r;
        }
        if (const Json &r = row(jget(m_api.state().props.get("home"), "mixes"), "oid"); r.is_object())
            i.object = r;
        if (const Json &mix = m_api.state().props.get("mix"); jstr(mix, "oid") == id)
            i.object = mix;
    }
    return i;
}

std::vector<Item> Items::of(const Json &a) const
{
    std::string kind = jstr(a, "kind");
    std::vector<std::string> ids;
    if (kind == "queueAll") {   // the queue picker: what was before the playing row, what is after it, everything
        kind = "track";
        const std::string scope = textOr(a, "scope", "all");
        bool before = true;
        for (const Json &r : m_api.arcRows("queue")) {
            const bool current = jbool(r, "current");
            before = before && !current;
            if (scope == "all" || (!current && (scope == "previous") == before))
                ids.push_back(jstr(r, "trackId"));
        }
    } else if (jbool(a, "all")) {
        const auto left = jstringList(jget(a, "except"));
        const std::set<std::string> except(left.begin(), left.end());
        for (const std::string &id : m_browsers.ids(jstr(a, "page")))
            if (!except.contains(id))
                ids.push_back(id);
    } else {
        ids = jstringList(jget(a, "oids"));
        for (const char *k : {"oid", "key", "name"})
            if (const std::string id = jstr(a, k); ids.empty() && !id.empty())
                ids.push_back(id);
        if (ids.empty() && !a.contains("oids"))
            ids.push_back(open(kind));
    }
    std::vector<Item> out;
    std::set<std::string> seen;
    for (const std::string &id : ids)
        if (!id.empty() && seen.insert(id).second)
            out.push_back(item(kind, id));
    return out;
}

void Items::read(const Json &args, Reply failed, std::function<void(std::vector<Item>)> then) { read(of(args), std::move(failed), std::move(then)); }

void Items::read(std::vector<Item> items, Reply failed, std::function<void(std::vector<Item>)> then)
{
    const std::string gone = items.size() > 1 ? "Some of the selected items aren't loaded any more; select them again." : "That isn't loaded any more; open it again.";
    if (items.empty())
        return failed(false, gone);
    std::vector<std::string> ask;
    for (const Item &i : items) {
        if (i.id.empty())
            return failed(false, gone);
        if (!i.object.is_object()) {
            if (i.type == "playlist" || i.type == "tag" || i.type.empty())
                return failed(false, gone);
            ask.push_back(i.id);
        }
    }
    if (ask.empty())
        return then(std::move(items));
    m_library.fetchObjects(ask, [items = std::move(items), failed, then, gone, g = m_life.guard()](bool ok, const Json &objects) mutable {
        if (!g)
            return;
        if (!ok)
            return failed(false, "Your Roon Server didn't answer. Try again.");
        for (Item &i : items) {
            if (!i.object.is_object())
                i.object = jget(objects, i.id);
            if (!i.object.is_object())
                return failed(false, gone);
        }
        then(std::move(items));
    });
}

} // namespace arc::loomapi
