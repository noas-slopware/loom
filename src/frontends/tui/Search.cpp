// Search: Roon's result sections in its order (classical first when it is), view-all pages, the client-side filter,
// Library only, autocomplete suggestions and recent searches.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::tui {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::sanitize;

namespace {
struct Sec {
    const char *field, *title, *kind;
};
std::string low(std::string t)
{
    for (auto &c : t)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return t;
}
} // namespace

const std::vector<std::pair<std::string, std::pair<std::string, std::string>>> &App::searchSections() const
{
    static std::vector<std::pair<std::string, std::pair<std::string, std::string>>> classical, normal;
    if (classical.empty()) {
        const std::pair<std::string, std::pair<std::string, std::string>> composers{"composers", {"Composers", "composer"}}, works{"works", {"Compositions", "work"}},
            radio{"stations", {"Live Radio", "station"}};
        const std::vector<std::pair<std::string, std::pair<std::string, std::string>>> mid = {
            {"artists", {"Artists", "artist"}}, {"albums", {"Albums", "album"}}, {"tracks", {"Tracks", "track"}}, {"playlists", {"Playlists", "playlist"}}, {"tags", {"Tags", "tag"}}, {"genres", {"Genres", "genre"}}};
        classical = {composers, works, radio};
        classical.insert(classical.end(), mid.begin(), mid.end());
        normal = {radio};
        normal.insert(normal.end(), mid.begin(), mid.end());
        normal.push_back(composers);
        normal.push_back(works);
        for (auto *v : {&classical, &normal}) {
            v->push_back({"labels", {"Labels", "label"}});
            v->push_back({"nugsVenues", {"Shows: Venues", "nugsVenue"}});
            v->push_back({"nugsSongs", {"Shows: Songs", "nugsSong"}});
        }
    }
    return jbool(m_store.prop("searchView"), "isClassical") ? classical : normal;
}

std::vector<Json> App::searchRows() const
{
    std::vector<Json> out;
    const Json &sv = m_store.prop("searchView");
    const Json &top = jget(sv, "top");
    const std::string f = low(m_searchFilter);
    auto keep = [&](const Json &r) {
        if (m_libOnly && jget(r, "lib").is_boolean() && !jbool(r, "lib"))
            return false;
        if (!f.empty() && low(jstr(r, "title") + " " + jstr(r, "subtitle") + " " + jstr(r, "name")).find(f) == std::string::npos)
            return false;
        return true;
    };
    if (top.is_object() && !jstr(top, "title").empty() && keep(top)) {
        out.push_back(Json{{"_header", "Top result"}});
        out.push_back(top);
    }
    for (const auto &[field, tk] : searchSections()) {
        const Json &rows = jget(sv, field);
        if (!rows.is_array() || rows.empty())
            continue;
        std::vector<Json> kept;
        for (const auto &r : rows) {
            if (!keep(r))
                continue;
            Json x = r;
            if (!x.contains("kind"))
                x["kind"] = tk.second;
            kept.push_back(std::move(x));
        }
        if (kept.empty())
            continue;
        out.push_back(Json{{"_header", tk.first + (kept.size() > 6 ? "  (" + std::to_string(kept.size()) + ")" : std::string())}});
        for (size_t i = 0; i < kept.size() && i < 6; ++i)
            out.push_back(kept[i]);
        if (kept.size() > 6)
            out.push_back(Json{{"_more", field}, {"title", "More " + tk.first + " (" + std::to_string(kept.size()) + ")"}, {"kind", "more"}});
    }
    return out;
}

void App::openSearchAll(const std::string &field)
{
    std::string title;
    std::string kind;
    for (const auto &[f, tk] : searchSections())
        if (f == field) {
            title = tk.first;
            kind = tk.second;
        }
    pushPanel("All " + title + " search results for \"" + sanitize(jstr(m_store.prop("searchView"), "terms")) + "\"", [this, field, kind](std::vector<PRow> &rows) {
        const Json &list = jget(m_store.prop("searchView"), field);
        const std::string f = low(m_searchFilter);
        for (const auto &r : list) {
            if (m_libOnly && jget(r, "lib").is_boolean() && !jbool(r, "lib"))
                continue;
            if (!f.empty() && low(jstr(r, "title") + " " + jstr(r, "subtitle")).find(f) == std::string::npos)
                continue;
            Json row = r;
            if (!row.contains("kind"))
                row["kind"] = kind;
            std::string sub = sanitize(jstr(r, "subtitle"));
            if (!sanitize(jstr(r, "artist")).empty() && sub.empty())
                sub = sanitize(jstr(r, "artist"));
            rows.push_back(pItem(sanitize(jstr(r, "title").empty() ? jstr(r, "name") : jstr(r, "title")), sub, [this, row] {
                closePanels();
                searchOpenRow(row);
            }, [this, row] { openRowMenu(row, "", "search"); }));
        }
        if (rows.empty())
            rows.push_back(pText("No matches for \"" + sanitize(m_searchFilter) + "\"", true));
    }, "Enter: open   M: menu   Esc: back");
}

void App::searchOpenRow(const Json &row)
{
    const std::string kind = jstr(row, "kind");
    if (kind == "album" || kind == "show")
        openAlbum(jstr(row, "key"));
    else if (kind == "artist" || kind == "composer")
        openArtist(jstr(row, "key"));
    else if (kind == "work")
        openWork(jstr(row, "key"));
    else if (kind == "tag")
        openTagByKey(jstr(row, "key"), jstr(row, "title"));
    else if (kind == "genre")
        openGenreByName(jstr(row, "key").empty() ? jstr(row, "title") : jstr(row, "key"));
    else if (kind == "label") {
        m_ipc.setProp("albumsView", Json{{"focus", Json::array({Json{{"column", "label"}, {"id", jstr(row, "oid")}, {"text", jstr(row, "title")}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}});
        m_libTab = 0;
        go(View::Library);
    } else if (kind == "nugsSong")
        openShelfList("nugs", "GetSongReleases", "Song", "album", "", "", jstr(row, "key"));
    else if (kind == "nugsVenue")
        openShelfList("nugs", "GetReleasesByVenues", "Location", "album", "", "", jstr(row, "key"));
    else if (kind == "station" || kind == "playlist" || kind == "track")
        playItem(row, kind == "station" ? "" : kind, "now");
    else
        m_ipc.call("activateRow", row);
    if (kind == "station")
        m_ipc.call("activateRow", row);
}

// Suggestions under the input while typing (searchSuggest), or the recent searches while it is empty.
std::vector<Json> App::searchSuggestions() const
{
    std::vector<Json> out;
    if (base::trimmed(m_searchText).empty()) {
        // A typed text (kind "query"), or the album, artist ... that was opened from a search.
        for (const auto &r : m_store.prop("recentSearches")) {
            Json row = r;
            const std::string kind = jstr(r, "kind");
            row["suggestKind"] = kind == "query" ? "recent" : kind;
            out.push_back(std::move(row));
        }
        return out;
    }
    for (const auto &r : jget(m_store.prop("searchSuggest"), "rows"))
        out.push_back(r);
    return out;
}

void App::searchTyped()
{
    m_suggestSel = -1;
    const std::string t = base::trimmed(m_searchText);
    if (t.empty()) {
        m_ipc.call("searchSuggestClear");
        m_ipc.call("loadRecentSearches");
        return;
    }
    m_suggestTimer.start(180);   // loomd asks for a debounce
}

void App::drawSearchSuggest(const Rect &r)
{
    const std::vector<Json> sug = searchSuggestions();
    const Json &ss = m_store.prop("searchSuggest");
    const bool typed = !base::trimmed(m_searchText).empty();
    const int n = std::min<int>(int(sug.size()), std::max(0, r.h - 6));
    int h = n + 2 + (typed ? 1 : 0);
    const Rect box{2, r.y + 1, std::min(r.w - 4, 70), h};
    m_images->addOccluder(box);
    m_screen.fill(box, Style{});
    m_screen.box(box, Style{}.withFg(m_theme.rule));
    m_screen.text(box.x + 2, box.y, typed ? " Suggestions " : " Recents ", Style{}.with(AttrBold));
    for (int i = 0; i < n; ++i) {
        const Json &x = sug[size_t(i)];
        const bool sel = i == m_suggestSel;
        const Rect row{box.x + 1, box.y + 1 + i, box.w - 2, 1};
        if (sel)
            m_screen.fill(row, Style{}.withBg(m_theme.selBg));
        const Style base = sel ? Style{}.withBg(m_theme.selBg) : Style{};
        const std::string kind = jstr(x, "suggestKind");
        m_screen.text(row.x + 1, row.y, kind.empty() || kind == "text" || kind == "recent" ? "⌕" : kind.substr(0, 1), base.withFg(m_theme.dim));
        m_screen.text(row.x + 3, row.y, sanitize(jstr(x, "title")), sel ? base.with(AttrBold) : base, row.w - 4);
    }
    if (typed)
        m_screen.text(box.x + 2, box.y + n + 1, jbool(ss, "loading") ? "Searching…" : sug.empty() ? "No results found" : "Enter: See all results", Style{}.withFg(m_theme.dim), box.w - 4);
    if (!sanitize(jstr(ss, "notice")).empty())
        m_screen.text(box.x + 2, box.y + box.h - 1, sanitize(jstr(ss, "notice")), Style{}.withFg(m_theme.red), box.w - 4);
}

} // namespace loom::tui
