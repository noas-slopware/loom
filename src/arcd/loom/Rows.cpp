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

} // namespace arc::loomapi
