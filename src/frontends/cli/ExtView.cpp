// Focus, the heart, the text filter and the sort of the library browsers (My Albums, Artists, Composers, Compositions, Tracks,
// History, Genres), as `loom view ...`.
//
// loomd keeps ONE view per page and every client shares it (a GUI's Focus panel and this command show the same filter), and
// albumsView / browserView REPLACE the stored view, so `view set` reads the current one first and changes only what it was
// given. The list commands (`loom library albums`, ...) show what the stored view selects. loomd has no one-off focused
// query: createSmartPlaylist, playBrowserView and updateSmartPlaylist read the stored view too, so `view set` is the way in.
//
// Focus syntax:  --focus COLUMN=VALUE   --focus COLUMN!=VALUE (leave out)   --focus COLUMN=MIN..MAX (ranges)
//   COLUMN is the id or the title shown by `loom view columns PAGE`; VALUE the id or the text of one of its values
//   (the lists Roon cuts off with "View more" are searched through focusMore). Ranges: Release date `decade=1985..1992`,
//   Added in the last `added=30` or `added=2024-01-01..2024-06-30`, `bitrate=128..320`, `trackcount=3..10`, `disccount=2..4`.
//   --match COLUMN=all|any sets Roon's MODE of Genres / Performers / Composers / Production / Labels (Compositions: Composers,
//   Periods, Forms, Instrumentations ...).
#include "Ext.h"

#include "base/Strings.h"

#include "client2/Text.h"

#include <algorithm>
#include <cmath>

namespace loom::cli {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::fitCols;
using client2::sanitize;

namespace {

std::string lower(const std::string &s) { return base::toLowerAscii(s); }

const char *kPages[] = {"albums", "artists", "composers", "works", "tracks", "history", "genres", "tags"};

bool knownPage(const std::string &p) { return std::find(std::begin(kPages), std::end(kPages), p) != std::end(kPages); }

bool hasFocus(const std::string &p) { return p != "history" && p != "genres" && p != "tags"; }

std::string modelOf(const std::string &page)
{
    if (page == "albums")
        return "albums";
    if (page == "artists")
        return "artists";
    if (page == "genres" || page == "tags")
        return "list:" + page;
    return "library:" + (page == "composers" ? std::string("composers") : page == "works" ? std::string("works") : page);
}


Json currentView(App &a, const std::string &page)
{
    Json v = page == "albums" ? a.store.prop("albumsView") : page == "tags" ? a.store.prop("tagsView") : jget(a.store.prop("browserViews"), page);
    return v.is_object() ? v : Json::object();
}

void sendView(App &a, const std::string &page, const Json &view)
{
    if (page == "albums")
        a.ipc.call("albumsView", view);
    else if (page == "tags")
        a.ipc.send(Json{{"cmd", "setProp"}, {"name", "tagsView"}, {"value", view}});   // tagsView takes only what it is given
    else
        a.ipc.call("browserView", Json{{"page", page}, {"view", view}});
}

std::string rangeText(const Json &f)
{
    const int lo = jint(f, "min"), hi = jint(f, "max");
    if (lo > 0 || hi > 0)
        return (lo > 0 ? std::to_string(lo) : "") + ".." + (hi > 0 ? std::to_string(hi) : "");
    return {};
}

void printView(App &a, const std::string &page)
{
    const Json v = currentView(a, page);
    const Json sorts = jget(a.store.prop("sorts"), page);
    if (a.o.json) {
        a.printJson(Json{{"page", page}, {"view", v}, {"sort", sorts}});
        return;
    }
    a.out(a.bold("View: " + page));
    a.out("Filter     " + (jstr(v, "filter").empty() ? a.dim("(none)") : sanitize(jstr(v, "filter"))));
    if (page != "history" && page != "genres")
        a.out("Favorites  " + std::string(jbool(v, "favorites") ? "only favorites" : a.dim("off")));
    if (jbool(v, "classical"))
        a.out("Classical  only classical compositions");
    if (jget(v, "columns").is_object())
        for (auto it = jget(v, "columns").begin(); it != jget(v, "columns").end(); ++it)
            if (!it.value().is_string() || !it.value().get<std::string>().empty())
                a.out("Column " + it.key() + "  " + sanitize(it.value().is_string() ? it.value().get<std::string>() : it.value().dump()));
    const Json &focus = jget(v, "focus");
    if (focus.is_array() && !focus.empty()) {
        a.out("Focus");
        for (const auto &f : focus) {
            std::string t = sanitize(jstr(f, "text").empty() ? jstr(f, "id") : jstr(f, "text"));
            if (const std::string r = rangeText(f); !r.empty() && t.find("..") == std::string::npos)
                t += " " + r;
            a.out("  " + std::string(jbool(f, "exclude") ? "not " : "") + jstr(f, "column") + " = " + t);
        }
    } else if (hasFocus(page)) {
        a.out("Focus      " + a.dim("(none)"));
    }
    if (jget(v, "modes").is_object())
        for (auto it = jget(v, "modes").begin(); it != jget(v, "modes").end(); ++it)
            a.out("Match " + it.key() + "  " + (it.value().is_string() ? it.value().get<std::string>() : it.value().dump()));
    if (sorts.is_object() && !jstr(sorts, "key").empty())
        a.out("Sort       " + jstr(sorts, "key") + (jstr(sorts, "key") == "random" ? "" : jbool(sorts, "asc") ? " ascending" : " descending"));
    if (const client2::Model *m = a.store.findModel(modelOf(page)); m && m->known)
        a.out("Selects    " + std::to_string(m->total) + (m->total == 1 ? " item" : " items"));
}

// ---- the Focus panel ---------------------------------------------------------------------------------------------------

// Opens the panel of `page` (loomd has one panel for all pages), waits until its columns are there, calls cb, then puts the page
// that was open before back.
void withPanel(App &a, const std::string &page, std::function<void()> cb)
{
    const std::string prev = jstr(a.store.props(), "focusPage");
    a.ipc.call("watchFocus", Json{{"page", page}, {"on", true}});
    waitPropNow(a, "", [&a, page] {
        const Json &cols = a.store.prop("focusColumns");
        return jstr(a.store.props(), "focusPage") == page && cols.is_array() && !cols.empty();
    }, 8000, [&a, page, prev, cb](bool ok) {
        if (!ok) {
            a.fail(TimedOut, "Roon didn't send the Focus panel in time.");
            return;
        }
        cb();
        if (!prev.empty() && prev != page)
            a.ipc.call("watchFocus", Json{{"page", prev}, {"on", true}});
    });
}

const Json *columnNamed(const Json &cols, const std::string &name)
{
    const std::string l = lower(name);
    const Json *prefix = nullptr;
    int n = 0;
    for (const auto &c : cols) {
        if (lower(jstr(c, "id")) == l || lower(jstr(c, "title")) == l)
            return &c;
        if (lower(jstr(c, "title")).starts_with(l) || lower(jstr(c, "id")).starts_with(l)) {
            prefix = &c;
            ++n;
        }
    }
    return n == 1 ? prefix : nullptr;
}

const Json *valueNamed(const Json &list, const std::string &want)
{
    const std::string l = lower(want);
    const Json *prefix = nullptr;
    int n = 0;
    for (const auto &v : list) {
        if (lower(jstr(v, "id")) == l || lower(jstr(v, "text")) == l)
            return &v;
        if (lower(jstr(v, "text")).starts_with(l) || (lower(jstr(v, "text")).find(l) != std::string::npos && l.size() > 2)) {
            prefix = &v;
            ++n;
        }
    }
    return n == 1 ? prefix : nullptr;
}

struct Want {
    std::string col, val;
    bool exclude = false;
};

bool parseWant(const std::string &t, Want *w)
{
    const size_t eq = t.find('=');
    if (eq == std::string::npos) {   // a flag of the Inspector columns: --focus corrupt
        w->col = t;
        return !t.empty();
    }
    if (eq == 0)
        return false;
    w->exclude = t[eq - 1] == '!';
    w->col = t.substr(0, w->exclude ? eq - 1 : eq);
    w->val = t.substr(eq + 1);
    return !w->col.empty();
}

// Resolves the wanted values one after the other (a "View more" search is a call and an answer), then cb(rows, error).
// Where the Focus columns of the current command are: the panel (focusColumns), or a detail page's own panel (artist.discographyFocus, ...).
std::string gColumnsPath = "focusColumns";

void resolveFocus(App &a, std::shared_ptr<std::vector<Want>> wants, size_t i, std::shared_ptr<Json> rows, std::function<void(const Json &, const std::string &)> cb)
{
    if (i >= wants->size()) {
        cb(*rows, {});
        return;
    }
    const Want w = (*wants)[i];
    const Json cols = jpath(a.store.props(), gColumnsPath);
    const Json *col = columnNamed(cols, w.col);
    if (!col) {
        // A flag or a range of the Inspector columns (corrupt, banned, trackcount, ...) is named by its own id.
        const std::string l = lower(w.col);
        if (l == "bitrate") {   // "Restrict lossy files to bitrate" lives in the Sample rate column
            const size_t dd = w.val.find("..");
            const int lo2 = base::parseInt32(w.val.substr(0, dd)).value_or(0);
            const int hi2 = dd == std::string::npos ? 0 : base::parseInt32(w.val.substr(dd + 2)).value_or(0);
            if (!lo2 && !hi2) {
                cb({}, "bitrate takes MIN..MAX in kbps (loom view columns PAGE samplerate shows the range in view)");
                return;
            }
            Json r = Json{{"column", "bitrate"}, {"id", "bitrate"}, {"text", w.val}, {"exclude", w.exclude}};
            if (lo2 > 0)
                r["min"] = lo2;
            if (hi2 > 0)
                r["max"] = hi2;
            rows->push_back(r);
            resolveFocus(a, wants, i + 1, rows, cb);
            return;
        }
        for (const auto &c : cols)
            for (const auto &x : jget(c, "all").empty() ? jget(c, "values") : jget(c, "all"))
                if (lower(jstr(x, "id")) == l || lower(jstr(x, "text")) == l) {
                    if (jstr(x, "kind") == "range") {
                        const size_t dd = w.val.find("..");
                        const int lo2 = base::parseInt32(w.val.substr(0, dd)).value_or(0);
                        const int hi2 = dd == std::string::npos ? 0 : base::parseInt32(w.val.substr(dd + 2)).value_or(0);
                        if (!lo2 && !hi2) {
                            cb({}, jstr(x, "text") + " takes MIN..MAX (" + std::to_string(jint(x, "rangeMin")) + ".." + std::to_string(jint(x, "rangeMax")) + " here)");
                            return;
                        }
                        Json r = Json{{"column", jstr(x, "id")}, {"id", jstr(x, "id")}, {"text", w.val}, {"exclude", w.exclude}};
                        if (lo2 > 0)
                            r["min"] = lo2;
                        if (hi2 > 0)
                            r["max"] = hi2;
                        rows->push_back(r);
                    } else {
                        rows->push_back(Json{{"column", jstr(c, "id")}, {"id", jstr(x, "id")}, {"text", jstr(x, "text")}, {"exclude", w.exclude}});
                    }
                    resolveFocus(a, wants, i + 1, rows, cb);
                    return;
                }
        std::string ids;
        for (const auto &c : cols)
            ids += (ids.empty() ? "" : ", ") + jstr(c, "id");
        cb({}, "this page has no Focus column '" + w.col + "' (it has: " + ids + ")");
        return;
    }
    const std::string id = jstr(*col, "id");
    auto next = [&a, wants, i, rows, cb]() { resolveFocus(a, wants, i + 1, rows, cb); };
    auto push = [rows, id, w](const std::string &vid, const std::string &text, int lo, int hi) {
        Json r = Json{{"column", id}, {"id", vid}, {"text", text}, {"exclude", w.exclude}};
        if (lo > 0)
            r["min"] = lo;
        if (hi > 0)
            r["max"] = hi;
        rows->push_back(r);
    };
    // Ranges and numbers.
    const size_t dots = w.val.find("..");
    const bool range = dots != std::string::npos;
    const std::string lo = range ? w.val.substr(0, dots) : w.val, hi = range ? w.val.substr(dots + 2) : std::string();
    if (id == "bitrate" || id == "trackcount" || id == "disccount" || (id == "decade" && range)) {
        const int a1 = base::parseInt32(lo).value_or(0), b1 = base::parseInt32(hi).value_or(0);
        if ((!lo.empty() && !a1) || (!hi.empty() && !b1) || (!a1 && !b1)) {
            cb({}, jstr(*col, "title") + " takes MIN..MAX (e.g. 3..10)");
            return;
        }
        push(id == "decade" ? std::to_string(a1) : id, w.val, a1, b1);
        next();
        return;
    }
    if (id == "added" && range) {
        push(w.val, w.val, 0, 0);
        next();
        return;
    }
    if ((id == "added" || id == "played" || id == "mostplayed" || id == "decade") && !valueNamed(jget(*col, "all"), w.val)) {
        if (base::parseInt32(w.val)) {
            push(w.val, w.val, 0, 0);
            next();
            return;
        }
    }
    if (const Json *v = valueNamed(jget(*col, "all").empty() ? jget(*col, "values") : jget(*col, "all"), w.val)) {
        push(jstr(*v, "id"), jstr(*v, "text"), 0, 0);
        next();
        return;
    }
    if (id == "rating" && (lower(w.val) == "picks" || base::parseInt32(w.val))) {
        push(lower(w.val), w.val, 0, 0);
        next();
        return;
    }
    if (jstr(*col, "more").empty() && jget(*col, "all").empty() == false) {
        std::string vals;
        for (const auto &v : jget(*col, "all"))
            vals += (vals.empty() ? "" : ", ") + jstr(v, "text");
        cb({}, "'" + w.val + "' is not one of " + jstr(*col, "title") + ": " + vals);
        return;
    }
    // "View more": the whole list, searched on the Core.
    a.ipc.call("focusMore", Json{{"column", id}, {"filter", w.val}});
    waitProp(a, "focusMore", [&a, id] { const Json &m = a.store.prop("focusMore"); return jstr(m, "column") == id && !jbool(m, "loading"); }, 8000,
             [&a, w, id, push, next, cb](bool ok) {
        const Json m = a.store.prop("focusMore");
        const Json *v = ok ? valueNamed(jget(m, "rows"), w.val) : nullptr;
        if (!v) {
            cb({}, "'" + w.val + "' was not found in " + id + (ok ? "" : " (Roon didn't answer in time)"));
            return;
        }
        push(jstr(*v, "id"), jstr(*v, "text"), 0, 0);
        next();
    });
}

// ---- sort ---------------------------------------------------------------------------------------------------------------------

// KEY[:asc|desc]; chooseSort flips when the key is already selected, `random` reshuffles. Returns how many chooseSort calls: 0, 1 or 2
// (or -1 and an error).
int sortCalls(App &a, const std::string &page, const std::string &spec, std::string *key, std::string *err)
{
    std::string k = spec, dir;
    if (const size_t c = spec.find(':'); c != std::string::npos) {
        k = spec.substr(0, c);
        dir = lower(spec.substr(c + 1));
    }
    const Json &opts = jget(a.store.prop("sortOptionsAll"), page);
    const Json *o = nullptr;
    for (const auto &x : opts)
        if (lower(jstr(x, "key")) == lower(k) || lower(jstr(x, "text")) == lower(k))
            o = &x;
    if (!o) {
        std::string keys;
        for (const auto &x : opts)
            keys += (keys.empty() ? "" : ", ") + jstr(x, "key");
        *err = "no sort '" + k + "' on this page (it has: " + keys + ")";
        return -1;
    }
    *key = jstr(*o, "key");
    if (!dir.empty() && dir != "asc" && dir != "desc") {
        *err = "the direction is asc or desc";
        return -1;
    }
    const Json cur = jget(a.store.prop("sorts"), page);
    const bool hasDir = jbool(*o, "dir");
    const bool want = dir.empty() ? jbool(*o, "asc") : dir == "asc";
    if (!hasDir)
        return 1;   // Random: every pick shuffles again ("Randomize again")
    if (jstr(cur, "key") == *key) {
        if (dir.empty())
            return 0;
        return jbool(cur, "asc") == want ? 0 : 1;
    }
    return jbool(*o, "asc") == want ? 1 : 2;
}

void sendSort(App &a, const std::string &page, const std::string &key, int n)
{
    for (int i = 0; i < n; ++i)
        a.ipc.call("chooseSort", Json{{"page", page}, {"key", key}});
}

// ---- verbs --------------------------------------------------------------------------------------------------------------------

bool pageArg(App &a, const std::string &p)
{
    if (knownPage(p))
        return true;
    a.fail(Usage, "PAGE is albums, artists, composers, works (compositions), tracks, history, genres or tags");
    return false;
}

bool sortPageArg(App &a, const std::string &p)
{
    if (jget(a.store.prop("sortOptionsAll"), p).is_array())
        return true;
    a.fail(Usage, "PAGE is albums, artists, composers, works, tracks, genres, tags or playlists");
    return false;
}

void viewShow(ExtCtx &c)
{
    if (!pageArg(c.a, c.pos[0]))
        return;
    printView(c.a, c.pos[0]);
    c.a.done(Ok);
}

void finishView(App &a, const std::string &page, const std::string &what)
{
    a.awaitMessage(900, [&a, page, what](const std::string &m) {
        if (!m.empty() && failureWords(m)) {
            finishWith(a, false, m);
            return;
        }
        if (!what.empty() && !a.o.json)
            a.out(what);
        printView(a, page);
        a.done(Ok);
    });
}

// Builds the new view: the stored one with only the given parts changed.
void applyView(App &a, const std::string &page, Json view, const Json &focusRows, bool replaceFocus, const std::string &sortSpec, const std::string &what)
{
    if (replaceFocus)
        view["focus"] = focusRows;
    std::string key, err;
    int calls = 0;
    if (!sortSpec.empty()) {
        calls = sortCalls(a, page, sortSpec, &key, &err);
        if (calls < 0) {
            a.fail(Usage, err);
            return;
        }
    }
    sendView(a, page, view);
    if (calls)
        sendSort(a, page, key, calls);
    finishView(a, page, what);
}

void viewSet(ExtCtx &c)
{
    App &a = c.a;
    const std::string page = c.pos[0];
    if (!pageArg(a, page))
        return;
    Json view = currentView(a, page);
    bool changed = false;
    if (a.o.values.count("text")) {
        view["filter"] = a.o.value("text");
        changed = true;
    }
    if (a.o.values.count("favorites")) {
        bool on = false;
        if (!parseSwitch(a.o.value("favorites"), &on)) {
            a.fail(Usage, "--favorites takes on or off");
            return;
        }
        if (!hasFocus(page)) {
            a.fail(Failed, "Roon has no heart on that page.");
            return;
        }
        view["favorites"] = on;
        changed = true;
    }
    for (const std::string &t : a.o.all("set")) {
        const size_t eq = t.find('=');
        const std::string k = t.substr(0, eq), v = eq == std::string::npos ? "" : t.substr(eq + 1);
        bool on = false;
        if (k == "classical" && parseSwitch(v, &on) && page == "works")
            view["classical"] = on;
        else if (k.starts_with("columns.") && (page == "tracks" || page == "works"))
            view["columns"][k.substr(8)] = v;
        else {
            a.fail(Usage, "--set takes classical=on|off (compositions) or columns.NAME=TEXT (tracks: title, album, albumArtist, artist, composer, path; compositions: title, composer, period, form, instrumentation)");
            return;
        }
        changed = true;
    }
    for (const std::string &t : a.o.all("match")) {
        const size_t eq = t.find('=');
        const std::string v = eq == std::string::npos ? "" : lower(t.substr(eq + 1));
        if (eq == std::string::npos || (v != "all" && v != "any")) {
            a.fail(Usage, "--match takes COLUMN=all or COLUMN=any");
            return;
        }
        view["modes"][t.substr(0, eq)] = v;
        changed = true;
    }
    const std::string sortSpec = a.o.value("sort");
    const auto &focusArgs = a.o.all("focus");
    if (!changed && focusArgs.empty() && sortSpec.empty()) {
        a.fail(Usage, "nothing to set (--text, --favorites, --focus, --match, --set, --sort)");
        return;
    }
    if (focusArgs.empty()) {
        applyView(a, page, view, Json::array(), false, sortSpec, "Applied.");
        return;
    }
    if (!hasFocus(page)) {
        a.fail(Failed, "Roon has no Focus panel on that page.");
        return;
    }
    auto wants = std::make_shared<std::vector<Want>>();
    for (const std::string &t : focusArgs) {
        Want w;
        if (!parseWant(t, &w)) {
            a.fail(Usage, "--focus takes COLUMN=VALUE or COLUMN!=VALUE");
            return;
        }
        wants->push_back(w);
    }
    withPanel(a, page, [&a, page, view, wants, sortSpec] {
        // modes: COLUMN names are the panel's ids
        Json v = view;
        resolveFocus(a, wants, 0, std::make_shared<Json>(Json::array()), [&a, page, v, sortSpec](const Json &rows, const std::string &err) {
            if (!err.empty()) {
                a.fail(Failed, err);
                return;
            }
            applyView(a, page, v, rows, true, sortSpec, "Applied.");
        });
    });
}

// view focus PAGE COL=VAL...  (adds)    view unfocus PAGE COL[=VAL]...  (removes)
void viewFocus(ExtCtx &c)
{
    App &a = c.a;
    const std::string page = c.pos[0];
    if (!pageArg(a, page))
        return;
    if (!hasFocus(page)) {
        a.fail(Failed, "Roon has no Focus panel on that page.");
        return;
    }
    auto wants = std::make_shared<std::vector<Want>>();
    for (size_t i = 1; i < c.pos.size(); ++i) {
        Want w;
        if (!parseWant(c.pos[i], &w)) {
            a.fail(Usage, "needs COLUMN=VALUE or COLUMN!=VALUE");
            return;
        }
        wants->push_back(w);
    }
    const Json view = currentView(a, page);
    withPanel(a, page, [&a, page, view, wants] {
        resolveFocus(a, wants, 0, std::make_shared<Json>(Json::array()), [&a, page, view](const Json &rows, const std::string &err) {
            if (!err.empty()) {
                a.fail(Failed, err);
                return;
            }
            Json v = view;
            Json focus = jget(v, "focus").is_array() ? v["focus"] : Json::array();
            for (const auto &r : rows) {
                bool replaced = false;
                for (auto &f : focus)
                    if (jstr(f, "column") == jstr(r, "column") && jstr(f, "id") == jstr(r, "id")) {
                        f = r;
                        replaced = true;
                    }
                if (!replaced)
                    focus.push_back(r);
            }
            applyView(a, page, v, focus, true, "", "Applied.");
        });
    });
}

void viewUnfocus(ExtCtx &c)
{
    App &a = c.a;
    const std::string page = c.pos[0];
    if (!pageArg(a, page))
        return;
    Json view = currentView(a, page);
    Json keep = Json::array();
    const Json &cur = jget(view, "focus");
    size_t removed = 0;
    for (const auto &f : cur) {
        bool drop = false;
        for (size_t i = 1; i < c.pos.size(); ++i) {
            const size_t eq = c.pos[i].find('=');
            const std::string col = lower(c.pos[i].substr(0, eq)), val = eq == std::string::npos ? "" : lower(c.pos[i].substr(eq + 1));
            if (lower(jstr(f, "column")) == col && (val.empty() || lower(jstr(f, "id")) == val || lower(jstr(f, "text")) == val))
                drop = true;
        }
        if (drop)
            ++removed;
        else
            keep.push_back(f);
    }
    if (!removed) {
        a.fail(Failed, "none of that is in the Focus (loom view show " + page + ")");
        return;
    }
    applyView(a, page, view, keep, true, "", "Removed " + std::to_string(removed) + ".");
}

void viewClear(ExtCtx &c)
{
    App &a = c.a;
    if (!pageArg(a, c.pos[0]))
        return;
    sendView(a, c.pos[0], Json::object());
    finishView(a, c.pos[0], "Cleared.");
}

void viewColumns(ExtCtx &c)
{
    App &a = c.a;
    const std::string page = c.pos[0];
    if (!pageArg(a, page))
        return;
    if (!hasFocus(page)) {
        a.fail(Failed, "Roon has no Focus panel on that page.");
        return;
    }
    const std::string only = c.pos.size() > 1 ? c.pos[1] : "";
    withPanel(a, page, [&a, only] {
        const Json cols = a.store.prop("focusColumns");
        if (a.o.json) {
            a.printJson(cols);
            a.done(Ok);
            return;
        }
        const Json *one = only.empty() ? nullptr : columnNamed(cols, only);
        if (!only.empty() && !one) {
            a.fail(Failed, "no Focus column '" + only + "' on this page");
            return;
        }
        for (const auto &col : cols) {
            if (one && one != &col)
                continue;
            std::string title = sanitize(jstr(col, "title"));
            std::string head = a.bold(title) + a.dim("  [" + jstr(col, "id") + "]");
            if (!jstr(col, "group").empty())
                head += a.dim("  " + jstr(col, "group"));
            if (jbool(col, "multi"))
                head += a.dim("  (several values; --match " + jstr(col, "id") + "=all|any)");
            a.out(head);
            const Json &vals = one ? (jget(col, "all").empty() ? jget(col, "values") : jget(col, "all")) : jget(col, "values");
            if (vals.empty())
                a.out(a.dim("    " + sanitize(jstr(col, "empty"))));
            for (const auto &v : vals)
                a.out("    " + fitCols(sanitize(jstr(v, "text")), 30) + fitCols(v.contains("count") ? std::to_string(jint(v, "count")) : "", 8) + a.dim(jstr(v, "id")) + (jbool(v, "selected") ? (jbool(v, "exclude") ? "  excluded" : "  applied") : ""));
            if (!jstr(col, "more").empty() && !one)
                a.out(a.dim("    more: loom view columns " + std::string("PAGE ") + jstr(col, "id") + "  /  loom view more PAGE " + jstr(col, "id") + " TEXT"));
            if (jget(col, "years").is_array() && one)
                for (const auto &y : col["years"])
                    a.out("    " + std::to_string(jint(y, "year")) + "  " + std::to_string(jint(y, "count")));
            if (jget(col, "days").is_array() && one)
                for (const auto &d : col["days"])
                    a.out("    " + jstr(d, "date") + "  " + std::to_string(jint(d, "count")));
            if (jget(col, "bitrate").is_object())
                a.out("    lossy bitrates in view: " + std::to_string(jint(col["bitrate"], "min")) + ".." + std::to_string(jint(col["bitrate"], "max")) + " kbps (bitrate=MIN..MAX)");
        }
        a.done(Ok);
    });
}

void viewMore(ExtCtx &c)
{
    App &a = c.a;
    const std::string page = c.pos[0];
    if (!pageArg(a, page))
        return;
    if (!hasFocus(page)) {
        a.fail(Failed, "Roon has no Focus panel on that page.");
        return;
    }
    const std::string col = c.pos[1], filter = c.pos.size() > 2 ? c.pos[2] : "";
    withPanel(a, page, [&a, col, filter] {
        const Json *cc = columnNamed(a.store.prop("focusColumns"), col);
        const std::string id = cc ? jstr(*cc, "id") : col;
        a.ipc.call("focusMore", Json{{"column", id}, {"filter", filter}});
        waitProp(a, "focusMore", [&a, id] { const Json &m = a.store.prop("focusMore"); return jstr(m, "column") == id && !jbool(m, "loading"); }, 8000, [&a](bool ok) {
            const Json m = a.store.prop("focusMore");
            if (!ok) {
                a.fail(TimedOut, "Roon didn't send the list in time.");
                return;
            }
            if (a.o.json)
                a.printJson(m);
            else {
                const std::string lim = a.o.value("limit");
                size_t n = lim.empty() ? 1000000 : size_t(base::parseInt32(lim).value_or(0));
                for (const auto &r : jget(m, "rows")) {
                    if (n-- == 0)
                        break;
                    a.out(fitCols(sanitize(jstr(r, "text")), 40) + fitCols(r.contains("count") ? std::to_string(jint(r, "count")) : "", 8) + a.dim(jstr(r, "id")));
                }
                if (jget(m, "rows").empty())
                    a.out(a.dim("Nothing found."));
            }
            a.done(Ok);
        });
    });
}

void viewSorts(ExtCtx &c)
{
    App &a = c.a;
    const std::string page = c.pos[0];
    if (!sortPageArg(a, page))
        return;
    const Json &opts = jget(a.store.prop("sortOptionsAll"), page);
    const Json cur = jget(a.store.prop("sorts"), page);
    if (a.o.json) {
        a.printJson(Json{{"selected", cur}, {"options", opts}});
        a.done(Ok);
        return;
    }
    if (!opts.is_array() || opts.empty()) {
        a.out(a.dim("This page has no sort options."));
        a.done(Ok);
        return;
    }
    for (const auto &o : opts) {
        const bool sel = jstr(cur, "key") == jstr(o, "key");
        a.out(std::string(sel ? "* " : "  ") + fitCols(jstr(o, "key"), 18) + fitCols(sanitize(jstr(o, "text")), 22)
              + (jbool(o, "dir") ? (sel ? (jbool(cur, "asc") ? "ascending" : "descending") : (jbool(o, "asc") ? "starts ascending" : "starts descending")) : "shuffled; pick it again to reshuffle"));
    }
    a.done(Ok);
}

void viewSort(ExtCtx &c)
{
    App &a = c.a;
    const std::string page = c.pos[0];
    if (!sortPageArg(a, page))
        return;
    std::string key, err;
    const int n = sortCalls(a, page, c.pos[1], &key, &err);
    if (n < 0) {
        a.fail(Usage, err);
        return;
    }
    sendSort(a, page, key, n);
    a.awaitMessage(600, [&a, page](const std::string &) {
        const Json cur = jget(a.store.prop("sorts"), page);
        if (!a.o.json)
            a.out("Sort  " + jstr(cur, "key") + (jstr(cur, "key") == "random" ? "" : jbool(cur, "asc") ? " ascending" : " descending"));
        else
            a.printJson(cur);
        a.done(Ok);
    });
}

// ---- smart playlists from a view ------------------------------------------------------------------------------------------------

void smartCreate(ExtCtx &c)
{
    App &a = c.a;
    const std::string page = a.o.value("page", "albums");
    if (page != "albums" && page != "tracks") {
        a.fail(Usage, "--page is albums or tracks");
        return;
    }
    a.ipc.call("createSmartPlaylist", Json{{"name", c.pos[0]}, {"page", page}});
    waitProp(a, "callResult", [&a] { return jstr(a.store.prop("callResult"), "call") == "createSmartPlaylist"; }, 8000, [&a, name = c.pos[0]](bool ok) {
        const Json r = a.store.prop("callResult");
        if (!ok)
            finishWith(a, true, "Sent: Created the smart playlist “" + name + "” if Roon accepted it.");
        else
            finishWith(a, jbool(r, "ok"), jbool(r, "ok") ? "Created the smart playlist “" + name + "”." : jstr(r, "text"));
    });
}

void smartUpdate(ExtCtx &c)
{
    App &a = c.a;
    const std::string page = a.o.value("page", "albums");
    a.ipc.call("updateSmartPlaylist", Json{{"oid", c.pos[0]}, {"page", page}});
    finishSent(a, "Saved the current view into the smart playlist.", 1500);
}

void smartEdit(ExtCtx &c)
{
    App &a = c.a;
    a.ipc.call("smartPlaylistEdit", Json{{"oid", c.pos[0]}});
    waitProp(a, "smartPlaylistFocus", [&a, oid = c.pos[0]] { return jstr(a.store.prop("smartPlaylistFocus"), "oid") == oid; }, 6000, [&a](bool ok) {
        const Json s = a.store.prop("smartPlaylistFocus");
        if (!ok) {
            a.fail(TimedOut, "Roon didn't load the smart playlist in time.");
            return;
        }
        const std::string page = jstr(s, "page").empty() ? "albums" : jstr(s, "page");
        if (!a.o.json)
            a.out("Loaded the focus of “" + sanitize(jstr(s, "name")) + "” into the " + page + " view.");
        printView(a, page);
        a.done(Ok);
    });
}

void smartShow(ExtCtx &c)
{
    App &a = c.a;
    a.ipc.call("smartPlaylistFocus", Json{{"oid", c.pos[0]}});
    waitProp(a, "smartPlaylistFocus", [&a, oid = c.pos[0]] { return jstr(a.store.prop("smartPlaylistFocus"), "oid") == oid; }, 6000, [&a](bool ok) {
        const Json s = a.store.prop("smartPlaylistFocus");
        if (!ok) {
            a.fail(TimedOut, "Roon didn't answer in time.");
            return;
        }
        if (a.o.json) {
            a.printJson(s);
            a.done(Ok);
            return;
        }
        a.out(a.bold(sanitize(jstr(s, "name"))) + "  smart " + (jstr(s, "kind") == "track" ? "track" : "album") + " playlist");
        const Json &v = jget(s, "view");
        if (jbool(v, "favorites"))
            a.out("  only favorites");
        if (!jstr(v, "filter").empty())
            a.out("  text: " + sanitize(jstr(v, "filter")));
        for (const auto &f : jget(v, "focus"))
            a.out("  " + std::string(jbool(f, "exclude") ? "not " : "") + sanitize(jstr(f, "column")) + " = " + sanitize(jstr(f, "text").empty() ? jstr(f, "id") : jstr(f, "text")));
        a.done(Ok);
    });
}

// ---- the browsers of detail pages: an artist's Discography / Recordings / Compositions, a composition's Albums / Recordings --------------

struct DetailKind {
    const char *noun, *which, *call, *viewProp, *focusPath;
};
const DetailKind kDetails[] = {
    {"artist", "discography", "artistDiscographyView", "discographyView", "artist.discographyFocus"},
    {"artist", "recordings", "artistRecordingsView", "recordingsView", "artist.recordingsFocus"},
    {"artist", "works", "artistWorksView", "worksView", "artist.worksFocus"},
    {"work", "albums", "workView", "view", "work.focus"},
    {"work", "recordings", "workView", "view", "work.focus"},
};

// loom artist view KEY discography|recordings|works / loom work view KEY albums|recordings
//   [--sort SORT[:asc|desc]] [--text TEXT] [--favorites on|off] [--set library=on|off] [--set complete=on|off] [--focus COLUMN=VALUE]...
void detailView(ExtCtx &c)
{
    App &a = c.a;
    const std::string noun = a.o.command, key = c.pos[0], which = lower(c.pos[1]);
    const DetailKind *dk = nullptr;
    for (const DetailKind &d : kDetails)
        if (noun == d.noun && which == d.which)
            dk = &d;
    if (!dk) {
        a.fail(Usage, noun == "artist" ? "WHICH is discography, recordings or works" : "WHICH is albums or recordings");
        return;
    }
    a.ipc.call(noun == "artist" ? "openArtist" : "openWork", Json{{"key", key}});
    const std::string prop = noun;
    waitPropNow(a, "", [&a, prop, key] { const Json &v = a.store.prop(prop); return jstr(v, "key") == key || jstr(v, "oid") == key; }, 9000, [&a, dk, which, key](bool ok) {
        if (!ok) {
            a.fail(Failed, "Roon didn't open that page.");
            return;
        }
        const std::string noun2 = dk->noun;
        const Json page = a.store.prop(noun2);
        Json view = noun2 == "artist" ? jget(page, dk->viewProp) : jget(page, "view");
        if (!view.is_object())
            view = Json::object();
        if (noun2 == "work")
            view["view"] = which;
        if (a.o.values.count("text"))
            view["text"] = a.o.value("text");
        if (a.o.values.count("favorites")) {
            bool on = false;
            if (!parseSwitch(a.o.value("favorites"), &on)) {
                a.fail(Usage, "--favorites takes on or off");
                return;
            }
            view["favorites"] = on;
        }
        for (const std::string &t : a.o.all("set")) {
            const size_t eq = t.find('=');
            const std::string k = t.substr(0, eq);
            bool on = false;
            if (eq == std::string::npos || (k != "library" && k != "complete") || !parseSwitch(t.substr(eq + 1), &on)) {
                a.fail(Usage, "--set takes library=on|off or complete=on|off (recordings: Only complete performances)");
                return;
            }
            view[k] = on;
        }
        for (const std::string &t : a.o.all("match")) {
            const size_t eq = t.find('=');
            const std::string v = eq == std::string::npos ? "" : lower(t.substr(eq + 1));
            if (eq == std::string::npos || (v != "all" && v != "any")) {
                a.fail(Usage, "--match takes COLUMN=all or COLUMN=any");
                return;
            }
            view["modes"][t.substr(0, eq)] = v;
        }
        if (a.o.values.count("sort")) {
            std::string s = a.o.value("sort"), dir;
            if (const size_t cpos = s.find(':'); cpos != std::string::npos) {
                dir = lower(s.substr(cpos + 1));
                s.resize(cpos);
            }
            static const char *sorts[] = {"Popularity", "Date", "ReleaseDate", "Title", "AlbumTitle"};
            std::string found;
            for (const char *x : sorts)
                if (lower(x) == lower(s))
                    found = x;
            if (found.empty() || (!dir.empty() && dir != "asc" && dir != "desc")) {
                a.fail(Usage, "--sort is Popularity, Date, ReleaseDate, Title or AlbumTitle, then :asc or :desc");
                return;
            }
            view[noun2 == "work" ? "ordering" : "sort"] = found;
            if (!dir.empty())
                view["ascending"] = dir == "asc";
        }
        auto send = [&a, dk, noun2, view, key](const Json &focusRows, bool replace) {
            Json v = view;
            if (replace)
                v["focus"] = focusRows;
            a.ipc.call(dk->call, noun2 == "artist" ? Json{{"view", v}} : v);
            a.awaitMessage(900, [&a, v](const std::string &) {
                if (a.o.json)
                    a.printJson(v);
                else
                    a.out("Applied: " + v.dump());
                a.done(Ok);
            });
        };
        const auto &focusArgs = a.o.all("focus");
        if (focusArgs.empty()) {
            if (view.empty() || (a.o.values.empty() && a.o.all("set").empty())) {
                // nothing to change: show the panel and the view
                const std::string fp = dk->focusPath;
                const Json &cols = jpath(a.store.props(), fp);
                if (a.o.json) {
                    a.printJson(Json{{"view", view}, {"focus", cols}});
                } else {
                    a.out(a.bold(noun2 + " " + which) + a.dim("  " + view.dump()));
                    for (const auto &col : cols) {
                        a.out(sanitize(jstr(col, "title")) + a.dim("  [" + jstr(col, "id") + "]"));
                        for (const auto &v : jget(col, "values"))
                            a.out("    " + fitCols(sanitize(jstr(v, "text")), 30) + fitCols(std::to_string(jint(v, "count")), 8) + a.dim(jstr(v, "id")) + (jbool(v, "selected") ? "  applied" : ""));
                    }
                }
                a.done(Ok);
                return;
            }
            send(Json::array(), false);
            return;
        }
        auto wants = std::make_shared<std::vector<Want>>();
        for (const std::string &t : focusArgs) {
            Want w;
            if (!parseWant(t, &w)) {
                a.fail(Usage, "--focus takes COLUMN=VALUE or COLUMN!=VALUE");
                return;
            }
            wants->push_back(w);
        }
        gColumnsPath = dk->focusPath;
        resolveFocus(a, wants, 0, std::make_shared<Json>(Json::array()), [&a, send](const Json &rows, const std::string &err) {
            gColumnsPath = "focusColumns";
            if (!err.empty()) {
                a.fail(Failed, err);
                return;
            }
            send(rows, true);
        });
    });
}

void artistLibrarySort(ExtCtx &c)
{
    App &a = c.a;
    std::string s = c.pos[0], dir;
    if (const size_t cpos = s.find(':'); cpos != std::string::npos) {
        dir = lower(s.substr(cpos + 1));
        s.resize(cpos);
    }
    static const char *sorts[] = {"Popularity", "ReleaseDate", "Title"};
    std::string found;
    for (const char *x : sorts)
        if (lower(x) == lower(s))
            found = x;
    if (found.empty()) {
        a.fail(Usage, "SORT is Popularity, ReleaseDate or Title (then :asc or :desc)");
        return;
    }
    Json args = Json{{"sort", found}};
    if (!dir.empty())
        args["ascending"] = dir == "asc";
    a.ipc.call("artistLibrarySort", args);
    finishSent(a, "Sorted albums in my library by " + found + ".");
}

} // namespace

void extView(std::vector<ExtVerb> &out)
{
    static const ExtVerb table[] = {
        {"view", "show", "PAGE", "Show the view of a library browser page: text filter, heart, applied Focus, match modes and sort. PAGE: albums, artists, composers, works, tracks, history, genres, tags.", "LB-02 LB-03 LB-26 LB-27 LB-29 LB-109", 1, viewShow},
        {"view", "set", "PAGE [--text TEXT] [--favorites on|off] [--focus COLUMN=VALUE]... [--match COLUMN=all|any]... [--set classical=on|off] [--set columns.NAME=TEXT] [--sort KEY[:asc|desc]]", "Change the view (only what is given; --focus replaces the whole Focus). The view is loomd's and every Loom window shows it.", "LB-01 LB-02 LB-05 LB-14 LB-15 LB-16 LB-17 LB-18 LB-19 LB-20 LB-21 LB-22 LB-23 LB-24 LB-25 LB-28 LB-34 LB-35 LB-42 LB-43 LB-47 LB-48 LB-59 LB-64 LB-68 LB-73 LB-88 DT-97", 1, viewSet},
        {"view", "focus", "PAGE COLUMN=VALUE...", "Add Focus values to the view (COLUMN!=VALUE leaves a value out; ranges are MIN..MAX).", "LB-16 LB-22 LB-26 LB-28 LB-39 LB-44 LB-50 LB-69", 2, viewFocus},
        {"view", "unfocus", "PAGE COLUMN[=VALUE]...", "Remove Focus values from the view.", "LB-03", 2, viewUnfocus},
        {"view", "clear", "PAGE", "Reset the view: no filter, no heart, no Focus.", "LB-01 LB-03", 1, viewClear},
        {"view", "columns", "PAGE [COLUMN]", "Show the Focus panel of the page: its columns, values and counts (one column in full).", "LB-14 LB-15 LB-17 LB-18 LB-19 LB-20 LB-21 LB-23 LB-24 LB-25 LB-27 LB-43 LB-48 LB-59 LB-68 LB-122", 1, viewColumns},
        {"view", "more", "PAGE COLUMN [TEXT] [--limit N]", "The \"View more\" list of a Focus column (genres, people, places, tags, ...), searched on the Core.", "LB-26 LB-29", 2, viewMore},
        {"view", "sorts", "PAGE", "List the sort options of the page and the selected one.", "LB-34 LB-42 LB-47 LB-73 LB-88", 1, viewSorts},
        {"view", "sort", "PAGE KEY[:asc|desc]", "Sort the page (the same key again flips the direction; random reshuffles).", "LB-05 LB-34 LB-35 LB-42 LB-47 LB-73 LB-88", 2, viewSort},
        {"view", "smart-create", "NAME [--page albums|tracks]", "Create a Smart Playlist from the stored view of My Albums or Tracks.", "LB-04 LB-60 LB-108", 1, smartCreate},
        {"view", "smart-update", "PLAYLIST_OID [--page albums|tracks]", "Save the stored view into an existing Smart Playlist.", "LB-109", 1, smartUpdate},
        {"view", "smart-edit", "PLAYLIST_OID", "Load a Smart Playlist's focus into its browser's view (Edit Focus).", "LB-109 LB-39", 1, smartEdit},
        {"view", "smart-show", "PLAYLIST_OID", "Show the focus saved in a Smart Playlist.", "LB-109", 1, smartShow},
        {"artist", "view", "KEY discography|recordings|works [--sort Popularity|Date|ReleaseDate|Title[:asc|desc]] [--text TEXT] [--favorites on|off] [--set library=on] [--set complete=on] [--focus COLUMN=VALUE]...", "Change what an artist's Discography, Recordings or Compositions list shows (sort, filter, Library toggle, Only complete performances, Focus). Without options it shows the Focus columns.", "DT-68 DT-69 DT-70 DT-97 DT-131", 2, detailView},
        {"work", "view", "KEY albums|recordings [--sort ...] [--text TEXT] [--favorites on|off] [--set library=on] [--set complete=on] [--focus COLUMN=VALUE]...", "The same for a composition page: View Albums / Recordings, Sort by, Only complete recordings, Filter, Focus.", "DT-97 DT-131", 2, detailView},
        {"artist", "library-sort", "SORT[:asc|desc]", "Sort the \"Albums in my library\" of the artist page (Popularity, ReleaseDate, Title).", "DT-56", 1, artistLibrarySort},
    };
    for (const ExtVerb &v : table)
        out.push_back(v);
}

} // namespace loom::cli
