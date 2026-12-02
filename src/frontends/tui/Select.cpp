// Roon's selection bar: `v` marks rows, the bar at the bottom of the page shows loomd's `selectionBar`
// (count, play actions, Merge / Edit / Remove / Delete) and M opens the item menu for the selection.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::tui {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::displayWidth;
using client2::sanitize;

App::SelCtx App::selCtx()
{
    SelCtx c;
    auto set = [&](const char *model, const char *kind, const char *surface, const char *page, ListState *st) {
        c.model = model;
        c.kind = kind;
        c.surface = surface;
        c.page = page;
        c.st = st;
        c.ok = true;
    };
    if (m_view == View::Library) {
        switch (m_libTab) {
        case 0: set("albums", "album", "albums", "albums", &m_albums); break;
        case 1: set("artists", "artist", "artists", "artists", &m_artists); break;
        case 2: set("library:tracks", "track", "tracks", "tracks", &m_tracks); break;
        case 3: set("library:composers", "composer", "composers", "composers", &m_composers); break;
        default: set("library:works", "work", "works", "works", &m_works); break;
        }
    } else if (m_view == View::Album) {
        set("prop:album", "track", "album", "album", &m_album);
    } else if (m_view == View::Browse && m_drillKind == "playlist" && m_drillModel == "list:playlistTracks") {
        set("list:playlistTracks", "playlistItem", "playlist", "", &m_browse);
    } else if (m_view == View::Browse && m_drillModel.empty()) {
        if (m_browseTab == 1)
            set("library:history", "track", "history", "history", &m_browse);
        else if (m_browseTab == 2)   // Listen Later: one kind at a time, no Select all
            set("list:listenlater", jstr(m_browse.sel >= 0 && m_browse.sel < int(m_browseFlat.size()) ? m_browseFlat[size_t(m_browse.sel)] : Json::object(), "kind").c_str(), "listenLater", "", &m_browse);
        else if (m_browseTab == 4)
            set("list:tags", "tag", "tags", "tags", &m_browse);
        else if (m_browseTab == 5)
            set("playlists", "playlist", "playlists", "playlists", &m_browse);
    }
    return c;
}

std::string App::selOid(const SelCtx &c, int idx) const
{
    if (c.model == "list:listenlater")
        return idx >= 0 && idx < int(m_browseFlat.size()) ? jstr(m_browseFlat[size_t(idx)], "oid") : std::string();
    if (c.model == "prop:album") {
        const Json &t = jget(m_store.prop("album"), "tracks");
        return t.is_array() && idx >= 0 && idx < int(t.size()) ? jstr(t[size_t(idx)], "oid") : std::string();
    }
    const client2::Model *m = m_store.findModel(c.model);
    return m && m->hasRow(idx) ? jstr(m->row(idx), "oid") : std::string();
}

int App::selCount() const
{
    if (m_markAll) {
        const client2::Model *m = m_store.findModel(m_markModel);
        return std::max(0, (m ? m->total : 0) - int(m_marked.size()));
    }
    return int(m_marked.size());
}

bool App::isMarked(const std::string &oid) const
{
    if (oid.empty() || m_markModel.empty())
        return false;
    return m_markAll ? !m_marked.count(oid) : m_marked.count(oid) > 0;
}

Json App::selTarget() const
{
    Json t = Json::object();
    if (m_markAll) {
        t["page"] = m_markPage;
        t["all"] = true;
        Json ex = Json::array();
        for (const auto &o : m_marked)
            ex.push_back(o);
        t["except"] = ex;
    } else {
        Json os = Json::array();
        for (const auto &o : m_marked)
            os.push_back(o);
        t["oids"] = os;
    }
    return t;
}

void App::selChanged()
{
    if (selCount() == 0 && !m_markAll) {
        clearMarks();
        return;
    }
    Json a = Json{{"surface", m_markSurface}, {"kind", m_markKind}, {"hint", Json{{"smallscreen", false}}}};
    for (auto &[k, v] : selTarget().items())
        a[k] = v;
    m_ipc.call("selectionBar", a);
    scheduleRender();
}

void App::clearMarks()
{
    if (m_markModel.empty())
        return;
    m_marked.clear();
    m_markAll = false;
    m_markModel.clear();
    m_ipc.call("selectionBarClear");
    scheduleRender();
}

bool App::selKey(const InputEvent &e)
{
    const int k = e.key;
    const SelCtx c = selCtx();
    if (k == 'v' && c.ok && c.st) {
        const std::string oid = selOid(c, c.st->sel);
        if (oid.empty())
            return true;
        if (c.surface == "listenLater" && c.kind.empty())
            return true;
        if (m_markModel != c.model) {
            clearMarks();
            m_markModel = c.model;
            m_markKind = c.kind;
            m_markSurface = c.surface;
            m_markPage = c.page;
        }
        if (c.surface == "listenLater" && !m_marked.empty() && m_markKind != c.kind) {   // Roon's selection holds one type
            showMessage("A selection holds one kind of item at a time.", 3000);
            return true;
        }
        if (!m_marked.erase(oid))
            m_marked.insert(oid);
        selChanged();
        return true;
    }
    if (k == 'a' && (e.mods & ModCtrl) && c.ok && c.surface != "album" && c.surface != "playlist" && c.surface != "listenLater") {   // browsers only
        if (m_markModel != c.model)
            clearMarks();
        m_markModel = c.model;
        m_markKind = c.kind;
        m_markSurface = c.surface;
        m_markPage = c.page;
        m_marked.clear();
        m_markAll = true;
        selChanged();
        return true;
    }
    if (m_markModel.empty())
        return false;
    if (k == KeyEscape) {
        clearMarks();
        return true;
    }
    const Json &bar = m_store.prop("selectionBar");
    auto kindArg = [&] { return m_markKind == "composer" ? std::string("artist") : m_markKind == "playlistItem" ? std::string("track") : m_markKind; };
    const std::string menuContext = m_markSurface == "listenLater" ? "listenLater" : m_markKind == "track" ? (m_markSurface == "album" ? "albumTrack" : "tracks") : m_markKind == "playlistItem" ? "playlistItem" : "grid";
    auto withTarget = [&](Json a) {
        for (auto &[kk, v] : selTarget().items())
            a[kk] = v;
        return a;
    };
    if (k == 'M') {
        if (m_markAll) {
            Json a = withTarget(Json{{"kind", kindArg()}, {"hint", Json{{"context", menuContext}}}});
            m_menuWait = true;
            m_ipc.call("itemMenu", a);
        } else {
            openItemMenuFor(kindArg(), std::vector<std::string>(m_marked.begin(), m_marked.end()), Json{{"context", menuContext}});
        }
        return true;
    }
    static const std::map<int, std::string> modes = {{'P', "now"}, {'N', "next"}, {'Q', "queue"}, {'S', "shuffle"}, {'R', "radio"}};
    if (modes.count(k)) {
        const std::string how = modes.at(k);
        bool allowed = false;
        for (const auto &p : jget(bar, "play"))
            allowed = allowed || jstr(p, "how") == how;
        if (jget(bar, "play").is_array() && jget(bar, "play").empty()) {
            showMessage("No Play actions available - Please visit Settings to customize Play actions", 5000);
            return true;
        }
        if (!allowed && jget(bar, "play").is_array() && !jget(bar, "play").empty()) {
            showMessage("Roon has no \"" + how + "\" action for this selection.");
            return true;
        }
        m_ipc.call("playSelection", withTarget(Json{{"kind", kindArg()}, {"how", how}}));
        showMessage("Playing the selection", 2500);
        return true;
    }
    if (k == 'D' && jget(bar, "delete").is_object() && jbool(jget(bar, "delete"), "enabled")) {
        const Json b = jget(bar, "delete");
        confirm(sanitize(jstr(b, "confirmTitle") + ": " + jstr(b, "confirmText")) + " (y/n)", [this, b] {
            m_ipc.call(jstr(jget(b, "call"), "method"), jget(jget(b, "call"), "args"));
            clearMarks();
        });
        return true;
    }
    if (k == 'x' && jget(bar, "remove").is_object()) {
        const Json b = jget(bar, "remove");
        confirm(sanitize(jstr(b, "confirmTitle") + ": " + jstr(b, "confirmText")) + " (y/n)", [this] {
            Json os = Json::array();
            for (const auto &o : m_marked)
                os.push_back(o);
            m_ipc.call("playlistRemoveItems", Json{{"items", os}});
            clearMarks();
        });
        return true;
    }
    if (k == 'e' && jget(bar, "edit").is_object() && m_markSurface == "history") {
        std::vector<std::string> plays;
        const client2::Model *hm = m_store.findModel("library:history");
        for (int i = 0; hm && i < hm->count(); ++i)
            if (hm->hasRow(i) && m_marked.count(jstr(hm->row(i), "oid")) && !jstr(hm->row(i), "playOid").empty())
                plays.push_back(jstr(hm->row(i), "playOid"));
        if (!plays.empty())
            openHistoryEditor(plays);
        return true;
    }
    if (k == 'g' && jget(bar, "merge").is_object() && !m_markAll) {
        openMerge(m_markKind == "composer" ? "composer" : m_markKind, std::vector<std::string>(m_marked.begin(), m_marked.end()));
        return true;
    }
    return false;
}

void App::drawSelectionBar(const Rect &r)
{
    if (m_markModel.empty())
        return;
    if (selCtx().model != m_markModel) {   // another tab or view: the selection is over
        clearMarks();
        return;
    }
    const Json &bar = m_store.prop("selectionBar");
    std::string line = " " + (jstr(bar, "countText").empty() || jint(bar, "count") != selCount() ? std::to_string(selCount()) + " selected" : sanitize(jstr(bar, "countText")));
    line += "  M menu";
    if (jget(bar, "play").is_array() && !jget(bar, "play").empty()) {
        line += "  play ";
        for (const auto &p : jget(bar, "play")) {
            const std::string how = jstr(p, "how");
            line += how == "now" ? "P" : how == "next" ? "N" : how == "queue" ? "Q" : how == "shuffle" ? "S" : how == "radio" ? "R" : "?";
        }
    }
    if (jget(bar, "merge").is_object())
        line += "  g merge";
    if (jget(bar, "edit").is_object())
        line += "  e edit";
    if (jget(bar, "remove").is_object())
        line += "  x remove";
    if (jget(bar, "delete").is_object())
        line += "  D delete";
    line += m_markSurface == "album" || m_markSurface == "playlist" || m_markSurface == "listenLater" ? "  Esc" : "  ^A all  Esc";
    const Rect b{0, r.y + r.h - 1, r.w, 1};
    m_screen.fill(b, Style{}.withBg(m_theme.accent));
    m_screen.text(0, b.y, line, Style{}.withBg(m_theme.accent).withFg(0xFFFFFF).with(AttrBold), r.w);
}

void App::openMerge(const std::string &kind, std::vector<std::string> oids)
{
    Json os = Json::array();
    for (const auto &o : oids)
        os.push_back(o);
    m_ipc.call("mergeLoad", Json{{"kind", kind}, {"oids", os}});
    pushPanel("Merge", [this](std::vector<PRow> &rows) {
        const Json &mi = m_store.prop("mergeInfo");
        if (jbool(mi, "loading") || !mi.is_object()) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        rows.push_back(pHead(sanitize(jstr(mi, "title")) + ": " + sanitize(jstr(mi, "prompt"))));
        addWrapped(rows, jstr(mi, "text"), true);
        for (const auto &it : jget(mi, "items")) {
            const std::string oid = jstr(it, "oid");
            std::string sub = jint(it, "albums") ? std::to_string(jint(it, "albums")) + " albums" : std::string();
            if (jint(it, "compositions"))
                sub += (sub.empty() ? "" : ", ") + std::to_string(jint(it, "compositions")) + " compositions";
            if (jint(it, "recordings"))
                sub = std::to_string(jint(it, "recordings")) + " recordings";
            rows.push_back(pItem(sanitize(jstr(it, "name").empty() ? jstr(it, "title") : jstr(it, "name")), sub, [this, oid] {
                m_ipc.call("mergeCommit", Json{{"primary", oid}});
                popPanel();
                clearMarks();
            }));
        }
    }, "Enter: merge into this one   Esc: cancel", [this] { m_ipc.call("mergeClear"); });
}

// --- the same bar inside a panel page ----------------------------------------------------------------------------------------

void App::panelSelRow(std::vector<PRow> &rows, const std::shared_ptr<PSel> &ps, PRow row, const std::string &oid)
{
    if (!oid.empty()) {
        ps->oids[int(rows.size())] = oid;
        if (ps->marked.count(oid))
            row.text = "✓ " + row.text;
    }
    rows.push_back(std::move(row));
}

void App::panelSelBar(std::vector<PRow> &rows, const std::shared_ptr<PSel> &ps)
{
    ps->oids.clear();
    if (ps->marked.empty()) {   // one line either way, so the rows below keep their place
        rows.push_back(pText(ps->selectAll ? "v selects rows, ^A all" : "v selects rows", true));
        return;
    }
    const Json &bar = m_store.prop("selectionBar");
    std::string line = jstr(bar, "countText").empty() || jint(bar, "count") != int(ps->marked.size()) ? std::to_string(ps->marked.size()) + " selected" : sanitize(jstr(bar, "countText"));
    line += "  M menu";
    if (jget(bar, "play").is_array() && !jget(bar, "play").empty())
        line += "  play PNQ";
    if (jget(bar, "merge").is_object())
        line += "  g " + sanitize(jstr(jget(bar, "merge"), "label"));
    line += ps->selectAll ? "  ^D none  Esc clear" : "  Esc clear";
    rows.push_back(pText(line));
}

bool App::panelSelKey(const InputEvent &e, Panel &p, const std::shared_ptr<PSel> &ps)
{
    const int k = e.key;
    auto send = [this, ps] {
        if (ps->marked.empty()) {
            m_ipc.call("selectionBarClear");
            return;
        }
        Json os = Json::array();
        for (const auto &o : ps->marked)
            os.push_back(o);
        m_ipc.call("selectionBar", Json{{"surface", ps->surface}, {"kind", ps->kind}, {"oids", os}, {"hint", Json{{"smallscreen", false}}}});
    };
    if (ps->selectAll && (e.mods & ModCtrl) && (k == 'a' || k == 'd')) {   // SV-18: ^A selects every cell, ^D none
        ps->marked.clear();
        if (k == 'a')
            for (const auto &[idx, oid] : ps->oids)
                ps->marked.insert(oid);
        send();
        return true;
    }
    if (k == 'v') {
        auto it = ps->oids.find(p.st.sel);
        if (it == ps->oids.end())
            return true;
        if (!ps->marked.erase(it->second))
            ps->marked.insert(it->second);
        send();
        return true;
    }
    if (ps->marked.empty())
        return false;
    if (k == KeyEscape) {
        ps->marked.clear();
        send();
        return true;
    }
    const Json &bar = m_store.prop("selectionBar");
    Json os = Json::array();
    for (const auto &o : ps->marked)
        os.push_back(o);
    if (k == 'M') {
        openItemMenuFor(ps->kind, std::vector<std::string>(ps->marked.begin(), ps->marked.end()), Json{{"context", ps->context}});
        return true;
    }
    static const std::map<int, std::string> modes = {{'P', "now"}, {'N', "next"}, {'Q', "queue"}, {'S', "shuffle"}, {'R', "radio"}};
    if (modes.count(k)) {
        bool allowed = false;
        for (const auto &pl : jget(bar, "play"))
            allowed = allowed || jstr(pl, "how") == modes.at(k);
        if (!allowed) {
            showMessage("Roon has no \"" + modes.at(k) + "\" action for this selection.");
            return true;
        }
        m_ipc.call("playSelection", Json{{"kind", ps->kind}, {"oids", os}, {"how", modes.at(k)}});
        showMessage("Playing the selection", 2500);
        return true;
    }
    if (k == 'g' && jget(bar, "merge").is_object()) {
        openMerge(ps->kind, std::vector<std::string>(ps->marked.begin(), ps->marked.end()));
        return true;
    }
    return false;
}

} // namespace loom::tui
