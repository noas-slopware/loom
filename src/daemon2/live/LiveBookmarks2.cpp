// LiveSource2: Roon's bookmark data (SH-45). The `bookmarks` prop's items carry `target` (bookmarkTarget); bookmarkOpen
// resolves the ones that need the Core (album / artist / work persistent ids, playlists, mixes, tags) and bookmarkAddPage
// writes a bookmark Roon's own restore understands for a Loom page. Sources: topbar.broo add_bookmark / get_bookmarks,
// main.broo GMS_restore_bookmark, each page's GMS_save_bookmark / GMS_restore_bookmark (albumdetails.broo:2771-2795,
// artistdetails.broo:2789-2819, workdetails.broo:583-614, genrebrowser.broo:370-387, mixdetails.broo:39-56,
// playlistdetails.broo:451-479, playlistbrowser.broo:213-236, tagdetails.broo:68-110, search.broo:354-361,
// folderbrowser.broo:118-126 / 485-528, radiobrowser.broo, the library browsers' focus), RootBase.get_*_by_bookmark_id,
// brooexposure_BROKER*Base.generate_bookmark_id. See docs/ipc-protocol.md "Bookmarks on the Core".
#include "LiveBookmarks2.h"
#include "LiveRows2.h"
#include "LiveSource2.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Strings.h"
#include "base/System.h"

#include <format>
#include <map>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jget;
using loom::base::jstr;

std::string bookmarkBase64Encode(std::string_view b)
{
    static const char *t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    size_t i = 0;
    for (; i + 2 < b.size(); i += 3) {
        const uint32_t v = (uint8_t(b[i]) << 16) | (uint8_t(b[i + 1]) << 8) | uint8_t(b[i + 2]);
        o += {t[v >> 18], t[(v >> 12) & 63], t[(v >> 6) & 63], t[v & 63]};
    }
    if (i + 1 == b.size()) {
        const uint32_t v = uint8_t(b[i]) << 16;
        o += {t[v >> 18], t[(v >> 12) & 63], '=', '='};
    } else if (i + 2 == b.size()) {
        const uint32_t v = (uint8_t(b[i]) << 16) | (uint8_t(b[i + 1]) << 8);
        o += {t[v >> 18], t[(v >> 12) & 63], t[(v >> 6) & 63], '='};
    }
    return o;
}

std::optional<std::string> bookmarkBase64Decode(std::string_view s)
{
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z')
            return c - 'A';
        if (c >= 'a' && c <= 'z')
            return c - 'a' + 26;
        if (c >= '0' && c <= '9')
            return c - '0' + 52;
        if (c == '+')
            return 62;
        if (c == '/')
            return 63;
        return -1;
    };
    std::string out;
    uint32_t acc = 0;
    int bits = 0;
    for (char c : s) {
        if (c == '=')
            break;
        const int v = val(c);
        if (v < 0)
            return std::nullopt;
        acc = (acc << 6) | uint32_t(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += char((acc >> bits) & 0xff);
        }
    }
    return out;
}

namespace {

int32_t le32(const std::string &b, size_t p)
{
    return int32_t(uint32_t(uint8_t(b[p])) | (uint32_t(uint8_t(b[p + 1])) << 8) | (uint32_t(uint8_t(b[p + 2])) << 16) | (uint32_t(uint8_t(b[p + 3])) << 24));
}
void wle32(Bytes &o, int32_t v)
{
    for (int i = 0; i < 4; ++i)
        o += char((uint32_t(v) >> (8 * i)) & 0xff);
}

// .NET Guid text <-> its 16 bytes.
std::string guidText(std::string_view b)
{
    auto u = [&](int i) { return uint8_t(b[size_t(i)]); };
    return std::format("{:02x}{:02x}{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}{:02x}{:02x}{:02x}{:02x}", u(3), u(2), u(1),
                       u(0), u(5), u(4), u(7), u(6), u(8), u(9), u(10), u(11), u(12), u(13), u(14), u(15));
}
std::optional<Bytes> guidBytes(const std::string &text)
{
    const Bytes h = loom::base::fromHex(loom::base::replaceAll(text, "-", ""));
    if (h.size() != 16)
        return std::nullopt;
    Bytes b(16, '\0');
    const int order[16] = {3, 2, 1, 0, 5, 4, 7, 6, 8, 9, 10, 11, 12, 13, 14, 15};
    for (int i = 0; i < 16; ++i)
        b[size_t(i)] = h[size_t(order[i])];
    return b;
}

} // namespace

std::optional<Bytes> sooidFromText(const std::string &s)
{
    const size_t a = s.find(':'), b = a == std::string::npos ? a : s.find(':', a + 1);
    if (b == std::string::npos)
        return std::nullopt;
    const auto type = loom::base::parseInt32(s.substr(0, a));
    const auto dt = loom::base::parseInt32(s.substr(a + 1, b - a - 1));
    if (!type || !dt)
        return std::nullopt;
    const std::string data = s.substr(b + 1);
    Bytes out;
    out += char(*type);
    out += char(*dt);
    if (*dt == 0) {
        out += data;
    } else if (*dt == 1) {
        const auto g = guidBytes(data);
        if (!g)
            return std::nullopt;
        out += *g;
    } else if (*dt == 2) {
        const auto d = bookmarkBase64Decode(data);
        if (!d)
            return std::nullopt;
        out += *d;
    } else {
        return std::nullopt;
    }
    return out;
}

std::string sooidText(const Bytes &a)
{
    if (a.size() < 2)
        return {};
    const int type = uint8_t(a[0]), dt = uint8_t(a[1]);
    const std::string payload = a.substr(2);
    const std::string data = dt == 0 ? payload : dt == 1 && payload.size() == 16 ? guidText(payload) : bookmarkBase64Encode(payload);
    return std::format("{}:{}:{}", type, dt, data);
}

std::optional<Json> parsePersistentId(const Bytes &b)
{
    if (b.size() < 3 || uint8_t(b[1]) != 1)
        return std::nullopt;
    Json out{{"type", int(uint8_t(b[0]))}};
    size_t p = 2;
    if (b[p++]) {   // ReadOptionalGuid: a boolean, then the Guid
        if (p + 16 > b.size())
            return std::nullopt;
        out["brokerId"] = loom::base::toHex(b.substr(p, 16));
        p += 16;
    }
    auto sooid = [&](std::string &into) -> bool {
        if (p + 4 > b.size())
            return false;
        const int32_t n = le32(b, p);
        p += 4;
        if (n < 0)
            return true;
        if (p + size_t(n) > b.size())
            return false;
        into = b.substr(p, size_t(n));
        p += size_t(n);
        return true;
    };
    std::string lib;
    if (!sooid(lib))
        return std::nullopt;
    if (!lib.empty())
        out["libraryId"] = loom::base::toHex(lib);
    if (p + 4 > b.size())
        return std::nullopt;
    const int32_t count = le32(b, p);
    p += 4;
    Json ext = Json::array();
    for (int32_t i = 0; i < count; ++i) {
        std::string one;
        if (!sooid(one))
            return std::nullopt;
        ext.push_back(loom::base::toHex(one));
    }
    out["externalIds"] = ext;
    return out;
}

Bytes persistentIdBinary(const Json &id)
{
    Bytes o;
    o += char(loom::base::jint(jget(id, "type")));
    o += char(1);
    const Bytes broker = loom::base::fromHex(jstr(jget(id, "brokerId")));
    if (broker.size() == 16) {
        o += char(1);
        o += broker;
    } else {
        o += char(0);
    }
    const Bytes lib = loom::base::fromHex(jstr(jget(id, "libraryId")));
    if (lib.empty()) {
        wle32(o, -1);
    } else {
        wle32(o, int32_t(lib.size()));
        o += lib;
    }
    const Json &ext = jget(id, "externalIds");
    wle32(o, int32_t(ext.is_array() ? ext.size() : 0));
    for (const Json &e : ext.is_array() ? ext : Json::array()) {
        const Bytes s = loom::base::fromHex(jstr(e));
        wle32(o, int32_t(s.size()));
        o += s;
    }
    return o;
}

Json bookmarkTarget(const std::string &type, const Json &data)
{
    static const std::map<std::string, std::string> plain{
        {"home", "home"},          {"explore", "explore"},   {"tidal", "tidal"},       {"qobuz", "qobuz"},          {"kkbox", "kkbox"},
        {"nugs", "nugs"},          {"queue", "queue"},       {"nowplaying", "nowPlaying"}, {"settings", "settings"},
        {"albumbrowser", "albums"}, {"artistbrowser", "artists"}, {"composerbrowser", "composers"}, {"workbrowser", "works"},
        {"trackbrowser", "tracks"}, {"tagbrowser", "tags"},  {"historybrowser", "history"}, {"internetradiolibrary", "radioLibrary"},
        {"internetradiobrowser", "radio"}, {"folderbrowsertoplevel", "folders"}, {"unmergeartistsettings", "unmergeArtists"},
        {"unmergecompositionsettings", "unmergeCompositions"}, {"editgenremappingssettings", "genreMappings"},
        {"skippedfilessettings", "skippedFiles"}, {"importsettings", "importSettings"}, {"dsp", "dsp"},
        {"viewall_listen_later", "listenLater"}, {"nugsalbums", "nugsAlbums"}, {"nugsartists", "nugsArtists"},
        {"nugsartistsbyyear", "nugsArtistsByYear"}};
    Json t{{"restorable", true}};
    if (const auto it = plain.find(type); it != plain.end()) {
        t["page"] = it->second;
        // The browsers' focus ({type, focusdata}: the Core's Serialize<X>Query bytes) and the nugs / radio pages' own
        // state ride along for a frontend that wants them.
        for (const char *k : {"focus", "minifocus", "genre_filters", "title", "query_type", "performer", "year", "song_title", "album",
                              "navigation_mode"})
            if (data.is_object() && data.contains(k))
                t[k] = data[k];
        return t;
    }
    if (type == "unifiedsearch" || type == "search") {
        t["page"] = "search";
        t["terms"] = jstr(jget(data, "terms"));
        return t;
    }
    if (type == "genrebrowser") {
        if (jstr(jget(data, "genre")).empty()) {
            t["page"] = "genres";
        } else {
            t["page"] = "genre";
            t["genre"] = jstr(jget(data, "genre"));
        }
        return t;
    }
    const std::map<std::string, std::pair<std::string, std::string>> persistent{
        {"albumdetails", {"album", "album_id"}}, {"artistdetails", {"artist", "performer_id"}}, {"composerdetails", {"artist", "performer_id"}},
        {"workdetails", {"work", "work_id"}}};
    if (const auto it = persistent.find(type); it != persistent.end()) {
        t["page"] = it->second.first;
        const auto bin = bookmarkBase64Decode(jstr(jget(data, it->second.second)));
        const auto id = bin ? parsePersistentId(Bytes(*bin)) : std::nullopt;
        if (id)
            t["persistentId"] = *id;
        else
            t["restorable"] = false;   // RootBase: the lookup fails, the page shows its failed state
        if (type == "workdetails" && data.is_object() && data.contains("filter"))
            t["filter"] = data["filter"];
        return t;
    }
    const std::map<std::string, std::pair<std::string, std::string>> bySooid{
        {"mixdetails", {"mix", "mix_id"}}, {"playlistdetails", {"playlist", "playlist_id"}}, {"editorialplaylistdetails", {"playlist", "playlist_id"}},
        {"tagdetails", {"tag", "tag_id"}}};
    if (const auto it = bySooid.find(type); it != bySooid.end()) {
        t["page"] = it->second.first;
        const std::string text = jstr(jget(data, it->second.second));
        if (const auto s = sooidFromText(text))
            t["sooid"] = loom::base::toHex(*s);
        else if (type == "tagdetails" && !jstr(jget(data, "tagname")).empty())
            t["tagName"] = jstr(jget(data, "tagname"));   // the legacy form
        else
            t["restorable"] = type != "playlistdetails" && type != "mixdetails";
        if (data.is_object() && data.contains("focus"))
            t["focus"] = data["focus"];
        return t;
    }
    if (type == "playlistbrowser") {
        t["page"] = "playlists";
        t["filter"] = jstr(jget(data, "filter"));
        t["sort"] = jstr(jget(data, "sortv2")).empty() ? jstr(jget(data, "sort")) : jstr(jget(data, "sortv2"));
        if (const auto s = sooidFromText(jstr(jget(data, "playlist_folder_id"))))
            t["folder"] = loom::base::toHex(*s);
        return t;
    }
    if (type == "folderbrowser") {
        t["page"] = "folder";
        t["locationId"] = jstr(jget(data, "location_id"));
        if (const auto id = guidBytes(jstr(t["locationId"])))
            t["location"] = loom::base::toHex(*id);   // as openFolder takes it
        t["relativePath"] = jstr(jget(data, "relative_path"));
        t["textFilter"] = jstr(jget(data, "text_filter"));
        return t;
    }
    if (type == "internetradiodetails") {
        t["page"] = "radioStation";
        t["channelId"] = jget(data, "channel_id");
        return t;
    }
    if (type == "internetradiocategorydetails") {
        t["page"] = "radioCategory";
        t["categoryId"] = jget(data, "category_id");
        return t;
    }
    t["page"] = "roon";
    t["type"] = type;
    t["restorable"] = type != "concerts" && !type.starts_with("loom:");
    return t;
}

} // namespace loom::daemon2
