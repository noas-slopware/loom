#include "Focus.h"

#include "App.h"
#include "Dialog.h"
#include "FormRows.h"
#include "Table.h"

#include "base/Strings.h"
#include "daemon2/Ipc.h"

#include <algorithm>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <set>

namespace loom::macos9 {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;

namespace {

void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }

// What an applied value is called on its own.
std::string chipText(const std::string &column, const Json &v)
{
    const std::string text = jstr(v, "text");
    if (column == "played")
        return jstr(v, "id") == "7300" ? "Played" : "Played in the last " + base::toLowerAscii(text);
    if (column == "added")
        return "Added in the last " + base::toLowerAscii(text);
    return text;
}

void askRange(const std::string &title, int least, int most, std::function<void(int, int)> then)
{
    auto d = std::make_unique<Dialog>(title, 300, 116);
    Dialog *raw = d.get();
    auto *from = raw->add<TextField>(), *to = raw->add<TextField>();
    auto *a = raw->add<Label>(kThemeSystemFont, teFlushRight), *b = raw->add<Label>(kThemeSystemFont, teFlushRight);
    a->set("From:");
    b->set("To:");
    from->set(std::to_string(least));
    to->set(std::to_string(most));
    raw->button("OK", [=] {
        const auto x = base::parseInt32(base::trimmed(from->text())), y = base::parseInt32(base::trimmed(to->text()));
        if (!x || !y || *x > *y) {
            SysBeep(1);
            return false;
        }
        then(*x, *y);
        return true;
    });
    raw->cancelButton();
    raw->arrange = [=](Rect r) {
        a->place(box(r.left, r.top + 9, 50, 16));
        from->place(box(r.left + 55, r.top + 6, 70, 22));
        b->place(box(r.left + 135, r.top + 9, 40, 16));
        to->place(box(r.left + 180, r.top + 6, 70, 22));
    };
    App::get().show(std::move(d));
    raw->focus(from);
    from->selectAll();
}

// Two days, as 2003-08-14.
void askDays(const std::string &least, const std::string &most, const Json &years, std::function<void(std::string, std::string)> then)
{
    const auto from = std::make_shared<std::string>(least), to = std::make_shared<std::string>(most);
    showForm("Import Date", 360, 196, {}, [from, to, least, most, years = optionsOf(years)](FormDialog &d) {
        std::vector<Option> spans = {{"All", ""}};
        spans.insert(spans.end(), years.begin(), years.end());
        const std::string year = *from == least && *to == most ? "" : from->ends_with("-01-01") && *to == from->substr(0, 4) + "-12-31" ? from->substr(0, 4) : "-";
        return std::vector<FormRow>{choice("year", "Year", spans, year, [=, &d](const Json &v) {
                                        const std::string y = v.is_string() ? v.get<std::string>() : "";
                                        *from = y.empty() ? least : y + "-01-01";
                                        *to = y.empty() ? most : y + "-12-31";
                                        d.redo();
                                    }),
                                    note("Year, month and day, like 2003-08-14."), field("from", "From", *from, [from](const std::string &t) { *from = base::trimmed(t); }),
                                    field("to", "To", *to, [to](const std::string &t) { *to = base::trimmed(t); })};
    }, [from, to, then = std::move(then)](FormDialog &d) {
        d.button("OK", [from, to, then] {
            const auto day = [](const std::string &s) {
                if (s.size() != 10 || s[4] != '-' || s[7] != '-')
                    return false;
                const auto y = base::parseInt32(s.substr(0, 4)), m = base::parseInt32(s.substr(5, 2)), d = base::parseInt32(s.substr(8));
                return y && m && d && *y > 0 && *m >= 1 && *m <= 12 && *d >= 1 && *d <= 31;
            };
            if (!day(*from) || !day(*to) || *from > *to) {
                SysBeep(1);
                return false;
            }
            then(*from, *to);
            return true;
        });
        d.cancelButton();
    });
}

// A detail page's view: where it is, what changes it, and what its Focus offers.
struct Detail {
    const char *page, *prop, *view, *method, *focus;
    bool wrapped;
};

const Detail *detail(const std::string &page)
{
    static constexpr Detail all[] = {{kDiscography, "artist", "discographyView", "artistDiscographyView", "discographyFocus", true},
                                     {kRecordings, "artist", "recordingsView", "artistRecordingsView", "recordingsFocus", true},
                                     {kArtistWorks, "artist", "worksView", "artistWorksView", "worksFocus", false},
                                     {kWork, "work", "view", "workView", "focus", false}};
    for (const Detail &d : all)
        if (page == d.page)
            return &d;
    return nullptr;
}

const Json &columnsOf(const std::string &page)
{
    const Detail *d = detail(page);
    return d ? jget(Backend::get().prop(d->prop), d->focus) : Backend::get().prop("focusColumns");
}

// The window of the panel: what can be chosen on the left, its values on the right.
struct FocusPanel {
    std::string page, column;
    bool exclude = false;
    std::vector<Json> values;   // as they are listed
    std::map<std::string, Json> tree;   // subgenres of the genres that were opened
    std::set<std::string> unfolded;
    Table *columns;
    CheckList *list;
    PopUp *how, *match, *whose;
    std::string owner;       // of the tags: a profile, or empty for one's own
    bool shared = false;     // the tags of all, too
    bool byName = false;     // the genres; else those with the most first
    PopUp *order;
    Label *matchLabel, *summary;
    TextField *find;
    Label *findLabel;
    Dialog *dialog;

    Json focus() const { return asArray(jget(viewOf(page), "focus")); }

    const Json &open() const
    {
        static const Json none = Json::object();
        const Json &all = columnsOf(page);
        if (all.is_array())
            for (const Json &c : all)
                if (jstr(c, "id") == column)
                    return c;
        return none;
    }

    // Everything but the applied value `id` of the open column (or all of the column).
    Json without(const std::string &id, bool whole) const
    {
        Json out = Json::array();
        for (const Json &x : focus())
            if (jstr(x, "column") != column || (!whole && jstr(x, "id") != id))
                out.push_back(x);
        return out;
    }

    Json shown;   // the rows of the column list
    void columnsChanged()
    {
        Json rows = Json::array();
        const Json applied = focus();
        for (const Json &c : asArray(columnsOf(page))) {
            const auto n = std::count_if(applied.begin(), applied.end(), [&](const Json &x) { return jstr(x, "column") == jstr(c, "id"); });
            rows.push_back(Json{{"id", jstr(c, "id")}, {"title", jstr(c, "id") == "inspector2" ? "Covers, counts" : jstr(c, "title")}, {"n", n ? std::to_string(n) : std::string()}});
        }
        if (rows == shown)
            return;   // the counts come one after another while the library is read
        const auto was = columns->selection();
        const std::string id = was.empty() ? column : jstr(columns->rows.row(was[0]), "id");
        shown = rows;
        columns->rows.setList(rows);
        const auto at = std::find_if(rows.begin(), rows.end(), [&](const Json &r) { return jstr(r, "id") == id; });
        if (!rows.empty())
            columns->select(at == rows.end() ? 0 : int(at - rows.begin()));
    }

    // The genres with the subgenres of the open ones under them.
    void addGenre(std::vector<Json> &out, Json v, int depth) const
    {
        const std::string id = jstr(v, "id");
        const bool open = unfolded.contains(id);
        v["_depth"] = depth;
        v["_fold"] = depth && !base::jboolOr(v, "expandable", true) ? -1 : int(open);
        out.push_back(std::move(v));
        const auto below = tree.find(id);
        if (!open || below == tree.end() || depth > 5)
            return;
        for (const Json &g : asArray(below->second))
            addGenre(out, Json{{"id", jstr(g, "name")}, {"text", jstr(g, "name")}, {"count", jint(g, page == "artists" ? "artists" : "albums")}, {"expandable", jbool(g, "expandable")}}, depth + 1);
    }

    void fold(int i)
    {
        const std::string id = jstr(values[size_t(i)], "id");
        if (!unfolded.erase(id)) {
            unfolded.insert(id);
            if (!tree.contains(id))
                call("genreTree", Json{{"name", id}});
        }
        fill();
    }

    bool searched() const { return jstr(open(), "more") == "remote"; }
    bool tags() const { return !detail(page) && base::toLowerAscii(column).find("tags") != std::string::npos; }

    void ask() const
    {
        Json a{{"column", column}, {"filter", base::trimmed(find->text())}};
        if (tags())
            a["tagProfile"] = owner, a["sharedTags"] = shared;
        call("focusMore", a);
    }

    void fill()
    {
        const Json &c = open();
        const Json &more = Backend::get().prop("focusMore");
        const bool all = searched() && jstr(more, "column") == column;
        const Json &full = jget(c, "all");
        const Json &source = all && !(jbool(more, "loading") && asArray(jget(more, "rows")).empty()) ? jget(more, "rows") : full.is_array() && !full.empty() ? full : jget(c, "values");
        values.clear();
        for (const Json &v : asArray(source))
            values.push_back(v);
        if (const Json &bits = jget(c, "bitrate"); jint(bits, "max") > 0)
            values.push_back(Json{{"kind", "bitrate"}, {"text", "Bit rate of lossy files"}, {"rangeMin", jint(bits, "min")}, {"rangeMax", jint(bits, "max")}});
        if (column == "decade")
            if (const Json years = asArray(jget(c, "years")); years.size() > 1) {
                int least = 9999, most = 0;
                for (const Json &y : years)
                    least = std::min(least, jint(y, "year")), most = std::max(most, jint(y, "year"));
                values.push_back(Json{{"kind", "years"}, {"text", "Years"}, {"rangeMin", least}, {"rangeMax", most}});
            }
        if (jstr(c, "more") == "daterange") {
            std::map<std::string, int, std::greater<>> years;
            for (const Json &d : asArray(jget(c, "days")))
                years[jstr(d, "date").substr(0, 4)] += jint(d, "count");
            values.push_back(Json{{"kind", "days"}, {"text", "Between two days"}, {"from", jstr(c, "minDate")}, {"to", jstr(c, "maxDate")}, {"years", Json::array()}});
            for (const auto &[year, n] : years)
                values.back()["years"].push_back(Json{{"value", year}, {"label", std::format("{} ({})", year, n)}});
        }
        const Json applied = focus();
        // What is applied stays in sight, also when it isn't among the values that came.
        for (const Json &x : applied)
            if (jstr(x, "column") == column && !x.contains("min") && jstr(x, "id").find("..") == std::string::npos && std::none_of(values.begin(), values.end(), [&](const Json &v) { return jstr(v, "id") == jstr(x, "id"); }))
                values.insert(values.begin(), x);
        if (column == "genres" && !detail(page)) {
            if (const Json &g = Backend::get().prop("genreTree"); jget(g, "subgenres").is_array())
                tree[jstr(g, "name")] = jget(g, "subgenres");
            if (byName)
                std::stable_sort(values.begin(), values.end(), [](const Json &a, const Json &b) { return base::toLowerAscii(jstr(a, "text")) < base::toLowerAscii(jstr(b, "text")); });
            std::vector<Json> all;
            for (Json &v : values)
                addGenre(all, std::move(v), 0);
            values = std::move(all);
        }
        std::vector<CheckList::Line> lines;
        for (const Json &v : values) {
            const std::string kind = jstr(v, "kind");
            const bool range = kind == "range" || kind == "bitrate" || kind == "years";
            CheckList::Line l{jstr(v, "text")};
            l.depth = jint(v, "_depth");
            l.fold = v.contains("_fold") ? jint(v, "_fold") : -1;
            if (range)
                l.note = std::to_string(jint(v, "rangeMin")) + " to " + std::to_string(jint(v, "rangeMax")) + "…";
            else if (jint(v, "count") > 0)
                l.note = std::to_string(jint(v, "count"));
            if (kind == "days")
                l.note = "…";
            for (const Json &x : applied) {
                const std::string of = jstr(x, "column");
                if (kind == "days") {
                    if (of == column && jstr(x, "id").find("..") != std::string::npos)
                        l.state = 1, l.note = "";   // the line below has the days
                    continue;
                }
                const bool same = range ? of == (kind == "bitrate" ? "bitrate" : column) && x.contains("min") : of == column && jstr(x, "id") == jstr(v, "id");
                if (!same)
                    continue;
                l.state = jbool(x, "exclude") ? 2 : 1;
                if (range)
                    l.note = std::to_string(jint(x, "min")) + " to " + std::to_string(jint(x, "max"));
                else if (jbool(x, "exclude"))
                    l.note = "left out";
            }
            lines.push_back(std::move(l));
        }
        list->empty = all && jbool(more, "loading") ? "Loading…" : jstr(c, "empty").empty() ? "Nothing to show" : jstr(c, "empty");
        list->set(std::move(lines));
        const std::string mode = jstr(jget(viewOf(page), "modes"), column);
        const bool modes = jbool(c, "multi"), any = detail(page) || column == "labels";   // what counts until one is chosen
        match->set({"All", "Any"}, (mode.empty() ? any : mode == "any") ? 1 : 0);
        match->show(modes);
        matchLabel->show(modes);
        find->show(searched());
        whose->show(tags() && searched());
        findLabel->show(searched());
        order->show(column == "genres" && !detail(page));
        const std::string text = focusText(viewOf(page));
        summary->set(text.empty() ? "Everything is shown." : "Shown: " + text);
    }

    void openColumn()
    {
        const auto s = columns->selection();
        const std::string id = s.empty() ? std::string() : jstr(columns->rows.row(s[0]), "id");
        if (id.empty() || id == column)
            return;
        column = id;
        find->set("");
        list->scrollTo(0);
        if (searched())
            ask();
        fill();
        const Rect all = dialog->size();
        dialog->layout();
        InvalWindowRect(dialog->ref(), &all);
    }

    void toggle(int i)
    {
        const Json v = values[size_t(i)];
        const std::string kind = jstr(v, "kind"), id = jstr(v, "id");
        if (kind == "range" || kind == "bitrate" || kind == "years") {
            const std::string of = kind == "bitrate" ? "bitrate" : column;
            Json rest = Json::array(), now;
            for (const Json &x : focus())
                (jstr(x, "column") == of && x.contains("min") ? now = x : (rest.push_back(x), now));
            if (!now.is_null()) {   // it was on: off
                changeView(page, "focus", rest);
                return;
            }
            std::string text = jstr(v, "text");
            if (text.ends_with("…"))
                text.resize(text.size() - std::string_view("…").size());
            askRange(text, jint(v, "rangeMin"), jint(v, "rangeMax"), [page = page, of, rest, text, kind](int a, int b) mutable {
                const std::string range = a == b ? std::to_string(a) : std::to_string(a) + " to " + std::to_string(b);
                rest.push_back(Json{{"column", of}, {"id", std::to_string(a) + "-" + std::to_string(b)}, {"text", kind == "bitrate" ? "Lossy " + range + " kbps" : kind == "years" ? range : text + " " + range},
                                    {"exclude", false}, {"min", a}, {"max", b}});
                changeView(page, "focus", rest);
            });
            return;
        }
        if (kind == "days") {
            Json rest = Json::array();
            bool was = false;
            for (const Json &x : focus())
                jstr(x, "column") == column && jstr(x, "id").find("..") != std::string::npos ? void(was = true) : rest.push_back(x);
            if (was) {
                changeView(page, "focus", rest);
                return;
            }
            askDays(jstr(v, "from"), jstr(v, "to"), jget(v, "years"), [page = page, of = column, rest](const std::string &a, const std::string &b) mutable {
                rest.push_back(Json{{"column", of}, {"id", a + ".." + b}, {"text", "Added " + a + " to " + b}, {"exclude", false}});
                changeView(page, "focus", rest);
            });
            return;
        }
        bool on = false, out = false;
        for (const Json &x : focus())
            if (jstr(x, "column") == column && jstr(x, "id") == id)
                on = true, out = jbool(x, "exclude");
        const bool multi = !open().contains("multi") || jbool(open(), "multi");
        Json f = without(id, !multi);
        if (!on || out != exclude)
            f.push_back(Json{{"column", column}, {"id", id}, {"text", chipText(column, v)}, {"exclude", exclude}});
        changeView(page, "focus", f);
    }
};

} // namespace

Json viewOf(const std::string &page)
{
    const Backend &b = Backend::get();
    if (const Detail *d = detail(page)) {
        const Json &now = jget(b.prop(d->prop), d->view);
        if (now.is_object() && !now.empty())
            return now;
        Json v{{"library", false}, {"favorites", false}, {"focus", Json::array()}, {"modes", Json::object()}};
        if (d->wrapped)
            v["sort"] = "Popularity", v["text"] = "";
        if (page == kRecordings)
            v["complete"] = jbool(b.prop("prefs"), "onlyCompletePerformances");
        return v;
    }
    return daemon2::asObject(page == "albums" ? b.prop("albumsView") : jget(b.prop("browserViews"), page));
}

void setView(const std::string &page, const Json &view)
{
    if (const Detail *d = detail(page))
        call(d->method, d->wrapped ? Json{{"view", view}} : view);
    else if (page == "albums")
        Backend::get().state.setAlbumsView(view);
    else
        call("browserView", Json{{"page", page}, {"view", view}});
}

void changeView(const std::string &page, const std::string &member, const Json &value)
{
    Json v = viewOf(page);
    v[member] = value;
    setView(page, v);
}

// The columns that can be filtered on their own, with their names.
static const std::vector<std::pair<std::string, std::string>> &filterColumns(bool works)
{
    static const std::vector<std::pair<std::string, std::string>> tracks = {{"title", "Track"}, {"artist", "Track artist"}, {"albumArtist", "Album artist"}, {"album", "Album"}, {"composer", "Composer"}, {"path", "Path"}},
                                                                  compositions = {{"title", "Composition"}, {"composer", "Composer"}, {"period", "Period"}, {"form", "Form"}, {"instrumentation", "Instrumentation"}};
    return works ? compositions : tracks;
}

static std::string columnName(const std::string &id)
{
    for (const bool works : {false, true})
        for (const auto &[key, name] : filterColumns(works))
            if (key == id && key != "title")
                return base::toLowerAscii(name);
    return "title";
}

void columnFilters(const std::string &page)
{
    const auto texts = std::make_shared<std::map<std::string, std::string>>();
    for (const auto &[key, name] : filterColumns(page == "works"))
        (*texts)[key] = jstr(jget(viewOf(page), "columns"), key.c_str());
    showForm("Filter by Column", 400, page == "works" ? 262 : 290, {}, [page, texts](FormDialog &) {
        std::vector<FormRow> rows = {note("Shows what has all of these texts.")};
        for (const auto &[key, name] : filterColumns(page == "works"))
            rows.push_back(field(key, name, (*texts)[key], [texts, key](const std::string &t) { (*texts)[key] = base::trimmed(t); }));
        return rows;
    }, [page, texts](FormDialog &d) {
        const auto show = [page, texts] {
            Json columns = Json::object();
            for (const auto &[key, text] : *texts)
                if (!text.empty())
                    columns[key] = text;
            changeView(page, "columns", columns);
            return true;
        };
        d.button("Filter", show);
        d.cancelButton();
        d.sideButton("Show All", [texts, show] {
            texts->clear();
            return show();
        });
    });
}

std::string focusText(const Json &view)
{
    std::string out;
    for (const auto &[column, text] : daemon2::asObject(jget(view, "columns")).items())
        if (text.is_string() && !base::trimmed(text.get<std::string>()).empty())
            out += (out.empty() ? "" : ", ") + columnName(column) + " has “" + base::trimmed(text.get<std::string>()) + "”";
    for (const Json &x : asArray(jget(view, "focus")))
        out += (out.empty() ? "" : ", ") + std::string(jbool(x, "exclude") ? "not " : "") + jstr(x, "text");
    return out;
}

void focusDialog(const std::string &page)
{
    const auto p = std::make_shared<FocusPanel>();
    p->page = page;
    const bool library = !detail(page);
    if (library)
        call("watchFocus", Json{{"page", page}, {"on", true}});
    auto d = std::make_unique<Dialog>("Focus", 540, 340);
    Dialog *raw = p->dialog = d.get();
    p->columns = raw->add<Table>(std::vector<Column>{{"Focus On", 114, [](const Json &r) { return jstr(r, "title"); }}, {"", 40, [](const Json &r) { return jstr(r, "n"); }, {}, teFlushRight}});
    p->list = raw->add<CheckList>();
    p->how = raw->add<PopUp>([p](int i) { p->exclude = i == 1; });
    p->how->set({"Show Only", "Leave Out"}, 0);
    p->matchLabel = raw->add<Label>(kThemeSystemFont, teFlushRight);
    p->matchLabel->set("Match:");
    p->match = raw->add<PopUp>([p](int i) {
        Json modes = daemon2::asObject(jget(viewOf(p->page), "modes"));
        modes[p->column] = i == 1 ? "any" : "all";
        changeView(p->page, "modes", modes);
    });
    std::vector<std::string> owners = {"My Tags"};
    const std::string mine = Backend::get().prop("profileId").is_string() ? Backend::get().prop("profileId").get<std::string>() : "";
    std::vector<std::string> ids = {mine};
    p->owner = mine;
    for (const Json &x : asArray(Backend::get().prop("profiles")))
        if (jstr(x, "id") != mine)
            owners.push_back(jstr(x, "name")), ids.push_back(jstr(x, "id"));
    owners.push_back("Mine and Shared");
    p->whose = raw->add<PopUp>([q = p.get(), ids](int i) {
        q->shared = size_t(i) == ids.size();
        q->owner = q->shared ? ids[0] : ids[size_t(i)];
        q->ask();
    });
    p->whose->set(owners, 0);
    p->order = raw->add<PopUp>([q = p.get()](int i) {
        q->byName = i == 1;
        q->fill();
    });
    p->order->set({"Sort by Library", "Sort Alphabetically"}, 0);
    p->findLabel = raw->add<Label>(kThemeSystemFont, teFlushRight);
    p->findLabel->set("Find:");
    p->find = raw->add<TextField>();
    const auto soon = std::make_shared<base::Timer>();
    soon->setSingleShot(true);
    soon->setInterval(500);
    soon->setCallback([q = p.get()] { q->ask(); });
    p->find->changed = [soon] { soon->start(); };
    p->summary = raw->add<Label>(kThemeSmallSystemFont);
    p->columns->selectionChanged = [q = p.get()] { q->openColumn(); };
    p->list->toggle = [q = p.get()](int i) { q->toggle(i); };
    p->list->fold = [q = p.get()](int i) { q->fold(i); };
    raw->framed = {p->columns, p->list};
    raw->button("Done", [page, library] {
        if (library)
            call("watchFocus", Json{{"page", page}, {"on", false}});
        return true;
    });
    raw->sideButton("Show Everything", [page] {
        changeView(page, "focus", Json::array());
        return false;
    });
    if (page == "albums" || page == "tracks")
        raw->sideButton("Make Smart Playlist…", [page] {
            const auto name = std::make_shared<std::string>();
            showForm("New Smart Playlist", 380, 140, {}, [page, name](FormDialog &) {
                const std::string text = focusText(viewOf(page));
                return std::vector<FormRow>{field("name", "Name", *name, [name](const std::string &t) { *name = base::trimmed(t); }), fact(page == "tracks" ? "Track focus" : "Album focus", text.empty() ? "Everything in your library" : text)};
            }, [page, name](FormDialog &d) {
                d.button("Create", [page, name] {
                    if (name->empty()) {
                        ask("Enter a valid name.", "", {{"OK"}});
                        return false;
                    }
                    Json a{{"name", *name}};
                    if (page == "tracks")
                        a["page"] = "tracks";
                    call("createSmartPlaylist", a);
                    return true;
                });
                d.cancelButton();
            });
            return false;
        });
    raw->arrange = [q = p.get()](Rect r) {
        const int left = r.left + 176;
        q->columns->place(rect(r.left, r.top, left - 12, r.bottom - 24));
        q->how->place(box(left, r.top, 110, 20));
        int right = r.right;
        if (q->match->shown()) {
            q->match->place(box(right - 66, r.top, 66, 20));
            q->matchLabel->place(box(right - 122, r.top + 2, 50, 16));
            right -= 126;
        }
        if (q->find->shown()) {
            q->find->place(rect(left + 156, r.top - 1, right, r.top + 21));
            q->findLabel->place(box(left + 112, r.top + 2, 38, 16));
        }
        if (q->whose->shown())
            q->whose->place(box(left, r.top + 28, 160, 20));
        if (q->order->shown())
            q->order->place(box(left, r.top + 28, 160, 20));
        q->list->place(rect(left, r.top + (q->whose->shown() || q->order->shown() ? 56 : 28), r.right, r.bottom - 24));
        q->summary->place(rect(r.left, r.bottom - 14, r.right, r.bottom));
    };
    raw->watch({"focusColumns", "focusMore", "genreTree", "albumsView", "browserViews", "artist", "work"}, [q = p.get()] {
        q->columnsChanged();
        q->fill();
    });
    p->columnsChanged();
    p->openColumn();
    p->fill();
    App::get().show(std::move(d));
    raw->focus(p->columns);
}

// ---- columns

void keepColumns(const std::string &page, Table *table)
{
    App::get().prefs.setValue("columns/" + page, table->layoutText());
    App::get().prefs.sync();
}

void columnsDialog(const std::string &page, Table *table)
{
    auto d = std::make_unique<Dialog>("Columns", 280, 300);
    Dialog *raw = d.get();
    auto *list = raw->add<CheckList>();
    const auto fill = [=] {
        std::vector<CheckList::Line> lines;
        for (const Column &c : table->columns())
            lines.push_back({c.title.empty() ? "Playing" : c.title, "", c.shown ? 1 : 0, &c != &table->columns().front()});
        list->set(std::move(lines));
    };
    list->toggle = [=](int i) {
        table->showColumn(size_t(i), !table->columns()[size_t(i)].shown);
        keepColumns(page, table);
        fill();
    };
    raw->framed = {list};
    raw->button("Done", {});
    raw->sideButton("Restore Defaults", [=] {
        table->setLayout({});
        keepColumns(page, table);
        fill();
        return false;
    });
    raw->arrange = [list](Rect r) { list->place(r); };
    fill();
    App::get().show(std::move(d));
    raw->focus(list);
}

void playView(const std::string &page, const std::string &how)
{
    if (page == "albums")
        call("playAlbumsView", Json{{"how", how}});
    else
        call("playBrowserView", Json{{"page", page}, {"how", how}});
}

} // namespace loom::macos9
