#include "YearOnRecord2.h"

#include "base/Locale.h"
#include "base/Strings.h"
#include "base/Unicode.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <map>
#include <numeric>
#include <optional>
#include <set>

namespace loom::daemon2::yor {

using loom::base::jbool;
using loom::base::jdouble;
using loom::base::jget;
using loom::base::jint;
using loom::base::jint64;
using loom::base::Json;
using loom::base::jstr;

namespace {

// ---- small helpers -------------------------------------------------------------------------------------------------------------

std::string num(int64_t v)
{
    std::string s = std::to_string(v < 0 ? -v : v);
    for (int i = int(s.size()) - 3; i > 0; i -= 3)
        s.insert(size_t(i), ",");
    return v < 0 ? "-" + s : s;
}

std::string plural(int64_t n, const std::string &word) { return n == 1 ? word : word + "s"; }
std::string counted(int64_t n, const std::string &word) { return num(n) + " " + plural(n, word); }

const char *const kSmall[] = {"no", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten",
                              "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};

// 0 to `max` as a word, larger ones as digits.
std::string word(int64_t n, int64_t max = 20)
{
    if (n < 0 || n > max)
        return num(n);
    if (n < 20)
        return kSmall[n];
    static const char *const tens[] = {"", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};
    return n >= 100 ? num(n) : std::string(tens[n / 10]) + (n % 10 ? std::string("-") + kSmall[n % 10] : std::string());
}

std::string capital(std::string s)
{
    if (!s.empty())
        s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

std::string text(const Json &o, std::string_view key) { return loom::base::trimmed(jstr(o, key)); }
bool isNumber(const Json &o, std::string_view key) { return jget(o, key).is_number(); }

// "48h 07m", "31m"
std::string duration(double seconds)
{
    const int64_t m = std::llround(seconds / 60);
    return m >= 60 ? std::format("{}h {:02}m", num(m / 60), m % 60) : std::format("{}m", m);
}

struct Day {
    int y = 0, m = 0, d = 0;
};

std::optional<Day> day(const std::string &s)
{
    if (s.size() < 7 || s[4] != '-')
        return {};
    Day r;
    r.y = loom::base::parseInt32(s.substr(0, 4)).value_or(0);
    r.m = loom::base::parseInt32(s.substr(5, 2)).value_or(0);
    r.d = s.size() == 10 && s[7] == '-' ? loom::base::parseInt32(s.substr(8, 2)).value_or(0) : s.size() == 7 ? 1 : 0;
    const std::chrono::year_month_day ymd{std::chrono::year(r.y), std::chrono::month(unsigned(r.m)), std::chrono::day(unsigned(r.d))};
    return r.y > 0 && ymd.ok() ? std::optional(r) : std::nullopt;
}

std::string monthName(int m) { return m >= 1 && m <= 12 ? loom::base::englishMonthName(m) : std::string(); }
std::string longDay(const Day &d) { return std::format("{} {}", monthName(d.m), d.d); }

int dayOfYear(const Day &d)
{
    using namespace std::chrono;
    return int((sys_days(std::chrono::year(d.y) / d.m / d.d) - sys_days(std::chrono::year(d.y) / 1 / 1)).count());
}

// ---- rich text: [{t, s?}] --------------------------------------------------------------------------------------------------------

struct Rich {
    Json runs = Json::array();
    Rich &add(const std::string &t, const char *style = nullptr)
    {
        if (t.empty())
            return *this;
        if (!style && !runs.empty() && !runs.back().contains("s")) {
            runs.back()["t"] = jstr(runs.back(), "t") + t;
            return *this;
        }
        Json r{{"t", t}};
        if (style)
            r["s"] = style;
        runs.push_back(std::move(r));
        return *this;
    }
    Rich &n(int64_t v) { return add(num(v), "num"); }
    Rich &title(const std::string &t) { return add(t, "title"); }
    Rich &em(const std::string &t) { return add(t, "em"); }
    Rich &append(const Rich &o)
    {
        for (const Json &r : o.runs)
            r.contains("s") ? add(jstr(r, "t"), jstr(r, "s") == "num" ? "num" : jstr(r, "s") == "title" ? "title" : "em") : add(jstr(r, "t"));
        return *this;
    }
};

// "A", "A and B", "A, B, and C"
void names(Rich &r, const std::vector<std::string> &list, const char *style = "em")
{
    for (size_t i = 0; i < list.size(); ++i) {
        if (i)
            r.add(list.size() > 2 ? (i + 1 == list.size() ? ", and " : ", ") : " and ");
        r.add(list[i], style);
    }
}

// ---- pictures and records --------------------------------------------------------------------------------------------------------

// imageKey is the listener's own picture (an image key like every other in Loom); else the public picture's URL.
std::string picture(const Json &o, const char *urlField)
{
    const std::string key = jstr(o, "imageKey");
    return !key.empty() ? key : jstr(o, urlField);
}

Json album(const Json &a)
{
    return Json{{"title", text(a, "title")}, {"artist", text(a, "performedBy")}, {"image", picture(a, "coverUrl")}};
}

Json page(const char *kind, const std::string &eyebrow, const std::string &fact = {})
{
    return Json{{"kind", kind}, {"eyebrow", eyebrow}, {"fact", fact}};
}

const Json &list(const Json &o, std::string_view key)
{
    static const Json none = Json::array();
    const Json &v = jget(o, key);
    return v.is_array() ? v : none;
}

using Page = std::optional<Json>;

// ---- 1 opening ------------------------------------------------------------------------------------------------------------------

Page opening(const Json &s, int year)
{
    Json p = page("opening", "Year On Record");
    p["headline"] = std::format("Your Year On Record {}", year);
    Json lines = Json::array({"The records."});
    if (jbool(s, "discoveries"))
        lines.push_back("The discoveries.");
    lines.push_back("The moments in between.");
    p["lines"] = lines;
    const Json &first = jget(s, "firstPlay");
    Rich began;
    if (const auto d = day(jstr(first, "date")); d && !text(first, "title").empty()) {
        began.add("It began on " + longDay(*d) + " with ").title(text(first, "title")).add(".");
        p["fact"] = "It began with " + text(first, "title");
    }
    p["began"] = began.runs;
    Json albums = Json::array();
    for (const Json &a : list(s, "collage"))
        if (!picture(a, "coverUrl").empty())
            albums.push_back(album(a));
    p["albums"] = albums;
    return p;
}

// ---- 2 time well spent ----------------------------------------------------------------------------------------------------------

Page timeWellSpent(const Json &s, int)
{
    const Json &days = list(s, "daysWithMusic");
    const Json &parts = list(s, "partSeconds");
    const auto from = day(jstr(s, "firstDay")), through = day(jstr(s, "throughDate"));
    if (days.empty() || parts.size() != 4 || !from || !through || !isNumber(s, "minutes"))
        return {};
    const int64_t minutes = jint64(s, "minutes");
    Json p = page("timeWellSpent", "Time well spent", counted(minutes, "minute"));
    static const char *const when[] = {"in the morning", "in the afternoon", "in the evening", "after dark"};
    double total = 0, top = -1;
    int best = 0;
    for (int i = 0; i < 4; ++i) {
        const double v = jdouble(parts[size_t(i)]);
        total += v;
        if (v > top)
            top = v, best = i;
    }
    p["headline"] = std::string(top * 2 > total ? "Mostly " : "Most often ") + when[best];
    p["minutes"] = minutes;
    p["minutesText"] = num(minutes);
    p["unit"] = plural(minutes, "minute") + " of music.";
    std::string comparison;
    if (minutes >= 60) {
        const int64_t per = minutes >= 2880 ? 1440 : 60;
        const char *unit = minutes >= 2880 ? "day" : "hour";
        const int64_t n = minutes / per, rest = minutes - n * per;
        comparison = rest * 10 >= per * 6 ? std::format("nearly {} {}", word(n + 1), plural(n + 1, unit))
                                          : std::format("{}{} {}", rest > 0 ? "more than " : "", word(n), plural(n, unit));
        comparison = "That’s " + comparison + ", back to back.";
    }
    p["comparison"] = comparison;
    const Json &note = jget(s, "note");
    const std::string kind = jstr(note, "kind");
    const int64_t n = jint64(note, "days");
    p["streak"] = kind == "every"            ? std::string("Not a single week without music.")
                : kind == "run" && n >= 2    ? counted(n, "day") + " in a row with music."
                : kind == "top" && n >= 1    ? std::format("{} {} of music in {}.", capital(word(n)), plural(n, "day"),
                                                           jbool(note, "firstWeek") ? "your very first week" : "your fullest week")
                                             : std::string();
    p["days"] = counted(jint64(s, "listeningDays"), "day") + " with music, "
              + (dayOfYear(*from) > 31 ? longDay(*from) + " through " : std::string("through ")) + longDay(*through);
    Json played = Json::array();
    for (const Json &d : days)
        if (day(jstr(d)))
            played.push_back(jstr(d));
    p["calendar"] = Json{{"from", jstr(s, "firstDay")}, {"through", jstr(s, "throughDate")}, {"played", played}};
    return p;
}

// ---- 3 top artist ---------------------------------------------------------------------------------------------------------------

Page topArtist(const Json &s, int)
{
    const std::string name = text(s, "name");
    if (name.empty() || !isNumber(s, "seconds"))
        return {};
    Json p = page("topArtist", "Top artist", name);
    p["name"] = name;
    p["image"] = picture(s, "imageUrl");
    p["time"] = duration(jdouble(s, "seconds"));
    const double share = jdouble(s, "share");
    p["share"] = share < 0.02 ? std::string("this year, more than any other artist.")
                              : std::format("of listening this year, about {}% of everything you played.", std::llround(share * 100));
    const Json &all = list(s, "discographyAlbums");
    const bool known = isNumber(s, "discography") && isNumber(s, "discographyPlayed");
    const int64_t total = jint64(s, "discography"), heard = jint64(s, "discographyPlayed"), albums = jint64(s, "albums");
    const Json first = all.empty() ? Json::object() : all[0];
    Rich line;
    if (!known) {
        if (all.empty() && albums > 0)
            line.add("You played ").n(albums).add(" " + plural(albums, "album") + ".");
    } else if (total == 1) {
        if (const int64_t d = jint64(first, "daysPlayed"); d > 0) {
            line.add("Just one album so far, ");
            if (!text(first, "title").empty())
                line.title(text(first, "title")).add(", ");
            line.add("and you played it on ").n(d).add(std::string(d > 1 ? " different " : " ") + plural(d, "day") + ".");
        }
    } else if (total >= 3 && heard == 1) {
        line.add("All of it on one album");
        if (jbool(first, "played") && !text(first, "title").empty())
            line.add(", ").title(text(first, "title"));
        line.add(", with ").n(total - 1).add(" more in the discography.");
    } else if (total >= 3 && heard == total) {
        line.add("You played all ").add(word(total), "num").add(" albums in the discography.");
    } else if (total >= 3) {
        line.add("You played ").n(heard).add(" of the ").n(total).add(" albums in the discography.");
    }
    p["discography"] = line.runs;
    const int64_t also = jint64(s, "alsoCreditedOn");
    p["also"] = also > 0 ? std::format("Also credited on {} more {} you played.", num(also), plural(also, "album")) : std::string();
    constexpr size_t kTiles = 20;
    Json tiles = Json::array(), moreImages = Json::array();
    const size_t room = known && total > int64_t(kTiles) ? kTiles - 1 : kTiles;
    for (const Json &a : all) {
        const bool played = jbool(a, "played");
        if (!known && !played)
            continue;
        if (tiles.size() < room) {
            Json t = album(a);
            t["played"] = played;
            tiles.push_back(std::move(t));
        } else if (known && moreImages.size() < 4 && !picture(a, "coverUrl").empty()) {
            moreImages.push_back(picture(a, "coverUrl"));
        }
    }
    const int64_t more = known ? std::max<int64_t>(0, total - int64_t(tiles.size())) : 0;
    p["albums"] = tiles;
    p["more"] = more;
    p["moreImages"] = more ? moreImages : Json::array();
    return p;
}

// ---- 4 release years ------------------------------------------------------------------------------------------------------------

std::string decade(int d)
{
    static const std::map<int, std::string> names{{1920, "twenties"}, {1930, "thirties"}, {1940, "forties"}, {1950, "fifties"},
                                                  {1960, "sixties"}, {1970, "seventies"}, {1980, "eighties"}, {1990, "nineties"}};
    const auto it = names.find(d);
    return it != names.end() ? it->second : std::to_string(d) + "s";
}

// "late-1980s" -> "the late eighties"
std::string era(const std::string &key)
{
    std::string part, rest = key;
    if (const size_t dash = key.find('-'); dash != std::string::npos)
        part = key.substr(0, dash), rest = key.substr(dash + 1);
    if (rest.size() != 5 || rest.back() != 's' || (!part.empty() && part != "early" && part != "mid" && part != "late"))
        return {};
    const int d = loom::base::parseInt32(rest.substr(0, 4)).value_or(0);
    if (d % 10 || d < 1900 || d > 2010)
        return {};
    return "the " + (part.empty() ? std::string() : part == "mid" ? std::string("mid-") : part + " ") + decade(d);
}

Page soundedLike(const Json &s, int year)
{
    const std::string form = jstr(s, "eraForm"), e = era(jstr(s, "eraKey"));
    if (form != "everyDecade" && (form != "era" || e.empty()))
        return {};
    Json p = page("soundedLike", "Release years", form == "everyDecade" ? std::string("Every decade") : capital(e));
    Rich head;
    head.add("Your ").add(std::to_string(year), "num").add(form == "everyDecade" ? " had room for " : " sounded like ")
        .em(form == "everyDecade" ? std::string("every decade") : e);
    p["headline"] = head.runs;
    const std::string support = jstr(s, "support");
    const int64_t dated = jint64(s, "albumsDated");
    p["line"] = form == "everyDecade"  ? "From the " + decade(jint(s, "oldestDecade")) + " to now, every decade got a turn."
              : support == "allYear"   ? std::string("In heavy rotation all year.")
              : support == "thisYear"  ? std::string("In heavy rotation this year.")
              : isNumber(s, "albumsInEra") && dated > 0
                  ? std::format("About {}% of the albums you played came out then.", std::llround(100.0 * jdouble(s, "albumsInEra") / double(dated)))
                  : std::string();
    Json albums = Json::array();
    for (const Json &a : list(s, "figure"))
        albums.push_back(album(a));
    p["albums"] = albums;
    return p;
}

// ---- 5 composer -----------------------------------------------------------------------------------------------------------------

Page yourComposer(const Json &s, int)
{
    const std::string name = text(s, "name");
    const Json &performers = list(s, "performers");
    const double seconds = jdouble(s, "seconds");
    if (name.empty() || performers.empty() || seconds <= 0)
        return {};
    Json p = page("yourComposer", "Composer", name);
    p["name"] = name;
    p["image"] = picture(s, "imageUrl");
    const int64_t minutes = std::llround(seconds / 60), hours = std::llround(double(minutes) / 60), albums = jint64(s, "albums"),
                  count = jint64(s, "performerCount");
    Rich line;
    line.add(minutes < 60 ? counted(std::max<int64_t>(1, minutes), "minute") : counted(hours, "hour")).add(" this year, ");
    if (const std::string work = text(s, "work"); !work.empty())
        line.add("all of it ").title(work).add(std::format(", across {} {}.", word(albums, 12), plural(albums, "recording")));
    else
        line.add(std::format("across {} {} by {} {}.", word(albums, 12), plural(albums, "album"), word(count, 12), plural(count, "performer")));
    p["line"] = line.runs;
    Rich hook;
    const std::string shortName = text(s, "shortName");
    hook.add("When it came to " + (shortName.empty() ? name : shortName) + ", you kept going back to ").em(text(performers[0], "name")).add(".");
    p["hook"] = hook.runs;
    Json rows = Json::array();
    for (const Json &x : performers) {
        Json covers = Json::array();
        for (const Json &a : list(x, "albums")) {
            Json c = album(a);
            c["work"] = text(a, "work");
            covers.push_back(std::move(c));
        }
        rows.push_back(Json{{"name", text(x, "name")}, {"time", duration(jdouble(x, "seconds"))}, {"albums", covers}});
    }
    p["performers"] = rows;
    Json others = Json::object();
    if (const Json &o = jget(s, "others"); o.is_object()) {
        const int64_t n = jint64(o, "performers"), a = jint64(o, "albums");
        others = Json{{"name", n == 0 ? std::format("and {} more {}", num(a), plural(a, "album")) : std::format("{} more {}", num(n), plural(n, "performer"))},
                      {"detail", n == 0 ? std::string() : counted(a, "album")},
                      {"time", duration(jdouble(o, "seconds"))}};
    }
    p["others"] = others;
    return p;
}

// ---- 6 in the credits -----------------------------------------------------------------------------------------------------------

Json creditAlbum(const Json &a)
{
    Json c = album(a);
    if (const std::string leader = text(a, "leader"); !leader.empty())
        c["artist"] = leader;
    return c;
}

std::string onRole(const std::string &role) { return role == "conducting" ? role : "on " + role; }

Page creditedPerformer(const Json &s, int)
{
    struct Role {
        std::string role;
        int64_t albums = 0;
        bool generic = false;
    };
    const std::string name = text(s, "name");
    const int64_t albums = jint64(s, "albums"), leaders = jint64(s, "leaders");
    const Json &groups = list(s, "groups");
    if (name.empty() || albums <= 0 || leaders <= 0 || groups.empty())
        return {};
    std::vector<Role> roles;
    for (const Json &r : list(s, "roles"))
        if (!text(r, "role").empty())
            roles.push_back({text(r, "role"), jint64(r, "albums"), jbool(r, "genericOnly")});
    Json p = page("creditedPerformer", "In the credits", name);
    p["name"] = name;
    p["image"] = picture(s, "imageUrl");
    Rich line;
    line.add("is credited on ").n(albums).add(" " + plural(albums, "album") + " you played, ");
    const auto leaderNames = loom::base::jstringList(jget(s, "leaderNames"));
    if (!leaderNames.empty() && leaderNames.size() <= 2) {
        line.add("by ");
        names(line, leaderNames);
    } else if (leaders == 1) {
        line.add("by one artist");
    } else if (albums == leaders) {
        line.add("each by a different artist");
    } else {
        line.add("by ").n(leaders).add(" different " + plural(leaders, "artist"));
    }
    // A pianist whose other credits are keyboards on some of the same albums: one sentence, no split.
    std::string summary;
    if (roles.size() > 1 && roles[0].role == "piano" && roles[0].albums == albums && roles[1].role == "keyboards" && roles[1].albums > 0
        && roles[1].albums < albums) {
        summary = std::string(albums == 2 ? "Both" : "All") + " on piano";
        for (size_t i = roles[1].generic ? 2 : 1; i < roles.size() && i < 3; ++i)
            summary += roles[i].albums == 1 ? ". One also credits " + roles[i].role : std::format(". {} also credit {}", num(roles[i].albums), roles[i].role);
        summary += ".";
    }
    Json out = Json::array();
    auto group = [&](const Rich &label, const Json &from, size_t max) {
        Json covers = Json::array();
        for (const Json &a : from)
            if (covers.size() < max)
                covers.push_back(creditAlbum(a));
        if (!covers.empty() || !label.runs.empty())
            out.push_back(Json{{"label", label.runs}, {"albums", covers}});
    };
    if (roles.size() > 1 && summary.empty()) {
        const Role &a = roles[0], &b = roles[1];
        const bool overlapKnown = isNumber(s, "rolesOverlap");
        const std::string others = roles.size() == 3 ? ", plus " + roles[2].role : roles.size() > 3 ? std::string(", plus other instruments") : std::string();
        if (a.albums == albums && b.albums == albums) {
            Rich label;
            label.add(capital(onRole(a.role)) + " and " + onRole(b.role) + others);
            Json merged = Json::array();
            std::set<std::string> seen;
            for (const Json &g : groups)
                for (const Json &x : list(g, "albums"))
                    if (const std::string id = jstr(x, "roonAlbumId"); id.empty() || seen.insert(id).second)
                        merged.push_back(x);
            group(label, merged, 5);
        } else {
            const int64_t both = overlapKnown ? jint64(s, "rolesOverlap") : a.albums == albums ? b.albums : 0;
            Rich first, second;
            first.n(a.albums).add(" " + onRole(a.role));
            if (both == b.albums) {
                second.n(b.albums).add(" of them " + onRole(b.role) + " too");
            } else {
                second.n(b.albums).add(" " + onRole(b.role));
                if (both > 0)
                    second.add(", ").n(both).add(" of them on both");
            }
            second.add(others);
            group(first, list(groups[0], "albums"), 3);
            group(second, groups.size() > 1 ? list(groups[1], "albums") : Json::array(), 2);
        }
        line.add(!overlapKnown && a.albums < albums && a.albums + b.albums > albums ? ". Some albums count in both roles." : ".");
    } else {
        if (summary.empty() && !roles.empty() && roles[0].albums == albums)
            line.add(", all " + onRole(roles[0].role));
        line.add(".");
        Json merged = Json::array();
        for (const Json &g : groups)
            for (const Json &x : list(g, "albums"))
                merged.push_back(x);
        group(Rich(), merged, 6);
    }
    p["line"] = line.runs;
    p["summary"] = summary;
    p["groups"] = out;
    return p;
}

// ---- 7 genres -------------------------------------------------------------------------------------------------------------------

Page genres(const Json &s, int)
{
    struct Genre {
        std::string name, inText;
        int share;
    };
    std::vector<Genre> top;
    for (const Json &g : list(s, "genres"))
        if (!text(g, "genre").empty())
            top.push_back({text(g, "genre"), genreInSentence(text(g, "genre")), jint(g, "share")});
    if (top.size() != 3)
        return {};
    const Json &rows = list(s, "genres");
    const std::string kind = jstr(s, "kind");
    const bool strong = top[0].share >= 10;
    using loom::base::upperFirst;
    Json p = page("genres", "Genres", top[0].name);
    Rich head;
    if (!strong && (kind == "close" || kind == "lead")) {
        head.add("No single genre dominated. ");
        names(head, {upperFirst(top[0].inText), top[1].inText, top[2].inText});
        head.add(" came closest.");
    } else if (kind == "one") {
        static const std::map<std::string, std::string> family{{"Pop/Rock", "pop and rock"}, {"Electronic", "electronic music"}, {"R&B", "R&B"},
                                                               {"Rap", "hip hop"}, {"Latin", "Latin music"}, {"International", "world music"},
                                                               {"Classical", "classical music"}};
        const std::string f = text(rows[0], "family");
        const auto it = family.find(f);
        head.add("All " + (it != family.end() ? it->second : loom::base::toLowerUnicode(f)) + ", but never just one kind: ");
        names(head, {top[0].inText, top[1].inText, top[2].inText});
        head.add(".");
    } else if (kind == "close") {
        head.add("You split your year between ");
        names(head, {top[0].inText, top[1].inText, top[2].inText});
        head.add(".");
    } else if (kind == "wide") {
        const int64_t n = jint64(s, "totalGenres");
        head.add(std::format("You spread your year across {} {}.", word(n, 99), plural(n, "genre")));
    } else {
        std::vector<std::string> others;
        for (const std::string &g : loom::base::jstringList(jget(s, "room")))
            others.push_back(genreInSentence(g));
        if (others.empty())
            others = {top[1].inText, top[2].inText};
        head.em(upperFirst(top[0].inText)).add(" at heart, with room for ");
        names(head, others);
        head.add(".");
    }
    p["headline"] = head.runs;
    const int lead = top[0].share - top[1].share;
    const int64_t days = jint64(rows[0], "days");
    Rich line;
    if (strong && kind == "close" && lead <= 0)
        line.add("None of them pulled ahead.");
    else if ((strong && kind == "close") || (!strong && lead == 1))
        line.em(upperFirst(top[0].inText)).add(lead == 1 ? std::string(" won by a single point.") : std::format(" won by {} points.", word(lead, 99)));
    else
        line.add("You came back to ").em(top[0].inText).add(" on ").n(days).add(std::string(days == 1 ? " " : " different ") + plural(days, "day") + ".");
    p["line"] = line.runs;
    Json cards = Json::array();
    for (size_t i = 0; i < 3; ++i) {
        const Json &a = jget(rows[i], "artist"), &al = jget(rows[i], "album");
        std::string who = text(a, "name");
        if (who.empty())
            who = text(al, "performedBy");
        const std::string photo = picture(a, "imageUrl");
        cards.push_back(Json{{"name", top[i].name}, {"share", top[i].share}, {"artist", a.is_object() ? who : std::string()},
                             {"album", a.is_object() ? text(al, "title") : std::string()},
                             {"image", !a.is_object() ? std::string() : !photo.empty() ? photo : picture(al, "coverUrl")}, {"round", a.is_object() && !photo.empty()}});
    }
    p["top"] = cards;
    Json rest = Json::array();
    for (const Json &g : list(s, "more"))
        rest.push_back(Json{{"name", text(g, "genre")}, {"share", jint(g, "share")}});
    p["rest"] = rest;
    p["othersShare"] = rest.empty() ? 0 : jint(s, "othersShare");
    return p;
}

// ---- 8 the collection -----------------------------------------------------------------------------------------------------------

Page shelf(const Json &s, int)
{
    const Json &wall = list(s, "wall");
    const auto import = day(jstr(jget(s, "importDay"), "day"));
    if (wall.empty() && !import)
        return {};
    const int64_t together = jint64(s, "arrivedTogether2026"), single = jint64(s, "arrivedOneByOne2026");
    Json p = page("shelf", "The collection", counted(together + single, "album") + " added");
    Rich head;
    std::string line;
    const int64_t bulk = int64_t(list(s, "bulkEvents").size());
    const std::string leader = text(jget(s, "leadArtist"), "name");
    static const std::set<std::string> nobody{"various artists", "various", "va", "v.a.", "unknown artist", "unknown", "[unknown]"};
    const int64_t leaderCount = jint64(jget(s, "leadArtist"), "count");
    const bool byLeader = !import && leaderCount >= 3 && !nobody.contains(loom::base::toLowerUnicode(loom::base::simplified(leader)));
    if (import && bulk > 1) {
        head.add("You added ").n(together).add(" albums across ").n(bulk).add(" imports");
        if (single > 0)
            line = std::format("{} more {} came one by one.", num(single), plural(single, "album"));
    } else if (import) {
        const int64_t count = jint64(jget(s, "importDay"), "count");
        if (jbool(s, "startedIn2026"))
            head.add("You brought your collection to Roon on " + longDay(*import));
        else
            head.add(longDay(*import) + " was a big day: ").n(count).add(" " + plural(count, "album") + " added");
        const int64_t rest = isNumber(s, "arrived2026") ? std::max<int64_t>(0, jint64(s, "arrived2026") - count) : single;
        line = rest > 1 ? std::format("The other {} came one by one.", num(rest)) : rest == 1 ? std::string("The other one came on its own.") : std::string();
    } else {
        head.n(single).add(" " + plural(single, "album") + " added this year");
        const double yearly = double(single) * 12 / double(std::max<size_t>(1, list(s, "months2026").size()));
        if (byLeader)
            line = std::format("Including {} from {}.", word(leaderCount, 12), leader);
        else if (jget(s, "pace").is_object() && yearly >= 24)
            line = yearly < 40    ? std::string("A steady handful every month.")
                 : yearly <= 60   ? std::string("Nearly one a week.")
                                  : capital(word(std::llround(yearly / 52), 12)) + " a week.";
    }
    p["headline"] = head.runs;
    p["line"] = line;
    Json tiles = Json::array();
    if (!wall.empty()) {
        std::vector<std::pair<int, const Json *>> sorted;
        for (const Json &a : wall)
            if (const auto d = day(jstr(a, "added")))
                sorted.push_back({d->m, &a});
        std::ranges::stable_sort(sorted, {}, &std::pair<int, const Json *>::first);
        int month = 0;
        for (const auto &[m, a] : sorted) {
            if (m != month)
                tiles.push_back(Json{{"month", monthName(m).substr(0, 3)}});
            month = m;
            Json t = album(*a);
            t["lead"] = byLeader && jbool(*a, "lead");
            tiles.push_back(std::move(t));
        }
    } else {
        for (const Json &a : list(s, "importCovers"))
            tiles.push_back(album(a));
    }
    p["tiles"] = tiles;
    p["more"] = jint64(s, "wallOverflow");
    return p;
}

// ---- 9 start to finish ----------------------------------------------------------------------------------------------------------

Page startToFinish(const Json &s, int)
{
    struct Row {
        const Json *album;
        std::string title;
        size_t index;
    };
    std::vector<Row> rows;
    std::map<std::string, int> seen;
    const Json &all = list(s, "albums");
    for (size_t i = 0; i < all.size(); ++i)
        if (const std::string t = text(all[i], "title"); !t.empty()) {
            rows.push_back({&all[i], t, i});
            ++seen[loom::base::toLowerUnicode(t)];
        }
    if (rows.empty())
        return {};
    // Two records of the same name are told apart by their artist.
    for (Row &r : rows)
        if (const std::string by = text(*r.album, "performedBy"); seen[loom::base::toLowerUnicode(r.title)] > 1 && !by.empty())
            r.title += " by " + by;
    const std::string finished = text(jget(s, "finishedMost"), "title");
    Json p = page("startToFinish", "Start to finish", finished);
    const int64_t count = int64_t(rows.size()), times = jint64(all[0], "wholeDays");
    Rich head;
    head.add("You played ").n(count).add(" " + plural(count, "album") + " all the way through");
    if (rows[0].index == 0 && !jbool(s, "topTie") && times >= 2) {
        if (count > 1)
            head.add(", led by ").title(rows[0].title);
        head.add(times == 2 ? std::string(", twice") : std::format(", {} times", word(times, 6)));
    }
    p["headline"] = head.add(".").runs;
    p["line"] = "From the first note to the last!";
    constexpr size_t kShown = 120;
    Json albums = Json::array();
    for (const Row &r : rows) {
        if (albums.size() == kShown)
            break;
        Json a = album(*r.album);
        a["title"] = r.title;
        albums.push_back(std::move(a));
    }
    p["more"] = count - int64_t(albums.size());
    p["albums"] = albums;
    return p;
}

// ---- 10 month by month --------------------------------------------------------------------------------------------------------

Page biggestMonth(const Json &s, int)
{
    const auto month = day(jstr(s, "month"));
    const double ratio = jdouble(s, "ratio");
    if (!month || ratio < 1.25 || list(s, "dates").empty() || list(s, "albums").empty())
        return {};
    const std::string name = monthName(month->m);
    Json p = page("biggestMonth", "Month by month", name);
    p["month"] = name;
    p["headline"] = "was your biggest month";
    const int64_t minutes = std::llround(jdouble(s, "seconds") / 60);
    Rich line;
    line.n(minutes).add(" " + plural(minutes, "minute") + ", "
                        + (ratio >= 3      ? "more than three times"
                           : ratio >= 2    ? "more than twice"
                           : ratio >= 1.75 ? "nearly twice"
                           : ratio >= 1.4  ? "about one and a half times"
                           : ratio >= 1.29 ? "about a third more than"
                                           : "about a quarter more than")
                        + " a typical month.");
    p["line"] = line.runs;
    std::set<int> days;
    for (const Json &d : list(s, "dates"))
        if (const auto x = day(jstr(d)); x && x->m == month->m)
            days.insert(x->d);
    p["calendar"] = Json{{"year", month->y}, {"month", month->m}, {"played", days}};
    p["through"] = jbool(s, "partial") && !days.empty() ? std::format("Through {} {}", name, *days.rbegin()) : std::string();
    Json albums = Json::array();
    for (const Json &a : list(s, "albums")) {
        Json x = album(a);
        x["time"] = duration(jdouble(a, "seconds"));
        albums.push_back(std::move(x));
    }
    p["albums"] = albums;
    p["note"] = jbool(s, "arrivedThisMonth") ? "Added to your library in " + name : std::string();
    return p;
}

// ---- 11 the sound of your year ------------------------------------------------------------------------------------------------

std::string sourceName(const std::string &s)
{
    static const std::map<std::string, std::string> names{{"local", "Your files"}, {"tidal", "TIDAL"}, {"qobuz", "Qobuz"}, {"kkbox", "KKBOX"}};
    const auto it = names.find(s);
    return it != names.end() ? it->second : capital(s);
}

Page soundOfYourYear(const Json &s, int)
{
    static const char *const keys[] = {"lossy", "cd", "hires"};
    static const char *const labels[] = {"Lossy", "CD quality", "Hi-res"};
    const Json &shares = jget(s, "shares");
    int raw[6] = {}, sum = 0;
    for (int i = 0; i < 6; ++i)
        sum += raw[i] = std::max(0, jint(loom::base::jat(list(shares, keys[i / 2]), size_t(i % 2))));
    const int unknown = jint(shares, "unknown");
    if (sum + unknown != 100 || raw[2] + raw[3] + raw[4] + raw[5] <= 0)
        return {};
    // What Roon could identify, as whole percents that add up to 100 (largest remainder).
    int v[6], left = 100, order[6];
    for (int i = 0; i < 6; ++i)
        left -= v[i] = raw[i] * 100 / sum;
    std::iota(order, order + 6, 0);
    std::ranges::stable_sort(order, std::greater{}, [&](int i) { return raw[i] * 100 % sum; });
    for (int i = 0; i < left; ++i)
        ++v[order[i]];
    const int lossy = v[0] + v[1], cd = v[2] + v[3], hires = v[4] + v[5], lossless = 100 - lossy;
    Json p = page("soundOfYourYear", "The sound of your year",
                  hires >= cd ? std::format("{}% hi-res", hires) : std::format("{}% CD quality", cd));
    struct Near {
        double at;
        const char *hook, *support;
    };
    static const Near near[] = {{50, "Half your listening was", "Half of it"}, {40, "Two out of five minutes were", "Two out of five minutes"},
                                {100.0 / 3, "A third of your listening was", "A third of it"}, {25, "A quarter of your listening was", "A quarter of it"},
                                {20, "One minute in five was", "One minute in five"}, {10, "One minute in ten was", "One minute in ten"}};
    auto nearest = [](int share) {
        const Near *best = &near[0];
        for (const Near &n : near)
            if (std::abs(share - n.at) <= std::abs(share - best->at))
                best = &n;
        return *best;
    };
    const bool allLossless = jdouble(s, "losslessShare") == 1 && unknown < 25, allHires = allLossless && raw[2] + raw[3] == 0;
    p["headline"] = allHires         ? std::string("All hi-res, all year")
                  : allLossless      ? std::string("Not a single lossy minute")
                  : lossless >= 90   ? std::string("Nearly all of it lossless")
                  : lossless >= 75   ? std::string("Most of your listening was lossless")
                  : lossless > 50    ? std::string("More than half your listening was lossless")
                  : lossless < 8     ? std::string("A little of your listening was lossless")
                                     : std::string(nearest(lossless).hook) + " lossless";
    p["line"] = allHires       ? std::string("Nothing but the best, all year long.")
              : hires >= 50    ? std::string("Most of it in hi-res.")
              : hires >= 10    ? std::string(nearest(hires).support) + " in hi-res."
              : hires > 0      ? std::string("With a little hi-res too.")
              : allLossless    ? std::string("All of it in CD quality.")
                               : std::string();
    p["note"] = unknown >= 25 ? std::format("Roon couldn’t identify the format of {}% of your listening.", unknown) : std::string();
    const Json &parts = jget(s, "parts");
    std::vector<std::string> sources{sourceName(jstr(parts, "one"))}, second;
    for (const std::string &x : loom::base::jstringList(jget(parts, "two")))
        second.push_back(sourceName(x));
    if (!second.empty())
        sources.push_back(jbool(parts, "twoMore") ? std::string("Your other services") : loom::base::join(second, " and "));
    // Both sources are told apart when the Core says so, or when no quality mixes them; otherwise a bar names its bigger one.
    const bool apart = jbool(s, "split") || (!(v[0] && v[1]) && !(v[2] && v[3]) && !(v[4] && v[5]));
    Json bars = Json::array();
    for (int i = 0; i < 3; ++i) {
        Json split = Json::array();
        if (!apart || sources.size() == 1)
            split.push_back(Json{{"label", sources[sources.size() > 1 && v[i * 2 + 1] > v[i * 2] ? 1 : 0]}, {"share", v[i * 2] + v[i * 2 + 1]}});
        else for (size_t k = 0; k < sources.size(); ++k)
            split.push_back(Json{{"label", sources[k]}, {"share", v[size_t(i) * 2 + k]}});
        bars.push_back(Json{{"label", labels[i]}, {"share", v[i * 2] + v[i * 2 + 1]}, {"parts", split}});
    }
    p["bars"] = bars;
    p["sources"] = sources;
    return p;
}

// ---- 12 on repeat --------------------------------------------------------------------------------------------------------------

Page topAlbums(const Json &s, int)
{
    Json albums = Json::array();
    for (const Json &a : list(s, "albums")) {
        if (text(a, "title").empty() || albums.size() == 5)
            continue;
        Json x = album(a);
        x["time"] = duration(jdouble(a, "seconds"));
        const int months = jint(a, "monthsPlayed");
        x["note"] = !albums.empty() ? std::string()   // said of the top album only
                  : months == 12 ? std::string("In rotation every month of the year")
                  : months >= 6  ? std::format("In rotation {} months of the year", word(months, 12))
                                 : std::string();
        albums.push_back(std::move(x));
    }
    if (albums.empty())
        return {};
    const int64_t more = int64_t(albums.size()) - 1;
    Json p = page("topAlbums", "On repeat", jstr(albums[0], "title") + (more ? std::format(" and {} more", word(more)) : std::string()));
    p["headline"] = "Your top albums of the year";
    p["albums"] = albums;
    return p;
}

// ---- 13 your top tracks ------------------------------------------------------------------------------------------------------

Page topTracks(const Json &s, int)
{
    const Json &all = list(s, "tracks");
    if (all.size() < 5 || all.size() > 25 || text(all[0], "title").empty())
        return {};
    const int64_t more = int64_t(all.size()) - 1, plays = jint64(all[0], "plays"), days = jint64(all[0], "days");
    Json p = page("topTracks", "Your top tracks", std::format("{} and {} more", text(all[0], "title"), word(more, 4)));
    p["line"] = plays < 2               ? std::string()
              : jint64(s, "lead") > 0   ? counted(plays, "play") + ", more than anything from your top album."
              : days == 1               ? counted(plays, "play") + ", all in one day."
              : days == plays           ? counted(plays, "play") + ", each on a different day."
                                        : std::format("{} on {} different days.", counted(plays, "play"), num(days));
    Json tracks = Json::array();
    bool any = false;
    for (size_t i = 0; i < all.size(); ++i) {
        any = any || !text(all[i], "playId").empty();
        if (text(all[i], "title").empty())
            continue;
        tracks.push_back(Json{{"rank", i + 1}, {"title", text(all[i], "title")}, {"artist", text(all[i], "performedBy")},
                              {"album", text(all[i], "albumTitle")}, {"image", picture(all[i], "coverUrl")}, {"plays", counted(jint64(all[i], "plays"), "play")}});
    }
    p["tracks"] = tracks;
    p["canSave"] = any;
    return p;
}

// ---- 14 start next year with ------------------------------------------------------------------------------------------------

Page forNext(const Json &s, int year)
{
    const Json &lead = jget(s, "lead");
    const std::string title = text(lead, "title"), link = jstr(s, "link"), to = text(s, "linkName");
    if (title.empty())
        return {};
    Json p = page("forNext", std::format("Start {} with", year + 1), title);
    Rich why;
    if (link == "artist" && !to.empty())
        why.add("One more from ").em(to).add(".");
    else if (link == "credit" && !to.empty())
        why.add("With ").em(to).add(text(s, "role").empty() ? std::string(".") : " on " + text(s, "role") + ".");
    else if (link == "genre" && !to.empty())
        why.add("It’s ").em(genreInSentence(to)).add(", one of your top sounds this year.");
    p["headline"] = why.runs.empty() ? "New to your library. Not yet played." : "Added this year. Still unplayed.";
    if (const auto added = day(jstr(lead, "added")); why.runs.empty() && added)
        why.add("You added it in " + monthName(added->m) + ".");
    p["reason"] = why.runs;
    p["album"] = album(lead);
    p["year"] = jint(lead, "originalYear") > 0 ? std::to_string(jint(lead, "originalYear")) : std::string();
    p["canAdd"] = !jstr(lead, "libraryAlbumId").empty();
    return p;
}

// ---- 15 end credits --------------------------------------------------------------------------------------------------------------

Json endCredits(const Json &recap, const std::map<std::string, Json> &shown, int year)
{
    auto of = [&](const char *kind, const char *field) {
        const auto it = shown.find(kind);
        return it == shown.end() ? std::string() : jstr(it->second, field);
    };
    const std::string star = of("topArtist", "name"), minutes = of("timeWellSpent", "fact");
    Json p = page("endCredits", "End credits", !star.empty() ? "Starring " + star : minutes);
    p["headline"] = std::to_string(year);
    Json rows = Json::array();
    auto row = [&](const char *role, const std::string &name) {
        if (!name.empty())
            rows.push_back(Json{{"role", role}, {"name", name}});
    };
    row("Starring", star);
    row("Featuring", of("creditedPerformer", "name"));
    if (shown.contains("soundedLike"))
        row("Set in", era(jstr(jget(recap, "soundedLike"), "eraKey")));
    if (const auto it = shown.find("topTracks"); it != shown.end())
        row("Main theme", "“" + jstr(loom::base::jat(jget(it->second, "tracks"), 0), "title") + "”");
    row("Running time", minutes);
    row("Directed by", "you");
    p["rows"] = rows;
    Json months = Json::array();
    for (const Json &m : list(jget(recap, "yearTracks"), "months")) {
        const auto d = day(jstr(m, "month"));
        Json tracks = Json::array();
        for (const Json &t : list(m, "tracks"))
            if (!text(t, "title").empty())
                tracks.push_back(Json{{"title", text(t, "title")}, {"artist", text(t, "performedBy")}});
        if (d && !tracks.empty())
            months.push_back(Json{{"month", monthName(d->m)}, {"tracks", tracks}});
    }
    p["months"] = months;
    return p;
}

} // namespace

// Lower case except names of places and peoples; a genre that is only such a name gets "music". Checked against the words
// Roon's own page uses (tests/qtfree/tst_yearonrecord.cpp).
std::string genreInSentence(const std::string &genre)
{
    static const std::map<std::string, std::string> special{
        {"Rap", "rap"}, {"Classical", "classical"}, {"Beach", "beach music"}, {"Bubblegum", "bubblegum pop"}, {"Cool", "cool jazz"},
        {"Film Score", "film scores"}, {"Holidays", "holiday music"}, {"Orchestral", "orchestral music"}, {"Choral", "choral music"},
        {"Keyboard", "keyboard music"}, {"Symphony", "symphonies"}, {"Concerto", "concertos"}, {"Experimental", "experimental music"},
        {"Psychedelic", "psychedelic rock"}, {"Relaxation", "relaxation music"}, {"Nature", "nature sounds"}, {"Tropical", "tropical music"},
        {"Son", "son cubano"}, {"Urban", "urban contemporary"}, {"Red Dirt", "Red Dirt country"}, {"Space", "space music"},
        {"Golden Age", "golden age hip hop"}, {"Trap (Latin)", "Latin trap"}, {"Trap (Rap)", "trap (rap)"}, {"AustroPop", "Austropop"},
        {"Andalus Classical", "Andalus classical"}, {"Bay Area Rap", "Bay Area rap"}, {"Beat Poetry", "Beat poetry"},
        {"Brill Building Pop", "Brill Building pop"}, {"British Invasion", "British Invasion"}, {"Cadence", "cadence music"},
        {"Carnival", "carnival music"}, {"Celebrity", "celebrity records"}, {"Central/West Asian Traditions", "Central/West Asian traditions"},
        {"Ceremonial", "ceremonial music"}, {"Chinese Classical", "Chinese classical music"}, {"Cocktail", "cocktail music"},
        {"Contemporary Singer/Songwriter", "contemporary singer-songwriter"}, {"Corrido", "corridos"}, {"Country & Irish", "country & Irish"},
        {"Cowboy", "cowboy songs"}, {"Cuatro", "cuatro music"}, {"Delta Blues", "Delta blues"}, {"Dirty South", "Dirty South"},
        {"Documentary", "audio documentaries"}, {"Drama", "audio drama"}, {"Early Creative", "early creative jazz"},
        {"East Coast Blues", "East Coast blues"}, {"East Coast Rap", "East Coast rap"}, {"Eastern European Pop", "Eastern European pop"},
        {"Educational", "educational songs"}, {"Electric Delta Blues", "electric Delta blues"}, {"Environmental", "environmental music"},
        {"Ethio-Jazz", "Ethio-jazz"}, {"Exercise", "workout music"}, {"Fantasy", "fantasy stories"}, {"Folk Dance", "folk dance music"},
        {"Glitter", "glitter rock"}, {"Guinea-Bissau", "Guinea-Bissau music"}, {"Gypsy", "gypsy music"}, {"Healing", "healing music"},
        {"Hot Rod", "hot rod rock"}, {"Indian Classical", "Indian classical music"}, {"Indian Devotional", "Indian devotional music"},
        {"Industrial Drum'n'Bass", "industrial drum'n'bass"}, {"Inspirational", "inspirational music"}, {"Instructional", "instructional recordings"},
        {"Interview", "interviews"}, {"Iran-Classical", "Iran-classical"}, {"Japanese Orchestral", "Japanese orchestral music"},
        {"Jibaro", "jibaro music"}, {"Jungle/Drum'n'Bass", "jungle/drum'n'bass"}, {"Kabuki", "kabuki music"},
        {"Keyboard/Synthesizer/New Age", "new age keyboard and synthesizer"}, {"Khmer Dance", "Khmer dance music"}, {"Kora", "kora music"},
        {"M-Base", "M-Base"}, {"Mbira", "mbira music"}, {"Mbuti Choral", "Mbuti choral music"}, {"Microtonal", "microtonal music"},
        {"Middle Eastern Pop", "Middle Eastern pop"}, {"Middle Eastern Traditions", "Middle Eastern traditions"}, {"Midwest Rap", "Midwest rap"},
        {"Military", "military music"}, {"Minstrel", "minstrel songs"}, {"Modern Creative", "modern creative jazz"},
        {"Modern Delta Blues", "modern Delta blues"}, {"Modern Free", "modern free jazz"}, {"Modern Son", "modern son cubano"},
        {"Neo-Traditional", "neo-traditional music"}, {"New Romantic", "New Romantic"}, {"New Traditionalist", "new traditionalist country"},
        {"North/East Asian Traditions", "North/East Asian traditions"}, {"Northern Soul", "Northern soul"}, {"Novelty", "novelty songs"},
        {"Oceanic Traditions", "Oceanic traditions"}, {"Oi!", "Oi!"}, {"Okinawan Traditional", "Okinawan traditional music"},
        {"Old-Timey", "old-timey music"}, {"Pacific Islands", "Pacific Islands music"}, {"Paisley Underground", "Paisley Underground"},
        {"Palm-Wine", "palm-wine music"}, {"Raga", "ragas"}, {"Rodeo", "rodeo songs"}, {"Shock Jock", "shock jocks"},
        {"Sierra Leonian", "Sierra Leonian music"}, {"Solomon Islands", "Solomon Islands music"}, {"Song Parody", "song parodies"},
        {"South/Eastern European Traditions", "South/Eastern European traditions"}, {"Southeast Asian Traditions", "Southeast Asian traditions"},
        {"Spiritual", "spiritual music"}, {"St. Louis Blues", "St. Louis blues"}, {"Stories", "children's stories"}, {"Tex-Mex", "Tex-Mex"},
        {"Tin Pan Alley Pop", "Tin Pan Alley pop"}, {"Traditional Middle Eastern Folk", "traditional Middle Eastern folk"},
        {"Urban Cowboy", "urban cowboy country"}, {"Vaudou", "Vaudou music"}, {"Volksmusik", "Volksmusik"}, {"Waltz", "waltzes"},
        {"West Coast Blues", "West Coast blues"}, {"West Coast Jazz", "West Coast jazz"}, {"West Coast Rap", "West Coast rap"},
        {"Western European Traditions", "Western European traditions"}};
    if (const auto it = special.find(genre); it != special.end())
        return it->second;
    static const std::set<std::string> proper{
        "Aboriginal", "Acadian", "Afghanistan", "African", "Afro", "Afrobeat", "Afrobeats", "Afroswing", "Albanian", "Algerian", "Alpine", "American",
        "Americana", "Andean", "Angolan", "Antilles", "Appalachian", "Arabian", "Arabic", "Argentinian", "Armenian", "Asian", "Aussie", "Australasian",
        "Australian", "Austrian", "Azerbaijani", "Azorean", "Bahamian", "Bakersfield", "Balinese", "Balkan", "Baltic", "Bambara", "Bangladeshi",
        "Basque", "Bavarian", "Belarusian", "Belgian", "Bengali", "Berber", "Bolivian", "Bollywood", "Bornean", "Bosnian", "Brazilian", "Breton", "Brill",
        "British", "Britpop", "Buddhist", "Bulgarian", "Burundi", "Cajun", "Cambodian", "Cameroonian", "Canadian", "Canterbury", "Cantopop", "Cape",
        "Caribbean", "Carnatic", "Celtic", "Chanukah", "Chassidic", "Chicago", "Chilean", "Chinese", "Christian", "Christmas", "Colombian", "Congolese",
        "Creole", "Cretan", "Croatian", "Cuban", "Czech", "Dagestani", "Danish", "Detroit", "Dominican", "Dutch", "Easter", "Ecuadorian", "Egyptian",
        "Estonian", "Ethiopian", "Euro", "European", "Finnish", "French", "Gabonese", "Gambian", "Georgian", "German", "Ghanaian", "Goa", "Greek",
        "Guadeloupe", "Guatemalan", "Guianese", "Guinea", "Guinean", "Haitian", "Halloween", "Hawaiian", "Hebrew", "Honduran", "Hungarian", "Icelandic",
        "Incan", "Indian", "Indipop", "Indonesian", "Inuit", "Iranian", "Iraqi", "Irish", "Islamic", "Israeli", "Italian", "Italo", "Ivorian", "Jamaican",
        "Japanese", "Javanese", "Jesus", "Jewish", "Kazakhstani", "Kenyan", "Khmer", "Korean", "Kurdish", "Kuwaiti", "Laotian", "Latin", "Latvian",
        "Lebanese", "Louisiana", "Macedonian", "Madagascan", "Madchester", "Malawian", "Malaysian", "Malian", "Mandopop", "Martinique", "Mauritanian",
        "Mbuti", "Mediterranean", "Melanesian", "Memphis", "Merseybeat", "Mexican", "Mexico", "Micronesian", "Minneapolis", "Moldavian", "Mongolian",
        "Moravian", "Moroccan", "Motown", "Mozambiquan", "Myanmarian", "Namibian", "Nashville", "Native", "Nepalese", "Nicaraguan", "Nigerian", "Noh",
        "Nordic", "Norwegian", "Okinawan", "Orleans", "Pacific", "Paisley", "Pakistani", "Palestinian", "Panamanian", "Papua", "Paraguayan", "Persian",
        "Peruvian", "Philippine", "Philly", "Piedmont", "Polish", "Polynesian", "Portuguese", "Puerto", "Pygmy", "Quebecois", "Quechua", "Rican",
        "Romanian", "Russian", "Salvadoran", "Sami", "Samoan", "Sardinian", "Saudi", "Scandinavian", "Scottish", "Senegalese", "Serbian", "Shibuya",
        "Shinto", "Siamese", "Siberian", "Sierra", "Slovakian", "Slovenian", "Solomon", "Somalian", "Spanish", "Sudanese", "Sufi", "Sumatran", "Swahili",
        "Swedish", "Swiss", "Syrian", "Tahitian", "Tajik", "Tanzanian", "Tex", "Texas", "Thai", "Thanksgiving", "Tibetan", "Tongan", "Transylvanian",
        "Trinidadian", "Turkish", "Tuvan", "Tyrolean", "Ugandan", "Ukrainian", "Uruguayan", "Uzbekistani", "Venezuelan", "Verdean", "Vietnamese", "Welsh",
        "Yemenite", "York", "Yoruban", "Yugoslavian", "Zairean", "Zambian", "Zealand", "Zimbabwean", "Zulu"};
    std::vector<std::string> words;
    std::string seps, out, cur;
    auto flush = [&](char sep) {
        words.push_back(cur);
        seps += sep;
        cur.clear();
    };
    for (char c : genre)
        c == ' ' || c == '/' || c == '-' ? flush(c) : void(cur += c);
    flush('\0');
    std::string last;
    for (size_t i = 0; i < words.size(); ++i) {
        const std::string &w = words[i];
        const bool before = i + 1 < words.size() && proper.contains(words[i + 1]);   // "New Orleans", "South African", "West Coast"
        const bool compass = before && (w == "New" || w == "South" || w == "North" || w == "East" || w == "West" || w == "Central" || w == "Southern");
        const bool letterPop = w.size() == 1 && i + 1 < words.size() && seps[i] == '-' && std::isupper(static_cast<unsigned char>(w[0]));   // J-pop
        const bool acronym = std::any_of(w.begin() + (w.empty() ? 0 : 1), w.end(), [](unsigned char c) { return std::isupper(c); });
        out += proper.contains(w) || compass || letterPop || acronym ? w : loom::base::toLowerUnicode(w);
        if (seps[i])
            out += seps[i];
        last = w;
    }
    static const std::set<std::string> styles{"Afrobeat", "Afrobeats", "Afroswing", "Americana", "Bollywood", "Britpop", "Cantopop", "Mandopop", "Merseybeat",
                                              "Madchester", "Indipop", "Motown", "Latin", "Goa"};
    return proper.contains(last) && !styles.contains(last) ? out + " music" : out;
}

int year(const Json &recap) { return jint(recap, "year"); }
std::string playlistName(int year) { return std::format("Year On Record {}", year); }

std::vector<std::string> playlistTrackIds(const Json &recap)
{
    std::vector<std::string> out;
    for (const Json &t : list(jget(recap, "playlist"), "tracks"))
        if (const std::string id = text(t, "playId"); !id.empty() && out.size() < 25 && std::ranges::find(out, id) == out.end())
            out.push_back(id);
    return out;
}

std::string nextAlbumId(const Json &recap) { return text(jget(jget(recap, "forNext"), "lead"), "libraryAlbumId"); }

bool enoughListening(const Json &recap)
{
    if (jdouble(jget(recap, "timeWellSpent"), "seconds") < 15 * 3600)
        return false;
    const Json &artist = jget(recap, "topArtist"), &top = jget(recap, "topFiveAlbums");
    bool hour = jdouble(artist, "seconds") >= 3600;
    for (const Json &a : list(artist, "topArtists"))
        hour = hour || jdouble(a, "seconds") >= 3600;
    const Json &eligible = jget(jget(top, "audit"), "eligible");
    return hour || (eligible.is_number() ? jint64(jget(top, "audit"), "eligible") : int64_t(list(top, "albums").size())) >= 3;
}

Json pages(const Json &recap)
{
    using Make = Page (*)(const Json &, int);
    // Roon's order.
    static const std::pair<const char *, Make> all[] = {
        {"opening", opening}, {"timeWellSpent", timeWellSpent}, {"topArtist", topArtist}, {"soundedLike", soundedLike},
        {"yourComposer", yourComposer}, {"creditedPerformer", creditedPerformer}, {"genres2026", genres}, {"shelf", shelf},
        {"startToFinish", startToFinish}, {"biggestMonth", biggestMonth}, {"soundOfYourYear", soundOfYourYear}, {"topFiveAlbums", topAlbums},
        {"playlist", topTracks}, {"forNext", forNext}};
    const int y = year(recap);
    Json out = Json::array();
    if (!recap.is_object() || y <= 0)
        return out;
    std::map<std::string, Json> shown;
    for (const auto &[key, make] : all) {
        const Json &section = jget(recap, key);
        if (!section.is_object())
            continue;
        if (const Page p = make(section, y)) {
            shown[jstr(*p, "kind")] = *p;
            out.push_back(*p);
        }
    }
    if (!out.empty())
        out.push_back(endCredits(recap, shown, y));
    return out;
}

} // namespace loom::daemon2::yor
