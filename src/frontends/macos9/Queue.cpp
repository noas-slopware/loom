#include "Queue.h"

#include "App.h"
#include "Dates.h"
#include "Focus.h"
#include "FormRows.h"
#include "Sheets.h"
#include "Transfer.h"

#include "daemon2/Ipc.h"

#include <format>

namespace loom::macos9 {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;

namespace {

const int kHead = 34, kFoot = 40;

std::string clock(int s) { return s >= 3600 ? std::format("{}:{:02}:{:02}", s / 3600, s / 60 % 60, s % 60) : std::format("{}:{:02}", s / 60, s % 60); }

std::string trackTitle(const Json &r)
{
    std::string t = jstr(r, "title");
    if (const int parts = jint(r, "partCount"); parts > 1)
        t += jint(r, "currentPart") ? std::format(" (Part {} of {})", jint(r, "currentPart"), parts) : std::format(" ({} parts)", parts);
    if (jget(r, "available").is_boolean() && !jbool(r, "available"))
        t += " (Unavailable)";
    else if (jbool(r, "corrupt"))
        t += " (Corrupt)";
    return t;
}

void call(const std::string &method, const Json &args = Json::object()) { App::get().backend.call(method, args); }

std::string namesOf(const Json &of, const char *whom, const char *before)
{
    std::string out;
    for (const Json &p : daemon2::asArray(jget(of, whom)))
        out += (out.empty() ? before : between(jget(of, whom))) + jstr(p, "name");
    return out;
}

} // namespace

// The parts of a performance that is one row in the queue.
void showParts(const std::string &id)
{
    call("queueParts", Json{{"id", id}});
    const ListDialog l = listDialog("Parts", 460, 260, {{"", 32, [](const Json &r) { return std::string(jbool(r, "playing") ? "▶" : ""); }, {}, teCenter},
                                                        {"Part", 230, trackTitle},
                                                        {"Time", 58, [](const Json &r) { return jint(r, "length") > 0 ? clock(jint(r, "length")) : std::string(); }, {}, teFlushRight},
                                                        {"Performed by", 130, [](const Json &r) {
                                                             std::string who;
                                                             for (const Json &p : daemon2::asArray(jget(r, "mainPerformers")))
                                                                 who += (who.empty() ? "" : ", ") + jstr(p, "name");
                                                             return who;
                                                         }}}, false);
    const auto fill = [l, id] {
        const Json &q = App::get().backend.prop("queueParts");
        const bool here = jstr(q, "id") == id;
        l.note->set(!here || jbool(q, "loading") ? "Loading…" : jbool(q, "gone") ? "It is no longer in the queue." : jstr(q, "title") + namesOf(q, "composers", ", by ") + namesOf(q, "performers", ", performed by "));
        l.table->rows.setList(here ? daemon2::asArray(jget(q, "parts")) : Json::array());
    };
    const auto play = [l](const char *how) {
        if (const Json r = chosenRow(l.table); !r.empty())
            call("itemAction", Json{{"kind", "queuePart"}, {"oid", jstr(r, "id")}, {"action", how}, {"args", Json::object()}});
        return false;
    };
    l.table->open = [play](int, bool) { play("playNow"); };
    l.dialog->button("Done", [] {
        call("queuePartsClear");
        return true;
    });
    l.dialog->sideButton("Play Now", [play] { return play("playNow"); });
    l.dialog->needs(l.table);
    l.dialog->sideButton("Play From Here", [play] { return play("playFromHere"); });
    l.dialog->needs(l.table);
    l.dialog->watch(std::set<std::string>{"queueParts"}, fill);
    l.dialog->layout();
    fill();
}

namespace {

const std::pair<const char *, const char *> kReasons[] = {{"dislike", "I Don’t Like This Track"}, {"not_right_now", "I Don’t Want to Hear This Right Now"}, {"bad_for_seed", "Not Related"}, {"bad_for_radio", "Bad for Radio"}, {"holiday", "Holiday Music"}};

} // namespace

void wantSuggestions(bool on)
{
    static int wanted = 0;
    wanted += on ? 1 : -1;
    if (wanted == (on ? 1 : 0))
        call("radioRecommendation", Json{{"on", on}});
}

void askWhy(const std::string &id, const std::string &title)
{
    const auto why = std::make_shared<int>(0);
    showForm("Roon Radio", 340, 236, {}, [why, title](FormDialog &d) {
        std::vector<FormRow> rows{{.kind = FormRow::Kind::Note, .text = "Skipped “" + title + "”. Tell us why:"}};
        for (int i = 0; i < int(std::size(kReasons)); ++i)
            rows.push_back({.kind = FormRow::Kind::Check, .label = kReasons[i].second, .on = *why == i, .radio = true, .toggled = [why, i, d = &d](bool) {
                                *why = i;
                                d->redo();
                            }});
        return rows;
    }, [why, id](FormDialog &d) {
        d.button("Send", [why, id] {
            call("radioFeedback", Json{{"id", id}, {"key", kReasons[*why].first}});
            return true;
        });
        d.cancelButton("Don’t Send");
    });
}

void thumbDown(const std::string &id, const std::string &title)
{
    call("radioThumbDown", Json{{"id", id}});
    askWhy(id, title);
}

namespace {

// Roon Radio's next two, to choose from.
void beTheDj()
{
    wantSuggestions(true);
    showForm("Be the DJ", 420, 190, {"radioRecommendation", "radioInfo"}, [](FormDialog &) {
        const Backend &b = App::get().backend;
        std::vector<FormRow> rows = {head(jstr(b.prop("radioInfo"), "seed").empty() ? "Roon Radio" : jstr(b.prop("radioInfo"), "seed"))};
        Json ids = Json::array();
        for (const Json &i : daemon2::asArray(jget(b.prop("radioRecommendation"), "items"))) {
            if (ids.size() == 2)
                break;
            ids.push_back(jget(i, "id"));
            const std::string title = jstr(i, "workTitle").empty() ? jstr(i, "title") : jstr(i, "workTitle");
            rows.push_back(buttons({{"Add to Queue", [id = jget(i, "id")] { call("radioAddToQueue", Json{{"id", id}}); }}}, "", title + ", " + jstr(i, "artist")));
        }
        if (ids.empty())
            rows.push_back(note("Loading…"));
        else
            rows.push_back(buttons({{"Other Suggestions", [ids] { call("radioPickAnother", Json{{"ids", ids}}); }}}));
        return rows;
    }, [](FormDialog &d) {
        d.button("Done", {});
        d.closed = [] { wantSuggestions(false); };
    });
}

} // namespace

QueueWindow::QueueWindow(Rect where) : Window(Kind::Document, "Queue", where)
{
    minWidth = 340;
    minHeight = 180;
    m_head = add<Label>(kThemeSmallSystemFont);
    m_clear = add<Button>("Clear", [] { App::get().backend.call("clearQueueAuto"); });
    m_more = add<Button>("Queue", nullptr);
    m_more->setMenu([this] { return menu(); });
    m_table = add<Table>(std::vector<Column>{
        {"", 32, [](const Json &r) { return std::string(jstr(r, "kind") == "now" ? "▶" : ""); }, {}, teCenter},
        {"Track", 190, trackTitle},
        {"Time", 58, [](const Json &r) { return jint(r, "length") > 0 ? clock(jint(r, "length")) : std::string(); }, {}, teFlushRight},
        {"Artist", 140, [](const Json &r) { return jstr(r, "artist"); }},
        {"Album", 140, [](const Json &r) { return jstr(r, "album"); }, {}, teFlushLeft, false},
        {"Favorite", 58, [](const Json &r) { return std::string(jbool(r, "favorite") ? "♥" : jbool(r, "banned") ? "Banned" : ""); }, {}, teCenter, false},
        {"Lyrics", 48, [](const Json &r) { return std::string(jbool(r, "hasLyrics") ? "Yes" : ""); }, {}, teCenter, false},
        {"Added By", 90, [](const Json &r) { return jbool(r, "fromRadio") ? "Roon Radio" : jstr(r, "addedBy"); }, {}, teFlushLeft, false},
        {"Played", 130, [](const Json &r) {
             const std::string when = jstr(r, "lastPlayed");
             return when.empty() || jint(r, "playedPercent") == 0 ? std::string() : std::to_string(jint(r, "playedPercent")) + "%" + (jstr(r, "playedBy").empty() ? "" : " by " + jstr(r, "playedBy")) + ", " + agoText(when);
         }, {}, teFlushLeft, false}});
    if (const std::string kept = App::get().prefs.stringValue("columns/queue"); kept.find('|') != std::string::npos)
        m_table->setLayout(kept);
    m_table->columnsMoved = [this] { keepColumns("queue", m_table); };
    m_table->bold = [](const Json &r) { return jstr(r, "kind") == "now"; };
    m_table->dimmed = [](const Json &r) { return jstr(r, "kind") == "played" || jstr(r, "kind") == "skipped"; };
    m_table->open = [this](int i, bool) { App::get().backend.call("queueFrom", Json{{"id", jstr(m_table->rows.row(i), "id")}}); };
    m_table->menu = [this](Point p) {
        Entries first = menu();   // playing and moving come first there
        first.resize(m_table->selected() > 1 ? 5 : 4);   // removing one is among the item's own
        std::erase_if(first, [](const Entry &e) { return !e.enabled; });
        App::get().item.contextual(chosen(), p, std::move(first));
    };
    m_table->drags = [this] {
        Dragged d{chosen(), m_table};
        for (const int i : m_table->selection())
            d.rows.push_back(jstr(m_table->rows.row(i), "id"));
        return d;
    };
    m_table->takes = [](const Dragged &d) { return d.what.kind != "station" && !d.what.oids.empty(); };
    m_table->take = [this](const Dragged &d, int row) {
        const Rows &rows = m_table->rows;
        if (d.from == m_table) {
            // They take the place of the row they are dropped on: after it on the way down, before it on the way up.
            const std::string on = jstr(rows.row(row < 0 ? rows.count() - 1 : row), "id");
            const auto at = m_table->selection();
            if (std::find(d.rows.begin(), d.rows.end(), on) == d.rows.end())
                App::get().backend.call("queueMoveItems", Json{{"ids", d.rows}, {"where", row < 0 || (!at.empty() && at[0] < row) ? "after" : "before"}, {"relativeTo", on}});
            return;
        }
        // Up to the track that plays: next. Anywhere below: the end.
        const bool next = row >= 0 && (jstr(rows.row(row), "kind") == "now" || jstr(rows.row(row), "kind") == "played");
        act(d.what.kind, d.what.oids, next ? "next" : "queue");
    };
    m_table->rows.setModel("queue");
    m_table->rows.reset.connect(m_life, [this] {
        m_current = -1;
        refresh();
    });
    m_radio = add<CheckBox>("Roon Radio", [](bool on) { App::get().backend.call("radio", Json{{"on", on}, {"zone", jstr(App::get().zone(), "id")}}); });
    m_radio->help = "When the queue ends, Roon goes on with music like it.";
    m_clear->help = "Removes the tracks that are still to come.";
    m_more->help = "What you can do with the queue and the tracks selected in it.";
    m_table->help = "Double-click a track to play from there. Drag tracks to change their order.";
    m_radioText = add<Label>(kThemeSmallSystemFont);
    App::get().backend.changed.connect(m_life, [this](const std::set<std::string> &names) {
        if (names.contains("queueInfo") || names.contains("radioInfo") || names.contains("currentZone") || names.contains("zones"))
            refresh();
    });
    refresh();
    focus(m_table);
}

void QueueWindow::refresh()
{
    const Backend &b = App::get().backend;
    const Json &q = b.prop("queueInfo"), &r = b.prop("radioInfo");
    const int left = jint(q, "trackCountRemaining");
    const std::string mode = jstr(App::get().zone(), "mode");
    m_head->set(mode == "Channel" ? "Live radio playing" : mode.starts_with("AudioInput") ? "Paused while " + jstr(jget(App::get().zone(), "audioInput"), "displayName") + " plays" : !left ? "Nothing queued" : std::format("{} {} remaining ({})", left, left == 1 ? "track" : "tracks", clock(int(jdouble(q, "lengthSecondsRemaining")))));
    const std::string clear = jstr(q, "clearLabel");
    m_clear->enable(!clear.empty());
    if (!clear.empty()) {
        m_clear->setTitle(capitals(clear));
        m_clear->help = clear == "Clear all" ? "Empties the queue." : "Removes the tracks that are still to come.";
    }
    m_radio->set(jbool(r, "auto") || jbool(r, "running"));
    m_radio->enable(!jbool(r, "paused") && !App::get().zone().empty());
    const std::string seed = jstr(r, "seed");
    m_radioText->set(jbool(r, "paused") ? "Paused when loop is on" : jbool(r, "running") && (jbool(r, "recomputing") || base::toLowerAscii(jstr(r, "status")) == "loading") ? "Finding music…" : jbool(r, "running") && base::toLowerAscii(jstr(r, "status")) == "offline" ? "Roon Radio needs the internet" : jbool(r, "running") && !seed.empty() ? seed : "Automatically pick music based on your queue");
    // The row that plays stays in sight when the music moves on.
    if (const int now = q.contains("currentIndex") ? jint(q, "currentIndex") : -1; now != m_current && now < m_table->rows.count()) {
        m_current = now;
        if (now >= 0)
            m_table->reveal(now, 2);
    }
    setTitle(App::get().zone().empty() ? "Queue" : "Queue: " + jstr(App::get().zone(), "name"));
}

void QueueWindow::layout()
{
    const Rect r = size();
    m_clear->place(rect(r.right - 122, 7, r.right - 12, 27));
    m_more->place(rect(r.right - 126 - m_more->width(), 7, r.right - 130, 27));
    m_head->place(rect(12, 10, r.right - 138 - m_more->width(), 26));
    m_table->place(rect(-1, kHead, r.right + 1, r.bottom - kFoot));
    m_radio->place(box(12, r.bottom - 29, m_radio->width(), 18));
    m_radioText->place(rect(20 + m_radio->width(), r.bottom - 27, r.right - 20, r.bottom - 11));
}

void QueueWindow::background()
{
    Window::background();
    const Rect head = rect(-1, -1, size().right + 1, kHead);
    DrawThemeWindowHeader(&head, active() ? kThemeStateActive : kThemeStateInactive);
}

Entries QueueWindow::menu()
{
    const std::vector<int> at = m_table->selection();
    const Json one = at.size() == 1 ? m_table->rows.row(at[0]) : Json::object(), &radio = App::get().backend.prop("radioInfo");
    std::vector<std::string> ids, coming;
    for (const int i : at)
        if (const Json r = m_table->rows.row(i); !jstr(r, "id").empty()) {
            ids.push_back(jstr(r, "id"));
            if (jstr(r, "kind") == "upcoming")
                coming.push_back(ids.back());
        }
    const auto item = [&](const char *action) { return [id = jstr(one, "id"), action] { call("itemAction", Json{{"kind", "queue"}, {"oid", id}, {"action", action}, {"args", Json::object()}}); }; };
    const auto pick = [this](std::function<bool(const Json &, int)> which) {
        return [this, which] {
            std::vector<int> all;
            for (int i = 0; i < m_table->rows.count(); ++i)
                if (which(m_table->rows.row(i), i))
                    all.push_back(i);
            m_table->selectAll(all);
        };
    };
    const auto is = [](const char *kind) { return [kind](const Json &r, int) { return jstr(r, "kind") == kind; }; };
    std::string me;
    for (const Json &p : daemon2::asArray(App::get().backend.prop("profiles")))
        if (jget(p, "id") == App::get().backend.prop("profileId"))
            me = jstr(p, "name");
    Entries radioMenu;
    if (jbool(radio, "supportsLibraryOnly"))
        radioMenu.push_back({.text = "Limit to Library", .run = [on = jbool(radio, "libraryOnly")] { call("setRadioLibraryOnly", Json{{"on", !on}}); }, .checked = jbool(radio, "libraryOnly")});
    if (jbool(radio, "supportsExplicitFilter"))
        radioMenu.push_back({.text = "Filter Explicit Content", .run = [on = jbool(radio, "explicitFilter")] { call("setRadioExplicitFilter", Json{{"on", !on}}); }, .checked = jbool(radio, "explicitFilter")});
    if (const std::string id = jstr(radio, "debugId"); !id.empty())
        radioMenu.push_back({.text = "Copy Debug ID", .run = [id] { copyText(id); }});
    radioMenu.push_back({.text = "Be the DJ…", .run = beTheDj, .enabled = jbool(radio, "running")});
    radioMenu.push_back({.text = "End", .run = [] { call("endRadio"); }, .enabled = jbool(radio, "running")});
    Entries feedback = {{.text = "I Like This Track", .run = [id = jstr(one, "id"), up = jbool(one, "thumbsUp")] { call("radioThumb", Json{{"id", id}, {"up", !up}}); }, .checked = jbool(one, "thumbsUp")},
                        {.text = "Skip This Track…", .run = [id = jstr(one, "id"), title = trackTitle(one)] { thumbDown(id, title); }},
                        {.text = "-"}};
    for (const auto &[key, text] : kReasons)
        feedback.push_back({.text = text, .run = [id = jstr(one, "id"), key = std::string(key)] { call("radioFeedback", Json{{"id", id}, {"key", key}}); }});
    const bool any = m_table->rows.count() > 0;
    const auto whole = [this](bool coming) {
        std::vector<std::string> ids;
        for (int i = 0; i < m_table->rows.count(); ++i)
            if (const Json r = m_table->rows.row(i); jstr(r, "kind") != "now" && (jstr(r, "kind") == "upcoming") == coming && !jstr(r, "trackOid").empty())
                ids.push_back(jstr(r, "trackOid"));
        const bool some = !ids.empty();
        return Entries{{.text = "Add to Playlist…", .run = [ids] { pickPlaylist("track", ids); }, .enabled = some},
                       {.text = "Add to Tag…", .run = [ids] { pickTags("track", ids); }, .enabled = some},
                       {.text = "Export…", .run = [coming] { exportItems("queue", "Queue", "queueExport", Json{{"scope", coming ? "upcoming" : "previous"}}); }, .enabled = some}};
    };
    return {{.text = "Play This Now", .run = item("playNow"), .enabled = at.size() == 1 && jstr(one, "kind") != "now"},
            {.text = "Play From Here", .run = item("playFromHere"), .enabled = at.size() == 1},
            {.text = "Move to Next", .run = [coming] { call("queueMoveTo", Json{{"ids", coming}, {"to", "next"}}); }, .enabled = !coming.empty()},
            {.text = "Move to End", .run = [coming] { call("queueMoveTo", Json{{"ids", coming}, {"to", "end"}}); }, .enabled = !coming.empty()},
            {.text = "Remove from Queue", .run = [this] { run(Command::Clear); }, .enabled = !ids.empty()},
            {.text = "Feedback for Roon Radio", .run = {}, .enabled = at.size() == 1 && jbool(one, "fromRadio") && jbool(radio, "supportsFeedback"), .sub = std::move(feedback)},
            {.text = "View Parts…", .run = [id = jstr(one, "id")] { showParts(id); }, .enabled = jbool(one, "viewParts")},
            {.text = "-"},
            {.text = "Select", .run = {}, .enabled = any, .sub = {{.text = "Played", .run = pick(is("played"))},
                                                                  {.text = "Skipped", .run = pick(is("skipped"))},
                                                                  {.text = "From Here", .run = pick([from = at.empty() ? 0 : at[0]](const Json &, int i) { return i >= from; }), .enabled = !at.empty()},
                                                                  {.text = "Added by Me", .run = pick([me](const Json &r, int) { return jstr(r, "addedBy").empty() || jstr(r, "addedBy") == me; })},
                                                                  {.text = "Added by Others", .run = pick([me](const Json &r, int) { return !jstr(r, "addedBy").empty() && jstr(r, "addedBy") != me; })}}},
            {.text = "Columns…", .run = [this] { run(Command::Columns); }},
            {.text = "Show What Plays", .run = [this] {
                 if (m_current >= 0)
                     m_table->reveal(m_current, 2);
             }, .enabled = m_current >= 0},
            {.text = "What Comes", .run = {}, .enabled = any, .sub = whole(true)},
            {.text = "What Was Played", .run = {}, .enabled = any, .sub = whole(false)},
            {.text = "-"},
            {.text = "Roon Radio", .run = {}, .sub = std::move(radioMenu)}};
}

Chosen QueueWindow::chosen() const
{
    // One is a place in the queue, several are the tracks there.
    const std::vector<int> at = m_table->selection();
    const bool one = at.size() == 1;
    Chosen c;
    for (const int i : at)
        if (const std::string id = jstr(m_table->rows.row(i), one ? "id" : "trackOid"); !id.empty() && std::find(c.oids.begin(), c.oids.end(), id) == c.oids.end())
            c.oids.push_back(id);
    if (!c.oids.empty()) {
        c.kind = one ? "queue" : "track";
        c.hint = one ? Json{{"context", "queue"}, {"queueItem", true}} : Json{{"context", "tracks"}};
    }
    return c;
}

bool QueueWindow::otherKey(char c)
{
    if ((c != kBackspaceCharCode && c != kDeleteCharCode) || !can(Command::Clear))
        return false;
    run(Command::Clear);
    return true;
}

void QueueWindow::run(Command c)
{
    if (c == Command::Columns)
        return columnsDialog("queue", m_table);
    for (int i : m_table->selection())
        App::get().backend.call("itemAction", Json{{"kind", "queue"}, {"oid", jstr(m_table->rows.row(i), "id")}, {"action", "remove"}, {"args", Json::object()}});
}

} // namespace loom::macos9
