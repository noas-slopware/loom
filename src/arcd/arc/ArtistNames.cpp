#include "ArtistNames.h"

#include "base/Strings.h"

#include <functional>

namespace arc {

using namespace loom::base;

namespace {

// Part of a word: letters and digits of any script, not punctuation, spaces or the joiners between names.
bool wordChar(char32_t c)
{
    if (c < 0x80)
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
    if (c < 0xC0 || c == 0xD7 || c == 0xF7 || (c >= 0x2000 && c <= 0x2BFF) || c == 0x30FB)
        return false;
    if (c >= 0x3000 && c <= 0x303F)
        return c >= 0x3005 && c <= 0x3007;
    if (c >= 0xFF00 && c <= 0xFF65)
        return (c >= 0xFF10 && c <= 0xFF19) || (c >= 0xFF21 && c <= 0xFF3A) || (c >= 0xFF41 && c <= 0xFF5A);
    return true;
}

char32_t charBefore(const std::string &s, size_t at)
{
    size_t i = at;
    while (i > 0 && (static_cast<unsigned char>(s[--i]) & 0xC0) == 0x80) {
    }
    return utf8Next(s, i);
}

bool wholeName(const std::string &s, size_t at, size_t len)
{
    const std::string name = s.substr(at, len);
    size_t first = 0, after = at + len;
    if (at > 0 && wordChar(charBefore(s, at)) && wordChar(utf8Next(name, first)))
        return false;
    return after >= s.size() || !wordChar(charBefore(name, name.size())) || !wordChar(utf8Next(s, after));
}

// "[[94:9:1014|Mina Alder]] feat. ...": calls `each` with every link's id and name, and puts its answer in the name's place.
std::string eachLink(const std::string &s, const std::function<std::string(const std::string &, const std::string &)> &each)
{
    std::string out;
    size_t at = 0;
    while (at < s.size()) {
        const size_t open = s.find("[[", at), bar = open == std::string::npos ? open : s.find('|', open);
        const size_t close = bar == std::string::npos ? bar : s.find("]]", bar);
        if (close == std::string::npos)
            break;
        const std::string id = s.substr(open + 2, bar - open - 2);
        out.append(s, at, bar + 1 - at);
        out += each(id, s.substr(bar + 1, close - bar - 1));
        out += "]]";
        at = close + 2;
    }
    return out.append(s, at, std::string::npos);
}

void walk(const Json &v, const std::function<void(const Json &)> &visit)
{
    if (v.is_object())
        visit(v);
    if (v.is_object() || v.is_array())
        for (const Json &x : v)
            walk(x, visit);
}

} // namespace

std::string ArtistNames::key(const std::vector<std::string> &languages) { return join(languages, ","); }

std::set<std::string> ArtistNames::unknown(const Json &value, const std::vector<std::string> &languages) const
{
    std::set<std::string> out;
    const auto it = m_known.find(key(languages));
    const auto want = [&](const std::string &id) {
        if (!id.empty() && (it == m_known.end() || !it->second.contains(id)))
            out.insert(id);
    };
    walk(value, [&](const Json &o) {
        if (const std::string line = jstr(o, "albumArtist"); !line.empty())
            for (const Json &a : jget(o, "mainArtists"))
                if (line.find(jstr(a, "name")) == std::string::npos)
                    want(jstr(a, "artistId"));
        eachLink(jstr(o, "albumArtistWithLinks"), [&](const std::string &id, const std::string &name) {
            want(id);
            return name;
        });
    });
    return out;
}

void ArtistNames::learn(const std::vector<std::string> &languages, const std::string &id, Names names)
{
    const std::string k = key(languages);
    if (!m_known.contains(k))
        m_known.clear();   // the languages changed: the names of the ones before are not asked for again
    m_known[k][id] = std::move(names);
}

void ArtistNames::apply(Json &value, const std::vector<std::string> &languages) const
{
    const auto it = m_known.find(key(languages));
    if (it == m_known.end())
        return;
    const auto &known = it->second;
    if (value.is_object()) {
        if (const std::string line = jstr(value, "albumArtist"); !line.empty()) {
            std::vector<Names> artists;
            for (const Json &a : jget(value, "mainArtists"))
                if (const auto n = known.find(jstr(a, "artistId")); n != known.end())
                    artists.push_back(n->second);
            if (!artists.empty())
                value["albumArtist"] = rename(line, artists);
        }
        if (const std::string line = jstr(value, "albumArtistWithLinks"); !line.empty())
            value["albumArtistWithLinks"] = eachLink(line, [&](const std::string &id, const std::string &name) {
                const auto n = known.find(id);
                return n != known.end() && n->second.others.contains(name) && !n->second.name.empty() ? n->second.name : name;
            });
    }
    if (value.is_object() || value.is_array())
        for (Json &x : value)
            apply(x, languages);
}

std::string ArtistNames::rename(const std::string &line, const std::vector<Names> &artists)
{
    std::map<std::string, std::string> to;
    std::set<std::string> unclear;
    for (const Names &a : artists) {
        if (a.name.empty() || line.find(a.name) != std::string::npos)
            continue;
        for (const std::string &o : a.others)
            if (!o.empty() && o != a.name)
                if (const auto [at, fresh] = to.emplace(o, a.name); !fresh && at->second != a.name)
                    unclear.insert(o);   // two artists by that name: which one the line means is a guess
    }
    for (const std::string &o : unclear)
        to.erase(o);
    if (to.empty())
        return line;
    std::string out;
    for (size_t at = 0; at < line.size();) {
        const std::pair<const std::string, std::string> *best = nullptr;
        for (const auto &p : to)
            if ((!best || p.first.size() > best->first.size()) && line.compare(at, p.first.size(), p.first) == 0
                && wholeName(line, at, p.first.size()))
                best = &p;
        if (best) {
            out += best->second;
            at += best->first.size();
        } else {
            out += line[at++];
        }
    }
    return out;
}

} // namespace arc
