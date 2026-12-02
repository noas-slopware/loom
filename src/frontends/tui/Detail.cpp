// The detail pages' browsers: the toolbar (View, Sort by, direction, Library, Favorites, Filter, Focus) and the Focus
// value pickers shared by the artist's Discography / Recordings / Compositions and the composition page, the artist's
// view-all albums page, Shows and Concerts. Everything is read from the `artist` / `work` props (docs "Artist and
// composition pages, round 2").
#include "App.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::tui {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using base::jdouble;
using client2::formatTime;
using client2::sanitize;

namespace {
std::string s(const Json &j, const char *k)
{
    const Json &v = jget(j, k);
    return v.is_string() ? sanitize(v.get<std::string>()) : v.is_number() ? std::to_string(v.get<int64_t>()) : std::string();   // false / null are not text
}

std::string names(const Json &list)
{
    std::string out;
    if (list.is_array())
        for (const auto &p : list)
            out += (out.empty() ? "" : ", ") + sanitize(p.is_string() ? p.get<std::string>() : jstr(p, "name"));
    return out;
}

std::string badges(const Json &a)
{
    std::string b;
    auto add = [&](bool on, const char *t) {
        if (on)
            b += (b.empty() ? "" : ", ") + std::string(t);
    };
    add(jbool(a, "isPick"), "Album pick");
    add(jbool(a, "favorite"), "Favorite");
    add(jbool(a, "banned"), "Banned");
    add(jbool(a, "isLive"), "Live");
    add(jbool(a, "isCompilation"), "Compilation");
    add(jbool(a, "isBootleg"), "Bootleg");
    add(jint(a, "mediaCount") > 1, "Multi-disc set");
    add(!jbool(a, "inLibrary") && jstr(a, "service").size(), "streaming");
    return b;
}
} // namespace

// One row of a browser's toolbar and the Focus entry (DT-68, DT-69, DT-70, DT-97).
void App::detailBar(std::vector<PRow> &rows, const Json &view, const DetailBar &bar)
{
    std::string cur = jstr(view, bar.sortKey);
    if (cur == "CatalogNumber")
        cur = "CatalogNumber:" + jstr(view, "catalog");
    if (cur.empty())
        cur = "Popularity";
    DetailSort now;
    bool found = false;
    for (const auto &so : bar.sorts)
        if (so.value == cur) {
            now = so;
            found = true;
        }
    if (!found && !bar.sorts.empty())
        now = bar.sorts.front();
    const bool asc = view.contains("ascending") && !jget(view, "ascending").is_null() ? jbool(view, "ascending") : now.asc;
    if (!bar.sorts.empty()) {
        rows.push_back(pField("Sort by", now.text + (asc ? "  ▲" : "  ▼"), [this, bar, view, now, asc] {
            std::vector<MenuItem> items;
            for (const auto &so : bar.sorts) {
                const bool same = so.value == now.value;
                items.push_back({so.text + (same ? (asc ? "  (ascending, again for descending)" : "  (descending, again for ascending)") : ""), 0, [bar, view, so, same, asc] {
                    Json nv = view.is_object() ? view : Json::object();
                    if (so.value.rfind("CatalogNumber:", 0) == 0) {
                        nv[bar.sortKey] = "CatalogNumber";
                        nv["catalog"] = so.value.substr(14);
                    } else {
                        nv[bar.sortKey] = so.value;
                        nv.erase("catalog");
                    }
                    nv["ascending"] = same ? !asc : so.asc;
                    bar.send(nv);
                }});
            }
            openMenu("Sort by", std::move(items));
        }));
    }
    auto flip = [bar, view](const char *k, bool dflt) {
        return [bar, view, k, dflt] {
            Json nv = view.is_object() ? view : Json::object();
            const bool on = nv.contains(k) ? jbool(nv, k) : dflt;
            nv[k] = !on;
            bar.send(nv);
        };
    };
    if (bar.libraryFavorites) {
        rows.push_back(pToggle("Library", jbool(view, "library"), flip("library", false)));
        rows.push_back(pToggle("Favorites", jbool(view, "favorites"), flip("favorites", false)));
    }
    if (!bar.completeLabel.empty())
        rows.push_back(pToggle(bar.completeLabel, view.contains("complete") ? jbool(view, "complete") : bar.completeDefault, flip("complete", bar.completeDefault)));
    rows.push_back(pField("Filter", sanitize(jstr(view, "text")), [this, bar, view] {
        openPrompt("Filter", jstr(view, "text"), [bar, view](const std::string &t) {
            Json nv = view.is_object() ? view : Json::object();
            nv["text"] = base::trimmed(t);
            bar.send(nv);
        });
    }));
    if (bar.focusCols.is_array() && !bar.focusCols.empty()) {
        const size_t n = jget(view, "focus").is_array() ? jget(view, "focus").size() : 0;
        rows.push_back(pItem("Focus", n ? std::to_string(n) + " applied" : "", [this, bar, view] { openDetailFocus(bar); }));
    }
}

// The Focus panel of a detail page: columns `[{id, title, mode?, multi, values, all, more}]`, applied values in view.focus.
void App::openDetailFocus(const DetailBar &bar)
{
    pushPanel("Focus", [this, bar](std::vector<PRow> &rows) {
        const Json view = bar.viewNow();
        const Json cols = bar.colsNow();
        const Json applied = jget(view, "focus").is_array() ? jget(view, "focus") : Json::array();
        auto apply = [bar](Json focus, Json modes) {
            Json nv = bar.viewNow();
            if (!nv.is_object())
                nv = Json::object();
            nv["focus"] = focus;
            if (modes.is_object())
                nv["modes"] = modes;
            bar.send(nv);
        };
        rows.push_back(pItem("Clear Focus", applied.empty() ? "" : std::to_string(applied.size()) + " applied", [apply] { apply(Json::array(), Json::object()); }));
        const Json &counts = bar.countsNow();
        if (counts.is_object() && !counts.empty()) {
            std::string line;
            for (const auto &[k, label] : std::vector<std::pair<const char *, const char *>>{{"inLibrary", "in library"}, {"favorite", "favorite"}, {"played", "played"}, {"live", "live"}, {"complete", "complete"}})
                if (jint(counts, k))
                    line += (line.empty() ? "" : ", ") + std::to_string(jint(counts, k)) + " " + label;
            if (!line.empty())
                rows.push_back(pText(line, true));
        }
        if (!cols.is_array() || cols.empty()) {
            rows.push_back(pText("Nothing to filter by.", true));
            return;
        }
        for (const auto &c : cols) {
            const std::string cid = jstr(c, "id");
            const bool multi = jbool(c, "multi");
            const Json modes = jget(view, "modes").is_object() ? jget(view, "modes") : Json::object();
            std::string mode = jstr(modes, cid.c_str());
            if (mode.empty())
                mode = jstr(c, "mode");
            rows.push_back(pHead(s(c, "title")));
            if (multi && !mode.empty())
                rows.push_back(pItem("Match " + std::string(mode == "any" ? "any" : "all"), "(Enter switches)", [apply, applied, modes, cid, mode] {
                    Json m = modes;
                    m[cid] = mode == "any" ? "all" : "any";
                    apply(applied, m);
                }));
            const Json &all = jget(c, "all").is_array() && !jget(c, "all").empty() ? jget(c, "all") : jget(c, "values");
            if (!all.is_array() || all.empty()) {
                rows.push_back(pText("Nothing to show", true));
                continue;
            }
            for (const auto &v : all) {
                const std::string vid = jstr(v, "id");
                const Json val = v;
                bool on = false, ex = false;
                for (const auto &x : applied)
                    if (jstr(x, "column") == cid && jstr(x, "id") == vid) {
                        on = true;
                        ex = jbool(x, "exclude");
                    }
                auto set = [apply, applied, cid, vid, val, multi, modes](bool include, bool exclude) {
                    Json f = Json::array();
                    for (const auto &x : applied)
                        if (!(jstr(x, "column") == cid && (jstr(x, "id") == vid || !multi)))
                            f.push_back(x);
                    if (include || exclude)
                        f.push_back(Json{{"column", cid}, {"id", vid}, {"text", jstr(val, "text")}, {"exclude", exclude}});
                    apply(f, modes);
                };
                PRow r = pToggle(s(v, "text") + (ex ? "  (excluded)" : ""), on, [set, on] { set(!on, false); });
                r.right = jint(v, "count") ? std::to_string(jint(v, "count")) : std::string();
                r.alt = [set] { set(false, true); };
                rows.push_back(r);
            }
        }
    }, "Enter / Space: include   M: exclude   Esc: close");
}

// --- the artist page: Discography, Compositions, Shows, Concerts -----------------------------------------------------------

void App::openArtistTabs()
{
    const Json &ar = m_store.prop("artist");
    if (jstr(ar, "key") != m_artistKey)
        return;
    std::vector<MenuItem> items;
    items.push_back({"Discography", 'd', [this] { openArtistDiscography(false); }});
    if (jget(ar, "discographyViews").is_array() && jget(ar, "discographyViews").size() > 1)
        items.push_back({"Recordings", 'r', [this] { openArtistDiscography(true); }});
    items.push_back({"Compositions", 'c', [this] { openArtistWorks(); }});
    items.push_back({"Shows", 's', [this] { openArtistShows(); }, jget(jget(ar, "shows"), "rows").is_array() && !jget(jget(ar, "shows"), "rows").empty()});
    items.push_back({"Upcoming Concerts", 'u', [this] { openArtistConcerts(); }});
    items.push_back({"View all tracks", 't', [this] {
        const Json &a = m_store.prop("artist");
        closePanels();
        m_libTab = 2;
        go(View::Library);
        m_filterText = jstr(a, "name");
        applyFilter();
    }});
    items.push_back({"View all albums", 'a', [this] {
        const Json &a = m_store.prop("artist");
        m_ipc.setProp("albumsView", Json{{"focus", Json::array({Json{{"column", "performers"}, {"id", jstr(a, "oid")}, {"text", jstr(a, "name")}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}});
        closePanels();
        m_libTab = 0;
        go(View::Library);
    }});
    openMenu(sanitize(jstr(ar, "name")), std::move(items));
}

void App::openArtistDiscography(bool recordings)
{
    auto rec = std::make_shared<bool>(recordings);
    if (recordings && !jget(m_store.prop("artist"), "recordings").is_array())
        m_ipc.call("artistRecordingsView", Json{{"view", jget(m_store.prop("artist"), "recordingsView").is_object() ? jget(m_store.prop("artist"), "recordingsView") : Json::object()}});
    pushPanel("Discography", [this, rec](std::vector<PRow> &rows) {
        const Json &ar = m_store.prop("artist");
        const bool both = jget(ar, "discographyViews").is_array() && jget(ar, "discographyViews").size() > 1;
        if (both)
            rows.push_back(pField("View", *rec ? "Recordings" : "Albums", [this, rec, ar] {
                openMenu("View", {{"Albums", 0, [rec] { *rec = false; }}, {"Recordings", 0, [this, rec, ar] {
                    *rec = true;
                    if (!jget(ar, "recordings").is_array())
                        m_ipc.call("artistRecordingsView", Json{{"view", jget(ar, "recordingsView").is_object() ? jget(ar, "recordingsView") : Json::object()}});
                }}});
            }));
        DetailBar bar;
        bar.sortKey = "sort";
        bar.viewNow = [this, rec] { return jget(m_store.prop("artist"), *rec ? "recordingsView" : "discographyView"); };
        bar.colsNow = [this, rec] { return jget(m_store.prop("artist"), *rec ? "recordingsFocus" : "discographyFocus"); };
        bar.countsNow = [this, rec]() -> const Json & { return jget(m_store.prop("artist"), *rec ? "recordingsFocusCounts" : "discographyFocusCounts"); };
        bar.send = [this, rec](const Json &v) { m_ipc.call(*rec ? "artistRecordingsView" : "artistDiscographyView", Json{{"view", v}}); };
        bar.focusCols = bar.colsNow();
        if (*rec) {
            bar.sorts = {{"Popularity", "Popularity", false}, {"Release date", "ReleaseDate", false}, {"Recording date", "Date", false}, {"Title", "Title", true}};
            bar.completeLabel = "Only complete performances";
            bar.completeDefault = jbool(m_store.prop("prefs"), "onlyCompletePerformances");
        } else {
            bar.sorts = {{"Popularity", "Popularity", false}, {"Date", "Date", true}, {"Title", "Title", true}};
        }
        detailBar(rows, bar.viewNow(), bar);
        if (!*rec) {
            const std::string status = jstr(ar, "discographyStatus");
            if (status != "Loaded" && status != "InProgress" && !status.empty() && !jget(ar, "discography").is_array()) {
                rows.push_back(pText(s(ar, "discographyStatusText").empty() ? "Discography unavailable" : s(ar, "discographyStatusText")));
                rows.back().err = true;
                addWrapped(rows, jstr(ar, "discographyStatusDetail"), true);
                return;
            }
            if (jbool(ar, "discographyLoading") || status == "InProgress")
                rows.push_back(pText("Loading…", true));
            const Json &groups = jget(ar, "discography");
            if (groups.is_array() && groups.empty() && !jbool(ar, "discographyLoading"))
                rows.push_back(pText("No albums.", true));
            for (const auto &g : groups) {
                rows.push_back(pHead(s(g, "title")));
                int n = 0;
                for (const auto &a : jget(g, "albums")) {
                    if (++n > 8)
                        break;
                    const std::string key = jstr(a, "key");
                    std::string right = s(a, "showType").empty() ? s(a, "year") : s(a, "showType") + "  " + s(a, "year");
                    if (!s(a, "version").empty())
                        right = s(a, "version") + "  " + right;
                    const Json row = a;
                    rows.push_back(pItem(s(a, "title"), right, [this, key] {
                        closePanels();
                        openAlbum(key);
                    }, [this, row] { openRowMenu(row, "album", "grid"); }));
                }
                if (jget(g, "albums").size() > 8 || !s(g, "viewAllTitle").empty())
                    rows.push_back(pItem(s(g, "viewAllTitle").empty() ? "Show more" : s(g, "viewAllTitle"), std::to_string(jget(g, "albums").size()) + " albums", [this, g] { openAllAlbums(g); }));
            }
        } else {
            const std::string st = jstr(ar, "recordingsStatus");
            if (!st.empty() && st != "Loaded" && st != "InProgress") {
                rows.push_back(pText(s(ar, "recordingsStatusText").empty() ? "Recordings unavailable" : s(ar, "recordingsStatusText")));
                rows.back().err = true;
                return;
            }
            const Json &recs = jget(ar, "recordings");
            if (jbool(ar, "recordingsLoading") && (!recs.is_array() || recs.empty()))
                rows.push_back(pText("Loading…", true));
            if (recs.is_array() && !recs.empty() && jint(ar, "recordingsTotal"))
                rows.push_back(pText(std::to_string(jint(ar, "recordingsTotal")) + " recordings", true));
            for (const auto &r : recs) {
                const Json row = r;
                const std::string albumKey = jstr(r, "albumKey");
                rows.push_back(pItem(s(r, "title"), s(r, "dateText"), [this, row] {
                    Json os = jget(row, "oids").is_array() ? jget(row, "oids") : Json::array();
                    m_ipc.call("playSelection", Json{{"kind", "track"}, {"oids", os}, {"how", "now"}});
                    showMessage("Playing the recording", 2500);
                }, [this, row] {
                    openItemMenu("performance", jstr(row, "performanceOid"), Json{{"context", "artistRecording"}, {"title", jstr(row, "title")}, {"albumKey", jstr(row, "albumKey")}});
                }));
                std::string d;
                auto part = [&](const std::string &label, const std::string &v) {
                    if (!v.empty())
                        d += (d.empty() ? "" : " · ") + label + " " + v;
                };
                part("Performed by", !names(jget(r, "performedByPeople")).empty() ? names(jget(r, "performedByPeople")) : s(r, "performedBy"));
                part("Composed by", names(jget(r, "composedBy")));
                part("Conducted by", names(jget(r, "conductedBy")));
                part("Featuring", names(jget(r, "featuring")));
                part(s(r, "performedLabel"), s(r, "performedText"));
                if (!d.empty())
                    addWrapped(rows, d, true, 2);
                if (!s(r, "appearsOn").empty())
                    rows.push_back(pItem("  Appears on " + s(r, "appearsOn"), "", [this, albumKey] {
                        closePanels();
                        openAlbum(albumKey);
                    }));
            }
            if (jbool(ar, "recordingsMore"))
                rows.push_back(pItem("Load more recordings", "", [this] { m_ipc.call("artistRecordingsMore"); }));
        }
    }, "Enter: open / play   M: menu   Esc: back");
}

// DT-71: the whole album list of one discography group.
void App::openAllAlbums(const Json &group)
{
    auto ps = std::make_shared<PSel>();
    ps->surface = "albums";
    ps->kind = "album";
    ps->context = "grid";
    const std::string title = s(group, "viewAllTitle").empty() ? s(group, "title") : s(group, "viewAllTitle");
    pushPanel(title, [this, group, ps](std::vector<PRow> &rows) {
        panelSelBar(rows, ps);
        for (const auto &a : jget(group, "albums")) {
            const std::string key = jstr(a, "key");
            const Json row = a;
            std::string right = s(a, "year");
            const std::string b = badges(a);
            if (!b.empty())
                right = b + "  " + right;
            panelSelRow(rows, ps, pItem(s(a, "title"), right, [this, key] {
                closePanels();
                openAlbum(key);
            }, [this, row] { openRowMenu(row, "album", "grid"); }), jstr(a, "oid"));
        }
    }, "Enter: open   M: menu   v: select   Esc: back", [this, ps] {
        if (!ps->marked.empty())
            m_ipc.call("selectionBarClear");
    }, [this, ps](const InputEvent &e, Panel &p) { return panelSelKey(e, p, ps); });
}

void App::openArtistWorks()
{
    auto ps = std::make_shared<PSel>();
    ps->surface = "composer";
    ps->kind = "work";
    ps->context = "composer";
    pushPanel("Compositions", [this, ps](std::vector<PRow> &rows) {
        const Json &ar = m_store.prop("artist");
        DetailBar bar;
        bar.sortKey = "ordering";
        bar.sorts = {{"Composition date", "CompositionDate", true}, {"Popularity", "Popularity", false}, {"Title", "Title", true}};
        for (const auto &c : jget(ar, "catalogSystems"))
            bar.sorts.push_back({sanitize(c.get<std::string>()) + " number", "CatalogNumber:" + c.get<std::string>(), true});
        bar.viewNow = [this] { return jget(m_store.prop("artist"), "worksView"); };
        bar.colsNow = [this] { return jget(m_store.prop("artist"), "worksFocus"); };
        bar.countsNow = [this]() -> const Json & { return jget(m_store.prop("artist"), "worksFocusCounts"); };
        bar.send = [this](const Json &v) { m_ipc.call("artistWorksView", v); };
        bar.focusCols = bar.colsNow();
        panelSelBar(rows, ps);
        detailBar(rows, bar.viewNow(), bar);
        const Json &works = jget(ar, "works");
        if (jbool(ar, "worksLoading") && (!works.is_array() || works.empty()))
            rows.push_back(pText("Loading…", true));
        else if (works.is_array() && works.empty())
            rows.push_back(pText(s(ar, "worksStatusText").empty() ? "No compositions." : s(ar, "worksStatusText"), true));
        if (jint(ar, "worksTotal"))
            rows.push_back(pText(std::to_string(jint(ar, "worksTotal")) + " compositions", true));
        for (const auto &w : works) {
            const std::string key = jstr(w, "key");
            const Json row = w;
            std::string sub = s(w, "form");
            if (!s(w, "period").empty())
                sub += (sub.empty() ? "" : ", ") + s(w, "period");
            panelSelRow(rows, ps, pItem(s(w, "title"), (sub.empty() ? "" : sub + "  ") + s(w, "years"), [this, key] { openWork(key); }, [this, row] { openRowMenu(row, "work", "grid"); }), jstr(w, "oid"));
        }
        if (jbool(ar, "worksMore"))
            rows.push_back(pItem("Load more compositions", "", [this] { m_ipc.call("artistWorksMore"); }));
    }, "Enter: open   M: menu   v: select   Esc: back", [this, ps] {
        if (!ps->marked.empty())
            m_ipc.call("selectionBarClear");
    }, [this, ps](const InputEvent &e, Panel &p) { return panelSelKey(e, p, ps); });
}

// DT-67: the nugs Shows tab, year by year, 30 a page.
void App::openArtistShows()
{
    pushPanel("Shows", [this](std::vector<PRow> &rows) {
        const Json &sh = jget(m_store.prop("artist"), "shows");
        if (jbool(sh, "loading") && (!jget(sh, "rows").is_array() || jget(sh, "rows").empty())) {
            rows.push_back(pText(s(sh, "loadingText").empty() ? "Loading shows..." : s(sh, "loadingText"), true));
            return;
        }
        if (!jget(sh, "rows").is_array() || jget(sh, "rows").empty()) {
            rows.push_back(pText(s(sh, "empty").empty() ? "No nugs releases found" : s(sh, "empty"), true));
            return;
        }
        std::string year;
        for (const auto &r : jget(sh, "rows")) {
            if (s(r, "year") != year) {
                year = s(r, "year");
                rows.push_back(pHead(year));
            }
            const std::string key = jstr(r, "key");
            const Json row = r;
            rows.push_back(pItem(s(r, "title"), s(r, "showDate"), [this, key] {
                closePanels();
                openAlbum(key);
            }, [this, row] { openRowMenu(row, "album", "grid"); }));
        }
        if (jbool(sh, "more"))
            rows.push_back(pItem("Load more shows", "", [this] { m_ipc.call("artistShowsMore"); }));
    }, "Enter: open   M: menu   Esc: back");
}

// DT-66: Roon's "Upcoming Concerts" (Songkick): the featured ones first, "Show all concerts" for the rest.
void App::openArtistConcerts()
{
    auto all = std::make_shared<bool>(false);
    pushPanel("Upcoming Concerts", [this, all](std::vector<PRow> &rows) {
        const Json &cs = jget(m_store.prop("artistExtras"), "concerts");
        const Json &featured = jget(cs, "featured"), &every = jget(cs, "all");
        if (jbool(cs, "loading") && (!featured.is_array() || featured.empty()) && (!every.is_array() || every.empty())) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        const Json &list = *all && every.is_array() ? every : featured;
        if (!list.is_array() || list.empty()) {
            rows.push_back(pText("No upcoming concerts", true));
            return;
        }
        for (const auto &c : list) {
            std::string when = s(c, "date");
            if (!s(c, "endDate").empty() && s(c, "endDate") != when)
                when += " to " + s(c, "endDate");
            std::string where = s(c, "venue");
            if (!s(c, "location").empty())
                where += (where.empty() ? "" : ", ") + s(c, "location");
            rows.push_back(pItem(s(c, "name"), jbool(c, "canceled") ? "Canceled" : when, [this, url = jstr(c, "url")] {
                if (!url.empty()) {
                    copyText(url);
                    showMessage("Link copied: " + url, 6000);
                }
            }));
            rows.back().err = jbool(c, "canceled");
            if (!where.empty())
                rows.push_back(pText("  " + where, true));
        }
        if (every.is_array() && every.size() > featured.size())
            rows.push_back(pItem(*all ? "Show fewer concerts" : "Show all concerts", "", [all] { *all = !*all; }));
    }, "Enter: copy the link   Esc: back");
}

// --- the album page: disc headers, disc versions, track credits, credited-on listing -------------------------------------------

// DT-28: a "Label" credit opens the album browser with that label as its Focus.
void App::openLabelBrowser(const std::string &name)
{
    if (name.empty())
        return;
    m_ipc.setProp("albumsView", Json{{"focus", Json::array({Json{{"column", "labels"}, {"id", name}, {"text", name}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}});
    closePanels();
    m_libTab = 0;
    go(View::Library);
}

// DT-21: the disc headers: "Disc N" or the disc's own title, date, "N songs" and the length, Play disc, Other versions.
void App::openAlbumDiscs()
{
    pushPanel("Discs", [this](std::vector<PRow> &rows) {
        const Json &a = m_store.prop("album");
        const Json &heads = jget(a, "discHeaders");
        if (!heads.is_object() || heads.empty()) {
            rows.push_back(pText("This album has one disc.", true));
            return;
        }
        std::vector<std::pair<int, Json>> discs;
        for (const auto &[k, v] : heads.items())
            discs.push_back({base::parseInt32(k).value_or(0), v});
        std::sort(discs.begin(), discs.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
        for (const auto &[n, d] : discs) {
            const std::string title = s(d, "title");
            rows.push_back(pHead("Disc " + std::to_string(n) + (title.empty() ? "" : ": " + title)));
            const int tc = jint(d, "tracks"), secs = jint(d, "lengthSeconds");
            std::string line = s(d, "date");
            if (tc > 0) {
                char b[24];
                snprintf(b, sizeof b, "%d:%02d", secs / 60, secs % 60);
                line += (line.empty() ? "" : " · ") + std::to_string(tc) + (tc == 1 ? " song" : " songs") + (secs > 0 ? std::string(" · ") + b : std::string());
            }
            if (!line.empty())
                rows.push_back(pText(line, true));
            rows.push_back(pItem("Play disc", "", [this, n] {
                m_ipc.call("playAlbumDisc", Json{{"disc", n}, {"how", "now"}});
                showMessage("Playing disc " + std::to_string(n), 2500);
            }));
            const std::string member = jstr(d, "memberAlbumKey");
            if (!member.empty())
                rows.push_back(pItem("Other versions", "", [this, n, member] { openDiscVersions(n, member); }));
        }
    }, "Enter: choose   Esc: back");
}

// DT-41: "Other versions" of one disc's own album (`album.discVersions`).
void App::openDiscVersions(int disc, const std::string &memberKey)
{
    m_ipc.call("discVersions", Json{{"disc", disc}, {"key", memberKey}});
    pushPanel("Other versions", [this](std::vector<PRow> &rows) {
        const Json &dv = jget(m_store.prop("album"), "discVersions");
        if (!dv.is_object() || jbool(dv, "loading")) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        if (jstr(dv, "status") == "notfound") {
            rows.push_back(pText("This album was not found."));
            rows.back().err = true;
            return;
        }
        for (const auto &v : jget(dv, "rows")) {
            std::string sub = s(v, "tracksText");
            if (!s(v, "formatText").empty())
                sub += (sub.empty() ? "" : " · ") + s(v, "formatText");
            std::string marks;
            if (jbool(v, "isLocal"))
                marks += "Library";
            for (const auto &[f, n] : std::vector<std::pair<const char *, const char *>>{{"onTidal", "TIDAL"}, {"onQobuz", "Qobuz"}, {"onKkbox", "KKBOX"}})
                if (jbool(v, f))
                    marks += (marks.empty() ? "" : ", ") + std::string(n);
            if (!marks.empty())
                sub += (sub.empty() ? "" : " · ") + marks;
            const std::string key = jstr(v, "key");
            rows.push_back(pItem(s(v, "version").empty() ? s(v, "title") : s(v, "version"), sub, [this, key] {
                closePanels();
                openAlbum(key);
            }));
        }
    }, "Enter: open the album   Esc: back", [this] { m_ipc.call("discVersionsClear"); });
}

// DT-43: the credits of the track under the cursor: Composers, Conductors, Performers, Ensembles; a name opens the artist.
void App::openTrackCreditsMenu()
{
    const Json &tracks = jget(m_store.prop("album"), "tracks");
    if (!tracks.is_array() || m_album.sel < 0 || m_album.sel >= int(tracks.size()))
        return;
    const Json &t = tracks[size_t(m_album.sel)];
    std::vector<MenuItem> items;
    bool any = false;
    for (const auto &[label, field] : std::vector<std::pair<const char *, const char *>>{{"Composers", "composedBy"}, {"Conductors", "conductedBy"}, {"Performers", "performedBy"}, {"Ensembles", "ensembles"}}) {
        const Json &list = jget(t, field);
        if (!list.is_array() || list.empty())
            continue;
        items.push_back({label, 0, nullptr, true, true});
        for (const auto &p : list) {
            any = true;
            const std::string key = jstr(p, "key");
            items.push_back({"  " + s(p, "name"), 0, [this, key] { openArtist(key); }, !key.empty()});
        }
    }
    if (!any) {
        showMessage("No credits for this track.");
        return;
    }
    openMenu(sanitize(jstr(t, "title")), std::move(items));
}

// DT-44: the tracks a person is credited on, in a list of their own; Enter plays from there.
void App::openCreditListing(const Json &credit)
{
    const std::string name = s(credit, "name"), key = jstr(credit, "key");
    pushPanel(name, [this, credit, name, key](std::vector<PRow> &rows) {
        const Json &a = m_store.prop("album");
        rows.push_back(pText("Credited on " + s(a, "title"), true));
        rows.push_back(pItem("Go to " + name, "", [this, key] {
            closePanels();
            openArtist(key);
        }));
        std::set<std::string> want;
        for (const auto &o : jget(credit, "tracks"))
            want.insert(o.is_string() ? o.get<std::string>() : std::string());
        int idx = 0;
        for (const auto &t : jget(a, "tracks")) {
            const int index = idx++;
            if (!want.count(jstr(t, "oid")))
                continue;
            std::string line = s(t, "number") + "  " + s(t, "title");
            if (jbool(t, "isLive"))
                line += " Live";
            std::string mark = jbool(t, "isPick") ? "★ Track pick" : "";
            if (jbool(t, "favorite"))
                mark += (mark.empty() ? "" : " ") + std::string("♥");
            const Json row = t;
            rows.push_back(pItem(line, mark.empty() ? formatTime(jdouble(t, "length")) : mark + "  " + formatTime(jdouble(t, "length")), [this, index] {
                m_ipc.call("playAlbumTrack", Json{{"index", index}, {"how", "from"}});
            }, [this, row, index] { openRowMenu(row, "track", "albumTrack", Json{{"albumKey", jstr(m_store.prop("album"), "key")}, {"trackIndex", index}}); }));
        }
    }, "Enter: play from here   M: menu   Esc: back");
}

} // namespace loom::tui
