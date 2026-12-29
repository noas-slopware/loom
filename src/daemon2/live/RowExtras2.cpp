#include "RowExtras2.h"

#include "LiveNpEssentials2.h"
#include "LiveRows2.h"

#include "roon2/intern/ProfileData.h"

#include "base/System.h"

#include <charconv>
#include <cmath>
#include <ctime>
#include <format>
#include <iterator>
#include <vector>

namespace loom::daemon2::live {

using loom::intern2::profileFlag;

bool g_librarySupportsListenLater = true;
bool g_librarySupportsGlobalBans = true;

void refreshLibraryFlags(const ObjectGraph &g, uint64_t libraryOid)
{
    const RoonObject *lib = g.object(libraryOid);
    // A flag the Core hasn't sent reads as supported, as svcFlag (LiveSelection2.cpp) has it.
    auto flag = [lib](const char *f) {
        const Value v = lib ? lib->field(f) : Value();
        return !v.isValid() || v.toBool();
    };
    g_librarySupportsListenLater = flag("SupportsListenLater");
    g_librarySupportsGlobalBans = flag("SupportsGlobalBans");
}

void addAlbumBadges(Json &row, const ObjectGraph &g, const RoonObject &a, const Bytes &profileId)
{
    // AlbumLite.ContentSource (MediaSource flags: Local 1, Tidal 0x80, Qobuz 0x100, KKBox 0x800, Nugs 0x1000).
    const int64_t source = (a.fields.contains("ContentSource") ? a.field("ContentSource") : a.field("Source")).toLongLong();
    row["favorite"] = profileFlag(a.field("IsFavorite"), profileId);
    row["banned"] = g_librarySupportsGlobalBans && profileFlag(a.field("IsBanned"), profileId);
    row["listenLater"] = g_librarySupportsListenLater && profileFlag(a.field("IsListenLater"), profileId);
    row["isTidal"] = (source & 0x80) != 0;
    row["isQobuz"] = (source & 0x100) != 0;
    row["isKkbox"] = (source & 0x800) != 0;
    // is_show: Type == AlbumType.Show (7) or a ShowPerformanceDate; the nugs badge reads it.
    row["isShow"] = a.field("Type").toInt() == 7 || a.field("ShowPerformanceDate").isValid();
    // compact_format (AlbumFormatText.Compact) starts with "MQA" exactly when the format has an MQASampleRate and isn't
    // "Mixed Formats" (mixed and not streaming).
    const RoonObject *fmt = g.object(a.ref("AlbumFormat"));
    row["isMqa"] = fmt && fmt->field("MQASampleRate").isValid()
                && !(fmt->field("IsMixed").toBool() && !fmt->field("IsStreaming").toBool());
    row["isLive"] = a.field("IsLive").toBool();
    row["isBootleg"] = a.field("IsBootleg").toBool();
    row["explicit"] = a.field("ContainsExplicitContent").toBool();
    // The "in library" badge (componentlibrary.broo:24389): source Local, or a LibraryAlbumId.
    row["inLibrary"] = (source & 0x01) != 0 || a.field("LibraryAlbumId").toULongLong() != 0;
    row["version"] = a.str("Version");
}

std::string endpointTypeName(const Value &v)
{
    if (v.isString())
        return v.toString();
    if (!v.isValid())
        return {};
    // Roon.Broker.Api.EndpointType: Local 0, Meridian 1, AirPlay 2, Sonavox 6, Raat 7, Squeezebox 8, HQPlayer 9, Sonos 10,
    // Devialet 11, Kef 12, Linn 13, Cast 14.
    static const char *names[] = {"Local", "Meridian", "AirPlay", "", "", "", "Sonavox", "Raat",
                                  "Squeezebox", "HQPlayer", "Sonos", "Devialet", "Kef", "Linn", "Cast"};
    const int i = v.toInt();
    return i >= 0 && i < int(std::size(names)) && *names[i] ? std::string(names[i]) : std::to_string(i);
}

std::unordered_map<uint64_t, const RoonObject *> audioDevicesOf(const ObjectGraph &g)
{
    // property_get_audio_device: Meridian, Devialet, AirPlay, SongcastDirect, Cast, Sonos, ... devices of the Transport,
    // the first whose Endpoint is this one.
    static const char *types[] = {"MeridianAudioDevice", "DevialetAudioDevice", "AirPlayAudioDevice", "SongcastDirectAudioDevice",
                                  "CastAudioDevice", "SonosAudioDevice", "KefAudioDevice", "RaatAudioDevice",
                                  "SqueezeboxAudioDevice", "HQPlayerAudioDevice", "SonavoxAudioDevice", "RaatServerAudioDevice"};
    std::unordered_map<uint64_t, const RoonObject *> out;
    for (const char *t : types)
        for (const RoonObject *d : g.byType(t))
            if (const uint64_t ep = d->ref("Endpoint"))
                out.emplace(ep, d);
    return out;
}

std::string museEndpointDevice(const std::string &type, const RoonObject *d)
{
    // settings_dsp.broo:4277-4287, the picker's second line. `endpoint.local_device` is no property of Roon's Endpoint
    // exposure, so a Local endpoint's line is empty; "Remote" and "Roon" aren't EndpointType values (no such endpoint).
    if (type == "Local" || type == "Roon")
        return {};
    if (type == "HQPlayer")
        return "HQPlayer";
    if (!d)
        return {};   // audio_device is null while the endpoint is unavailable
    if (type == "Squeezebox")
        return d->str("Model");
    if (type == "Meridian")
        return d->str("Model") + "#" + d->str("Serial");
    if (type == "Remote" || type == "Sonavox" || type == "Raat" || type == "AirPlay" || type == "Devialet")
        return d->str("Name");
    return d->str("Name") + " (" + d->str("IPAddress") + ")";
}

Json deleteViewItem(const ObjectGraph &g, const RoonObject *track, const RoonObject *album)
{
    Json row = Json::object();
    auto names = [&g](const std::vector<uint64_t> &oids) {
        std::string out;
        for (uint64_t o : oids)
            if (const RoonObject *p = g.object(o); p && !p->str("Name").empty())
                out += (out.empty() ? "" : "/") + performerName(*p);
        return out;
    };
    if (track) {
        // edit.broo:337-372: title + "(Track)", artist = track_performers_summary joined by "/", source by ContentSource.
        row["kind"] = "track";
        row["kindLabel"] = "(Track)";
        row["title"] = track->str("Title");
        row["artist"] = names(NpEssentialsImpl::trackPerformersSummary(g, *track, nullptr));
        const int64_t src = track->field("ContentSource").toLongLong();
        row["source"] = src == 1 ? "Local" : src == 0x80 ? "TIDAL" : src == 0x100 ? "Qobuz" : src == 0x800 ? "KKBOX" : "";
        row["trackOid"] = std::to_string(track->oid);
    } else if (album) {
        // edit.broo:380-412: title + "(Album)", artist = main_performers joined by "/", source by is_local / is_tidal / ...
        row["kind"] = "album";
        row["kindLabel"] = "(Album)";
        row["title"] = albumTitle(*album);
        std::vector<uint64_t> mains;
        for (const RoonObject *p : g.resolveItems(g.object(album->ref("MainPerformers"))))
            mains.push_back(p->oid);
        row["artist"] = names(mains);
        const int64_t src = (album->fields.contains("ContentSource") ? album->field("ContentSource") : album->field("Source")).toLongLong();
        row["source"] = (src & 0x01) ? "Local" : (src & 0x80) ? "TIDAL" : (src & 0x100) ? "Qobuz" : (src & 0x800) ? "KKBOX" : "";
    }
    if (album)
        row["albumOid"] = std::to_string(album->oid);
    return row;
}

void publishCallResult(Json &prop, const std::string &call, bool ok, const std::string &status, const std::string &text)
{
    static int64_t seq = 0;
    prop = Json::object({{"call", call}, {"seq", ++seq}, {"ok", ok}, {"status", status}, {"text", text}});
}

std::string storageLocationErrorText(const std::string &status)
{
    if (status == "InvalidPath")
        return "Invalid path specified";
    if (status == "NetworkError")
        return "Network error: Please check your connection";
    if (status == "NetworkTimeout")
        return "Network time out: Please check your connection";
    if (status == "AlreadyExists")
        return "This folder has already been added.";
    return "There was an Unexpected error: " + status;
}

std::string addShareErrorText(const std::string &status)
{
    if (status == "Unauthorized")
        return "Could not connect to share: Unauthorized";
    if (status == "AccessDenied")
        return "Could not connect to share: This account does not have access to it";
    if (status == "GuestBlocked")
        return "Could not connect to share: Windows does not allow guest access. Enter the user name and password of an account on the server";
    if (status == "NotFound")
        return "Invalid network path specified";
    if (status == "NotAvailable")
        return "Could not connect to share: Host not found";
    if (status == "NetworkError")
        return "Network error: Please check your connection";
    return "There was an Unexpected error: " + status;
}

namespace {
// Broo's number-to-text: .NET's shortest round-trip form ("12.3", "12", "0.30000000000000004").
std::string numberText(double v)
{
    char buf[64];
    const auto r = std::to_chars(buf, buf + sizeof buf, v);
    return std::string(buf, r.ptr);
}
} // namespace

void addAuthorizationDetails(Json &row, const ObjectGraph &g, const RoonObject &a)
{
    row["email"] = a.str("Email");
    row["website"] = a.str("Website");
    // RoonApiAuthorization.Services is a DataList<string> (no [Inline]: a list object); an inline blob is read too.
    Json services = Json::array();
    if (const RoonObject *list = g.object(a.ref("Services"))) {
        for (const Value &v : list->items)
            services.push_back(v.toString());
    } else if (a.field("Services").isValid() && !a.field("Services").isRef()) {
        for (const Value &v : g.decodeInlineList(a.field("Services").toByteArray(), loom::intern2::PropType::String))
            services.push_back(v.toString());
    }
    std::string joined;
    for (const Json &s : services)
        joined += (joined.empty() ? "" : ", ") + s.get<std::string>();
    row["services"] = services;
    row["servicesText"] = "Services authorized: " + joined;
    // LastConnected (DateTime, ToBinary form) -> format_last_seen(t, now): relative to the time of this publish.
    const Value last = a.field("LastConnected");
    int64_t ms = 0;
    if (last.isValid()) {
        const int64_t ticks = int64_t(last.toULongLong() & 0x3FFFFFFFFFFFFFFFull);
        constexpr int64_t epoch = 621355968000000000LL;
        ms = ticks > epoch ? (ticks - epoch) / 10000 : 0;
    }
    row["lastConnectedMs"] = ms;
    const std::string when = formatLastSeen(ms, loom::base::currentMSecsSinceEpoch());   // empty after half a year
    row["lastSeenText"] = (when.empty() ? "Last seen at " : "Last seen: " + when + " at ") + a.str("LastIPAddress");
}

std::string dotnetDateTimeText(const Value &binary)
{
    if (!binary.isValid())
        return {};
    const uint64_t b = binary.toULongLong();
    const int64_t ticks = int64_t(b & 0x3FFFFFFFFFFFFFFFull);
    constexpr int64_t epoch = 621355968000000000LL;
    if (ticks <= epoch)
        return {};
    const std::time_t t = std::time_t((ticks - epoch) / 10000000);
    std::tm tm{};
    if ((b >> 62) == 2)
        localtime_r(&t, &tm);   // DateTimeKind.Local: ToBinary stored it in UTC, FromBinary turns it back into local time
    else
        gmtime_r(&t, &tm);
    const int h12 = tm.tm_hour % 12 == 0 ? 12 : tm.tm_hour % 12;
    return std::format("{}/{}/{} {}:{:02}:{:02} {}", tm.tm_mon + 1, tm.tm_mday, tm.tm_year + 1900, h12, tm.tm_min, tm.tm_sec,
                       tm.tm_hour < 12 ? "AM" : "PM");
}

std::string formatFileSize(int64_t size)
{
    if (size < 1000)
        return std::to_string(size) + " bytes";
    if (size < 1000 * 1000)
        return numberText(std::ceil(double(size) / 1000)) + " KB";
    if (size < int64_t(1000) * 1000 * 1000)
        return numberText(0.1 * std::floor(double(size) / (1000.0 * 1000) * 10)) + " MB";
    return numberText(0.1 * std::floor(double(size) / (1000.0 * 1000 * 1000) * 10)) + " GB";
}

std::string formatBackgroundWorkHour(int hour)
{
    if (hour == 0)
        return "12 AM";
    if (hour < 12)
        return std::to_string(hour) + " AM";
    if (hour == 12)
        return "12 PM";
    return std::to_string(hour - 12) + " PM";
}

std::string formatLastSeen(int64_t whenMs, int64_t nowMs)
{
    const double s = double(nowMs - whenMs) / 1000.0;
    auto unit = [](int64_t n, const char *word) { return std::format("{} {}{} ago", n, word, n == 1 ? "" : "s"); };
    if (s < 5)
        return "Just now";
    if (s < 60)
        return unit(int64_t(std::floor(s)), "second");
    if (s < 60 * 60)
        return unit(int64_t(std::floor(s / 60)), "minute");
    if (s < 60 * 60 * 24)
        return unit(int64_t(std::floor(s / 3600)), "hour");
    if (s < 60 * 60 * 24 * 10)
        return unit(int64_t(std::floor(s / 86400)), "day");
    if (s < 60 * 60 * 24 * 180) {
        // Month names as the bytes have them ("Nov" without its space).
        static const char *months[] = {"Jan ", "Feb ", "Mar ", "Apr ", "May ", "Jun ", "Jul ", "Aug ", "Sep ", "Oct ", "Nov", "Dec "};
        const std::time_t t = std::time_t(whenMs / 1000);
        std::tm local{};
        localtime_r(&t, &local);
        return months[local.tm_mon] + std::to_string(local.tm_mday);
    }
    return {};   // format_last_seen returns undef past 180 days
}

std::string playlistFolderErrorText(const std::string &status)
{
    if (status == "InvalidName")
        return "Enter a valid name";
    if (status == "CantRenameThisFolder")
        return "This folder cannot be renamed";
    if (status == "CantCreateFolderHere")
        return "This folder does not support sub-folders";
    if (status == "FolderDepthLimitReached")
        return "Folder hierarchy is too deep.";
    return "There was an Unexpected error: " + status;
}

std::string exportItemsText(const std::string &kind, int count)
{
    std::string one = "item", many = "items";
    if (kind == "artist")
        one = "artist", many = "playlists";   // Roon's own plural here
    else if (kind == "album")
        one = "album", many = "albums";
    else if (kind == "track" || kind == "queue")
        one = "track", many = "tracks";
    else if (kind == "work")
        one = "composition", many = "compositions";
    else if (kind == "playlist")
        one = "playlist", many = "playlists";
    else if (kind == "composer")
        one = "composer", many = "composers";
    return count == 1 ? "1 " + one + " will be exported" : std::format("{} {} will be exported", count, many);
}

Json tagChips(const ObjectGraph &g, uint64_t list)
{
    Json out = Json::array();
    for (const RoonObject *tg : g.resolveItems(g.object(list)))
        if (!tg->str("Name").empty())
            out.push_back(Json{{"key", loom::base::toHex(tg->field("TagId").toByteArray())}, {"oid", std::to_string(tg->oid)},
                               {"name", tg->str("Name")}});
    return out;
}

int64_t nullDateDaysAgo(const Value &nullDate)
{
    const Ymd d = ymdOf(nullDate);
    if (d.y <= 0)
        return -1;
    const loom::base::Date date{d.y, d.m > 0 ? d.m : 1, d.d > 0 ? d.d : 1};
    if (!date.isValid())
        return -1;
    return loom::base::Date::currentDate().toJulianDay() - date.toJulianDay();
}

int performerAge(const RoonObject &p)
{
    if (p.field("Type").toInt() != 1)   // PerformerType.Individual
        return -1;
    const int64_t born = nullDateDaysAgo(p.field("BirthDate"));
    if (born < 0)
        return -1;
    const int64_t died = nullDateDaysAgo(p.field("DeathDate"));
    return int(std::floor(double(born - (died >= 0 ? died : 0)) / 365.25));
}

} // namespace loom::daemon2::live
