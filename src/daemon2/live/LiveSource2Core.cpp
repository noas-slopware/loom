// LiveSource.cpp lines 1-1219 without Qt: the row helpers every Live* file shares (declared in
// LiveRows2.h), the constructor / shutdown, the profile and core lists, the browse prefs, the displays,
// audio devices and extensions publishers. start() and everything after it are in the other files.
#include "LiveSource2.h"
#include "LiveNpEssentials2.h"
#include "LiveRows2.h"
#include "RowExtras2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/AlbumFocus.h"
#include "roon2/intern/Calls.h"
#include "roon2/intern/LibraryPrefs.h"
#include "roon2/intern/Localization.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/IniSettings.h"
#include "base/Locale.h"
#include "base/Log.h"
#include "base/Strings.h"
#include "base/System.h"
#include "base/Unicode.h"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <regex>

namespace loom::daemon2::live {

using namespace loom::base;
using namespace loom::intern2;

namespace {

// qRound(double).
int qRound(double d)
{
    return d >= 0.0 ? int(d + 0.5) : int(d - 0.5);
}

// One "[[<digits>|<name>]]" Roon credit link at text[pos] (QRegularExpression \[\[(\d+)\|([^\]]*)\]\]).
struct CreditLink {
    size_t start = 0, end = 0;
    std::string id, name;
};

bool matchCreditLinkAt(const std::string &s, size_t pos, CreditLink &out)
{
    if (s.compare(pos, 2, "[[") != 0)
        return false;
    size_t i = pos + 2;
    const size_t idStart = i;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9')
        ++i;
    if (i == idStart || i >= s.size() || s[i] != '|')
        return false;
    const size_t idEnd = i;
    ++i;
    const size_t nameStart = i;
    while (i < s.size() && s[i] != ']')
        ++i;
    if (s.compare(i, 2, "]]") != 0)
        return false;
    out.start = pos;
    out.end = i + 2;
    out.id = s.substr(idStart, idEnd - idStart);
    out.name = s.substr(nameStart, i - nameStart);
    return true;
}

// Every non-overlapping link, left to right (QRegularExpression::globalMatch).
std::vector<CreditLink> creditLinks(const std::string &s)
{
    std::vector<CreditLink> out;
    size_t pos = 0;
    while (pos < s.size()) {
        const size_t at = s.find("[[", pos);
        if (at == std::string::npos)
            break;
        CreditLink m;
        if (matchCreditLinkAt(s, at, m)) {
            out.push_back(m);
            pos = m.end;
        } else {
            pos = at + 1;
        }
    }
    return out;
}

// ^broker:///image/([^.]+)\.  -> the captured key, "" when the url isn't one.
std::string brokerImageKey(const std::string &url)
{
    static const std::string prefix = "broker:///image/";
    if (!url.starts_with(prefix))
        return {};
    const size_t dot = url.find('.', prefix.size());
    if (dot == std::string::npos || dot == prefix.size())
        return {};
    return url.substr(prefix.size(), dot - prefix.size());
}

// "FLAC 44.1kHz 16bit" -> "FLAC 44/16", anything else as it is.
std::string shortFormat(const std::string &f)
{
    const auto digits = [&f](size_t at) {
        while (at < f.size() && f[at] >= '0' && f[at] <= '9')
            ++at;
        return at;
    };
    const size_t name = f.find_first_of(" \t\n\v\f\r");
    if (name == std::string::npos || name == 0 || f[name] != ' ')
        return f;
    const size_t rate = digits(name + 1);
    size_t unit = rate;
    if (rate < f.size() && f[rate] == '.' && (unit = digits(rate + 1)) == rate + 1)
        return f;
    if (rate == name + 1 || f.compare(unit, 4, "kHz ") != 0)
        return f;
    const size_t bits = digits(unit + 4);
    if (bits == unit + 4 || f.compare(bits, std::string::npos, "bit") != 0)
        return f;
    return f.substr(0, rate) + "/" + f.substr(unit + 4, bits - unit - 4);
}

} // namespace

const std::vector<std::string> kAlbumRoles = {"key", "oid", "title", "artist", "format", "image", "subtitle", "badge", "compilation",
                                               "rating", "ratingMine", "isPick", "favorite", "banned", "listenLater", "isTidal", "isQobuz",
                                               "isKkbox", "isShow", "isMqa", "isLive", "isBootleg", "explicit", "inLibrary", "version"};
const std::vector<std::string> kArtistRoles = {"key", "oid", "name", "image", "subtitle"};

// The user's name languages, in order (Settings > Languages for artist and album names);
// Roon picks each performer's name from LocalizedName with them, client-side.
std::vector<std::string> g_nameLanguages = {std::string("en")};
// Settings > General > Customize album display: what the line under a cover shows.
bool g_albumShowFormat = true;     // "Show album format" (album_format)
bool g_albumShowLoudness = true;   // "Show album dynamic range" (album_loudness_range)
// The profile whose ProfileData album rows read (ProfileRating): Session::profileId(), refreshed by restartLibrary().
Bytes g_profileId;

std::string performerName(const RoonObject &p)
{
    return localizedName(p.field("LocalizedName"), g_nameLanguages, p.str("Name"));
}

// The album artist exactly as Roon writes it: LocalizedPerformedBy picked for the user's languages
// (fallback PerformedBy), keeping the release's own joiners ("picco & ど〜ぱみん", "429, yume.").
// Roon's client: MetadataLocalization.GetLocalizedAlbumArtist + ServiceLinkHelper.RemoveLinks.
std::string albumArtistRaw(const RoonObject &a)
{
    return localizedName(a.field("LocalizedPerformedBy"), g_nameLanguages, a.str("PerformedBy"));
}

// The same string split into links: [{key, name, oid?} | {name} for the text between links]. `oid` is the
// PerformerLite object of the album's MainPerformers with that PerformerId, when it has arrived (item menus
// need an object; the PerformerId alone is no oid).
Json albumArtistParts(const ObjectGraph *g, const RoonObject &a)
{
    const std::string raw = albumArtistRaw(a);
    std::map<std::string, uint64_t> oids;
    if (g)
        for (const RoonObject *p : g->resolveItems(g->object(a.ref("MainPerformers"))))
            oids[std::to_string(p->field("PerformerId").toULongLong())] = p->oid;
    Json parts = Json::array();
    size_t at = 0;
    for (const CreditLink &m : creditLinks(raw)) {
        if (m.start > at)
            parts.push_back(Json::object({{"name", raw.substr(at, m.start - at)}}));
        Json part = Json::object({{"key", m.id}, {"name", m.name}});
        if (const auto it = oids.find(m.id); it != oids.end() && it->second)
            part["oid"] = std::to_string(it->second);
        parts.push_back(part);
        at = m.end;
    }
    if (at < raw.size())
        parts.push_back(Json::object({{"name", raw.substr(at)}}));
    return parts;
}

Json openedFrom(const std::string &artist, const std::string &group, Json row)
{
    if (group != "MainAlbums" && group != "OtherAlbums")   // their own albums and singles open whole
        row["openFrom"] = artist;
    return row;
}

std::string albumArtistText(const RoonObject &a)
{
    return plainCredits(albumArtistRaw(a));
}

std::string albumTitle(const RoonObject &a)
{
    return localizedName(a.field("LocalizedTitle"), g_nameLanguages, a.str("Title"));
}

std::string imageKeyOf(const ObjectGraph &g, const RoonObject &o, const std::string &field)
{
    // A performer's Avatar/Photo is real only when AvatarCount/PhotoCount > 0 or it has a legacy
    // (single main) image: Roon client HasImagesFalseNegativesOk / has_*_false_negatives_ok; without
    // one Roon draws the initials. The Core still hands out the best AvatarImageIds/PhotoImageIds
    // entry as an Image (LibraryPerformer), and /image/ 404s it in every spec (CY8ER's yuigot,
    // Spacelectro). Checked 2026-11-26: all 124 keys this hides (artists, home, album credits) 404;
    // the ones it keeps answer 200 except a rare miss (Various Artists), the false negative Roon accepts.
    if (field == "Avatar" || field == "Photo") {
        const Value count = o.field(field + "Count");
        if (count.isValid() && count.toInt() <= 0 && !o.field("HasLegacyImage").toBool())
            return {};
    }
    const RoonObject *im = g.object(o.ref(field));
    if (!im)
        return {};
    const std::string url = im->str("Url");
    if (const std::string key = brokerImageKey(url); !key.empty())
        return key;
    // Station logos and some streaming art are plain web pictures.
    return url.starts_with("http://") || url.starts_with("https://") ? url : std::string();
}

// Roon credit strings carry links as [[performerId|Name]]; show just the names.
std::string plainCredits(const std::string &s)
{
    std::string out;
    size_t at = 0;
    for (const CreditLink &m : creditLinks(s)) {
        out.append(s, at, m.start - at);
        out += m.name;
        at = m.end;
    }
    out.append(s, at, std::string::npos);
    return out;
}

std::string markdownCredits(const std::string &s)
{
    std::string out;
    size_t at = 0;
    for (const CreditLink &m : creditLinks(s)) {
        out.append(s, at, m.start - at);
        out += "[" + m.name + "](" + m.id + ")";
        at = m.end;
    }
    out.append(s, at, std::string::npos);
    return out;
}

// An object counts as loaded once its display name has arrived.
bool hasName(const RoonObject &o)
{
    return !o.str("Title").empty() || !o.str("Name").empty();
}

Json albumRow(const ObjectGraph &g, const RoonObject &a)
{
    const RoonObject *fmt = g.object(a.ref("AlbumFormat"));
    const std::string artist = [&] {
        const std::string line = albumArtistText(a);
        if (!line.empty())
            return line;
        std::vector<std::string> names;   // only while the album's own line hasn't arrived
        for (const RoonObject *p : g.resolveItems(g.object(a.ref("MainPerformers"))))
            if (!p->str("Name").empty())
                names.push_back(performerName(*p));
        return join(names, " / ");
    }();
    // Roon's album-display line, per Customize album display: "FLAC 44/16 | ∫4".
    const std::string format = [&] {
        std::vector<std::string> parts;
        if (g_albumShowFormat && fmt && !fmt->str("FormatString").empty()) {
            // Streaming albums come as "FLAC 48kHz 24bit"; Roon shows them like library
            // ones, "FLAC 48/24" (44.1 kHz as 44).
            parts.push_back(shortFormat(fmt->str("FormatString")));
        }
        const Value lr = a.field("LoudnessRange");
        if (g_albumShowLoudness && lr.isValid() && lr.toDouble() > 0)
            parts.push_back("∫ " + std::to_string(qRound(lr.toDouble())));   // thin space: ∫ sat on the digit
        return join(parts, " | ");
    }();
    Json row = Json::object();
    row["key"] = std::to_string(a.field("AlbumId").toULongLong());
    row["oid"] = std::to_string(a.oid);
    row["title"] = albumTitle(a);
    row["artist"] = artist;
    row["format"] = format;
    // The album page's own Format fact and chip: always the format alone.
    row["formatName"] = fmt ? fmt->str("FormatString") : std::string();
    row["formatString"] = row["formatName"];
    row["compilation"] = a.field("IsCompilation").toBool();
    row["image"] = imageKeyOf(g, a);
    row["isPick"] = a.field("IsPick").toBool();   // the cell's pick badge (prefs albumPick)
    // The cell's stars (Settings > Customize album display > Show album rating, prefs albumRating): Roon's AlbumLite
    // `rating` (brooexposure_BROKERAlbumLite property_get_rating), this profile's rating or else the editorial one, in half
    // stars 0..10, -1 for none (issue #15: the editorial fallback was missing, so albums she never rated showed nothing).
    // `ratingMine` says it is the profile's own: Roon draws those stars in the accent and editorial ones in grey.
    {
        const int mine = profileRatingFor(a.field("ProfileRating").toByteArray(), g_profileId);
        const Value &ed = a.field("Rating");
        const int editorial = ed.isValid() && ed.toInt() >= 0 && ed.toInt() <= 10 ? ed.toInt() : -1;   // property_get_editorial_rating
        row["rating"] = mine >= 0 ? mine : editorial;
        row["ratingMine"] = mine >= 0;
    }
    addAlbumBadges(row, g, a, g_profileId);   // the cell's badges (Customize album display)
    return row;
}

// Genres/moods: inline structs; show their name.
Json decodeNamedList(const ObjectGraph &g, const Bytes &payload)
{
    Json rows = Json::array();
    for (const Value &v : g.decodeListReturn(payload)) {
        const ValueMap m = v.toMap();
        std::string name = v.get("Name").toString();
        if (name.empty())
            name = v.get("Title").toString();
        for (auto it = m.cbegin(); name.empty() && it != m.cend(); ++it)
            if (it->first != "$type" && it->second.isString())
                name = it->second.toString();
        // TIDAL's genres/moods: Name is in the account's locale, Path is the id the
        // Get<Genre|Mood><X>(TidalGenre|TidalMood, ...) calls need back.
        std::string path = v.get("Path").toString();
        if (path.empty())
            path = v.get("GenreId").toString();   // Qobuz genres (the filter ids of its shelves)
        if (!name.empty())
            rows.push_back(Json::object({{"kind", "genre"}, {"key", path.empty() ? name : path},
                                         {"title", name}, {"name", name}, {"path", path}}));
    }
    return rows;
}

Json artistRow(const ObjectGraph &g, const RoonObject &p)
{
    // Performers carry Avatar (square, what Roon's circles show) and Photo.
    const std::string image = [&] {
        const std::string avatar = imageKeyOf(g, p, "Avatar");
        return avatar.empty() ? imageKeyOf(g, p, "Photo") : avatar;
    }();
    Json row = Json::object();
    row["key"] = std::to_string(p.field("PerformerId").toULongLong());
    row["oid"] = std::to_string(p.oid);
    row["name"] = performerName(p);
    row["image"] = image;
    return row;
}

const std::vector<std::string> kListRoles = {
    "key", "oid", "kind", "title", "subtitle", "detail", "image", "trailing", "albumKey", "trackKey", "section",
    // My Tracks / Compositions table columns
    "number", "length", "date", "albumTitle", "period", "form", "instrumentation",
    // History: the HistoryPlay object of the row (what historyDelete / historyMove take)
    "playOid",
    // Tracks table "Artist" column: the track's own performers (Track.PerformedBy)
    "artist",
    // My Tracks table, extra columns (Roon's gear menu): composer, date added, dynamic range, plays, last played, path
    "composer", "dateAdded", "dynamicRange", "plays", "lastPlayed", "path",
    // agent K: the location link (LB-58) and the last-played time
    "location", "relativePath", "lastPlayedMs"};

// The year of a NullDate blob (flexInt(y << 16 | m << 8 | d)); 0 when there is none.
int yearOfBlob(const Value &v)
{
    const Bytes b = v.toByteArray();
    if (b.empty())
        return 0;
    BinaryReader r(b);
    const int y = int(r.flexInt() >> 16);
    return r.ok() && y > 0 ? y : 0;
}

std::string clock(int seconds)
{
    if (seconds <= 0)
        return {};
    return seconds >= 3600 ? std::format("{}:{:02}:{:02}", seconds / 3600, seconds / 60 % 60, seconds % 60)
                           : std::format("{}:{:02}", seconds / 60, seconds % 60);
}

// Names of the performer objects a list field points at (Composers, ...).
std::vector<std::string> namesIn(const ObjectGraph &g, const RoonObject &o, const std::string &field)
{
    std::vector<std::string> out;
    if (const RoonObject *list = g.object(o.ref(field)))
        for (const Value &v : list->items)
            if (const RoonObject *p = g.object(v.refOid()))
                if (!p->str("Name").empty())
                    out.push_back(performerName(*p));
    return out;
}

// Tracks (library browser, Listen Later, history): title, album artist, album, length.
Json trackRow(const ObjectGraph &g, const RoonObject &t)
{
    const RoonObject *album = g.object(t.ref("Album"));
    // The album artist as Roon writes it (see albumArtistText).
    std::string artist = album ? albumArtistText(*album) : std::string();
    if (artist.empty())
        artist = t.str("PerformedBy");
    std::string image = album ? imageKeyOf(g, *album) : std::string();
    if (image.empty())
        image = imageKeyOf(g, t);
    const std::string date = [&] {
        int y = 0;
        if (album) {
            y = yearOfBlob(album->field("OriginalReleaseDate"));
            if (!y)
                y = yearOfBlob(album->field("ReleaseDate"));
        }
        return y ? std::to_string(y) : std::string();
    }();
    Json row = Json::object();
    row["key"] = std::to_string(t.field("TrackId").toULongLong());
    row["trackKey"] = row["key"];
    row["oid"] = std::to_string(t.oid);
    row["kind"] = "track";
    row["title"] = t.str("Title");
    row["subtitle"] = plainCredits(artist);
    row["artist"] = plainCredits(t.str("PerformedBy").empty() ? artist : t.str("PerformedBy"));
    row["detail"] = album ? albumTitle(*album) : std::string();
    row["length"] = t.field("LengthSeconds").toInt();
    row["image"] = image;
    row["trailing"] = clock(t.field("LengthSeconds").toInt());
    row["albumKey"] = album ? std::to_string(album->field("AlbumId").toULongLong()) : std::string();
    row["number"] = t.field("TrackNumber").toInt() > 0 ? t.field("TrackNumber").toString() : std::string();
    row["albumTitle"] = row["detail"];
    row["date"] = date;
    if (album) {
        // The album artist line split into links, so lists can open each artist.
        Json &parts = row["artists"] = albumArtistParts(&g, *album);
        for (const Json &p : parts)
            if (const std::string k = jstr(p, "key"); !k.empty()) {
                row["artistKey"] = k;
                break;
            }
    }
    if (t.ref("Album") && !(album && album->loaded))
        row["_incomplete"] = true;
    return row;
}

// A work's first picture (Work/WorkLite.Images: DataList<Image>).
std::string workImage(const ObjectGraph &g, const RoonObject &w)
{
    if (const RoonObject *images = g.object(w.ref("Images")))
        for (const Value &v : images->items)
            if (const RoonObject *im = g.object(v.refOid())) {
                if (const std::string key = brokerImageKey(im->str("Url")); !key.empty())
                    return key;
            }
    return {};
}

// Roon's NullDateValue blob: flexInt(year << 16 | month << 8 | day), 0 = unknown part
// (verified: Je te veux CompositionStartDate 0xbba48000 = 1897, a PerformanceStartDate 0xbdfc8a00 = May 1983).
Ymd ymdOf(const Value &v)
{
    const Bytes b = v.toByteArray();
    if (b.empty())
        return {};
    BinaryReader r(b);
    const uint32_t n = r.flexInt();
    return {int(n >> 16), int((n >> 8) & 255), int(n & 255)};
}

// "1897", or "1910 – 1917" when Roon has a span (Roon: "Composed 1710 – 1717").
std::string compositionYears(const RoonObject &w)
{
    const Ymd a = ymdOf(w.field("CompositionStartDate"));
    const Ymd b = ymdOf(w.field("CompositionEndDate"));
    if (a.y <= 0 && b.y <= 0)
        return {};
    if (a.y <= 0 || b.y <= 0 || a.y == b.y)
        return std::to_string(std::max(a.y, b.y));
    return std::format("{} – {}", a.y, b.y);
}

// "May 1983" / "1983" / "12 May 1983" from a NullDateValue.
std::string monthYear(const Ymd &d)
{
    if (d.y <= 0)
        return {};
    if (d.m <= 0 || d.m > 12)
        return std::to_string(d.y);
    return d.d > 0 ? std::format("{} {} {}", d.d, englishMonthName(d.m), d.y) : std::format("{} {}", englishMonthName(d.m), d.y);
}

// A work as a card (Roon's work cards and the COMPOSITIONS list): title, form, "Composed 1897",
// Roon's blurb (WorkLite.Description inline {Text}), composers as links.
Json workCard(const ObjectGraph &g, const RoonObject &w)
{
    Json composers = Json::array();
    for (const RoonObject *p : g.resolveItems(g.object(w.ref("Composers"))))
        if (!p->str("Name").empty())
            composers.push_back(Json::object({{"key", std::to_string(p->field("PerformerId").toULongLong())},
                                              {"name", performerName(*p)}}));
    const std::string years = compositionYears(w);
    // WorkLite.Description is Roon's excerpt, cut mid-word: mark the cut.
    std::string blurb = trimmed(plainCredits(w.field("Description").get("Text").toString()));
    if (!blurb.empty()) {
        // blurb.back(): the last character, looked up in the set .!?"')” …
        size_t from = blurb.size() - 1;
        while (from > 0 && (static_cast<unsigned char>(blurb[from]) & 0xC0) == 0x80)
            --from;
        size_t i = from;
        const char32_t last = utf8Next(blurb, i);
        const bool terminal = last == U'.' || last == U'!' || last == U'?' || last == U'"' || last == U'\'' || last == U')'
                           || last == U'”' || last == U'…';
        if (!terminal)
            blurb += "…";
    }
    return Json::object({
        {"key", std::to_string(w.field("WorkId").toLongLong())},
        {"oid", std::to_string(w.oid)},   // item menus act on this work
        {"kind", "work"},
        {"title", w.str("Title")},
        {"form", w.str("Form")},
        {"period", w.str("Period")},
        {"years", years},
        {"composed", years.empty() ? std::string() : "Composed " + years},
        {"description", blurb},
        {"image", workImage(g, w)},
        {"composers", composers},
    });
}

// A people OneBox (DataList<PerformerWithExtras> or DataList<PerformerLite>) as round-portrait cards.
Json peopleIn(const ObjectGraph &g, uint64_t list, bool *complete)
{
    Json rows = Json::array();
    const RoonObject *l = g.object(list);
    if (!l)
        return rows;
    for (const Value &item : l->items) {
        const uint64_t oid = item.isRef() ? item.refOid() : item.get("Performer").refOid();
        const RoonObject *p = g.object(oid);
        if (p && p->typeName.ends_with("PerformerWithExtras"))
            p = g.object(p->ref("Performer"));
        if (!p || p->str("Name").empty()) {
            *complete = false;
            continue;
        }
        Json row = artistRow(g, *p);
        row["title"] = row["name"];
        rows.push_back(row);
    }
    return rows;
}

// One recording of a work (WorkTracksGroup: its TrackBrowserItems, each with a Track once
// WorkTracksGroup::Load has run). Roon's Recordings view row: cover, "Released 1984", title,
// PERFORMED BY, APPEARS ON, PERFORMED (date + venue), length.
Json recordingRow(const ObjectGraph &g, const RoonObject &browser, const RoonObject &group, const std::string &workTitle, bool *complete)
{
    std::vector<const RoonObject *> tracks;
    for (const RoonObject *item : g.resolveItems(g.object(group.ref("Items")))) {
        const RoonObject *t = g.object(item->ref("Track"));
        if (!t || t->str("Title").empty()) {
            *complete = false;
            return Json::object();
        }
        tracks.push_back(t);
    }
    if (tracks.empty()) {
        *complete = false;
        return Json::object();
    }
    const RoonObject *t0 = tracks.front();
    const RoonObject *album = g.object(t0->ref("Album"));
    if (t0->ref("Album") && !(album && hasName(*album))) {
        *complete = false;
        return Json::object();
    }
    // Performers: every credit that isn't the composition's own (CreditType: Composer 1,
    // Conductor 2, MainPerformer 3, Performer 4, Ensemble 5, Production 6).
    std::vector<std::string> performers;
    Json performerLinks = Json::array();
    if (const RoonObject *list = g.object(t0->ref("Credits")))
        for (const Value &c : list->items) {
            const int type = c.get("Type").toInt();
            if (type < 2 || type > 5)
                continue;
            const RoonObject *p = g.object(c.get("Performer").refOid());
            if (!p || p->str("Name").empty())
                continue;
            const std::string name = performerName(*p);
            if (std::find(performers.begin(), performers.end(), name) != performers.end())
                continue;
            performers.push_back(name);
            performerLinks.push_back(Json::object({{"key", std::to_string(p->field("PerformerId").toULongLong())},
                                                   {"name", name}}));
        }
    if (performers.empty() && album)
        performers.push_back(albumArtistText(*album));
    Ymd released = album ? ymdOf(album->field("OriginalReleaseDate")) : Ymd{};
    if (released.y <= 0 && album)
        released = ymdOf(album->field("ReleaseDate"));
    const std::string start = monthYear(ymdOf(t0->field("PerformanceStartDate")));
    const std::string end = monthYear(ymdOf(t0->field("PerformanceEndDate")));
    std::vector<std::string> performed;
    if (!start.empty())
        performed.push_back(end.empty() || end == start ? start : start + " – " + end);
    if (!t0->str("PerformanceLocation").empty())
        performed.push_back(t0->str("PerformanceLocation"));
    int length = 0;
    Json oids = Json::array();
    for (const RoonObject *t : tracks) {
        length += t->field("LengthSeconds").toInt();
        oids.push_back(std::to_string(t->oid));
    }
    // The Core says which recordings are complete only where it knows of any; its own filter lets all of them through
    // otherwise (TrackBrowserLibraryFilter). A pop song's recordings aren't partial.
    const RoonObject *info = g.object(browser.ref("FilterInfo"));
    const bool known = info && info->field("IsCompletePerformanceCount").toInt() > 0;
    return Json::object({
        {"oid", std::to_string(t0->oid)},
        // loomd2: the recording's Performance (item menus kind "performance", itemExport); "" when the track has none.
        {"performanceOid", t0->ref("Performance") ? std::to_string(t0->ref("Performance")) : std::string()},
        {"oids", oids},
        {"trackKey", std::to_string(t0->field("TrackId").toULongLong())},
        {"title", tracks.size() == 1 ? t0->str("Title") : workTitle},
        {"tracks", int(tracks.size())},
        {"released", released.y > 0 ? std::format("Released {}", released.y) : std::string()},
        {"performers", join(performers, ", ")},
        {"performerLinks", performerLinks},
        {"album", album ? albumTitle(*album) : std::string()},
        {"albumKey", album ? std::to_string(album->field("AlbumId").toULongLong()) : std::string()},
        {"image", album ? imageKeyOf(g, *album) : imageKeyOf(g, *t0)},
        {"performed", join(performed, ", ")},
        {"length", length},
        {"complete", !known || group.field("IsCompletePerformance").toBool()},
    });
}

// Compositions: title, composers, period/form, performances.
Json workRow(const ObjectGraph &g, const RoonObject &w)
{
    const std::string image = workImage(g, w);
    const int performances = w.field("PerformanceCount").toInt();
    std::vector<std::string> detail;
    for (const char *f : {"Period", "Form"})
        if (!w.str(f).empty())
            detail.push_back(w.str(f));
    // Roon's Date column: "1889 - 1897" when the composition took years.
    const std::string date = [&] {
        const int a = yearOfBlob(w.field("CompositionStartDate")), b = yearOfBlob(w.field("CompositionEndDate"));
        return a && b && a != b ? std::format("{} - {}", a, b) : a ? std::to_string(a) : b ? std::to_string(b) : std::string();
    }();
    return Json::object({
        {"key", std::to_string(w.field("WorkId").toULongLong())},
        {"oid", std::to_string(w.oid)},
        {"kind", "work"},
        {"title", w.str("Title")},
        {"subtitle", join(namesIn(g, w, "Composers"), ", ")},
        {"detail", join(detail, " · ")},
        {"image", image},
        {"trailing", performances == 1 ? std::string("1 performance")
                     : performances > 1 ? std::format("{} performances", performances) : std::string()},
        {"period", w.str("Period")},
        {"form", w.str("Form")},
        {"instrumentation", w.str("Instrumentation")},
        {"date", date},
    });
}

TrackArtists trackArtists(const ObjectGraph &g, const RoonObject &t, bool *complete)
{
    TrackArtists out;
    for (const uint64_t oid : NpEssentialsImpl::trackPerformersSummary(g, t, complete)) {
        const RoonObject *p = g.object(oid);
        if (!p || p->str("Name").empty()) {
            if (complete)
                *complete = false;
            continue;
        }
        const std::string name = performerName(*p);
        out.text += (out.text.empty() ? "" : ", ") + name;
        if (p->field("PerformerId").isValid())
            out.links.push_back(Json{{"key", std::to_string(p->field("PerformerId").toULongLong())}, {"name", name}});
    }
    if (!out.text.empty())
        return out;
    const RoonObject *album = g.object(t.ref("Album"));
    const std::string raw = !t.str("PerformedBy").empty() ? t.str("PerformedBy") : album ? album->str("PerformedBy") : std::string();
    out.text = plainCredits(raw);
    for (const CreditLink &m : creditLinks(raw))
        out.links.push_back(Json{{"key", m.id}, {"name", m.name}});
    return out;
}

// A track's credits as clickable people: Credit{Role, Type, Performer}. CreditType order in
// Roon.Broker (Context._Convert): Unknown 0, Composer 1, Conductor 2, MainPerformer 3,
// Performer 4, Ensemble 5, Production 6 (deep-roon reads 3 as the main performer).
Json creditsOf(const ObjectGraph &g, const RoonObject &t, bool *complete)
{
    Json composed = Json::array(), performed = Json::array(), lyrics = Json::array(), arranged = Json::array(), mainPerformers = Json::array();
    const RoonObject *list = g.object(t.ref("Credits"));
    if (!list)
        return Json::object();
    for (const Value &c : list->items) {
        const RoonObject *p = g.object(c.get("Performer").refOid());
        if (!p || p->str("Name").empty()) {
            *complete = false;
            continue;
        }
        Json person = Json::object();
        person["key"] = std::to_string(p->field("PerformerId").toULongLong());
        person["oid"] = std::to_string(p->oid);
        person["name"] = performerName(*p);
        const std::string role = c.get("Role").toString();
        const int type = c.get("Type").toInt();
        // One person can hold several credits of a kind (Composer + Arranger...): list them once.
        auto add = [&person](Json &to) {
            if (std::find(to.begin(), to.end(), person) == to.end())
                to.push_back(person);
        };
        if (containsCaseInsensitive(role, "Lyric"))
            add(lyrics);
        else if (containsCaseInsensitive(role, "Arrang"))
            add(arranged);
        else if (type == 1)
            add(composed);
        else if (type == 3 || type == 5)
            add(performed);
        if (type == 3)
            add(mainPerformers);
    }
    Json out = Json::object();
    out["composedBy"] = std::move(composed);
    out["performedBy"] = std::move(performed);
    out["lyricsBy"] = std::move(lyrics);
    out["arrangedBy"] = std::move(arranged);
    out["mainPerformers"] = std::move(mainPerformers);
    return out;
}

// History: a play is a track at a time.
Json historyRow(const ObjectGraph &g, const RoonObject &play)
{
    const RoonObject *track = g.object(play.ref("Track"));
    if (!track || !track->loaded)
        return Json::object({{"_incomplete", true}});
    Json row = trackRow(g, *track);
    row["playOid"] = std::to_string(play.oid);   // historyDelete / historyMove take these
    // historybrowser_row_artist: the track's own performers (track_performers_summary), not the album artist, so a
    // compilation's play names its singer. The library's track list keeps the album artist.
    bool people = true;
    if (const TrackArtists who = trackArtists(g, *track, &people); !who.text.empty()) {
        // Parts with the separators between them, as albumArtistParts writes them.
        Json parts = Json::array();
        std::string joined;
        for (const Json &link : who.links) {
            if (!parts.empty()) {
                parts.push_back(Json{{"name", ", "}});
                joined += ", ";
            }
            joined += jstr(link, "name");
            parts.push_back(link);
        }
        if (joined != who.text)   // someone has no page of their own
            parts = Json::array({Json{{"name", who.text}}});
        row["subtitle"] = row["artist"] = who.text;
        row["artists"] = std::move(parts);
        row.erase("artistKey");
        if (!who.links.empty())
            row["artistKey"] = jstr(who.links.front(), "key");
    }
    if (!people)
        row["_incomplete"] = true;
    // .NET ticks with the DateTimeKind bits on top.
    const int64_t ticks = play.field("Time").toLongLong() & ((int64_t(1) << 62) - 1);
    const DateTime at = DateTime::fromMSecsSinceEpoch((ticks - 621355968000000000LL) / 10000);
    const DateTime now = DateTime::currentDateTime();
    // Rows are grouped under a day heading (the list's sections), so the row itself shows
    // only the time. ICU's short time format puts U+202F before AM/PM, which the UI font
    // lacks (it drew "2:10AM"): use a plain space.
    const Date day = at.date, today = now.date;
    row["section"] = day == today ? std::string("Today")
                   : day == today.addDays(-1) ? std::string("Yesterday")
                   : day.year == today.year ? localeDateFormat(day, "dddd d MMMM")
                                            : localeDateFormat(day, "dddd d MMMM yyyy");
    row["trailing"] = replaceAll(localeTimeShort(at.hour, at.minute), " ", " ");
    // Roon's History columns (historybrowser_row): the play time for Roon's relative "Played" (format_date_time), how much was
    // played ("x% / m:ss", format_play_pct: seconds_played as a share of the length; " / n/a" without one), the play's
    // origin, and the row marks (Live, Unavailable, Corrupt, lyrics).
    const int secs = play.field("SecondsPlayed").toInt();
    const int len = track->field("LengthSeconds").toInt();
    row["playedAt"] = dateTimeToJsonString(at);
    row["secondsPlayed"] = secs;
    row["playedText"] = len > 0 ? std::format("{}% / {}", std::min(100, int((secs * 100.0) / len + 0.5)), clock(len))
                                : std::format("{} / n/a", clock(secs));
    row["fromRadio"] = play.field("IsFromSwim").toBool();
    row["fromMix"] = play.field("IsFromMix").toBool();
    row["isLive"] = track->field("IsLive").toBool();
    row["available"] = track->fields.contains("IsAvailable") ? track->field("IsAvailable").toBool() : true;
    row["corrupt"] = track->field("IsCorrupt").toBool();
    row["hasLyrics"] = track->field("HasLyrics").toBool();
    row["hasLrc"] = track->field("HasLRC").toBool();
    return row;
}

// Roon's win_delete lines, verbatim ("deleted" in red is the frontend's job).
std::string deleteSummary(int local, int tidal, int qobuz, int kkbox)
{
    std::vector<std::string> l;
    if (local)
        l.push_back(local == 1 ? std::string("1 file will be deleted from your hard drive")
                               : std::format("{} files will be deleted from your hard drive", local));
    auto svc = [&](int n, const char *name) {
        if (n)
            l.push_back(n == 1 ? std::format("1 track will be removed from your {} Favorites", name)
                               : std::format("{} tracks will be removed from your {} Favorites", n, name));
    };
    svc(tidal, "TIDAL");
    svc(qobuz, "Qobuz");
    svc(kkbox, "KKBOX");
    return l.empty() ? std::string("No items selected. View items to view unselected items.") : join(l, "\n");
}

// Loom, DMS Roon and DuxRoon extensions are approved without asking.
bool isAutoApprovedExtension(const std::string &extensionId)
{
    return extensionId == "codes.noa.loom"
        || extensionId.starts_with("codes.noa.loom.")
        || extensionId == "codes.noa.duxroon"
        || extensionId.starts_with("codes.noa.duxroon.")
        || extensionId == "codes.noa.dms-roon"
        || extensionId.starts_with("codes.noa.dms-roon.");
}

} // namespace loom::daemon2::live

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Bytes;
using loom::base::Json;

namespace {
// brooexposure_BROKERZone.property_get_name: Zone.Name is only the custom name; without one a single-output zone is called
// after its endpoint (a grouped zone has no name of its own there).
std::string zoneDisplayName(const ObjectGraph &g, const RoonObject &zone)
{
    if (std::string custom = zone.str("Name"); !custom.empty())
        return custom;
    const std::vector<const RoonObject *> eps = g.resolveItems(g.object(zone.ref("Endpoints")));
    return eps.size() == 1 ? eps.front()->str("Name") : std::string();
}
} // namespace

void LiveSource2::refreshArtistFlags()
{
    const RoonObject *p = m_artistOid ? m_session->graph().object(m_artistOid) : nullptr;
    if (!p || !p->loaded)
        return;
    if (m_roon.artist().empty())
        return;
    Json a = Json::object();
    a["favorite"] = profileFlag(p->field("IsFavorite"), m_session->profileId());
    a["listenLater"] = profileFlag(p->field("IsListenLater"), m_session->profileId());
    a["banned"] = profileFlag(p->field("IsBanned"), m_session->profileId());
    // "Hide Essentials for this artist" / "Show Essentials for this artist": Performer.IsDiscoveryStripHidden (ProfileData<bool>),
    // the flag the client's menu reads (brooexposure_BROKERPerformerLite.cs:337).
    const bool essentialsHidden = profileFlag(p->field("IsDiscoveryStripHidden"), m_session->profileId());
    a["essentialsHidden"] = essentialsHidden;
    m_roon.props().merge("artist", std::move(a));
    if (loom::base::jstr(m_extras, "key") == loom::base::jstr(m_roon.artist(), "key")
        && loom::base::jbool(m_extras, "essentialsHidden") != essentialsHidden) {
        m_extras["essentialsHidden"] = essentialsHidden;
        m_roon.setArtistExtras(m_extras);
    }
}

void LiveSource2::refreshAlbumFlags()
{
    const RoonObject *al = m_albumOid ? m_session->graph().object(m_albumOid) : nullptr;
    if (!al || !al->loaded)
        return;
    if (m_roon.album().empty())
        return;
    Json a = Json::object();
    a["favorite"] = profileFlag(al->field("IsFavorite"), m_session->profileId());
    a["hidden"] = al->field("IsHidden").toBool();
    a["isDuplicate"] = al->field("IsDuplicate").toBool();
    a["isPick"] = al->field("IsPick").toBool();
    a["rating"] = al->field("Rating").isValid() ? al->field("Rating").toInt() : -1;
    a["profileRating"] = profileRatingFor(al->field("ProfileRating").toByteArray(), m_session->profileId());
    const bool plainDiscs = al->field("HidesDiscMetadata").toBool();
    const bool discsChange = jhas(m_roon.album(), "hidesDiscMetadata") && jbool(m_roon.album(), "hidesDiscMetadata") != plainDiscs;
    if (discsChange)
        a["hidesDiscMetadata"] = plainDiscs;
    m_roon.props().merge("album", std::move(a));
    if (discsChange) {   // every disc's header is another one now: the page is made again
        const auto page = m_openPages.find("openAlbum");
        const std::string key = jstr(m_roon.album(), "key");
        openAlbum(key, page != m_openPages.end() && jstr(page->second.second, "key") == key ? jstr(page->second.second, "performer") : std::string());
    }
}

LiveSource2::LiveSource2(DaemonState &state, Controller &roon)
    : m_state(state)
    , m_loop(state.loop())
    , m_roon(roon)
    , m_sood(m_loop)
    , m_albums(std::make_unique<PagedQuery2>("Album", kAlbumRoles, albumRow, m_loop))
    , m_artists(std::make_unique<PagedQuery2>("Performer", kArtistRoles, artistRow, m_loop))
    , m_composers(std::make_unique<PagedQuery2>("Performer", kArtistRoles, artistRow, m_loop))
    , m_tracks(std::make_unique<PagedQuery2>("Track", kListRoles, PagedQuery2::RowMapper([this](const ObjectGraph &g, const RoonObject &t) {
          // My Tracks: the table's extra columns on top of the usual track row.
          Json row = trackRow(g, t);
          const Json more = liveTrackColumns(g, t, m_session ? m_session->profileId() : Bytes(), showHidden());
          for (const auto &[key, value] : more.items())
              row[key] = value;
          return row;
      }), m_loop))
    , m_works(std::make_unique<PagedQuery2>("Work", kListRoles, PagedQuery2::RowMapper([this](const ObjectGraph &g, const RoonObject &w) {
          Json row = workRow(g, w);
          row["favorite"] = m_session && profileFlag(w.field("IsFavorite"), m_session->profileId());
          return row;
      }), m_loop))
    , m_history(std::make_unique<PagedQuery2>("History", kListRoles, PagedQuery2::RowMapper([this](const ObjectGraph &g, const RoonObject &play) {
          Json row = historyRow(g, play);
          if (const RoonObject *t = m_session ? g.object(play.ref("Track")) : nullptr; t && t->loaded) {
              row["favorite"] = profileFlag(t->field("IsFavorite"), m_session->profileId());
              row["banned"] = profileFlag(t->field("IsBanned"), m_session->profileId());
          }
          return row;
      }), m_loop))
    , m_queueRefresh(m_loop)
    , m_queueFill(m_loop)
    , m_followZoneTimer(m_loop)
    , m_playlistWait(m_loop)
    , m_audioDevicesTimer(m_loop)
    , m_museTimer(m_loop)
    , m_signalPathTimer(m_loop)
    , m_storageTimer(m_loop)
    , m_homeBuild(m_loop)
    , m_coreSettingsTimer(m_loop)
    , m_retry(m_loop)
{
    for (const std::string &id : loom::base::jstringList(loom::base::IniSettings(m_state.settingsFile()).value("extensions/userDisabled")))
        m_userDisabledExtensions.insert(id);
    m_retry.setSingleShot(true);
    m_retry.setCallback([this] {
        if (m_haveCore)
            connectTo(m_core);
        else
            discover();
    });
    // Connect on the first reply from our Core (or any Core the first time);
    // the rest of the reply window only matters when nothing answered.
    m_conns.push_back(m_sood.coreFound.scoped([this](const roon2::CoreInfo &c) {
        m_coreProbes[c.uniqueId].lastSeenMs = loom::base::currentMSecsSinceEpoch();
        // The card state of every Core loomd isn't connected to (or about to connect to): its own Core's state is the
        // session's, and a second connection to it would only race the real one.
        auto probeOther = [this, &c] {
            if (!(m_haveCore && c.uniqueId == m_core.uniqueId))
                probeCore(c);
            publishCores();
        };
        if (m_session || m_choosingCore) {
            probeOther();
            return;
        }
        const std::string wanted = loom::base::IniSettings(m_state.settingsFile()).stringValue("core/uniqueId");
        if (!wanted.empty() && c.uniqueId != wanted) {
            probeOther();
            return;
        }
        m_core = c;
        m_haveCore = true;
        loom::base::IniSettings(m_state.settingsFile()).setValue("core/uniqueId", c.uniqueId);
        connectTo(c);
        publishCores();
    }));
    m_conns.push_back(m_sood.finished.scoped([this] {
        if (m_session)
            return;
        if (m_choosingCore) {   // the Core chooser: the list is in `cores`, nothing connects by itself
            m_roon.setConnection(std::string(), "disconnected");
            return;
        }
        m_roon.setConnection(std::string(), "searching");
        scheduleRetry();
    }));
    m_conns.push_back(m_state.commandRequested.scoped([this](const std::string &command, const Json &args) { handleCommand(command, args); }));
    // A new selection refreshes everything that follows the zone (zone settings, displays, radio,
    // waveform), not only on the zone's next object update: an idle zone sends none, and zone
    // settings kept the previous zone's endpoints.
    m_conns.push_back(m_state.currentZoneChanged.scoped([this] {
        publishPlayback();
        followZone();
        if (!m_followZoneTimer.isActive())
            m_followZoneTimer.start();
    }));
    m_conns.push_back(m_state.currentZoneChanged.scoped([this] {
        if (m_continueOn && m_roon.currentZoneId() != m_continueZone && !m_continueTimer.isActive())
            m_continueTimer.start();   // what there is to continue depends on the zone that asks
        if (m_session && m_session->state() == Session::State::Ready) {
            // Every change of the zones list says so too (a volume, a name): only another Queue is a reason to ask again,
            // what changes inside one comes as its own update (m_queueRefresh).
            const RoonObject *zone = internalZone();
            if ((zone ? zone->ref("Queue") : 0) != m_queueOid)
                loadQueue();
            museFollowZone();
        }
    }));
    m_followZoneTimer.setSingleShot(true);
    m_playlistWait.setSingleShot(true);
    m_playlistWait.setCallback([this] {
        m_roon.props().merge("playlistInfo", Json{{"status", "Error"}, {"statusText", "There was an error loading your playlist (NotFound)."}});
    });
    m_followZoneTimer.setInterval(0);
    m_followZoneTimer.setCallback([this] {
        followZone();
        publishDisplays();
        museFollowZone();   // MUSE reloads only when the zone or its endpoints change
        publishRadio();
        publishWaveform();
        publishZoneSetup();
    });
    m_continueTimer.setSingleShot(true);
    m_continueTimer.setInterval(100);
    m_continueTimer.setCallback([this] { askContinueListening(); });
    m_storageTimer.setSingleShot(true);
    m_storageTimer.setInterval(150);
    m_storageTimer.setCallback([this] { publishStorage(); });
    // Settings tabs, service logins, backups, zone settings: one coalesced republish on any of their objects' updates.
    m_coreSettingsTimer.setSingleShot(true);
    m_coreSettingsTimer.setInterval(150);
    m_coreSettingsTimer.setCallback([this] {
        if (!m_session || m_session->state() != Session::State::Ready)
            return;
        publishFeatures();
        publishServerSettings();
        publishServiceLogins();
        followSignIn();
        publishOnboarding();
        publishBackups();
        publishLibraryMaintenance();
        publishZoneSetup();
        publishAlerts();
    });
    // A device setup transaction belongs to the zone it was opened for: closing it unsaved when another is picked. Opening
    // it can take a RAAT zone off the list for a moment; another zone shows meanwhile, but nobody picked that one.
    m_conns.push_back(m_state.currentZoneChanged.scoped([this] {
        if (m_session && (m_setupOid || m_setupEndpoint) && m_state.chosenZoneId() != m_setupZone)
            endZoneSetup(false);   // also a BeginSetup still in flight
    }));
    m_museTimer.setSingleShot(true);
    m_museTimer.setInterval(60);
    m_museTimer.setCallback([this] {
        m_signalPathTimer.stop();   // publishZoneDsp publishes the signal path too
        publishZoneDsp();
    });
    m_signalPathTimer.setSingleShot(true);
    m_signalPathTimer.setInterval(60);
    m_signalPathTimer.setCallback([this] { publishSignalPath(); });
    m_audioDevicesTimer.setSingleShot(true);
    m_audioDevicesTimer.setInterval(100);
    m_audioDevicesTimer.setCallback([this] { publishAudioDevices(); });
    m_queueRefresh.setSingleShot(true);
    m_queueRefresh.setInterval(250);
    m_queueRefresh.setCallback([this] {
        if (m_session && m_session->state() == Session::State::Ready)
            loadQueue();
    });
    m_homeBuild.setSingleShot(true);
    m_homeBuild.setInterval(40);
    m_homeBuild.setCallback([this] { homeDue(); });
    m_queueFill.setSingleShot(true);
    m_queueFill.setCallback([this] {
        if (m_session && m_session->state() == Session::State::Ready)
            m_queuePass ? goOnWithQueue() : fillQueue();
    });
}

LiveSource2::~LiveSource2()
{
    m_roon.rowQueue()->setMaker({});   // the model outlives us
    shutdown();
}

void LiveSource2::shutdown()
{
    if (m_shuttingDown)
        return;
    m_shuttingDown = true;
    m_retry.stop();
    m_searchConn.disconnect();
    m_albumConn.disconnect();
    m_serviceConn.disconnect();
    m_libraryConn.disconnect();
    // ReleasePage / Dispose go out while the session still runs.
    m_albums->clear();
    m_artists->clear();
    m_composers->clear();
    m_tracks->clear();
    m_works->clear();
    m_history->clear();
    if (m_genreAlbums)
        m_genreAlbums->clear();
    if (m_genreArtists)
        m_genreArtists->clear();
    if (m_folderItems)
        m_folderItems->clear();
    if (m_session) {
        // Qt: m_session->disconnect(this) and m_session->graph().disconnect(this): every connection of the
        // session's and graph's signals into us, the unstored ones (m_sessionConns) and the stored ones.
        m_sessionConns.clear();
        m_searchObjConn.disconnect();
        m_recentsConn.disconnect();
        m_recentsObjConn.disconnect();
        m_homeConn.disconnect();
        m_genreAlbumsConn.disconnect();
        m_alertConn.disconnect();
        m_folderConn.disconnect();
        m_npFlushConn.disconnect();
        m_session->close();
        m_session.reset();
    }
}

void LiveSource2::probeCore(const roon2::CoreInfo &c)
{
    CoreProbe &p = m_coreProbes[c.uniqueId];
    const int64_t now = loom::base::currentMSecsSinceEpoch();
    if (p.session || (p.probedAtMs && now - p.probedAtMs < 60000))
        return;
    p.probedAtMs = now;
    p.status = "connecting";
    p.conns.clear();
    p.session = std::make_unique<Session>(m_loop);
    Session *s = p.session.get();
    const std::string id = c.uniqueId;
    auto done = [this, id](const std::string &status) {
        const auto it = m_coreProbes.find(id);
        if (it == m_coreProbes.end() || !it->second.session)
            return;
        it->second.status = status;
        it->second.conns.clear();
        it->second.session->close();
        m_loop.deleteLater(std::move(it->second.session));
        publishCores();
    };
    // RemoteBrokerV2.OnConnectResponse: ConnectResponse -> Connected ("Ready"), InvalidVersionResponse -> InvalidVersion
    // ("Update required"); a connection that closes first -> ConnectionFailed ("Connection failed").
    p.conns.push_back(s->connectMessage.scoped([done](const Json &msg) {
        const std::string type = loom::base::jstr(loom::base::jget(msg, "_type"));
        done(type.ends_with(".InvalidVersionResponse") ? "updateRequired" : type.ends_with(".ConnectResponse") ? "ready" : "connectionFailed");
    }));
    p.conns.push_back(s->closed.scoped([done](const std::string &) { done("connectionFailed"); }));
    s->open(c.host, c.uniqueId);
}

// cores[]: {id, name, version, host, ipAddress, osVersion, lastSeenMs, status, statusText} (win_choosebroker,
// login.broo:1289-1550: "Ready", "Connecting...", "Initializing...", "Connection failed" (+ "Last seen <time ago>"),
// "Update required"). Loom's own Core: the live session's state.
void LiveSource2::publishCores()
{
    auto row = [this](const roon2::CoreInfo &c) {
        const bool ours = m_haveCore && c.uniqueId == m_core.uniqueId;   // its last discovery reply can be from before an update
        Json r = Json::object({{"id", c.uniqueId}, {"name", c.name}, {"version", ours ? m_core.version : c.version}, {"host", c.host},
                               {"ipAddress", c.host}, {"osVersion", loom::base::jstr(c.props, "os_version")}});
        std::string status;
        if (m_haveCore && c.uniqueId == m_core.uniqueId) {
            const Session::State st = m_session ? m_session->state() : Session::State::Closed;
            if (loom::base::jbool(loom::base::jget(m_roon.props().get("coreVersionMismatch"), "active")))
                status = "updateRequired";
            else
                status = st == Session::State::Ready     ? "ready"
                         : st == Session::State::Loading ? "initializing"
                         : st == Session::State::Connecting || st == Session::State::Idle ? "connecting"
                                                         : "connectionFailed";
        } else if (const auto it = m_coreProbes.find(c.uniqueId); it != m_coreProbes.end()) {
            status = it->second.status;
        } else {
            status = "connecting";
        }
        if (const auto it = m_coreProbes.find(c.uniqueId); it != m_coreProbes.end() && it->second.lastSeenMs)
            r["lastSeenMs"] = it->second.lastSeenMs;
        r["status"] = status;
        r["statusText"] = status == "ready"              ? "Ready"
                          : status == "initializing"     ? "Initializing..."
                          : status == "updateRequired"   ? "Update required"
                          : status == "connectionFailed" ? "Connection failed"
                                                         : "Connecting...";
        return r;
    };
    Json cores = Json::array();
    for (const roon2::CoreInfo &c : m_sood.cores())
        cores.push_back(row(c));
    if (m_haveCore && std::ranges::none_of(cores, [&](const Json &v) { return loom::base::jstr(v, "id") == m_core.uniqueId; }))
        cores.insert(cores.begin(), row(m_core));
    m_roon.setCores(cores, m_haveCore ? m_core.uniqueId : std::string(), m_haveCore ? m_core.version : std::string());
}

void LiveSource2::publishProfiles()
{
    if (!m_session)
        return;
    Json profiles = Json::array();
    for (const RoonObject *p : m_session->graph().byType("Profile"))
        profiles.push_back(Json::object({{"id", loom::base::toHex(p->field("ProfileId").toByteArray())},
                                         {"oid", std::to_string(p->oid)},
                                         {"name", p->str("Name")},
                                         {"image", imageKeyOf(m_session->graph(), *p)},
                                         {"birthDate", p->str("BirthDate")}}));
    m_roon.setProfiles(profiles, loom::base::toHex(m_session->profileId()));
}

// A different profile sees a different library, history and picks: run the views again.
// AlbumQueryCriteria for My Albums: the sort (sorts.albums + Settings sort prefs), Filter,
// the heart, Show hidden, and the Focus values (AlbumFocus.cpp).
Fields LiveSource2::albumsCriteria() const
{
    const Json v = m_roon.albumsView();
    Fields c;
    c.emplace_back("Ordering", ordering("albums"));
    if (m_browse.includeHidden)
        c.emplace_back("IncludeHidden", Value(true));
    if (const std::string f = loom::base::trimmed(loom::base::jstr(v, "filter")); !f.empty())
        c.emplace_back("TextFilter", Value(f));
    if (loom::base::jbool(v, "favorites"))
        c.emplace_back("RequireIsFavorite", Value(true));
    const Fields focus = focusCriteria(asArray(loom::base::jget(v, "focus")), asObject(loom::base::jget(v, "modes")));
    c.insert(c.end(), focus.begin(), focus.end());
    return c;
}

std::string LiveSource2::displayName(const RoonObject &performer)
{
    return performerName(performer);
}

// Browsing and sort prefs (Settings > General) + per-page sort on a library query.
Fields LiveSource2::withPrefs(const std::string &kind, Fields c) const
{
    if (kind == "Album")
        c.emplace_back("Ordering", Value(buildStruct(m_session->remoting(), "Sooloos.Broker.Api.AlbumQueryOrdering", albumOrderingFields(m_browse))));
    else if (kind == "Performer")
        c.emplace_back("Ordering", ordering("artists"));
    else if (kind == "Composer")
        c.emplace_back("Ordering", ordering("composers"));
    else if (kind == "Track")
        c.emplace_back("Ordering", ordering("tracks"));
    else if (kind == "Work")
        c.emplace_back("Ordering", ordering("works"));
    if (m_browse.includeHidden)
        c.emplace_back("IncludeHidden", Value(true));
    return c;
}

void LiveSource2::applyPrefs()
{
    const Json p = m_roon.prefs();
    m_browse = BrowsePrefs::fromMap(p);
    g_albumShowFormat = loom::base::jboolOr(p, "albumFormat", true);
    g_albumShowLoudness = loom::base::jboolOr(p, "albumLoudness", true);
}

// Roon's composer browser: RequireIsComposer always, RequireIsClassicalComposer while
// "Show only classical composers" is on (PerformerFocus.property_classical; on by default).
Fields LiveSource2::composersCriteria() const
{
    Fields c;
    c.emplace_back("RequireIsComposer", Value(true));
    if (m_roon.composersClassicalOnly())
        c.emplace_back("RequireIsClassicalComposer", Value(true));
    return c;
}

void LiveSource2::updateComposerCounts()
{
    if (const RoonObject *lib = m_session ? m_session->graph().first("Library") : nullptr)
        m_roon.setComposerCounts(Json::object({{"classical", lib->field("ClassicalComposerCount").toJson()},
                                               {"all", lib->field("ComposerCount").toJson()}}));
}

bool LiveSource2::showHidden() const
{
    return loom::base::jbool(m_roon.prefs(), "showHidden");
}

void LiveSource2::restartLibrary()
{
    g_profileId = m_session->profileId();
    refreshLibraryFlags(m_session->graph(), m_session->serviceOid("Library"));
    m_albums->start(m_session.get(), albumsCriteria());
    // Roon's My Artists: main performers only. Without it the query returns every
    // credit on every track (2448 here vs 386), test tags in file metadata included.
    startBrowser("artists");
    startBrowser("composers");
    updateComposerCounts();
    // The counts change with the library (imports, edits): follow the Library object's pushes.
    m_libraryConn.disconnect();
    if (const RoonObject *lib = m_session->graph().first("Library"))
        m_libraryConn = m_session->graph().objectChanged.scoped([this, libOid = lib->oid](uint64_t oid, const std::string &, bool) {
            if (oid == libOid) {
                updateComposerCounts();
                refreshLibraryFlags(m_session->graph(), libOid);
                publishLibraryStatus();   // supportsGlobalBans / supportsListenLater
            }
        });
    startBrowser("tracks");
    startBrowser("works");
    if (m_focusWatched)
        queryFocus();
    startBrowser("history");
}

// Settings > General > Streaming content preferences, as the Core's Library object holds them.
// Without a ready session (connecting, dropped, another Core picked) they read as not loaded,
// so Settings disables the rows instead of showing the last Core's values.
void LiveSource2::publishCorePrefs()
{
    publishFeatures();
    const RoonObject *lib = m_session && m_session->state() == Session::State::Ready
        ? m_session->graph().object(m_session->serviceOid("Library")) : nullptr;
    if (!lib || !lib->loaded) {
        m_roon.setCorePrefs(Json::object({{"loaded", false}}));
        return;
    }
    const Value edited = lib->field("PreferEditedVersions");   // bool?: null = never set = off
    m_roon.setCorePrefs(Json::object({{"loaded", true},
                                      {"preferEdited", edited.isValid() && edited.toBool()},
                                      {"mqa", normalizeMqaPreference(lib->str("MqaPreference"))},
                                      {"supported", lib->field("IsStreamingContentPreferencesSupportedV2").toBool()}}));
}

void LiveSource2::loadListenLaterPrefs()
{
    if (!m_session || m_session->state() != Session::State::Ready || m_session->profileId().empty()) {
        m_roon.setListenLaterPrefs(Json::object({{"loaded", false}, {"duration", 1800}, {"percent", 0.25}}));
        return;
    }
    const uint64_t lib = m_session->serviceOid("Library");
    const Bytes pid = m_session->profileId();
    const auto g = m_life.guard();
    m_session->call(lib, "Library", "GetListenLaterDurationPreference",
                    {"Sooid", "ResultCallback<int>"}, Args().sooid(pid).data(),
                    [this, g](const CallResult &r) {
        if (!g || !r.success)
            return;
        BinaryReader br(r.payload);
        const int secs = br.integer();
        if (!br.ok())
            return;
        Json m = m_roon.listenLaterPrefs();
        m["loaded"] = true;
        m["duration"] = secs;
        m_roon.setListenLaterPrefs(m);
    }, 10000);
    m_session->call(lib, "Library", "GetListenLaterPercentPreference",
                    {"Sooid", "ResultCallback<double>"}, Args().sooid(pid).data(),
                    [this, g](const CallResult &r) {
        if (!g || !r.success)
            return;
        BinaryReader br(r.payload);
        const double pct = br.f64();
        if (!br.ok())
            return;
        Json m = m_roon.listenLaterPrefs();
        m["loaded"] = true;
        m["percent"] = pct;
        m_roon.setListenLaterPrefs(m);
    }, 10000);
}

void LiveSource2::publishDisplays()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.setDisplays(Json::array());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *tr = g.first("Transport");
    const RoonObject *curZone = internalZone();
    const uint64_t curZoneOid = curZone ? curZone->oid : 0;
    Json rows = Json::array();
    for (const RoonObject *d : g.resolveItems(tr ? g.object(tr->ref("ZoneDisplays")) : nullptr)) {
        const std::string name = d->str("Name");
        if (name.empty())
            continue;
        const uint64_t activeZoneOid = d->ref("ActiveZone");
        const RoonObject *az = activeZoneOid ? g.object(activeZoneOid) : nullptr;
        // ZoneDisplay::Type is a string (TypeDirectory.cs; the Core's IZoneDisplay.Type: CastDevice "cast", RockDisplayDevice
        // "rock", ZoneDisplayServiceConsumer / TizenDisplayRaatAudioDevice "roonapi"). Roon's Settings > Displays names them
        // "Chromecast", "RoonOS" and, for anything else, "Web display" (settings.broo:2608-2610).
        const std::string rawType = d->field("Type").toString();
        const std::string typeStr = rawType == "cast" ? "Chromecast" : rawType == "rock" ? "RoonOS" : "Web display";
        rows.push_back(Json::object({
            {"oid", std::to_string(d->oid)},
            {"name", name},
            {"type", typeStr},
            {"enabled", !d->field("SupportsIsEnabled").toBool() || d->field("IsEnabled").toBool()},
            {"activeOnCurrent", curZoneOid != 0 && activeZoneOid == curZoneOid},
            {"activeZoneName", az ? zoneDisplayName(g, *az) : std::string()},
            // Roon's Displays dialog (zone_displays_item): the toggle (Display now / Stop display) is `active`, the dropdown is
            // `automatic`: the selected zone is in ZoneDisplay.AutomaticZones ("Start on playback") or not ("Don't start on playback").
            {"active", activeZoneOid != 0},
            {"automatic", curZoneOid != 0 && [&] {
                 for (const RoonObject *z : g.resolveItems(g.object(d->ref("AutomaticZones"))))
                     if (z->oid == curZoneOid)
                         return true;
                 return false;
             }()},
            {"supportsEnabled", d->field("SupportsIsEnabled").toBool()},
            {"supportsLyrics", d->field("SupportsEnableLyrics").toBool()},
            {"lyrics", d->field("EnableLyrics").toBool()},
            // The Core's own value ("cast", "rock", "roonapi"), for a frontend that wants more than Roon's three names.
            {"typeRaw", d->field("Type").toJson()},
        }));
    }
    m_roon.setDisplays(rows);
}

void LiveSource2::publishAudioDevices()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.setAudioDevices(Json::array());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *tr = g.first("Transport");
    if (!tr) {
        m_roon.setAudioDevices(Json::array());
        return;
    }

    auto deviceRow = [&](const RoonObject *d, const std::string &deviceType, const std::string &fallbackKind) -> Json {
        const std::string name = d->str("Name");
        const RoonObject *ep = g.object(d->ref("Endpoint"));
        const RoonObject *z = ep ? g.object(ep->ref("Zone")) : nullptr;
        const bool enabled = d->field("IsEnabled").toBool()
                          || d->str("Status") == "Enabled";
        std::string status = d->str("Status");
        if (status.empty())
            status = enabled ? (z ? "Enabled" : "Enabling…") : "Disabled";
        std::string kind = d->str("Type");
        if (kind.empty())
            kind = d->str("Model");
        if (kind.empty())
            kind = fallbackKind;
        Json row = Json::object({
            {"oid", std::to_string(d->oid)},
            {"deviceType", deviceType},
            {"name", name},
            {"kind", kind},
            {"ip", d->str("IPAddress")},
            {"status", status},
            {"enabled", enabled},
            {"hasZone", z != nullptr},
            {"zoneName", z ? zoneDisplayName(g, *z) : std::string()},
            {"zoneId", z ? loom::base::toHex(z->field("ZoneId").toByteArray()) : std::string()},
            {"zoneOid", z ? std::to_string(z->oid) : std::string()},
        });
        row.update(audioDeviceExtras(d, deviceType));   // Roon's status / connection texts, flags, device info (LiveDeviceSetup2.cpp)
        return row;
    };

    Json groups = Json::array();
    // 1. RAAT Servers (desktops, bridges, embedded Loom RAAT endpoints, streamers).
    for (const RoonObject *srv : g.resolveItems(g.object(tr->ref("RaatServers")))) {
        Json devs = Json::array();
        // settings_audio.broo:764-767 is_shown_device: every device of a Nucleus / Nucleus+; else an enabled, system-output
        // or USB device, or one with a (candidate) product that isn't a secondary driver. The rest fold under "Show all" /
        // "Show <n> more" / "Hide <n>" (raat_hidden_devices).
        const std::string model = srv->str("Model");
        int hidden = 0;
        for (const RoonObject *d : g.resolveItems(g.object(srv->ref("Devices")))) {
            if (d->str("Name").empty())
                continue;
            Json row = deviceRow(d, "RaatServerAudioDevice", "raat");
            const bool hasProduct = d->ref("Product") != 0 || d->str("ProductState") == "candidate_match";
            const bool shown = model == "Nucleus" || model == "Nucleus+" || d->field("IsEnabled").toBool()
                               || d->field("IsSystemOutput").toBool() || d->field("IsUsbDevice").toBool()
                               || (hasProduct && !d->field("IsSecondaryDriver").toBool());
            row["shown"] = shown;
            hidden += shown ? 0 : 1;
            devs.push_back(row);
        }
        if (devs.empty())
            continue;
        Json group = Json::object({
            {"host", srv->str("MachineName")},
            {"ip", srv->str("IPAddress")},
            {"os", srv->str("OSVersion")},
            {"version", srv->str("RaatVersion")},
            {"devices", devs},
        });
        group.update(audioServerExtras(srv));
        group["hiddenCount"] = hidden;
        group["shownCount"] = int(devs.size()) - hidden;
        groups.push_back(group);
    }

    // 2. Networked / other audio devices (Roon Ready, Squeezebox, AirPlay, Cast, Sonos, KEF, HQPlayer).
    struct DevListSpec { const char *field; const char *type; const char *kind; };
    static constexpr DevListSpec kOtherLists[] = {
        {"RaatAudioDevices", "RaatAudioDevice", "Roon Ready"},
        {"SqueezeboxAudioDevices", "SqueezeboxAudioDevice", "Squeezebox"},
        {"AirPlayAudioDevices", "AirPlayAudioDevice", "AirPlay"},
        {"CastAudioDevices", "CastAudioDevice", "Chromecast"},
        {"SonosAudioDevices", "SonosAudioDevice", "Sonos"},
        {"KefAudioDevices", "KefAudioDevice", "KEF"},
        {"HQPlayerAudioDevices", "HQPlayerAudioDevice", "HQPlayer"},
        {"DevialetAudioDevices", "DevialetAudioDevice", "Devialet"},
        {"MeridianAudioDevices", "MeridianAudioDevice", "Meridian"},
        {"SongcastDirectAudioDevices", "SongcastDirectAudioDevice", "Linn"},
        {"SonavoxAudioDevices", "SonavoxAudioDevice", "Sonavox"},
    };
    Json otherDevs = Json::array();
    for (const auto &spec : kOtherLists) {
        for (const RoonObject *d : g.resolveItems(g.object(tr->ref(spec.field)))) {
            if (d->str("Name").empty())
                continue;
            otherDevs.push_back(deviceRow(d, spec.type, spec.kind));
        }
    }
    if (!otherDevs.empty()) {
        groups.push_back(Json::object({
            {"host", "Networked & Other"},
            {"ip", ""},
            {"os", ""},
            {"version", ""},
            {"devices", otherDevs},
        }));
    }
    m_roon.setAudioDevices(groups);
}

void LiveSource2::publishExtensions()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.setExtensions(Json::array());
        m_roon.setExtensionAuthorizations(Json::array());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *api = g.first("RoonApi");
    const bool allowAuto = m_roon.autoApproveExtensions() && loom::base::envInt("LOOM_DRY_RUN") != 1
                        && loom::base::envInt("DUXROON_DRY_RUN") != 1;
    Json exts = Json::array();
    for (const RoonObject *e : g.resolveItems(api ? g.object(api->ref("Extensions")) : nullptr)) {
        const std::string extId = e->str("ExtensionId");
        const std::string name = e->str("DisplayName");
        if (extId.empty() && name.empty())
            continue;
        const bool isEnabled = e->field("IsEnabled").toBool();
        const bool needsPairing = e->field("NeedsPairing").toBool();
        const bool needsAuth = e->field("NeedsAuthorization").toBool();
        exts.push_back(Json::object({
            {"oid", std::to_string(e->oid)},
            {"extensionId", extId},
            {"name", name.empty() ? extId : name},
            {"version", e->str("DisplayVersion")},
            {"publisher", e->str("Publisher")},
            {"status", e->str("StatusMessage")},
            {"statusIsError", e->field("StatusIsError").toBool()},
            {"isEnabled", isEnabled},
            {"isIncompatible", e->field("IsIncompatible").toBool()},
            {"needsPairing", needsPairing},
            {"needsAuthorization", needsAuth},
            {"ipAddress", e->str("IPAddress")},
            {"userDisabled", m_userDisabledExtensions.contains(extId)},
            {"supportsSettings", e->field("SupportsSettings").toBool()},
        }));
        if (e->oid == m_extSettingsFor)
            exts.back()["settings"] = m_extSettings;   // the open settings dialog (extensionSettingsOpen)
        // Auto-approve the DMS plugin's extension, and an older Loom's on another machine, when detected on this Core, Enable first (what
        // Roon's own button does for a new extension), then Pair. Never one the user disabled:
        // a disabled extension reconnects as a new object and would otherwise be approved again.
        // One attempt per extension object (id + oid), so a failing call doesn't loop.
        const std::string attemptKey = extId + "#" + std::to_string(e->oid);
        if (allowAuto && isAutoApprovedExtension(extId) && !m_userDisabledExtensions.contains(extId)) {
            if (needsAuth && !m_autoAuthAttempted.contains(attemptKey)) {
                m_autoAuthAttempted.insert(attemptKey);
                const Call c = calls::extensionAuthorize();
                const auto self = m_life.guard();
                const std::string label = name.empty() ? extId : name;
                m_session->call(e->oid, c.service, c.method, c.types, c.args, [this, self, label](const CallResult &r) {
                    if (!self)
                        return;
                    if (r.success)
                        m_roon.notify(std::format("Auto-approved {}.", label));
                    else
                        loom::base::logWarning("loomd: auto-approve {} failed: {}", label, r.status);
                    publishExtensions();
                }, 10000);
            } else if (!needsAuth && needsPairing && !m_autoPairAttempted.contains(attemptKey)) {
                m_autoPairAttempted.insert(attemptKey);
                const Call c = calls::extensionPair();
                const auto self = m_life.guard();
                const std::string label = name.empty() ? extId : name;
                m_session->call(e->oid, c.service, c.method, c.types, c.args, [this, self, label](const CallResult &r) {
                    if (!self)
                        return;
                    if (!r.success)
                        loom::base::logWarning("loomd: auto-pair {} failed: {}", label, r.status);
                    publishExtensions();
                }, 10000);
            }
        }
    }
    Json auths = Json::array();
    for (const RoonObject *a : g.resolveItems(api ? g.object(api->ref("Authorizations")) : nullptr)) {
        const std::string extId = a->str("ExtensionId");
        const std::string name = a->str("DisplayName");
        if (extId.empty() && name.empty())
            continue;
        auths.push_back(Json::object({
            {"oid", std::to_string(a->oid)},
            {"extensionId", extId},
            {"name", name.empty() ? extId : name},
            {"version", a->str("DisplayVersion")},
            {"publisher", a->str("Publisher")},
            {"lastIp", a->str("LastIPAddress")},
            {"connected", a->ref("Extension") != 0},
        }));
        addAuthorizationDetails(auths.back(), g, *a);   // ST-193: email, website, services, last seen
    }
    m_roon.setExtensions(exts);
    m_roon.setExtensionAuthorizations(auths);
}

} // namespace loom::daemon2
