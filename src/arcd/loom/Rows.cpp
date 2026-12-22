#include "Rows.h"

#include "base/Strings.h"

#include <algorithm>
#include <format>

namespace arc::loomapi {

using namespace loom::base;

namespace {
// base64url without padding: the URI is all the image server needs, so it keeps no table of keys.
const char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
const char kPrefix[] = "api:image/";

std::string encode(const std::string &in)
{
    std::string out;
    uint32_t acc = 0;
    int bits = 0;
    for (unsigned char c : in) {
        acc = acc << 8 | c;
        for (bits += 8; bits >= 6; bits -= 6)
            out += kAlphabet[acc >> (bits - 6) & 63];
    }
    if (bits)
        out += kAlphabet[acc << (6 - bits) & 63];
    return out;
}

std::string decode(const std::string &in)
{
    std::string out;
    uint32_t acc = 0;
    int bits = 0;
    for (char c : in) {
        const char *p = c ? std::char_traits<char>::find(kAlphabet, 64, c) : nullptr;
        if (!p)
            return {};
        acc = acc << 6 | uint32_t(p - kAlphabet);
        if ((bits += 6) >= 8)
            out += char(acc >> (bits -= 8) & 255);
    }
    return out;
}
} // namespace

std::string imageKey(const Json &v)
{
    const std::string uri = v.is_string() ? v.get<std::string>() : std::string();
    if (uri.starts_with(kPrefix))
        return encode(uri.substr(sizeof kPrefix - 1));
    // The same with the Core's address filled in. That address changes between home and away, the key must not.
    if (const size_t at = uri.find("/image/"); at != std::string::npos && uri.find("__ROON_IMAGE_SIZE") != std::string::npos)
        return encode(uri.substr(at + 7));
    return uri.starts_with("https://") ? uri : std::string();
}

std::string imageUriOf(const std::string &key)
{
    const std::string rest = decode(key);
    const bool plain = !rest.empty() && std::all_of(rest.begin(), rest.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_' || c == '-' || c == '.' || c == '?' || c == '=' || c == '&';
    });
    return plain && rest.find("..") == std::string::npos ? kPrefix + rest : std::string();
}

Json person(const Json &a)
{
    const std::string id = jbool(a, "isNameOnly") ? std::string() : jstr(a, "artistId");
    return {{"key", id}, {"oid", id}, {"name", jstr(a, "name")}};
}

Json creditsOf(const Json &track)
{
    Json composed = Json::array(), performed = Json::array(), lyrics = Json::array(), arranged = Json::array(), main = Json::array();
    for (const Json &c : jget(track, "credits")) {
        const Json p = person(jget(c, "artist"));
        if (jstr(p, "name").empty())
            continue;
        const std::string role = toLowerAscii(jstr(c, "role")), type = jstr(c, "type");
        const auto add = [&p](Json &to) {
            if (std::find(to.begin(), to.end(), p) == to.end())
                to.push_back(p);
        };
        if (role.find("lyric") != std::string::npos)
            add(lyrics);
        else if (role.find("arrang") != std::string::npos)
            add(arranged);
        else if (type == "Composer")
            add(composed);
        else if (type == "MainPerformer" || type == "Ensemble")
            add(performed);
        if (type == "MainPerformer")
            add(main);
    }
    return {{"composedBy", composed}, {"performedBy", performed}, {"lyricsBy", lyrics}, {"arrangedBy", arranged}, {"mainPerformers", main}};
}

std::string formatText(const std::string &format, int sampleRate, int bits, int channels)
{
    std::string out = toUpperAscii(format);
    if (sampleRate > 0)
        out += std::format(" {}kHz", formatDoubleG(sampleRate / 1000.0, 5));
    if (bits > 0)
        out += std::format(" {}bit", bits);
    if (channels > 0)
        out += std::format(" {}ch", channels);
    return trimmed(out);
}

int yearOf(const Json &date)
{
    const std::string d = jstr(date);
    if (d.size() < 4 || !std::all_of(d.begin(), d.begin() + 4, [](char c) { return c >= '0' && c <= '9'; }))
        return 0;
    return std::stoi(d.substr(0, 4));
}

namespace {
std::string yearText(int y) { return y > 0 ? std::to_string(y) : std::string(); }

std::string clockText(int s)
{
    return s <= 0 ? std::string() : s >= 3600 ? std::format("{}:{:02}:{:02}", s / 3600, s / 60 % 60, s % 60) : std::format("{}:{:02}", s / 60, s % 60);
}

std::string names(const Json &people, const char *between = ", ")
{
    std::string out;
    for (const Json &p : people)
        if (const std::string n = jstr(p, "name"); !n.empty())
            out += (out.empty() ? "" : between) + n;
    return out;
}

// Where an object streams from, and what loomd's rows say about it.
void addSource(Json &row, const Json &o)
{
    const std::string from = toLowerAscii(jstrOr(o, "contentSource", jstr(o, "source")));
    row["isTidal"] = from == "tidal";
    row["isQobuz"] = from == "qobuz";
    row["isKkbox"] = from == "kkbox";
    row["service"] = from == "local" ? std::string() : from;
    row["inLibrary"] = jstr(o, "source") == "Local";
    row["isLive"] = jbool(o, "isLive");
    row["isBootleg"] = jbool(o, "isBootleg");
    row["isPick"] = jbool(o, "isPick");
    row["explicit"] = jbool(o, "containsExplicitContent");
}
} // namespace

Json albumRow(const Json &a, const Json &prefs)
{
    const std::string id = jstr(a, "albumId");
    const Json &f = jget(a, "albumFormat");
    const std::string codec = toUpperAscii(jstr(f, "format"));
    const int rate = jint(f, "sampleRate"), bits = jint(f, "bitsPerSample"), mqa = jint(f, "mqaOriginalSampleRate"), channels = jint(f, "channels");
    const bool mixed = jbool(f, "isMixed");
    const std::string full = mixed ? "Mixed Formats" : formatText(mqa ? "MQA" : codec, mqa ? mqa : rate, bits, channels > 2 ? channels : 0);
    std::string shown;
    if (jboolOr(prefs, "albumFormat", true))
        shown = !mixed && rate > 0 && bits > 0 ? std::format("{} {}/{}", mqa ? "MQA" : codec, (mqa ? mqa : rate) / 1000, bits) : full;
    if (const double lr = jdouble(a, "loudnessRange"); jboolOr(prefs, "albumLoudness", true) && lr > 0)
        shown += (shown.empty() ? "" : " | ") + std::format("∫\u2009{}", int(lr + 0.5));
    Json row = {{"key", id}, {"oid", id}, {"title", jget(a, "title")}, {"artist", jget(a, "albumArtist")}, {"format", shown}, {"formatName", full},
                {"formatString", full}, {"compilation", jbool(a, "isCompilation")}, {"image", imageKey(jget(a, "imageUri"))},
                {"version", jstr(a, "version")}, {"rating", -1}, {"ratingMine", false}, {"isMqa", mqa > 0 && !mixed},
                {"isShow", jstr(a, "albumType") == "Show" || jget(a, "showData").is_object()}};
    const int year = yearOf(jget(a, "originalReleaseDate"));
    row["date"] = yearText(year ? year : yearOf(jget(a, "releaseDate")));
    addSource(row, a);
    return row;
}

Json artistRow(const Json &a)
{
    const std::string id = jstr(a, "artistId"), avatar = imageKey(jget(a, "avatarUri"));
    return {{"key", id}, {"oid", id}, {"name", jget(a, "name")}, {"image", avatar.empty() ? imageKey(jget(a, "photoUri")) : avatar}};
}

Json trackRow(const Json &t)
{
    const std::string id = jstr(t, "trackId");
    const Json &album = jget(t, "album");
    const Json credits = creditsOf(t);
    const std::string albumArtist = jstr(album, "albumArtist"), main = names(jget(credits, "mainPerformers"));
    const int length = jint(t, "lengthSeconds"), number = jint(t, "trackNumber");
    const int year = yearOf(jget(album, "originalReleaseDate"));
    Json artists = Json::array(), composers = Json::array();
    std::string artistKey;
    for (const Json &a : jget(album, "mainArtists")) {
        artists.push_back(person(a));
        if (artistKey.empty())
            artistKey = jstr(artists.back(), "key");
    }
    for (const Json &c : jget(jget(t, "composition"), "composers"))
        composers.push_back(person(c));
    std::string image = imageKey(jget(album, "imageUri"));
    if (image.empty())
        image = imageKey(jget(t, "discImageUri"));
    Json row = {{"key", id}, {"trackKey", id}, {"oid", id}, {"kind", "track"}, {"title", jget(t, "title")}, {"subtitle", albumArtist.empty() ? main : albumArtist},
                {"artist", main.empty() ? albumArtist : main}, {"detail", jstr(album, "title")}, {"length", length}, {"image", image},
                {"trailing", clockText(length)}, {"albumKey", jstr(album, "albumId")}, {"albumTitle", jstr(album, "title")},
                {"number", number > 0 ? std::to_string(number) : std::string()}, {"date", yearText(year ? year : yearOf(jget(album, "releaseDate")))},
                {"artists", artists}, {"artistKey", artistKey}, {"composer", names(composers)}, {"composers", composers},
                {"available", jboolOr(t, "isAvailableForPlayback", true)}, {"corrupt", false}, {"hasLyrics", jbool(t, "hasLyrics")},
                {"hasLrc", jbool(t, "hasLRC")}};
    addSource(row, t);
    return row;
}

Json workRow(const Json &w)
{
    const std::string id = jstr(w, "compositionId");
    const int performances = jint(w, "performanceCount"), from = yearOf(jget(w, "compositionStartDate")), to = yearOf(jget(w, "compositionEndDate"));
    Json composers = Json::array();
    for (const Json &c : jget(w, "composers"))
        composers.push_back(person(c));
    return {{"key", id}, {"oid", id}, {"kind", "work"}, {"title", jget(w, "title")}, {"subtitle", names(composers)}, {"composers", composers}, {"detail", ""},
            {"image", imageKey(jget(w, "imageUri"))}, {"trailing", performances == 1 ? std::string("1 performance") : performances > 1 ? std::format("{} performances", performances) : std::string()},
            {"period", ""}, {"form", ""}, {"instrumentation", jstr(w, "instrumentation")},
            {"date", from && to && from != to ? std::format("{} - {}", from, to) : yearText(from ? from : to)}};
}

} // namespace arc::loomapi
