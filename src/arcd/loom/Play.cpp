#include "Play.h"

#include "BrowseTab.h"
#include "Rows.h"

#include "base/Strings.h"

#include <algorithm>
#include <random>
#include <set>

namespace arc::loomapi {

using namespace loom::base;

namespace {
std::string modeOf(const std::string &how) { return how.starts_with("next") ? "next" : how.starts_with("queue") ? "end" : ""; }
} // namespace

Play::Play(LoomApi &api, Folders &folders) : m_api(api)
{
    const auto prop = [&api](const char *name) -> const Json & { return api.state().props.get(name); };
    api.on("playAlbum", [this, prop](const Json &a, Reply reply) {
        container("album", textOr(a, "key", jstr(prop("album"), "key")), jstr(a, "how"), 0, m_api.told(reply));
    });
    api.on("playAlbumTrack", [this, prop](const Json &a, Reply reply) {
        reply = m_api.told(reply);
        const Json &album = prop("album");
        Json ids = Json::array();
        for (const Json &t : jget(album, "tracks"))
            ids.push_back(jget(t, "oid"));
        const int index = jint(a, "index");
        if (index < 0 || index >= int(ids.size()))
            return reply(false, "The album is still loading.");
        const std::string how = jstr(a, "how");
        if (how == "radio")
            return radio("trackRadio", ids[index], std::move(reply));
        if (!how.ends_with("FromHere") && how != "from")   // only that track
            return playList(Json::array({ids[index]}), 0, how, Json(), std::move(reply));
        playList(ids, index, how, {{"type", "album"}, {"id", jget(album, "key")}}, std::move(reply));
    });
    api.on("playAlbumDisc", [this, prop](const Json &a, Reply reply) {
        const Json &album = prop("album");
        Json ids = Json::array();
        for (const Json &t : jget(album, "tracks"))
            if ((jget(t, "disc").is_number() ? jint(t, "disc") : 1) == jint(a, "disc") && !jbool(t, "banned"))
                ids.push_back(jget(t, "oid"));
        playList(ids, 0, jstr(a, "how"), {{"type", "album"}, {"id", jget(album, "key")}}, m_api.told(reply));
    });
    api.on("playPlaylist", [this, prop](const Json &a, Reply reply) {
        const std::string open = jstr(prop("playlistInfo"), "oid"), id = textOr(a, "playlist", open), from = jstr(a, "from");
        int index = 0;
        if (id == open && !from.empty()) {
            const loom::daemon2::RowModel *rows = m_api.controller().listModel("playlist");
            for (int i = 0; i < rows->count(); ++i)
                if (jstr(rows->get(i), "key") == from)
                    index = i;
        }
        container("playlist", id, jstr(a, "how"), index, m_api.told(reply));
    });
    api.on("playArtist", [this, prop](const Json &a, Reply reply) { play("artist", {jstr(prop("artist"), "key")}, jstr(a, "how"), m_api.told(reply)); });
    api.on("playWork", [this, prop](const Json &a, Reply reply) { play("work", {textOr(a, "oid", jstr(prop("work"), "key"))}, jstr(a, "how"), m_api.told(reply)); });
    api.on("playRecording", [this, prop](const Json &a, Reply reply) {
        for (const Json &r : jget(prop("work"), "rows"))
            if (jint(r, "index") == jint(a, "index"))
                return playList(jget(r, "oids"), 0, jstr(a, "how"), {{"type", "composition"}, {"id", jget(prop("work"), "key")}}, m_api.told(reply));
        m_api.told(reply)(false, "That recording isn't loaded any more; open the composition again.");
    });
    api.on("playTag", [this, prop](const Json &a, Reply reply) { play("tag", {jstr(prop("tagInfo"), "id")}, textOr(a, "how", "shuffle"), m_api.told(reply)); });
    api.on("playGenre", [this](const Json &a, Reply reply) { play("genre", {jstr(a, "name")}, jstr(a, "how"), m_api.told(reply)); });
    api.on("playHome", [this](const Json &a, Reply reply) {
        const std::string kind = jstr(a, "kind");
        if (kind == "tracks")
            return play("track", split(jstr(a, "oid"), ',', true), jstr(a, "how"), m_api.told(reply));
        container(kind, jstr(a, "oid"), jstr(a, "how"), std::max(0, jint(a, "from")), m_api.told(reply));
    });
    api.on("playFolder", [this, &folders](const Json &a, Reply reply) {
        Json q = folders.query();
        if (q.empty())
            return m_api.told(reply)(false, "Open a folder first.");
        const std::string how = jstr(a, "how");
        q["shuffle"] = how == "shuffle";
        q["mode"] = modeOf(how);
        m_api.native("playFolder", q, m_api.told(modeOf(how).empty() ? m_api.starting(reply) : reply));
    });
    api.on("activateRow", [this](const Json &a, Reply reply) {
        if (jstr(a, "kind") == "station")
            return m_api.native("playStation", {{"stationId", jget(a, "oid")}}, m_api.told(reply));
        play(jstr(a, "kind"), {jstr(a, "oid")}, "now", m_api.told(reply));
    });
}

void Play::radio(const std::string &type, const std::string &id, Reply reply)
{
    m_api.native("startRadio", {{"type", type}, {"objectId", id}}, std::move(reply));
}

void Play::play(const std::string &kind, const std::vector<std::string> &ids, const std::string &how, Reply reply)
{
    if (ids.empty() || ids[0].empty())
        return reply(false, "There is nothing to play.");
    if (modeOf(how).empty())
        reply = m_api.starting(std::move(reply));
    const bool person = kind == "artist" || kind == "composer";
    if (person || kind == "genre" || how == "radio") {
        // ARC plays an artist as a radio session that stays with them, a genre as its radio.
        if (ids.size() > 1)
            return reply(false, "ARC can start Roon Radio from one item only.");
        if (person || kind == "genre" || kind == "album" || kind == "track")
            return radio(kind == "genre" ? "genreRadio" : kind == "album" ? "albumRadio" : kind == "track" ? "trackRadio" : how == "radio" ? "artistRadio" : "playArtist", ids[0], std::move(reply));
        return reply(false, "ARC can't start Roon Radio from that.");
    }
    if (ids.size() == 1 && (kind == "album" || kind == "playlist" || kind == "mix"))
        return container(kind, ids[0], how, 0, std::move(reply));
    std::vector<Item> items;
    for (const std::string &id : ids)
        items.emplace_back(kind, id);
    tracksOf(std::move(items), [this, how, kind, first = ids.size() == 1 ? ids[0] : std::string(), reply, g = m_life.guard()](bool ok, const Json &tracks) {
        if (!g)
            return;
        if (!ok)
            return reply(false, tracks);
        if (kind == "tag") {   // a track and its album can both have the tag
            std::set<std::string> seen;
            Json once = Json::array();
            for (const Json &t : tracks)
                if (seen.insert(jstr(t, "trackId")).second)
                    once.push_back(t);
            return playList(once, 0, how, Json(), reply);
        }
        playList(tracks, 0, how, kind == "work" && !first.empty() ? Json {{"type", "composition"}, {"id", first}} : Json(), reply);
    });
}

void Play::container(const std::string &type, const std::string &id, const std::string &how, int index, Reply reply)
{
    if (id.empty() || (type != "album" && type != "playlist" && type != "mix"))
        return reply(false, "There is nothing to play.");
    if (modeOf(how).empty())
        reply = m_api.starting(std::move(reply));
    if (how == "radio")
        return type == "album" ? radio("albumRadio", id, std::move(reply)) : reply(false, "ARC can't start Roon Radio from that.");
    if (const std::string mode = modeOf(how); !mode.empty()) {
        if (!how.ends_with("FromHere") || !index)
            return m_api.native("queueContainer", {{"type", type}, {"id", id}, {"mode", mode}}, std::move(reply));
        return tracksOf({{type, id}}, [this, how, index, reply, g = m_life.guard()](bool ok, const Json &tracks) {
            if (g)
                ok ? playList(tracks, index, how, Json(), reply) : reply(false, tracks);
        });
    }
    m_api.native(type == "album" ? "playAlbum" : type == "playlist" ? "playPlaylist" : "playMix", {{type + "Id", id}, {"index", index}, {"shuffle", how == "shuffle"}}, std::move(reply));
}

void Play::playList(const Json &tracks, int index, const std::string &how, const Json &context, Reply reply)
{
    if (!tracks.is_array() || tracks.empty())
        return reply(false, "There is nothing to play.");
    index = std::clamp(index, 0, int(tracks.size()) - 1);
    if (const std::string mode = modeOf(how); !mode.empty())
        return m_api.native("queueTracks", {{"tracks", Json(tracks.begin() + index, tracks.end())}, {"mode", mode}}, std::move(reply));
    if (how == "shuffle") {   // ARC's shuffle: any track first, the others in a random order behind it
        static std::mt19937 random {std::random_device {}()};
        index = int(random() % tracks.size());
    }
    m_api.native("play", {{"tracks", tracks}, {"index", index}, {"context", context}}, [this, how, reply, g = m_life.guard()](bool ok, const Json &r) {
        if (g && ok && how == "shuffle")
            return m_api.native("setShuffle", {{"on", true}}, reply);
        reply(ok, r);
    });
}

void Play::tracksOf(std::vector<Item> items, Tracks done)
{
    // A tag stands for what it holds, artists and genres left out: they have no list of tracks.
    std::vector<Item> flat;
    for (const Item &i : items) {
        if (i.first != "tag") {
            flat.push_back(i);
            continue;
        }
        for (const Json &t : m_api.arcRows("tags"))
            if (jstr(t, "tagId") == i.second)
                for (const Json &x : jget(t, "items"))
                    if (const std::string type = jstr(x, "objectType"); type == "album" || type == "track" || type == "composition" || type == "playlist")
                        flat.emplace_back(type == "composition" ? "work" : type, jstr(x, "objectId"));
    }
    next(std::make_shared<std::vector<Item>>(std::move(flat)), 0, std::make_shared<Json>(Json::array()), std::move(done));
}

void Play::next(std::shared_ptr<std::vector<Item>> items, size_t at, std::shared_ptr<Json> tracks, Tracks done)
{
    while (at < items->size() && (*items)[at].first == "track")
        tracks->push_back({{"trackId", (*items)[at++].second}});
    if (at >= items->size())
        return done(true, *tracks);
    const auto [kind, id] = (*items)[at];
    const auto goOn = [this, items, at, tracks, done, g = m_life.guard()](bool ok, const Json &found) {
        if (!g)
            return;
        if (!ok)
            return done(false, found);
        for (const Json &t : found)
            tracks->push_back(t);
        next(items, at + 1, tracks, done);
    };
    if (kind == "work")
        return m_api.native("browse", {{"list", "composition/recordings"}, {"compositionId", id}, {"ordering", "popularity"}, {"objects", false}}, [goOn](bool ok, const Json &r) {
            Json first = Json::array();
            if (ok)
                for (const Json &i : jget(jat(jget(r, "groups"), 0), "items"))
                    first.push_back({{"trackId", BrowseTab::idOf(i)}});
            goOn(ok, ok ? first : r);
        });
    if (kind != "album" && kind != "playlist" && kind != "mix")
        return done(false, "ARC has no list of tracks for that.");
    m_api.native("fetchContainerTracks", {{"type", kind}, {"id", id}}, [goOn](bool ok, const Json &r) { goOn(ok, ok ? jget(r, "tracks") : r); });
}

} // namespace arc::loomapi
