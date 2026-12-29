#include "Info.h"

#include "AlbumParts.h"
#include "App.h"
#include "Dialog.h"
#include "Pages.h"
#include "Preferences.h"
#include "Queue.h"
#include "Sheets.h"

#include "base/Strings.h"
#include "daemon2/Ipc.h"

#include <algorithm>
#include <format>
#include <map>
#include <memory>

namespace loom::macos9 {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;

namespace {

void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }
Rich plain(std::string s) { return {{std::move(s)}}; }

const int kHead = 34, kWave = 46;

std::string pageName(const std::string &type)
{
    static const std::map<std::string, std::string> names = {{"Nowplaying", "Now Playing"}, {"Lyrics", "Lyrics"}, {"Clean", "Artist Photo"}, {"Composition", "Composition"},
                                                             {"Review", "Review"}, {"Bio", "Biography"}, {"Credits", "Credits"}, {"Disc", "Disc Art"}};
    const auto it = names.find(type);
    return it == names.end() ? type : it->second;
}

Span link(const Json &row, const std::string &kind)
{
    Span s{firstOf(row, {"name", "title"})};
    if (!jstr(row, "key").empty() || !jstr(row, "oid").empty())
        s.run = [row, kind](bool apart) { openItem(row, kind, apart); };
    return s;
}

Rich people(const Json &rows)
{
    Rich out;
    for (const Json &p : asArray(rows)) {
        if (const std::string and_ = between(rows); !out.empty() && !and_.empty())
            out.push_back({and_});
        out.push_back(joiner(p) ? Span{jstr(p, "name")} : link(p, "artist"));
    }
    return out;
}

// Roon's texts with who wrote them, and whom they mention.
void addTexts(std::vector<Block> &out, const Json &texts, const std::string &title)
{
    int n = 0;
    for (const Json &t : asArray(texts)) {
        Block b{.kind = Block::Kind::Text, .id = title + std::to_string(n++), .title = title + (jstr(t, "language").empty() || asArray(texts).size() < 2 ? "" : " (" + jstr(t, "language") + ")"), .text = plain(jstr(t, "text"))};
        if (!jstr(t, "author").empty() || !jstr(t, "source").empty())
            b.text.push_back({"\n\n" + (jstr(t, "author").empty() ? jstr(t, "source") : jstr(t, "author") + (jstr(t, "source").empty() ? "" : ", " + jstr(t, "source")))});
        bool first = true;
        for (const Json &m : asArray(jget(t, "mentions"))) {
            b.text.push_back({std::exchange(first, false) ? "\n\nMentioned: " : ", "});
            b.text.push_back(link(m, jstr(m, "kind").empty() ? "artist" : jstr(m, "kind")));
        }
        out.push_back(std::move(b));
    }
}

// The pages in their order; the disc's art is offered even where the list is from before it.
Json allPages()
{
    Json pages = asArray(Backend::get().prop("nowPlayingPages"));
    if (std::none_of(pages.begin(), pages.end(), [](const Json &p) { return jstr(p, "type") == "Disc"; }))
        pages.push_back(Json{{"type", "Disc"}, {"bg", "Blur"}, {"checked", false}});
    return pages;
}

void customize()
{
    auto d = std::make_unique<Dialog>("Customize Now Playing", 300, 280);
    Dialog *raw = d.get();
    auto *list = raw->add<CheckList>();
    static const std::pair<const char *, const char *> more[] = {{"nowPlayingLyrics", "Show lyrics on Now Playing"}, {"nowPlayingFormat", "Show the track's format"}};
    const auto fill = [list] {
        std::vector<CheckList::Line> lines;
        for (const Json &p : allPages())
            lines.push_back({pageName(jstr(p, "type")), "page", jbool(p, "checked") ? 1 : 0});
        for (const auto &[key, text] : more) {
            const Json &v = Backend::get().prop(key);
            lines.push_back({text, "", v.is_boolean() && v.get<bool>() ? 1 : 0});
        }
        lines.push_back({"Show the album’s pictures in turn", "", jbool(Backend::get().prop("prefs"), "nowPlayingRotateArt") ? 1 : 0});
        list->set(std::move(lines));
    };
    list->toggle = [](int i) {
        Json pages = allPages();
        if (size_t(i) < pages.size()) {
            pages[size_t(i)]["checked"] = !jbool(pages[size_t(i)], "checked");
            call("setSetting", Json{{"key", "nowPlayingPages"}, {"value", pages}});
        } else if (size_t(i) - pages.size() == std::size(more)) {
            call("setSetting", Json{{"key", "prefs.nowPlayingRotateArt"}, {"value", !jbool(Backend::get().prop("prefs"), "nowPlayingRotateArt")}});
        } else {
            const char *key = more[size_t(i) - pages.size()].first;
            const Json &v = Backend::get().prop(key);
            call("setSetting", Json{{"key", key}, {"value", !(v.is_boolean() && v.get<bool>())}});
        }
    };
    raw->framed = {list};
    raw->button("Done", {});
    const auto move = [list](int by) {
        return [list, by] {
            Json pages = allPages();
            const int at = list->current(), to = at + by;
            if (at < int(pages.size()) && to >= 0 && to < int(pages.size())) {
                std::swap(pages[size_t(at)], pages[size_t(to)]);
                list->setCurrent(to);
                call("setSetting", Json{{"key", "nowPlayingPages"}, {"value", pages}});
            }
            return false;
        };
    };
    raw->sideButton("Move Up", move(-1));
    raw->sideButton("Move Down", move(1));
    raw->arrange = [list](Rect r) { list->place(r); };
    raw->watch({"nowPlayingPages", "nowPlayingLyrics", "nowPlayingFormat", "prefs"}, fill);
    fill();
    App::get().show(std::move(d));
    raw->focus(list);
}

} // namespace

// ---- a window of blocks

BlockWindow::BlockWindow(const std::string &title, const Rect &where, std::set<std::string> props, std::function<std::vector<Block>()> blocks, std::string empty)
    : Window(Kind::Document, title, where), m_props(std::move(props)), m_blocks(std::move(blocks))
{
    minWidth = 260;
    minHeight = 140;
    m_page = add<Page>();
    m_page->empty = std::move(empty);
    Backend::get().changed.connect(m_life, [this](const std::set<std::string> &names) {
        if (std::any_of(m_props.begin(), m_props.end(), [&](const std::string &p) { return names.contains(p); }))
            refresh();
    });
    focus(m_page);
    refresh();
}

void BlockWindow::refresh() { m_page->set(m_blocks()); }

BlockWindow::~BlockWindow()
{
    if (closed)
        closed();
}

void BlockWindow::layout()
{
    const Rect r = size();
    m_page->place(rect(0, 0, r.right, r.bottom - 15));
}

std::vector<Block> signalPathBlocks()
{
    const Json &path = Backend::get().prop("signalPath");
    std::vector<Block> out;
    for (const Json &e : asArray(jget(path, "endpoints"))) {
        if (jstr(e, "label").empty() && asArray(jget(e, "stages")).empty())
            continue;   // nothing plays there
        Block b{.kind = Block::Kind::Facts, .id = jstr(e, "id"), .title = jstr(e, "name") + (jstr(e, "label").empty() ? "" : ": " + jstr(e, "label"))};
        for (const Json &s : asArray(jget(e, "stages"))) {
            Rich text = plain(jstr(s, "subtitle"));
            if (const std::string how = jstr(s, "label"); !how.empty())
                text[0].text += (text[0].text.empty() ? "" : ", ") + base::toLowerAscii(how);
            if (const std::string more = jstr(s, "learnMore"); !more.empty()) {
                if (!text[0].text.empty())
                    text.push_back({"  "});
                text.push_back({"Learn more", [title = jstr(s, "title"), more](bool) { ask(title, more, {{"OK"}}, false); }});
            }
            b.facts.emplace_back(jstr(s, "title"), std::move(text));
        }
        if (jdouble(e, "processingSpeed") > 0)
            b.facts.emplace_back("Processing speed", plain(std::format("{:.1f}x", jdouble(e, "processingSpeed"))));
        if (jbool(e, "clipping"))
            b.facts.emplace_back("Clipping", plain("The signal is too loud for this output."));
        out.push_back(std::move(b));
    }
    if (jint(path, "dropoutCount") > 0)
        out.push_back({.kind = Block::Kind::Text, .id = "dropouts", .text = plain(std::format("{} {}", jint(path, "dropoutCount"), jint(path, "dropoutCount") == 1 ? "dropout" : "dropouts"))});
    return out;
}

bool neverBackedUp()
{
    const Json &b = Backend::get().prop("backups");
    return b.is_object() && b.contains("restoreSupported") && asArray(jget(b, "schedules")).empty() && jdouble(jget(b, "immediate"), "lastSuccessMs") <= 0;
}

int needAttention()
{
    const Backend &b = Backend::get();
    return jint(b.prop("alerts"), "count") + (jstr(b.prop("updates"), "status") == "available") + neverBackedUp();
}

std::vector<Block> activityBlocks()
{
    std::vector<Block> out;
    const Backend &b = Backend::get();
    const Json &alerts = b.prop("alerts");
    if (jstr(b.prop("updates"), "status") == "available") {
        out.push_back({.kind = Block::Kind::Text, .id = "update", .title = "Update available", .text = plain("A software update is available for one or more of your devices.")});
        out.push_back({.kind = Block::Kind::Buttons, .id = "doupdate", .actions = {{"View Details", [] { preferences("About"); }}}});
    }
    if (neverBackedUp()) {
        out.push_back({.kind = Block::Kind::Text, .id = "backups", .title = "You haven't backed up your Roon Server yet!", .text = plain("Regular backups keep your playlists, tags, edits, and play history safe.")});
        out.push_back({.kind = Block::Kind::Buttons, .id = "dobackups", .actions = {{"Set Up Backups", [] { preferences("Backups"); }}}});
    }
    int n = 0;
    for (const Json &a : asArray(jget(alerts, "items"))) {
        std::string text = jstr(a, "text");
        if (const Json &p = jget(a, "progress"); jint(p, "total") > 0)
            text += (text.empty() ? "" : "\n") + std::format("{} of {}", jint(p, "done"), jint(p, "total"));
        if (!jstr(a, "detail").empty())
            text += "\n" + jstr(a, "detail");
        if (jbool(a, "complete"))
            text += "\nCompleted";
        const std::string severity = jstr(a, "severity");
        out.push_back({.kind = Block::Kind::Text, .id = "alert" + (jstr(a, "id").empty() ? std::to_string(n++) : jstr(a, "id")),
                       .title = (severity == "error" ? "Error: " : severity == "warning" ? "Attention: " : "") + jstr(a, "title"), .text = plain(text)});
        if (jstr(a, "kind") == "bgworkStale")
            out.push_back({.kind = Block::Kind::Buttons, .id = "dostale", .actions = {{"Change Schedule", [] { preferences("Library"); }}, {"Remind Me Later", [] { call("alertsSnooze"); }}}});
        else if (const Json &act = jget(a, "action"); !jstr(act, "label").empty())
            out.push_back({.kind = Block::Kind::Buttons, .id = "do" + out.back().id, .actions = {{capitals(jstr(act, "label")), [url = jstr(act, "url"), target = jstr(act, "target")] {
                               if (!url.empty())
                                   openInBrowser(url);
                               else
                                   preferences(capitals(target.substr(target.find('/') + 1)));
                           }}}});
    }
    if (const std::string next = jstr(jget(alerts, "nextScheduled"), "text"); !next.empty())
        out.push_back({.kind = Block::Kind::Text, .id = "next", .title = "Background work", .text = plain(next)});
    const Json &exports = b.prop("exports");
    Block list{.kind = Block::Kind::Facts, .id = "exports", .title = "Exports"};
    bool paused = false;
    for (const char *group : {"failed", "active", "completed"})
        for (const Json &r : asArray(jget(exports, group))) {
            paused = paused || jstr(r, "statusText") == "Paused";
            const std::string progress = jstr(r, "progressText"), failed = jstr(r, "failedText");
            list.facts.emplace_back(jstr(r, "statusText").empty() ? "Done" : jstr(r, "statusText"),
                                    plain(jstr(r, "location") + (progress.empty() ? "" : "\n" + progress) + (failed.empty() ? "" : "\n" + failed)));
        }
    if (list.facts.empty()) {
        out.push_back({.kind = Block::Kind::Text, .id = "exports", .title = "Exports", .text = plain("No current exports.")});
    } else {
        out.push_back(std::move(list));
        out.push_back({.kind = Block::Kind::Buttons, .id = "exportButtons", .actions = {
                           {"Pause All", [] { call("exportPauseAll"); }, jbool(exports, "isActive")},
                           {"Resume All", [] { call("exportResumeAll"); }, paused || !asArray(jget(exports, "failed")).empty()},
                           {"Clean Up", [] { call("exportCleanUp"); }, !asArray(jget(exports, "completed")).empty()}}});
    }
    return out;
}

std::vector<Block> messageBlocks()
{
    std::vector<Block> out;
    const Json &m = Backend::get().prop("coreMessages");
    const auto call = [](const char *method, const std::string &oid) { Backend::get().call(method, Json{{"oid", oid}}); };
    const auto add = [&](const Json &x, const char *part) {
        const Json &t = jget(x, part);
        const std::string oid = jstr(x, "oid"), url = jstr(t, "actionUrl"), label = jstr(t, "actionLabel");
        if (!t.is_object() || (jstr(t, "title").empty() && jstr(t, "body").empty()))
            return;
        out.push_back({.kind = Block::Kind::Text, .id = part + oid, .title = jstr(t, "title") + (jbool(x, "isNew") ? " (New)" : ""), .text = plain(jstr(t, "body"))});
        Block b{.kind = Block::Kind::Buttons, .id = std::string("do") + part + oid};
        if (!url.empty())
            b.actions.push_back({label.empty() ? "Open" : label, [=] {
                                     openInBrowser(url);
                                     call("messageEngaged", oid);
                                 }});
        b.actions.push_back({"Dismiss", [=] { call("messageDismiss", oid); }});
        out.push_back(std::move(b));
    };
    add(jget(m, "hero"), "hero");
    for (const Json &x : asArray(jget(m, "items")))
        add(x, "notification");
    return out;
}

// ---- the waveform: how loud the track is over its length, what has been played darker. A click goes there.

class Waveform : public View {
public:
    using View::View;

    void set(const Json &wave, int length)
    {
        m_points.clear();
        for (const Json &p : asArray(jget(wave, "points")))
            m_points.push_back(p.is_number() ? UInt8(std::clamp(p.get<int>(), 0, 255)) : 0);
        m_length = length;
        m_played = -1;
        redraw();
    }
    bool any() const { return !m_points.empty(); }

    void tick(double second)
    {
        const int x = m_length > 0 ? int(second / m_length * widthOf(frame)) : 0;
        if (x == m_played || !shown())
            return;
        m_played = x;
        draw();
    }

    void paint() override
    {
        const int w = widthOf(frame), h = heightOf(frame) - 4;
        EraseRect(&frame);
        const RGBColor played = {0x3333, 0x3333, 0x9999}, rest = {0x9999, 0x9999, 0x9999};
        for (int x = 0; x + 1 < w && any(); x += 3) {
            // The loudest of the points that fall on this bar.
            const size_t from = size_t(x) * m_points.size() / size_t(w), to = std::max(from + 1, size_t(x + 3) * m_points.size() / size_t(w));
            UInt8 most = 0;
            for (size_t i = from; i < std::min(to, m_points.size()); ++i)
                most = std::max(most, m_points[i]);
            const int bar = std::max(2, most * h / 255);
            RGBForeColor(x < m_played ? &played : &rest);
            const Rect r = box(frame.left + x, frame.top + 2 + (h - bar) / 2, 2, bar);
            PaintRect(&r);
        }
        ForeColor(blackColor);
    }

    bool click(const EventRecord &, Point p) override
    {
        if (any() && m_length > 0 && jbool(App::get().zone(), "canSeek"))
            call("seek", Json{{"seconds", (p.h - frame.left) * m_length / std::max(1, widthOf(frame))}, {"zone", jstr(App::get().zone(), "id")}});
        return true;
    }

private:
    std::vector<UInt8> m_points;
    int m_length = 0, m_played = -1;
};

// ---- Now Playing

NowPlayingWindow::NowPlayingWindow(const Rect &where) : Window(Kind::Document, "Now Playing", where)
{
    minWidth = 340;
    minHeight = 240;
    m_which = add<PopUp>([this](int i) { choose(i); });
    m_turn.setCallback([this] {
        ++m_picture;
        refresh();
        cycle();
    });
    m_turn.setSingleShot(true);
    m_customize = add<Button>("Customize…", [] { customize(); });
    m_customize->help = "Choose what this window shows.";
    m_wave = add<Waveform>();
    m_wave->help = "How loud the track is over its length. Click to go to that place.";
    m_wave->show(false);
    m_page = add<Page>();
    m_page->empty = "Nothing is playing.";
    focus(m_page);
    Backend &b = Backend::get();
    call("nowPlayingDetails", Json{{"on", true}});
    b.state.lyricsDataChanged.connect(m_life, [this](const std::string &, const std::string &, const std::string &) {
        readLyrics();
        refresh();
    });
    b.state.positionChanged.connect(m_life, [this] { tick(); });
    b.changed.connect(m_life, [this](const std::set<std::string> &names) {
        for (const char *p : {"nowPlaying", "currentZone", "zones", "nowPlayingPages", "nowPlayingInfo", "nowPlayingFile", "nowPlayingBio", "nowPlayingArtist", "lyricsCredit", "waveform", "albumImages", "prefs"})
            if (names.contains(p)) {
                refresh();
                break;
            }
    });
    m_queue.setModel("queue");
    m_queue.reset.connect(m_life, [this] { refresh(); });
    m_queue.changed.connect(m_life, [this](int from, int to) {
        if (const int now = jint(Backend::get().prop("queueInfo"), "currentIndex"); from <= now && now <= to)
            refresh();
    });
    readLyrics();
    refresh();
}

NowPlayingWindow::~NowPlayingWindow()
{
    m_life.reset();
    call("nowPlayingDetails", Json{{"on", false}});
    if (!m_picturesOf.empty())
        call("albumImagesClear");
}

void NowPlayingWindow::choose(int page)
{
    if (page < 0 || page >= int(m_pages.size()))
        return;
    m_shown = m_pages[size_t(page)];
    m_page->restart();
    m_line = -1;
    refresh();
    tick();
}

bool NowPlayingWindow::otherKey(char c)
{
    if (c != kLeftArrowCharCode && c != kRightArrowCharCode)
        return false;
    choose(int(std::find(m_pages.begin(), m_pages.end(), m_shown) - m_pages.begin()) + (c == kLeftArrowCharCode ? -1 : 1));
    return true;
}

std::vector<Picture> NowPlayingWindow::pictures() const
{
    std::vector<Picture> out;
    const Json &all = Backend::get().prop("albumImages");
    if (m_picturesOf.empty() || jstr(all, "oid") != m_picturesOf)
        return out;
    for (const Json &i : asArray(jget(all, "images")))
        if (const std::string url = jstr(i, "url"); !url.empty())
            out.push_back({url, jstr(i, "title"), jstr(i, "subtitle").empty() ? jstr(i, "format") : jstr(i, "subtitle")});
    return out;
}

// The album's pictures take turns, only while somebody can see them.
void NowPlayingWindow::cycle()
{
    const Json &prefs = Backend::get().prop("prefs");
    if (!jbool(prefs, "nowPlayingRotateArt") || m_shown != "Nowplaying" || IsWindowCollapsed(ref()) || pictures().size() < 2)
        m_turn.stop();
    else if (!m_turn.isActive())
        m_turn.start(std::max(3000, jint(prefs, "nowPlayingRotateArtSpeed") > 0 ? jint(prefs, "nowPlayingRotateArtSpeed") : 22000));
}

void NowPlayingWindow::readLyrics()
{
    const daemon2::DaemonState &s = Backend::get().state;
    m_lines = client2::parseLrc(s.lastLyricsLrc());
    if (m_lines.empty())
        for (const std::string &l : base::split(s.lastLyricsPlain(), '\n'))
            m_lines.push_back({-1, base::trimmed(l)});
    while (!m_lines.empty() && m_lines.back().text.empty())
        m_lines.pop_back();
    m_line = -1;
}

void NowPlayingWindow::refresh()
{
    std::vector<std::string> pages, names;
    for (const Json &p : asArray(Backend::get().prop("nowPlayingPages")))
        if (jbool(p, "checked"))
            pages.push_back(jstr(p, "type"));
    if (pages.empty())
        pages = {"Nowplaying"};
    if (std::find(pages.begin(), pages.end(), m_shown) == pages.end())
        m_shown = pages.front();
    m_pages = pages;
    for (const std::string &p : m_pages)
        names.push_back(pageName(p));
    m_which->set(names, int(std::find(m_pages.begin(), m_pages.end(), m_shown) - m_pages.begin()));
    const Json playing = jget(App::get().zone(), "nowPlaying");
    if (const std::string track = jstr(playing, "title") + "\n" + jstr(playing, "album"); track != m_track) {
        m_track = track;
        m_page->restart();
    }
    if (const std::string album = jstr(jget(Backend::get().prop("nowPlayingFile"), "album"), "oid"); album != m_picturesOf || (!album.empty() && jstr(Backend::get().prop("albumImages"), "oid").empty())) {   // or the Images dialog was done with its own
        m_picturesOf = album;
        m_picture = 0;
        if (!album.empty())
            call("albumImages", Json{{"oid", album}});
    }
    cycle();
    const bool was = m_wave->any();
    m_wave->set(Backend::get().prop("waveform"), int(jdouble(playing, "length")));
    if (was != m_wave->any()) {
        m_wave->show(m_wave->any());
        layout();
        const Rect all = size();
        InvalWindowRect(ref(), &all);
    }
    m_page->set(blocks());
    tick();
}

void NowPlayingWindow::tick()
{
    const double at = Backend::get().state.position();
    m_wave->tick(at);
    if (m_shown != "Lyrics" || m_lines.empty() || m_lines.front().time < 0)
        return;
    if (const int line = client2::lyricIndexAt(m_lines, at); line != m_line) {
        m_line = line;
        m_page->set(blocks());
        if (line >= 0)
            m_page->revealRow("lyrics", std::to_string(line), false);
    }
}

Chosen NowPlayingWindow::chosen() const
{
    const Json &file = Backend::get().prop("nowPlayingFile");
    const std::string oid = jstr(file, "trackOid").empty() ? jstr(Backend::get().prop("nowPlayingInfo"), "oid") : jstr(file, "trackOid");
    if (oid.empty())
        return {};
    return {.kind = "track", .oids = {oid}, .hint = Json{{"context", "nowPlaying"}}};
}

std::vector<Block> NowPlayingWindow::blocks() const
{
    const Backend &b = Backend::get();
    const Json zone = App::get().zone(), playing = jget(zone, "nowPlaying");
    const Json &info = b.prop("nowPlayingInfo"), &file = b.prop("nowPlayingFile"), &album = jget(file, "album");
    std::vector<Block> out;
    if (jstr(playing, "title").empty())
        return out;
    const auto nothing = [&](const char *text) { out.push_back({.kind = Block::Kind::Text, .id = "none", .text = plain(text)}); };
    if (m_shown == "Lyrics") {
        if (m_lines.empty()) {
            nothing("No lyrics for this track.");
            return out;
        }
        Block l{.kind = Block::Kind::Tracks, .id = "lyrics"};
        for (size_t i = 0; i < m_lines.size(); ++i)
            l.rows.push_back(Json{{"oid", std::to_string(i)}, {"text", m_lines[i].text}, {"now", int(i) == m_line}});
        l.columns = {{"", 200, [](const Json &r) { return jstr(r, "text"); }, {}, teCenter}};
        l.bold = [](const Json &r) { return jbool(r, "now"); };
        l.open = [this](const Json &r, bool) {
            const auto i = base::parseInt32(jstr(r, "oid"));
            if (i && size_t(*i) < m_lines.size() && m_lines[size_t(*i)].time >= 0)
                call("seek", Json{{"seconds", int(m_lines[size_t(*i)].time)}, {"zone", jstr(App::get().zone(), "id")}});
        };
        out.push_back(std::move(l));
        const Json &by = b.prop("lyricsCredit");
        if (const std::string who = jstr(by, "author"); !who.empty())
            out.push_back({.kind = Block::Kind::Text, .id = "by", .text = plain("Written by " + who + (jstr(by, "publisher").empty() ? "" : " (" + jstr(by, "publisher") + ")") + "\nLyrics Licensed & Provided by LyricFind")});
        return out;
    }
    if (m_shown == "Credits") {
        std::vector<std::pair<std::string, Block>> sections;
        for (const Json &c : asArray(jget(file, "credits"))) {
            const std::string s = jstr(c, "section");
            auto at = std::find_if(sections.begin(), sections.end(), [&](const auto &x) { return x.first == s; });
            if (at == sections.end())
                at = sections.insert(at, {s, Block{.kind = Block::Kind::Facts, .id = "credits" + s, .title = s.empty() ? "Credits" : s}});
            at->second.facts.emplace_back(jstr(c, "role"), Rich{link(c, "artist")});
        }
        for (auto &x : sections)
            out.push_back(std::move(x.second));
        Block release{.kind = Block::Kind::Facts, .id = "release", .title = "Release information"};
        for (const Json &r : asArray(jget(file, "releaseInformation")))
        {
            Rich what = plain(jstr(r, "name"));
            if (jbool(r, "label"))
                what[0].run = [label = jstr(r, "name")](bool apart) { openItem(Json{{"key", label}, {"title", label}}, "label", apart); };
            release.facts.emplace_back(jstr(r, "role"), std::move(what));
        }
        if (!release.facts.empty())
            out.push_back(std::move(release));
        if (out.empty())
            nothing("No credits for this track.");
        return out;
    }
    if (m_shown == "Bio" || m_shown == "Clean") {
        const Json &artist = b.prop("nowPlayingArtist"), &bio = b.prop("nowPlayingBio");
        Block head{.kind = Block::Kind::Head, .id = "artist", .image = jstr(artist, "image"), .name = jstr(artist, "name"), .icon = Icon::Artist};
        const bool group = jbool(artist, "isGroup"), dead = !jstr(artist, "died").empty();
        if (const std::string born = jstr(artist, "born"); !born.empty())
            head.lines.push_back(plain((group ? "Formed " : "Born ") + born + (dead || jstr(artist, "agedText").empty() ? "" : " " + jstr(artist, "agedText"))));
        if (!jstr(artist, "from").empty())
            head.lines.push_back(plain("From " + jstr(artist, "from")));
        if (dead)
            head.lines.push_back(plain((group ? "Disbanded " : "Died ") + jstr(artist, "died") + (jstr(artist, "agedText").empty() ? "" : " " + jstr(artist, "agedText")) + (jstr(artist, "diedPlace").empty() ? "" : ", " + jstr(artist, "diedPlace"))));
        if (!jstr(artist, "aka").empty())
            head.lines.push_back(plain("Also known as " + jstr(artist, "aka")));
        if (const std::string image = head.image; !image.empty())
            head.press = [image, name = head.name] { showPicture(image, name); };
        Rich web;
        for (const Json &l : asArray(jget(artist, "links")))
            if (const std::string url = jstr(l, "url"), text = jstr(l, "name").empty() ? jstr(l, "label") : jstr(l, "name"); !url.empty()) {
                if (!web.empty())
                    web.push_back({", "});
                web.push_back({text.empty() ? "Link" : text, [url](bool) { openInBrowser(url); }});
            }
        if (!web.empty()) {
            web.insert(web.begin(), Span{"Around the web: "});
            head.lines.push_back(std::move(web));
        }
        head.actions.push_back({"Open Artist", [artist] { openItem(artist, "artist", false); }, !jstr(artist, "key").empty() || !jstr(artist, "oid").empty()});
        if (const Json performers = asArray(jget(bio, "performers")); performers.size() > 1) {
            Entries names;
            for (size_t i = 0; i < performers.size(); ++i)
                names.push_back({.text = jstr(performers[i], "name"), .run = [i] { call("nowPlayingBioIndex", Json{{"index", i}}); }, .checked = int(i) == jint(bio, "index")});
            head.actions.push_back({"Performers", {}, true, [names] { return names; }});
        }
        out.push_back(std::move(head));
        if (m_shown == "Bio") {
            if (const Json &sources = jget(artist, "bioSources"); !asArray(sources).empty())
                addTexts(out, sources, "Biography");
            else if (!jstr(artist, "bio").empty())
                out.push_back({.kind = Block::Kind::Text, .id = "bio", .title = "Biography", .text = plain(jstr(artist, "bio"))});
            else
                nothing("No biography for this artist.");
        } else {
            // Everybody who plays on the track, with a photo.
            Block all{.kind = Block::Kind::Covers, .id = "photos", .title = "Performers", .rows = Json::array(), .rowKind = "artist"};
            std::vector<Picture> photos;
            for (const Json &p : asArray(jget(file, "performers")))
                if (const std::string photo = jstr(p, "photo").empty() ? jstr(p, "avatar") : jstr(p, "photo"); !photo.empty()) {
                    Json row = p;
                    row["image"] = photo;
                    row["_i"] = photos.size();
                    photos.push_back({photo, jstr(p, "name"), ""});
                    all.rows.push_back(std::move(row));
                }
            all.cell = cellOf;
            all.icon = Icon::Artist;
            all.open = [photos](const Json &r, bool) { showPictures(photos, size_t(jint(r, "_i"))); };
            if (all.rows.size() > 1)
                out.push_back(std::move(all));
        }
        return out;
    }
    if (m_shown == "Composition") {
        const Json &work = jget(info, "composition");
        Block head{.kind = Block::Kind::Head, .id = "work", .image = jstr(playing, "image"), .name = jstr(work, "title").empty() ? jstr(playing, "title") : jstr(work, "title"), .icon = Icon::Work};
        if (Rich who = people(jget(info, "composedBy")); !who.empty()) {
            who.insert(who.begin(), Span{"Composed by "});
            head.lines.push_back(std::move(who));
        }
        if (const std::string key = jstr(album, "workKey"); !key.empty())
            head.actions.push_back({"Open Composition", [key] { App::get().open("work", Json{{"key", key}}); }});
        out.push_back(std::move(head));
        addTexts(out, jget(work, "texts"), "About this composition");
        return out;
    }
    if (m_shown == "Review") {
        Block head{.kind = Block::Kind::Head, .id = "album", .image = jstr(playing, "image"), .name = jstr(playing, "album")};
        out.push_back(std::move(head));
        addTexts(out, jget(album, "reviews"), "About this album");
        if (out.size() == 1)
            nothing("No review for this album.");
        Block about{.kind = Block::Kind::Facts, .id = "about", .title = "Information"};
        for (auto &f : albumFacts(album, jstr(file, "source")))
            if (!f.second.empty() && !f.second[0].text.empty())
                about.facts.push_back(std::move(f));
        if (!about.facts.empty())
            out.push_back(std::move(about));
        return out;
    }
    if (m_shown == "Disc") {
        const std::string image = jstr(file, "discImage"), name = "Disc " + std::to_string(std::max(1, jint(file, "discNumber")));
        if (image.empty()) {
            nothing("No disc art for this album.");
            return out;
        }
        Block disc{.kind = Block::Kind::Head, .id = "disc", .image = image, .name = name};
        disc.lines.push_back(plain(jstr(playing, "album")));
        disc.press = [image, name] { showPicture(image, name); };
        out.push_back(std::move(disc));
        return out;
    }
    // Now Playing itself
    Block head{.kind = Block::Kind::Head, .id = "track", .image = jstr(playing, "image"), .name = jstr(playing, "title")};
    if (const std::vector<Picture> all = pictures(); all.size() > 1) {
        if (jbool(b.prop("prefs"), "nowPlayingRotateArt"))
            head.image = all[m_picture % all.size()].key;
        head.actions.push_back({"Pictures", [all, at = m_picture % all.size()] { showPictures(all, at); }});
    }
    if (const Json docs = asArray(jget(album, "documents")); !docs.empty()) {
        Entries pdfs;
        for (const Json &d : docs)
            pdfs.push_back({.text = firstOf(d, {"title", "name"}).empty() ? "PDF" : firstOf(d, {"title", "name"}), .run = [url = jstr(d, "url")] { openInBrowser(url); }, .enabled = !jstr(d, "url").empty()});
        head.actions.push_back({pdfs.size() == 1 ? "1 PDF" : std::to_string(pdfs.size()) + " PDFs", {}, true, [pdfs] { return pdfs; }});
    }
    if (const std::string key = jstr(info, "albumKey"); !key.empty())
        head.press = [key] { App::get().open("album", Json{{"key", key}}); };
    const Json row = m_queue.row(jget(b.prop("queueInfo"), "currentIndex").is_number() ? jint(b.prop("queueInfo"), "currentIndex") : -1);
    if (jget(row, "available") == Json(false))
        head.lines.push_back(plain("Unavailable"));
    else if (jbool(row, "corrupt"))
        head.lines.push_back(plain("Corrupt"));
    const Json &work = jget(info, "composition");
    if (const std::string title = jstr(work, "title"), key = jstr(work, "key"); !title.empty() && !key.empty() && title != jstr(playing, "title"))
        head.lines.push_back({{title, [key](bool apart) { App::get().open("work", Json{{"key", key}}, apart); }}});
    if (const int parts = jint(row, "partCount"); parts > 1)
        head.lines.push_back({{std::format("Part {} of {}", jint(row, "currentPart"), parts), [id = jstr(row, "id")](bool) { showParts(id); }}});
    Rich who = people(jget(info, "mainPerformers"));
    head.lines.push_back(who.empty() ? plain(jstr(playing, "artist")) : std::move(who));
    if (jbool(info, "favorite") || jbool(info, "banned"))
        head.lines.push_back(plain(jbool(info, "banned") ? "Banned" : "♥ Favorite"));
    if (const std::string key = jstr(info, "albumKey"); !jstr(playing, "album").empty())
        head.lines.push_back({{jstr(playing, "album"), key.empty() ? std::function<void(bool)>() : [key](bool apart) { App::get().open("album", Json{{"key", key}}, apart); }}});
    if (jbool(file, "isShow"))
        head.lines.push_back(plain(jstr(file, "showDate") + (jstr(file, "showLocation").empty() ? "" : ", " + jstr(file, "showLocation"))));
    if (jget(file, "albumInLibrary").is_boolean() && !jbool(file, "albumInLibrary") && !jstr(album, "oid").empty())
        head.actions.push_back({"Add Album to Library", [oid = jstr(album, "oid")] { call("itemAction", Json{{"kind", "album"}, {"oid", oid}, {"action", "addLibrary"}, {"args", Json::object()}}); }});
    if (jbool(row, "fromRadio")) {
        Rich picked{{"Picked by Roon Radio"}};
        if (jbool(b.prop("radioInfo"), "supportsFeedback")) {
            const std::string id = jstr(row, "id");
            const bool liked = jbool(row, "thumbsUp");
            picked[0].text += liked ? ". You like it. " : ": ";
            picked.push_back({liked ? "Take Back" : "I Like It", [id, liked](bool) { call("radioThumb", Json{{"id", id}, {"up", !liked}}); }});
            picked.push_back({", "});
            picked.push_back({"Skip It", [id, title = jstr(row, "title")](bool) { thumbDown(id, title); }});
        }
        head.lines.push_back(std::move(picked));
    }
    out.push_back(std::move(head));
    Block facts{.kind = Block::Kind::Facts, .id = "facts"};
    if (Rich all = people(jget(info, "performedBy")); asArray(jget(info, "performedBy")).size() > asArray(jget(info, "mainPerformers")).size())
        facts.facts.emplace_back("Performed by", std::move(all));
    if (Rich by = people(jget(info, "composedBy")); !by.empty())
        facts.facts.emplace_back("Composed by", std::move(by));
    if (const Json &f = jget(file, "file"); f.is_object()) {
        const Json &wanted = b.prop("nowPlayingFormat");
        const std::string format = jstr(f, "formatText").empty() ? jstr(info, "format") : jstr(f, "formatText");
        if (!format.empty() && !(wanted.is_boolean() && !wanted.get<bool>()))
            facts.facts.emplace_back("Format", plain(format + (jbool(f, "corrupt") ? " (Corrupt)" : "")));
        facts.facts.emplace_back("Dynamic range", Rich{{std::format("{:.1f} LU  ", jdouble(f, "loudnessRange"))}, {"Learn more", [](bool) {
                                     ask("Dynamic range", "Dynamic range measures the difference in volume between the softest and the loudest portions of a track or album. It is most useful when comparing different releases of the same material.", {{"OK"}}, false);
                                 }}});
    }
    if (jint(file, "discNumber") > 0)
        facts.facts.emplace_back("Disc", plain(std::to_string(jint(file, "discNumber"))));
    if (jstr(zone, "mode") == "Channel") {
        const Json &c = jget(zone, "channel");
        for (const auto &[label, name] : {std::pair{"Station", "name"}, {"Now", "title"}, {"", "subtitle"}, {"Location", "location"}})
            if (const std::string text = jstr(c, name), key = jstr(c, "key"); !text.empty()) {
                Rich what = plain(text);
                if (std::string_view(name) == "name" && !key.empty())
                    what[0].run = [key](bool apart) { App::get().open("station", Json{{"key", key}}, apart); };
                facts.facts.emplace_back(label, std::move(what));
            }
        if (const std::string id = firstOf(c, {"oid", "key"}); !id.empty()) {
            const bool mine = jbool(c, "inLibrary");
            facts.facts.emplace_back("", Rich{{mine ? "Remove from My Live Radio" : "Add to My Live Radio", [id, mine](bool) { call("stationLibrary", Json{{"oid", id}, {"add", !mine}}); }}});
        }
    } else if (jstr(zone, "mode").starts_with("AudioInput")) {
        const Json &a = jget(zone, "audioInput");
        facts.facts.emplace_back("Source", Rich{{jstr(a, "displayName") + "  "}, {"Stop", [](bool) { call("stop"); }}});
        for (const char *line : {"threeLine2", "threeLine3"})
            if (!jstr(a, line).empty())
                facts.facts.emplace_back("", plain(jstr(a, line)));
    }
    facts.facts.emplace_back("Signal path", Rich{{jstr(b.prop("signalPath"), "label").empty() ? "None" : jstr(b.prop("signalPath"), "label"), [](bool) { App::get().showInfo("signalPath"); }}});
    out.push_back(std::move(facts));
    return out;
}

void NowPlayingWindow::layout()
{
    const Rect r = size();
    m_which->place(box(12, 7, 150, 20));
    m_customize->place(rect(r.right - 102, 7, r.right - 12, 27));
    const int top = kHead + (m_wave->shown() ? kWave : 0);
    m_wave->place(rect(12, kHead + 4, r.right - 12, kHead + kWave - 4));
    m_page->place(rect(0, top, r.right, r.bottom - 15));
}

void NowPlayingWindow::background()
{
    Window::background();
    const Rect head = rect(-1, -1, size().right + 1, kHead);
    DrawThemeWindowHeader(&head, active() ? kThemeStateActive : kThemeStateInactive);
    if (m_wave->shown()) {
        const Rect white = rect(0, kHead, size().right, kHead + kWave);
        NormalizeThemeDrawingState();
        EraseRect(&white);
    }
}

} // namespace loom::macos9
