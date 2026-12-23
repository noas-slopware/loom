#include "Browsers.h"

#include "Rows.h"

#include "base/Log.h"
#include "base/Strings.h"
#include "base/Unicode.h"

#include <algorithm>
#include <random>

namespace arc::loomapi {

using namespace loom::base;

namespace {

const std::vector<std::string> kAlbumRoles = {"key", "oid", "title", "artist", "format", "image", "subtitle", "badge", "compilation",
                                               "rating", "ratingMine", "isPick", "favorite", "banned", "listenLater", "isTidal", "isQobuz",
                                               "isKkbox", "isShow", "isMqa", "isLive", "isBootleg", "explicit", "inLibrary", "version"};
const std::vector<std::string> kArtistRoles = {"key", "oid", "name", "image", "subtitle"};
const std::vector<std::string> kListRoles = {"key", "oid", "kind", "title", "subtitle", "detail", "image", "trailing", "albumKey", "trackKey", "section",
                                              "number", "length", "date", "albumTitle", "period", "form", "instrumentation", "playOid", "artist",
                                              "composer", "dateAdded", "dynamicRange", "plays", "lastPlayed", "path", "location", "relativePath",
                                              "lastPlayedMs"};

// loomd's sort key as the Core's list: its name, whether it runs upwards, what a jump takes, and which of the text filter
// keys the letters are of (-1: none).
struct Order {
    const char *list;
    bool up;
    const char *jump;
    int text;
};
const std::map<std::string, std::map<std::string, Order>> kOrders = {
    {"albums", {{"artist", {"album_artist", true, "string", 1}}, {"most_played", {"most_played", false, "numeric", -1}},
                {"added", {"date_added", false, "date", -1}}, {"date", {"date", false, "date", -1}}, {"title", {"album_title", true, "string", 0}},
                {"random", {"album_title", true, "none", -1}}}},
    {"artists", {{"name", {"name", true, "string", 0}}, {"most_played", {"most_played", false, "numeric", -1}},
                 {"albums", {"album_count", false, "numeric", -1}}}},
    {"composers", {{"name", {"name", true, "string", 0}}, {"most_played", {"most_played", false, "numeric", -1}},
                   {"works", {"composition_count", false, "numeric", -1}}}},
    {"compositions", {{"title", {"composition_title", true, "string", 0}}, {"composer", {"composer_name", true, "string", 1}},
                      {"date", {"date", true, "date", -1}}}},
    {"tracks", {{"album_artist", {"album_artist", true, "string", 1}}, {"title", {"track_title", true, "string", 2}},
                {"album", {"album_title", true, "string", 0}}, {"plays", {"most_played", false, "numeric", -1}}}}};

Order orderOf(const std::string &kind, const std::string &key)
{
    const auto &orders = kOrders.at(kind);
    const auto it = orders.find(key);
    return it != orders.end() ? it->second : orders.contains("artist") ? orders.at("artist") : orders.contains("name") ? orders.at("name")
                                           : orders.contains("album_artist") ? orders.at("album_artist") : orders.at("title");
}

// The first number in a label ("2026", "Sep 2026"), -1 without one.
long numberIn(const std::string &label)
{
    const size_t at = label.find_first_of("0123456789");
    if (at == std::string::npos)
        return -1;
    const size_t end = label.find_first_not_of("0123456789", at);
    const std::string digits = label.substr(at, end == std::string::npos ? end : end - at);
    return digits.size() > 9 ? -1 : std::stol(digits);
}

long yearIn(const std::string &label)
{
    for (size_t at = 0; at + 4 <= label.size(); ++at)
        if (std::all_of(label.begin() + long(at), label.begin() + long(at) + 4, [](char c) { return c >= '0' && c <= '9'; }))
            return std::stol(label.substr(at, 4));
    return -1;
}

} // namespace

Browsers::Browsers(LoomApi &api, Library &library, Markers &markers) : m_api(api), m_library(library), m_markers(markers)
{
    api.controller().limitSorts({{"albums", {"artist", "most_played", "added", "date", "title", "random"}}, {"artists", {"name", "most_played", "albums"}},
                                 {"composers", {"name", "works", "most_played"}}, {"tracks", {"album_artist", "album", "title", "plays"}},
                                 {"works", {"title", "composer", "date"}}});
    add("albums", "albums", "album", "albums", kAlbumRoles);
    add("artists", "artists", "artist", "artists", kArtistRoles);
    add("composers", "composers", "artist", "library:composers", kArtistRoles);
    add("tracks", "tracks", "track", "library:tracks", kListRoles);
    add("works", "compositions", "composition", "library:works", kListRoles);
    add("genreAlbums", "albums", "album", "library:genreAlbums", kAlbumRoles);
    add("genreArtists", "artists", "artist", "library:genreArtists", kArtistRoles);

    api.follow({"connection", "offline", "coreId", "profileId", "browseSettings"}, [this] { loadAll(); });
    markers.changed.connect(m_life, [this] {
        for (auto &[name, p] : m_pages) {
            if (jbool(view(name), "favorites") && p.data)
                render(p);
            p.model->updateRows([this, &p](Json &row) { m_markers.mark(row, p.type, jstr(row, "key")); });
        }
    });

    api.on("sort", [this](const Json &a, Reply reply) {
        if (Page *p = page(a); p && p->data)
            render(*p);
        reply(true, Json::object());
    });
    const auto changed = [this](Page &p) {
        // Text, heart and classical only sift the lists that are here; Focus asks the Core.
        if (!p.data || focusOf(p) != p.focus)
            load(p);
        else
            return render(p);
        viewChanged.emit(p.name);   // the panel asks for its counts while the list loads
    };
    api.on("albumsView", [this, changed](const Json &, Reply reply) {
        changed(m_pages.at("albums"));
        reply(true, Json::object());
    });
    api.on("browserView", [this, changed](const Json &a, Reply reply) {
        if (Page *p = page(a))
            changed(*p);
        reply(true, Json::object());
    });
    api.on("composersView", [this, changed](const Json &, Reply reply) {
        changed(m_pages.at("composers"));
        reply(true, Json::object());
    });
    for (const char *name : {"genreAlbums", "genreArtists"})
        api.on(name, [this, name = std::string(name)](const Json &a, Reply reply) {
            Page &p = m_pages.at(name);
            if (p.genre != jstr(a, "name"))
                p.model->setIds({});   // the last genre's rows must not show under this one's title
            p.genre = jstr(a, "name");
            load(p);
            reply(true, Json::object());
        });
    api.on("browserSections", [this](const Json &a, Reply reply) {
        if (Page *p = page(a))
            sections(*p);
        reply(true, Json::object());
    });
    api.on("browserAlphaNav", [this](const Json &a, Reply reply) {
        if (Page *p = page(a))
            letters(*p, jstr(a, "prefix"));
        reply(true, Json::object());
    });
    api.on("browserAlphaNavJump", [this](const Json &a, Reply reply) {
        if (Page *p = page(a))
            jump(*p, jstr(a, "prefix"), false);
        reply(true, Json::object());
    });
    api.on("browserJump", [this](const Json &a, Reply reply) {
        if (Page *p = page(a))
            jump(*p, jstr(a, "text"), true);
        reply(true, Json::object());
    });
    api.on("playAlbumsView", [this](const Json &a, Reply reply) { play(m_pages.at("albums"), jstr(a, "how"), std::move(reply)); });
    api.on("playBrowserView", [this](const Json &a, Reply reply) {
        Page *p = page(a);
        if (!p)
            return reply(false, "Roon can't play everything in that view.");
        play(*p, jstr(a, "how"), std::move(reply));
    });
}

void Browsers::add(const std::string &name, const std::string &kind, const std::string &type, const std::string &model,
                   const std::vector<std::string> &roles)
{
    Page &p = m_pages[name];
    p.name = name;
    p.kind = kind;
    p.type = type;
    p.model = std::make_unique<IdModel>(
        roles,
        [this, kind](const std::vector<std::string> &ids, std::function<void(bool, const Json &)> done) {
            if (kind != "tracks")
                return m_library.fetchObjects(ids, std::move(done));
            m_library.fetchTracks(ids, [done = std::move(done)](bool ok, const Json &tracks) {
                Json byId = Json::object();
                for (const Json &t : ok ? tracks : Json::array())
                    byId[jstr(t, "trackId")] = t;
                done(ok, byId);
            });
        },
        [this, name, kind, type](const std::string &id, const Json &object) {
            Json o = object;
            if (!o.is_object()) {
                // Gone from the Core since the list was made: what the filter keys say.
                const Json keys = m_pages[name].data ? jget(m_pages[name].data->filter, id) : Json();
                std::string text = jstr(jat(keys, kind == "tracks" ? 2 : 0));
                text = text.substr(0, text.find('|'));
                o = {{kind == "albums" ? "albumId" : kind == "tracks" ? "trackId" : kind == "compositions" ? "compositionId" : "artistId", id},
                     {"title", text}, {"name", text}, {"isAvailableForPlayback", false}};
            }
            Json row = kind == "albums" ? albumRow(o, m_api.state().props.get("prefs")) : kind == "tracks" ? trackRow(o)
                     : kind == "compositions" ? workRow(o) : artistRow(o);
            m_markers.mark(row, type, id);
            return row;
        });
    m_api.state().models.setModel(model, p.model.get());
}

Browsers::Page *Browsers::page(const Json &args)
{
    const auto it = m_pages.find(jstr(args, "page"));
    return it == m_pages.end() ? nullptr : &it->second;
}

std::vector<std::string> Browsers::ids(const std::string &page) const
{
    const auto it = m_pages.find(page);
    return it == m_pages.end() ? std::vector<std::string>() : it->second.model->ids();
}

Json Browsers::view(const std::string &page) const
{
    return page == "albums" ? m_api.state().props.get("albumsView") : jget(m_api.state().props.get("browserViews"), page);
}

Json Browsers::focusOf(const Page &p) const
{
    if (p.name.starts_with("genre"))
        return criteria("albums", {{"focus", Json::array({{{"column", "genres"}, {"id", p.genre}}})}});
    const Json v = view(p.name);
    return criteria(p.name, v);
}

// Once per Core, profile, language setting and side of Offline mode; one list after the other, as they can be megabytes.
void Browsers::loadAll()
{
    const bool offline = jbool(m_api.arc("offline"), "active");
    if (!offline && jstr(m_api.arc("connection"), "state") != "connected")
        return;
    const std::string now = jstr(m_api.arc("coreId")) + " " + jstr(m_api.arc("profileId")) + (offline ? " offline " : " ") + m_library.browseSettings().dump();
    if (jstr(m_api.arc("profileId")).empty() || std::exchange(m_loadedFor, now) == now)
        return;
    for (auto &[name, p] : m_pages) {
        p.model->forgetRows();
        p.data.reset();
    }
    const bool running = !m_waiting.empty();
    m_waiting = {"albums", "artists", "composers", "tracks", "works"};
    if (!running)
        loadNext();
}

void Browsers::loadNext()
{
    if (m_waiting.empty())
        return;
    load(m_pages.at(m_waiting.front()), [this] {
        if (!m_waiting.empty())
            m_waiting.erase(m_waiting.begin());
        loadNext();
    });
}

void Browsers::load(Page &p, std::function<void()> done)
{
    const uint64_t asked = ++p.asked;
    p.focus = focusOf(p);
    p.model->setLoading(true);
    m_library.loadBrowser("loom:" + p.name, p.kind, p.focus, [this, &p, asked, done, g = m_life.guard()](bool ok, const std::string &err, std::shared_ptr<Library::Browser> data) {
        if (!g)
            return;
        if (asked == p.asked) {
            p.model->setLoading(false);
            if (ok) {
                p.data = data;
                count(p);
                render(p);
            } else {
                m_loadedFor.clear();   // tried again with the next connection
                logWarning("arcd: {} list: {}", p.name, err);
            }
        }
        if (done)
            done();
    });
}

void Browsers::count(const Page &p)
{
    if (!p.focus.empty() || !p.genre.empty() || p.name == "works" || p.data->sorted.empty())
        return;
    const Json &list = p.data->sorted.begin().value(), &classical = jget(p.data->extra, "items.is_classical");
    const size_t all = jget(list, "primarySort").size() + jget(list, "fallbackSort").size();
    m_totals[p.name] = p.name == "composers" && classical.is_object() ? jget(classical, "artistIds").size() : all;
    totalsChanged.emit();
}

void Browsers::render(Page &p)
{
    const Json v = view(p.name), sort = m_api.controller().sortFor(p.name.starts_with("genre") ? p.kind : p.name);
    const std::string key = jstr(sort, "key");
    const bool random = key == "random", asc = jboolOr(sort, "asc", true);
    const Order order = orderOf(p.kind, key);
    const Json &all = p.data->sorted;
    std::string name = order.list;
    bool flip = !random && asc != order.up;
    if (flip && all.contains(name + "_ascending")) {
        name += "_ascending";
        flip = false;
    }
    if (!all.contains(name) && !all.empty())
        name = all.begin().key();   // Offline mode has one order
    const Json &list = jget(all, name);

    // Ids with the label of their part of the list. What has no sort value stays last in both directions.
    std::vector<std::pair<std::string, std::string>> rows, rest;
    const Json &index = jget(list, "ascendingIndex");
    size_t at = 0, next = 0;
    std::string label;
    for (const Json &id : jget(list, "primarySort")) {
        while (next < index.size() && size_t(jint(index[next], "offset")) <= at)
            label = jstr(index[next++], "text");
        rows.emplace_back(jstr(id), label);
        ++at;
    }
    for (const Json &id : jget(list, "fallbackSort"))
        rest.emplace_back(jstr(id), std::string());
    if (flip)
        std::reverse(rows.begin(), rows.end());
    rows.insert(rows.end(), rest.begin(), rest.end());
    if (random) {
        std::mt19937 rng {uint32_t(jint(sort, "seed"))};
        std::shuffle(rows.begin(), rows.end(), rng);
    }

    const Json &marked = jget(p.data->extra, "items.is_classical");
    std::set<std::string> classical;
    for (const Json &id : jget(marked, p.kind == "compositions" ? "compositionIds" : "artistIds"))
        classical.insert(jstr(id));
    if (p.kind == "composers")
        m_api.controller().setComposerCounts({{"classical", classical.size()}, {"all", rows.size()}});
    const bool onlyClassical = marked.is_object() && (p.kind == "composers" ? m_api.controller().composersClassicalOnly()
                                                                             : p.kind == "compositions" && jbool(v, "classical"));
    const bool hearts = jbool(v, "favorites");
    const std::string text = caseFolded(trimmed(jstr(v, "filter")));
    std::set<std::string> without;   // what the tags to leave out are on: the Core's criteria can only require one
    for (const Json &f : jget(v, "focus"))
        if (jstr(f, "column") == "tags" && jbool(f, "exclude"))
            for (const Json &t : m_api.arcRows("tags"))
                if (jstr(t, "tagId") == jstr(f, "id"))
                    for (const Json &i : jget(t, "items"))
                        if (jstr(i, "objectType") == p.type)
                            without.insert(jstr(i, "objectId"));

    std::vector<std::string> ids;
    p.labels.clear();
    for (const auto &[id, l] : rows) {
        if ((onlyClassical && !classical.contains(id)) || (hearts && !m_markers.has("favorite", p.type, id)) || without.contains(id))
            continue;
        if (!text.empty()) {
            const Json &keys = jget(p.data->filter, id);
            if (std::none_of(keys.begin(), keys.end(), [&text](const Json &k) { return caseFolded(jstr(k)).find(text) != std::string::npos; }))
                continue;
        }
        ids.push_back(id);
        p.labels.push_back(random ? std::string() : l);
    }
    p.model->setIds(std::move(ids));
    if (jstr(m_api.state().props.get("browserSections"), "page") == p.name)
        sections(p);   // the page that shows them is open
    viewChanged.emit(p.name);
}

void Browsers::sections(const Page &p)
{
    Json out = Json::array();
    for (size_t i = 0; i < p.labels.size(); ++i) {
        if (p.labels[i].empty())
            continue;
        if (!out.empty() && jstr(out.back(), "label") == p.labels[i])
            out.back()["count"] = jint(out.back(), "count") + 1;
        else
            out.push_back({{"label", p.labels[i]}, {"shortLabel", p.labels[i]}, {"count", 1}, {"start", i}});
    }
    const std::string jump = orderOf(p.kind, jstr(m_api.controller().sortFor(p.name), "key")).jump;
    m_api.state().props.set("browserSections", {{"page", p.name}, {"jumpType", jump}, {"dateBubble", jump == "date"}, {"sections", out}});
}

std::string Browsers::sortText(const Page &p, const std::string &id) const
{
    const int which = orderOf(p.kind, jstr(m_api.controller().sortFor(p.name), "key")).text;
    return which < 0 || !p.data ? std::string() : caseFolded(jstr(jat(jget(p.data->filter, id), size_t(which))));
}

// The Core sorts "The Beatles" under B and doesn't send that text, so any word of the name may start with the letters.
bool Browsers::matches(const Page &p, const std::string &id, const std::string &prefix) const
{
    const std::string text = sortText(p, id);
    for (size_t at = text.find(prefix); at != std::string::npos; at = text.find(prefix, at + 1))
        if (at == 0 || text[at - 1] == ' ' || text[at - 1] == '|')
            return true;
    return false;
}

void Browsers::letters(const Page &p, const std::string &prefix)
{
    const std::string want = caseFolded(prefix);
    const auto &ids = p.model->ids();
    std::map<std::string, int> count;
    if (want.empty()) {
        for (const std::string &l : p.labels)
            if (!l.empty())
                ++count[l];
    } else {
        for (const std::string &id : ids) {
            const std::string text = sortText(p, id);
            std::set<std::string> after;
            for (size_t at = text.find(want); at != std::string::npos; at = text.find(want, at + 1)) {
                size_t end = at + want.size();
                if ((at && text[at - 1] != ' ' && text[at - 1] != '|') || end >= text.size() || text[end] == '|')
                    continue;
                std::string c;
                appendUtf8(c, utf8Next(text, end));
                after.insert(toUpperUnicode(c));
            }
            for (const std::string &c : after)
                ++count[c];
        }
    }
    Json chars = Json::array();
    for (const auto &[c, n] : count)
        chars.push_back({{"char", c}, {"count", n}});
    m_api.state().props.set("browserAlphaNav", {{"page", p.name}, {"prefix", prefix}, {"chars", chars}, {"status", "ok"},
                                                {"empty", chars.empty() ? "No suggestions available" : ""}});
}

void Browsers::jump(const Page &p, const std::string &text, bool typed)
{
    const Json sort = m_api.controller().sortFor(p.name);
    const std::string how = orderOf(p.kind, jstr(sort, "key")).jump, want = caseFolded(trimmed(text));
    const auto &ids = p.model->ids();
    const bool labelled = std::any_of(p.labels.begin(), p.labels.end(), [](const std::string &l) { return !l.empty(); });
    Json out = {{"page", p.name}, {"text", text}, {"index", -1}, {"status", "ok"}};
    if (typed && (how == "none" || (how != "string" && !labelled))) {
        out["status"] = "cannotJump";
        out["title"] = "Can't jump";
        out["message"] = "You can't quick jump using this sort method.";
    } else if (how == "string") {
        for (size_t i = 0; i < ids.size() && !want.empty() && jint(out, "index") < 0; ++i)
            if (caseFolded(p.labels[i]) == want)
                out["index"] = i;
        // Letters the index has no label for, or more than one of them: the name that starts with them, else a word of one.
        for (const bool start : {true, false})
            for (size_t i = 0; i < ids.size() && !want.empty() && jint(out, "index") < 0; ++i)
                if (start ? sortText(p, ids[i]).starts_with(want) : matches(p, ids[i], want))
                    out["index"] = i;
    } else {
        std::string digits = want.substr(0, want.find_first_not_of("0123456789"));
        if (digits.empty() || digits.size() > 6 || (how == "date" && digits.size() > 4)) {
            out["status"] = "invalid";
        } else {
            while (how == "date" && digits.size() < 4)
                digits += "0";   // "199" is 1990, as in Roon
            const long value = std::stol(digits);
            const bool asc = jboolOr(sort, "asc", true);
            for (size_t i = 0; i < p.labels.size(); ++i)
                if (const long l = how == "date" ? yearIn(p.labels[i]) : numberIn(p.labels[i]); l >= 0 && (asc ? l >= value : l <= value)) {
                    out["index"] = i;
                    break;
                }
        }
    }
    m_api.state().props.set("browserJump", out);
}

void Browsers::play(const Page &p, const std::string &how, Reply reply)
{
    const auto &ids = p.model->ids();
    if (ids.empty())
        return reply(false, "There is nothing to play.");
    if (p.name == "works" || ids.size() == 1) {
        if (ids.size() > 100 && how != "radio")
            return reply(false, "Those are too many compositions for ARC to play at once. Use Focus or the filter first.");
        static const std::map<std::string, std::string> kinds = {{"albums", "album"}, {"tracks", "track"}, {"artists", "artist"}, {"composers", "composer"}, {"works", "work"}};
        return m_api.dispatch("playSelection", {{"kind", kinds.at(p.name)}, {"oids", ids}, {"how", how}}, std::move(reply));
    }
    if (how == "radio")
        return reply(false, "ARC can start Roon Radio from one item only.");
    if (p.name != "albums" && p.name != "tracks")
        return reply(false, "ARC can play one artist at a time.");
    if (how == "next" || how == "queue") {
        const std::string mode = how == "next" ? "next" : "end";
        if (p.name == "tracks")
            return m_api.native("queueTracks", {{"trackIds", ids}, {"mode", mode}}, reply);
        auto list = std::make_shared<std::vector<std::string>>(ids);
        if (how == "next")
            std::reverse(list->begin(), list->end());   // each goes in front of the last one
        return appendAlbums(list, 0, mode, std::move(reply));
    }
    m_api.native("playList", {{"kind", p.name}, {"ids", ids}, {"shuffle", how == "shuffle"}}, m_api.starting(std::move(reply)));
}

void Browsers::appendAlbums(std::shared_ptr<std::vector<std::string>> ids, size_t at, const std::string &mode, Reply reply)
{
    if (at >= ids->size())
        return reply(true, Json::object());
    m_api.native("queueContainer", {{"type", "album"}, {"id", (*ids)[at]}, {"mode", mode}}, [this, ids, at, mode, reply, g = m_life.guard()](bool ok, const Json &r) {
        if (!g)
            return;
        if (!ok)
            return reply(false, r);
        appendAlbums(ids, at + 1, mode, reply);
    });
}

} // namespace arc::loomapi
