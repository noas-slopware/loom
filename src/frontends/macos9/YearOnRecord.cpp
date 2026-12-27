#include "YearOnRecord.h"

#include "App.h"
#include "Dialog.h"
#include "FormRows.h"
#include "Sheets.h"

#include "base/ShareTargets.h"
#include "base/Strings.h"
#include "daemon2/Ipc.h"

#include <algorithm>
#include <cstdio>
#include <format>
#include <map>
#include <set>

namespace loom::macos9 {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;

namespace {

using BlockKind = Block::Kind;   // in the window `Kind` is the window's
const int kFoot = 44;

const Json &year() { return Backend::get().prop("yearOnRecord"); }
void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }

// Texts come plain or as runs.
std::string words(const Json &v)
{
    std::string out = v.is_string() ? v.get<std::string>() : "";
    for (const Json &r : asArray(v))
        out += jstr(r, "t");
    return out;
}
std::string words(const Json &j, const char *key) { return words(jget(j, key)); }

std::string recordName(const Json &a) { return jstr(a, "work").empty() ? jstr(a, "title") : jstr(a, "work"); }

const char *const kMonths[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
int daysIn(int y, int m)
{
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return days[m - 1] + (m == 2 && ((y % 4 == 0 && y % 100) || y % 400 == 0));
}
std::string monthLine(int y, int m, const std::set<int> &played)
{
    std::string out;
    for (int d = 1; d <= daysIn(y, m); ++d)
        out += played.contains(d) ? "■" : "·";
    return out;
}

struct Sheet {
    std::vector<Block> out;
    int n = 0;

    void text(const std::string &t, const std::string &title = {})
    {
        if (!t.empty())
            out.push_back({.kind = BlockKind::Text, .id = "t" + std::to_string(n++), .title = title, .text = {{t}}});
    }
    void covers(const Json &list, const std::string &title = {})
    {
        Json rows = Json::array();
        for (const Json &a : asArray(list))
            if (!recordName(a).empty())
                rows.push_back(a);
        if (!rows.empty())
            out.push_back({.kind = BlockKind::Covers, .id = "c" + std::to_string(n++), .title = title, .rows = std::move(rows), .rowKind = "album", .cell = [](const Json &a) {
                               const std::string more = jstr(a, "time").empty() ? jstr(a, "note") : jstr(a, "time");
                               return CellText{jstr(a, "image"), recordName(a), jstr(a, "artist") + (more.empty() ? "" : ", " + more)};
                           }});
    }
    void facts(std::vector<std::pair<std::string, Rich>> f, const std::string &title = {})
    {
        std::erase_if(f, [](const auto &x) { return x.second.empty() || x.second[0].text.empty(); });
        if (!f.empty())
            out.push_back({.kind = BlockKind::Facts, .id = "f" + std::to_string(n++), .title = title, .facts = std::move(f)});
    }
    void actions(std::vector<Action> a) { out.push_back({.kind = BlockKind::Buttons, .id = "b" + std::to_string(n++), .actions = std::move(a)}); }
};

// A thing to do once: what it is called, or how it went.
Action once(const char *what, const char *method, const std::string &title, const char *done)
{
    const Json &s = jget(year(), what);
    const std::string state = jstr(s, "state"), text = jstr(s, "text");
    return {state == "busy" ? title + "…" : state == done && !text.empty() ? text : title, [method] { call(method); }, state != "busy" && state != done};
}

std::string shareLine(const Json &page)
{
    return std::format("My Year On Record {}\n", jint(year(), "year")) + base::replaceAll(base::replaceAll(jstr(page, "eyebrow"), "Your ", "My "), " your ", " my ") + ": " + jstr(page, "fact");
}

Entries shareMenu(const Json &page)
{
    const std::string text = shareLine(page);
    const auto post = [text](const char *service, const char *name) {
        return [=] {
            if (!openInBrowser(share::composeUrl(service, text)))
                ask("Loom couldn't open your Internet browser.", std::string("Copy the text instead and paste it on ") + name + ".", {{"OK"}});
        };
    };
    return {{.text = "Copy Text", .run = [text] {
                 copyText(text);
                 App::get().message("Copied.");
             }},
            {.text = "Share on Mastodon", .run = post("mastodon", "Mastodon")},
            {.text = "Share on Bluesky", .run = post("bluesky", "Bluesky")}};
}

} // namespace

bool yearOnRecordOffered() { return jbool(Backend::get().prop("libraryStatus"), "yearOnRecord"); }

YearWindow::YearWindow(const Rect &where) : Window(Window::Kind::Document, "Your Year On Record", where)
{
    minWidth = 420;
    minHeight = 240;
    m_page = add<Page>();
    m_page->empty = "Getting your year ready.";
    m_back = add<Button>("Previous", [this] { turn(-1); });
    m_next = add<Button>("Next", [this] { turn(1); });
    m_share = add<Button>("Share", [this] {
        const Json &pages = jget(year(), "pages");
        if (m_at < int(pages.size()))
            popUpMenu(mouse(), shareMenu(pages[size_t(m_at)]));
    });
    // One of the year's most played tracks plays quietly with it, on this Mac.
    m_music = add<Button>("Music", [] {});
    m_music->setMenu([] {
        const Json &s = Backend::get().prop("yearOnRecordSound");
        const bool playing = jstr(s, "state") == "playing", muted = jbool(s, "muted");
        const double at = jget(s, "volume").is_number() ? jget(s, "volume").get<double>() : 0;
        const auto tell = [](Json a) { return [a = std::move(a)] { call("yearOnRecordSoundtrack", a); }; };
        Entries e = {{.text = "Play", .run = tell(Json{{"action", playing ? "pause" : "resume"}}), .checked = playing}, {.text = "Mute", .run = tell(Json{{"muted", !muted}}), .checked = muted}, line()};
        for (const int v : {25, 50, 75, 100})
            e.push_back({.text = "Volume " + std::to_string(v) + "%", .run = tell(Json{{"volume", v / 100.0}}), .checked = !muted && std::abs(at * 100 - v) < 12.5});
        return e;
    });
    m_where = add<Label>(kThemeSmallSystemFont, teCenter);
    Backend::get().changed.connect(m_life, [this](const std::set<std::string> &names) {
        if (names.contains("yearOnRecord") || names.contains("yearOnRecordSound"))
            refresh();
    });
    m_music->show(false);
    call("yearOnRecordOpen");
    refresh();
    focus(m_page);
}

YearWindow::~YearWindow() { call("yearOnRecordClose"); }

void YearWindow::layout()
{
    const Rect r = size();
    m_page->place(rect(0, 0, r.right, r.bottom - kFoot));
    const int y = r.bottom - kFoot + 12, right = r.right - 24;
    m_next->place(box(right - 74, y, 74, 20));
    m_back->place(box(right - 160, y, 74, 20));
    m_share->place(box(14, y, 74, 20));
    m_music->place(box(94, y, 78, 20));
    m_where->place(rect(m_music->shown() ? 180 : 96, y + 2, right - 168, y + 18));
}

void YearWindow::background()
{
    Window::background();
    const Rect r = size(), line = rect(0, r.bottom - kFoot, r.right, r.bottom - kFoot + 2);
    DrawThemeSeparator(&line, active() ? kThemeStateActive : kThemeStateInactive);
}

bool YearWindow::otherKey(char c)
{
    if (c == kRightArrowCharCode || c == kReturnCharCode || c == kEnterCharCode)
        turn(1);
    else if (c == kLeftArrowCharCode)
        turn(-1);
    else
        return false;
    return true;
}

void YearWindow::turn(int by)
{
    const int to = std::clamp(m_at + by, 0, int(jget(year(), "pages").size()));
    if (to == m_at)
        return;
    m_at = to;
    m_page->restart();
    refresh();
}

void YearWindow::refresh()
{
    const bool there = jstr(year(), "status") == "ok";
    const int pages = there ? int(jget(year(), "pages").size()) : 0;
    m_at = std::clamp(m_at, 0, pages);
    m_back->enable(m_at > 0);
    m_next->enable(m_at < pages);
    m_share->enable(m_at < pages);
    m_where->set(there ? std::format("{} of {}", m_at + 1, pages + 1) : "");
    if (there && !std::exchange(m_started, true))
        call("yearOnRecordSoundtrack", Json{{"action", "start"}});
    if (const bool last = there && m_at == pages; last != m_last)
        call("yearOnRecordSoundtrack", Json{{"sharing", m_last = last}});
    if (const bool music = !jstr(Backend::get().prop("yearOnRecordSound"), "state").empty(); music != m_music->shown()) {
        m_music->show(music);
        layout();
    }
    if (there)
        setTitle(std::format("Your Year On Record {}", jint(year(), "year")), "Your Year On Record");
    m_page->set(blocks());
}

std::vector<Block> YearWindow::blocks() const
{
    const Json &y = year();
    const std::string status = jstr(y, "status");
    Sheet s;
    if (status != "ok") {
        if (status.empty() || status == "loading")
            return {};
        s.text(jstr(y, "text"), jstr(y, "title"));
        if (jbool(y, "canRetry"))
            s.actions({{"Try Again", [] { call("yearOnRecordOpen"); }}});
        return s.out;
    }
    const Json &pages = jget(y, "pages");
    if (m_at >= int(pages.size())) {
        s.text("Now share the love. Choose a line to share it.", "Thanks for listening.");
        Block lines{.kind = BlockKind::Facts, .id = "lines"};
        for (const Json &p : pages)
            lines.facts.push_back({jstr(p, "eyebrow"), {Span{jstr(p, "fact"), [p](bool) { popUpMenu(mouse(), shareMenu(p)); }}}});
        s.out.push_back(std::move(lines));
        return s.out;
    }
    const Json &p = pages[size_t(m_at)];
    const std::string kind = jstr(p, "kind");
    const auto shares = [&](const Json &rows, const char *name) {
        std::vector<std::pair<std::string, Rich>> f;
        for (const Json &r : asArray(rows)) {
            std::string bar;
            for (int i = 0; i < std::max(1, jint(r, "share") * 30 / 100); ++i)
                bar += "■";
            f.push_back({jstr(r, name), {{std::format("{} {}%", bar, jint(r, "share"))}}});
        }
        return f;
    };
    // Every page starts with its picture (a person, a record), its headline and the lines about it.
    Block top{.kind = BlockKind::Head, .id = "head", .image = jstr(p, "image"), .kindLine = jstr(p, "eyebrow"), .icon = Icon::Album};
    top.name = kind == "topArtist" || kind == "yourComposer" || kind == "creditedPerformer" ? jstr(p, "name") : kind == "biggestMonth" ? jstr(p, "month") + " " + words(p, "headline") : words(p, "headline");
    if (kind == "topTracks" || kind == "forNext") {
        const Json first = kind == "forNext" ? jget(p, "album") : asArray(jget(p, "tracks")).empty() ? Json::object() : jget(p, "tracks")[0];
        top.name = jstr(first, "title");
        top.image = jstr(first, "image");
        top.lines.push_back({{jstr(first, "artist") + (kind == "forNext" && !words(p, "year").empty() ? ", " + words(p, "year") : "")}});
        if (kind == "forNext")
            top.lines.push_back({{words(p, "headline")}});
    }
    if (kind == "timeWellSpent")
        top.lines.push_back({{jstr(p, "minutesText") + " " + jstr(p, "unit")}});
    for (const char *key : {"line", "time", "share", "comparison", "discography", "hook", "summary", "reason", "streak", "days", "through", "began"})
        if (const std::string t = words(p, key); !t.empty())
            top.lines.push_back({{t}});
    if (top.image.empty())
        for (const char *list : {"albums", "top", "performers", "groups", "tiles"})
            for (const Json &r : asArray(jget(p, list))) {
                if (top.image.empty())
                    top.image = jstr(r, "image");
                for (const Json &a : asArray(jget(r, "albums")))
                    if (top.image.empty())
                        top.image = jstr(a, "image");
            }
    s.out.push_back(std::move(top));

    if (kind == "opening") {
        std::string lines;
        for (const Json &l : asArray(jget(p, "lines")))
            lines += (lines.empty() ? "" : "\n") + words(l);
        s.text(lines);
        s.covers(jget(p, "albums"));
    } else if (kind == "timeWellSpent" || kind == "biggestMonth") {
        const Json &cal = jget(p, "calendar");
        std::map<std::pair<int, int>, std::set<int>> months;
        if (const int m = jint(cal, "month"); m >= 1 && m <= 12)
            months[{jint(cal, "year"), m}];
        for (const Json &d : asArray(jget(cal, "played"))) {
            int yy, mm, dd;
            if (d.is_number() && !months.empty())
                months.begin()->second.insert(d.get<int>());
            else if (d.is_string() && std::sscanf(d.get<std::string>().c_str(), "%d-%d-%d", &yy, &mm, &dd) == 3 && mm >= 1 && mm <= 12)
                months[{yy, mm}].insert(dd);
        }
        std::vector<std::pair<std::string, Rich>> f;
        for (const auto &[at, days] : months)
            f.push_back({kMonths[at.second - 1], {{monthLine(at.first, at.second, days)}}});
        s.facts(std::move(f), "Days with music");
        s.covers(jget(p, "albums"));
        s.text(words(p, "note"));
    } else if (kind == "topArtist") {
        Json played = Json::array();
        for (const Json &a : asArray(jget(p, "albums")))
            if (jbool(a, "played"))
                played.push_back(a);
        s.covers(played, "Albums you played");
        s.text(words(p, "also"));
    } else if (kind == "yourComposer") {
        for (const Json &f : asArray(jget(p, "performers")))
            s.covers(jget(f, "albums"), jstr(f, "name") + (jstr(f, "time").empty() ? "" : ", " + jstr(f, "time")));
        if (const Json &o = jget(p, "others"); !jstr(o, "name").empty())
            s.text(jstr(o, "detail"), jstr(o, "name") + (jstr(o, "time").empty() ? "" : ", " + jstr(o, "time")));
    } else if (kind == "creditedPerformer") {
        for (const Json &g : asArray(jget(p, "groups")))
            s.covers(jget(g, "albums"), words(g, "label"));
    } else if (kind == "genres") {
        auto f = shares(jget(p, "top"), "name");
        for (auto &x : shares(jget(p, "rest"), "name"))
            f.push_back(std::move(x));
        if (jint(p, "othersShare") > 0)
            f.push_back(shares(Json::array({Json{{"name", "Others"}, {"share", jint(p, "othersShare")}}}), "name")[0]);
        s.facts(std::move(f));
        Json records = Json::array();
        for (const Json &g : asArray(jget(p, "top")))
            if (!jstr(g, "album").empty())
                records.push_back({{"title", jstr(g, "album")}, {"artist", jstr(g, "artist")}, {"image", jstr(g, "image")}, {"note", jstr(g, "name")}});
        s.covers(records);
    } else if (kind == "shelf") {
        // A month opens the records that came in it.
        Json records = Json::array();
        std::string month;
        for (const Json &t : asArray(jget(p, "tiles"))) {
            if (jstr(t, "month").empty()) {
                records.push_back(t);
                continue;
            }
            s.covers(records, month);
            records = Json::array();
            month = jstr(t, "month");
        }
        s.covers(records, month);
    } else if (kind == "soundOfYourYear") {
        auto f = shares(jget(p, "bars"), "label");
        size_t i = 0;
        for (const Json &b : asArray(jget(p, "bars"))) {
            std::string parts;
            for (const Json &x : asArray(jget(b, "parts")))
                if (jint(x, "share") > 0)
                    parts += (parts.empty() ? "" : ", ") + std::format("{} {}%", jstr(x, "label"), jint(x, "share"));
            if (!parts.empty())
                f[i].second[0].text += "\n" + parts;
            ++i;
        }
        s.facts(std::move(f));
        s.text(words(p, "note"));
    } else if (kind == "topTracks") {
        if (jbool(p, "canSave"))
            s.actions({once("play", "yearOnRecordPlay", "Play", "-"), once("playlist", "yearOnRecordSavePlaylist", "Save as Playlist", "saved")});
        s.out.push_back({.kind = BlockKind::Tracks, .id = "tracks", .rows = asArray(jget(p, "tracks")), .columns = {{"", 30, [](const Json &t) { return std::to_string(jint(t, "rank")); }, {}, teFlushRight},
                                                                                                                {"Title", 180, [](const Json &t) { return jstr(t, "title"); }},
                                                                                                                {"Artist", 130, [](const Json &t) { return jstr(t, "artist"); }},
                                                                                                                {"", 80, [](const Json &t) { return words(t, "plays"); }, {}, teFlushRight}}});
    } else if (kind == "forNext") {
        if (jbool(p, "canAdd"))
            s.actions({once("listenLater", "yearOnRecordListenLater", "Add to Listen Later", "added")});
    } else if (kind == "endCredits") {
        std::vector<std::pair<std::string, Rich>> f;
        for (const Json &r : asArray(jget(p, "rows")))
            f.push_back({jstr(r, "role"), {{jstr(r, "name")}}});
        s.facts(std::move(f));
        for (const Json &m : asArray(jget(p, "months"))) {
            std::string list;
            for (const Json &t : asArray(jget(m, "tracks")))
                list += (list.empty() ? "" : "\n") + jstr(t, "title") + (jstr(t, "artist").empty() ? "" : " by " + jstr(t, "artist"));
            s.text(list, jstr(m, "month"));
        }
    } else {   // soundedLike, startToFinish, topAlbums, and pages a later Core adds
        s.covers(jget(p, "albums"));
    }
    if (jint(p, "more") > 0 && kind != "topArtist")
        s.text(std::format("and {} more", jint(p, "more")));
    return s.out;
}

} // namespace loom::macos9
