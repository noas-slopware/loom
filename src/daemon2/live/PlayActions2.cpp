#include "PlayActions2.h"

#include <algorithm>
#include <map>
#include <set>

namespace loom::daemon2 {

using loom::base::Json;
using loom::base::jget;
using loom::base::jstr;

namespace {

struct Category {
    const char *id;
    const char *name;   // "" = not in Settings > Play actions (uncounted, channels): never customized
    std::vector<const char *> items;   // the default list, in order (the first is the one-click action)
    std::vector<const char *> valid;   // what the user may switch on, in Roon's order
};

// $defaultoverrides (pawmashers.broo:15-88), in Roon's order; every description is ''.
const std::vector<Category> &categories()
{
    static const std::vector<Category> c = {
        {"uncounted", "", {"play_now", "shuffle_play", "add_next", "add_to_queue", "start_radio"},
         {"play_now", "shuffle_play", "add_next", "add_to_queue", "start_radio"}},
        {"channels", "", {"play_now"}, {"play_now"}},
        {"albums", "Albums", {"play_now", "add_next", "add_to_queue", "start_radio"},
         {"shuffle_play", "play_now", "add_next", "add_to_queue", "start_radio"}},
        {"tracks_in_album", "Tracks in albums", {"play_now_from_here", "play_now", "add_next", "add_to_queue", "start_radio"},
         {"play_now_from_here", "add_next_from_here", "add_to_queue_from_here", "play_now", "add_next", "add_to_queue", "start_radio"}},
        {"playlists", "Playlists and mixes", {"play_now", "shuffle_play", "add_next", "add_to_queue", "start_radio"},
         {"shuffle_play", "play_now", "add_next", "add_to_queue"}},
        {"tags", "Tags", {"shuffle_play"}, {"shuffle_play"}},
        {"tracks_in_playlist", "Tracks in playlists and mixes", {"play_now_from_here", "play_now", "add_next", "add_to_queue", "start_radio"},
         {"play_now_from_here", "add_next_from_here", "add_to_queue_from_here", "play_now", "add_next", "add_to_queue", "start_radio"}},
        {"tracks_and_performances", "Tracks and recordings", {"play_now", "add_next", "add_to_queue", "start_radio"},
         {"play_now", "add_next", "add_to_queue", "start_radio"}},
        {"compositions", "Compositions", {"play_now", "add_next", "add_to_queue"}, {"shuffle_play", "play_now", "add_next", "add_to_queue"}},
        {"composers_artists", "Composers and artists", {"play_now", "start_radio"}, {"shuffle_play", "play_now", "start_radio"}},
        {"labels", "Labels", {"shuffle_play"}, {"shuffle_play"}},
    };
    return c;
}

const Category *categoryOf(const std::string &id)
{
    for (const Category &c : categories())
        if (id == c.id)
            return &c;
    return nullptr;
}

bool contains(const std::vector<const char *> &v, const std::string &s)
{
    return std::any_of(v.begin(), v.end(), [&](const char *x) { return s == x; });
}

// $allplaybuttons (pawmashers.broo:92-100): id -> (how, name).
const std::vector<std::pair<const char *, std::pair<const char *, const char *>>> &buttonTable()
{
    static const std::vector<std::pair<const char *, std::pair<const char *, const char *>>> t = {
        {"play_now", {"now", "Play now"}},
        {"add_next", {"next", "Add next"}},
        {"add_to_queue", {"queue", "Queue"}},
        {"shuffle_play", {"shuffle", "Shuffle"}},
        {"start_radio", {"radio", "Start radio"}},
        {"play_now_from_here", {"nowFromHere", "Play from here"}},
        {"add_next_from_here", {"nextFromHere", "Add next from here"}},
        {"add_to_queue_from_here", {"queueFromHere", "Queue from here"}},
    };
    return t;
}

Json idList(const std::vector<const char *> &ids)
{
    Json a = Json::array();
    for (const char *s : ids)
        a.push_back(s);
    return a;
}

Json howList(const Json &ids)
{
    Json a = Json::array();
    for (const Json &v : ids)
        if (const std::string h = playHowOf(jstr(v)); !h.empty())
            a.push_back(h);
    return a;
}

} // namespace

std::string playHowOf(const std::string &roonId)
{
    for (const auto &[id, hn] : buttonTable())
        if (roonId == id)
            return hn.first;
    return {};
}

std::string playRoonIdOf(const std::string &how)
{
    for (const auto &[id, hn] : buttonTable())
        if (how == hn.first)
            return id;
    return {};
}

std::string playLabelOf(const std::string &how)
{
    for (const auto &[id, hn] : buttonTable())
        if (how == hn.first)
            return hn.second;
    return {};
}

// setup_play_button_logic (setup_pbl 0ad1-0e5c): an entry whose id has no validitems or that has no items list is
// removed; then every item its category doesn't allow; then the entry itself when its list is left empty.
Json loadPlayActions(const std::string &raw)
{
    Json out = Json::array();
    bool ok = false;
    const Json v = loom::base::parseJson(raw, &ok);
    if (!ok || !v.is_array())
        return out;
    for (const Json &e : v) {
        if (!e.is_object())
            continue;
        const Category *c = categoryOf(jstr(e, "id"));
        const Json &items = jget(e, "items");
        if (!c || !items.is_array())
            continue;
        Json kept = Json::array();
        for (const Json &it : items)
            if (it.is_string() && contains(c->valid, it.get<std::string>()))
                kept.push_back(it);
        if (kept.empty())
            continue;
        out.push_back(Json{{"id", c->id}, {"items", kept}});
    }
    return out;
}

// The second half of setup_play_button_logic: Gplaybuttons gets, per named category in $defaultoverrides order, the
// first loaded entry with that id or {id, items: the defaults}.
Json playButtonLists(const Json &saved)
{
    Json out = Json::array();
    for (const Category &c : categories()) {
        if (!*c.name)
            continue;
        Json entry = Json{{"id", c.id}, {"items", idList(c.items)}};
        if (saved.is_array())
            for (const Json &e : saved)
                if (jstr(e, "id") == c.id && jget(e, "items").is_array()) {
                    entry["items"] = jget(e, "items");
                    break;
                }
        out.push_back(entry);
    }
    return out;
}

bool applyPlayActions(const Json &current, const Json &value, Json *out)
{
    const Json patch = value.is_object() ? Json::array({value}) : value;
    if (!patch.is_array())
        return false;
    Json lists = playButtonLists(current);
    for (const Json &e : patch) {
        const Category *c = categoryOf(jstr(e, "id"));
        if (!c || !*c->name)
            return false;
        const Json &items = jget(e, "items");
        Json next = Json::array();
        if (items.is_null()) {
            next = idList(c->items);   // "Reset to default" (settings_play_actions.reset)
        } else if (items.is_array()) {
            std::set<std::string> seen;
            for (const Json &h : items) {
                const std::string id = playRoonIdOf(jstr(h));
                if (!id.empty() && contains(c->valid, id) && seen.insert(id).second)
                    next.push_back(id);
            }
        } else {
            return false;
        }
        for (Json &l : lists)
            if (jstr(l, "id") == c->id)
                l["items"] = next;
    }
    *out = lists;
    return true;
}

Json playActionsProp(const Json &lists)
{
    Json cats = Json::array();
    const Json all = playButtonLists(lists);
    for (const Category &c : categories()) {
        if (!*c.name)
            continue;
        Json items = Json::array();
        for (const Json &e : all)
            if (jstr(e, "id") == c.id)
                items = jget(e, "items");
        const Json defaults = idList(c.items);
        // The defaults as Roon lists them contain ids a category doesn't allow (start_radio for playlists): those never
        // show, so `defaults` lists only what play_button_logic can leave.
        Json shownDefaults = Json::array();
        for (const char *d : c.items)
            if (contains(c.valid, d))
                shownDefaults.push_back(d);
        Json allowedItems = Json::array();
        for (const Json &v : items)
            if (contains(c.valid, jstr(v)))
                allowedItems.push_back(v);
        cats.push_back(Json{{"id", c.id}, {"name", c.name}, {"items", howList(allowedItems)}, {"valid", howList(idList(c.valid))},
                            {"defaults", howList(shownDefaults)}, {"customized", items != defaults}});
    }
    Json labels = Json::object();
    for (const auto &[id, hn] : buttonTable())
        labels[hn.first] = hn.second;
    return Json{{"categories", cats}, {"labels", labels}};
}

// play_button_logic (pawmashers.broo:168-283): the first data member that is set picks the category.
std::string playCategoryOf(const PlayFacts &f)
{
    std::string cat;
    const std::string &k = f.kind;
    if (k == "station")
        cat = "channels";
    else if (k == "artist" || k == "composer")
        cat = "composers_artists";
    else if (k == "album" || k == "disc")
        cat = "albums";
    else if (k == "work")
        cat = "compositions";
    else if (k == "tag")
        cat = "tags";
    else if (k == "label")
        cat = "labels";
    else if (k == "playlist" || k == "mix")
        cat = "playlists";
    else if (k == "browser" || k == "genre")
        cat = "uncounted";
    else if (k == "track" || k == "performance" || k == "playlistItem" || k == "mixItem")
        cat = f.fromHere && !f.fromHereCategory.empty() ? f.fromHereCategory : "tracks_and_performances";
    if (!f.override.empty())
        cat = f.override;   // data.override (streaming track lists pass 'tracks_in_playlist')
    return cat;
}

Json playButtons(const Json &lists, const PlayFacts &f)
{
    const std::string cat = playCategoryOf(f);
    const Category *c = categoryOf(cat);
    Json out = Json::array();
    if (!c)
        return out;
    std::set<std::string> allowed(c->valid.begin(), c->valid.end());
    const std::string &k = f.kind;
    const bool bs = f.browserSelection;
    const bool tracksLike = k == "track" || k == "playlistItem" || k == "mixItem";
    // start_radio goes (0d35-17cb) for: an artist / composer browser selection of more than one; any history, album, track,
    // folder, work or tag browser selection; a browser; tags; recordings; composers; works; a show; more than one track,
    // album, playlist item, playlist, mix item, mix or genre; labels; discs.
    bool noRadio = false;
    if (bs)
        noRadio = (k == "artist" || k == "composer") ? f.count > 1 : true;
    if (k == "browser" || k == "tag" || k == "performance" || k == "work" || k == "label" || k == "disc")
        noRadio = true;
    if (k == "composer" && !bs)   // data.composers (a list, any count); a composer browser selection is the rule above
        noRadio = true;
    if ((tracksLike || k == "album") && f.firstIsShow)
        noRadio = true;
    if (f.count > 1 && (tracksLike || k == "album" || k == "artist" || k == "playlist" || k == "mix" || k == "genre"))
        noRadio = true;
    if (noRadio)
        allowed.erase("start_radio");
    if (k == "station") {
        // channels.count != 1: no play_now
        if (f.count != 1)
            allowed.erase("play_now");
    } else if (tracksLike && f.playable == 0) {
        // a track browser selection with nothing playable, or tracks none of which is_playable: no buttons at all
        allowed.clear();
    }
    if (k == "artist" || k == "composer") {
        // selection_count > 1 (get_selection_data sets it for every selection bar: lists and browser selections alike): no
        // play_now; a performer that isn't a library one: no shuffle_play
        if (f.count > 1)
            allowed.erase("play_now");
        if (f.anyNonLocalPerformer)
            allowed.erase("shuffle_play");
    }
    if (k == "genre") {
        if (f.nonLibraryGenres == f.count) {
            for (const char *x : {"play_now", "shuffle_play", "add_next", "add_to_queue"})
                allowed.erase(x);
        } else {
            for (const char *x : {"add_next", "add_to_queue"})
                allowed.erase(x);
        }
    }
    // The list: the user's for a named category (Gplaybuttons), the defaults for uncounted / channels.
    Json items = idList(c->items);
    if (*c->name)
        for (const Json &e : playButtonLists(lists))
            if (jstr(e, "id") == cat)
                items = jget(e, "items");
    for (const Json &v : items) {
        const std::string id = jstr(v);
        if (!allowed.contains(id))
            continue;
        const std::string how = playHowOf(id);
        out.push_back(Json{{"how", how}, {"label", playLabelOf(how)}, {"default", true}});
    }
    return out;
}

} // namespace loom::daemon2
