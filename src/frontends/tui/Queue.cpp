// The queue page: header and clear link, Roon Radio panel and its recommendation, rows with the skipped
// group, selection bar, row menu, parts, and the radio menus and dialogs.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::tui {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using client2::displayWidth;
using client2::formatTime;
using client2::sanitize;

namespace {
std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }
}

std::vector<App::QRow> App::queueDisplay() const
{
    std::vector<QRow> out;
    const client2::Model *m = m_store.findModel("queue");
    const int n = m ? m->count() : 0;
    auto skipped = [&](int i) { return m->hasRow(i) && jstr(m->row(i), "kind") == "skipped"; };
    for (int i = 0; i < n;) {
        if (!skipped(i)) {
            out.push_back({i, 0});
            ++i;
            continue;
        }
        int j = i;
        while (j < n && skipped(j))
            ++j;
        const int cnt = j - i;
        if (cnt == 1) {
            out.push_back({i, 0});
        } else {
            out.push_back({i, cnt});
            if (m_queueOpen.count(jstr(m->row(i), "id")))
                for (int k = i; k < j; ++k)
                    out.push_back({k, 0});
        }
        i = j;
    }
    return out;
}

void App::drawQueue(const Rect &r)
{
    const Style dim = Style{}.withFg(m_theme.dim);
    const Json &qi = m_store.prop("queueInfo");
    const Json &ri = m_store.prop("radioInfo");
    const int remaining = jint(qi, "trackCountRemaining");
    std::string head = remaining == 0 ? "Nothing queued" : remaining == 1 ? "1 track remaining" : std::to_string(remaining) + " tracks remaining";
    if (remaining)
        head += " (" + formatTime(jdouble(qi, "lengthSecondsRemaining")) + ")";
    m_screen.text(1, r.y, head, Style{}.with(AttrBold));
    {   // NP-64: Roon's hint above the list when earlier items are queued, and the jump back to the current row
        const client2::Model *qm = m_store.findModel("queue");
        int played = 0;
        for (int i = 0; qm && i < qm->count(); ++i)
            if (qm->hasRow(i) && jstr(qm->row(i), "kind") == "played")
                ++played;
        const std::string hint = r.w >= 130 ? "▲ Scroll up to see previously queued items   H: now playing" : "▲ earlier items  H: now";
        if (played && m_queue.top > 0 && r.w > displayWidth(head) + displayWidth(hint) + 40)
            m_screen.text(displayWidth(head) + 4, r.y, hint, dim);
    }
    const std::string clear = jstr(qi, "clearLabel");
    int rightX = r.w - 1;
    if (!clear.empty()) {
        const std::string lbl = clear + " (c)";
        rightX -= displayWidth(lbl);
        m_screen.text(rightX, r.y, lbl, Style{}.withFg(m_theme.accent));
        m_hits.push_back({{rightX, r.y, displayWidth(lbl), 1}, [this](const InputEvent &e) {
                              if (e.button == 0)
                                  m_ipc.call("clearQueueAuto");
                          }});
        rightX -= 2;
    }
    const std::string menuLbl = "⋮ o";
    rightX -= displayWidth(menuLbl);
    m_screen.text(rightX, r.y, menuLbl, dim);
    m_hits.push_back({{rightX, r.y, displayWidth(menuLbl), 1}, [this](const InputEvent &e) {
                          if (e.button == 0)
                              openItemMenu("queueAll", "", Json{{"context", "queue"}});
                      }});
    // Roon Radio panel.
    std::string radio;
    if (jbool(ri, "running")) {
        radio = "Roon Radio · " + (jstr(ri, "seed").empty() ? std::string("running") : s(ri, "seed"));
        if (jbool(ri, "supportsLibraryOnly"))
            radio += std::string(" · library only: ") + (jbool(ri, "libraryOnly") ? "yes" : "no") + " (b)";
        radio += "   r: End";
    } else {
        radio = std::string("Roon Radio · ") + (jbool(ri, "paused") ? "Paused when loop is on" : "Automatically pick music based on your queue: ") + (jbool(ri, "paused") ? "" : jbool(ri, "auto") ? "Yes" : "No");
    }
    radio += "  (r ;)";
    m_screen.text(1, r.y + 1, radio, dim, r.w - 2);
    m_hits.push_back({{1, r.y + 1, std::min(r.w - 2, displayWidth(radio)), 1}, [this](const InputEvent &e) {
                          if (e.button != 0)
                              return;
                          const Json &ri2 = m_store.prop("radioInfo");
                          if (jbool(ri2, "running"))
                              m_ipc.call("endRadio");
                          else if (!jbool(ri2, "paused"))
                              m_ipc.call("radio", Json{{"on", !jbool(ri2, "auto")}, {"zone", jstr(zone(), "id")}});
                      }});
    // Roon Radio's next pick.
    const Json &rr = m_store.prop("radioRecommendation");
    const Json &item = jget(rr, "item");
    if (jbool(ri, "running") && item.is_object() && !jbool(rr, "loading")) {
        const std::string line = "Next pick: " + s(item, "title") + " - " + s(item, "artist") + "   a add  A other  B DJ";
        m_screen.text(1, r.y + 2, line, Style{}.withFg(m_theme.accent), r.w - 2);
    } else if (!m_radioAdded.empty()) {
        m_screen.text(1, r.y + 2, "ADDED TO QUEUE: " + m_radioAdded, Style{}.withFg(m_theme.accent), r.w - 2);
    }
    const std::vector<QRow> disp = queueDisplay();
    const int count = int(disp.size());
    const client2::Model *m = m_store.findModel("queue");
    const bool detail = count > 0 && r.h > 8;
    const Rect list{0, r.y + 3, r.w, r.h - 3 - (detail ? 1 : 0)};
    m_queue.clamp(count, list.h);
    scrollTarget(list, m_queue, count);
    if (!count) {
        m_screen.text(2, list.y, "Nothing queued", Style{}.with(AttrBold));
        m_screen.text(2, list.y + 1, "Go find something to play!", dim);
        return;
    }
    m_store.ensureRows("queue", 0, std::min(m ? m->count() : 0, 400));
    const int numW = int(std::to_string(m->count()).size());
    for (int i = 0; i < list.h && m_queue.top + i < count; ++i) {
        const int di = m_queue.top + i;
        const QRow &q = disp[size_t(di)];
        const Json &row = m->row(q.idx);
        const bool sel = di == m_queue.sel;
        const Rect rr{0, list.y + i, r.w, 1};
        listRow(rr, sel, m_queue, di, [this, di] { queueActivate(di); }, [this] { openQueueRowMenu(); });
        Style base = sel ? Style{}.withBg(m_theme.selBg) : Style{};
        if (row.is_null()) {
            m_screen.text(2, rr.y, "…", base.withFg(m_theme.dim));
            continue;
        }
        if (q.skipped) {
            const bool open = m_queueOpen.count(jstr(row, "id")) > 0;
            m_screen.text(1, rr.y, std::string(open ? "▾ " : "▸ ") + std::to_string(q.skipped) + " skipped items", base.withFg(m_theme.dim));
            m_screen.text(r.w - 12, rr.y, open ? "Collapse" : "Expand", base.withFg(m_theme.accent));
            continue;
        }
        const std::string id = jstr(row, "id");
        const bool marked = m_qMarked.count(id) > 0;
        const std::string kind = jstr(row, "kind");
        const bool now = kind == "now" || jbool(row, "current");
        const bool past = kind == "played" || kind == "skipped";
        Style st = now ? base.withFg(m_theme.accent).with(AttrBold) : past ? base.withFg(m_theme.dim) : base;
        std::string num = std::to_string(q.idx + 1);
        num = std::string(size_t(numW - int(num.size())), ' ') + num;
        int x = 1;
        if (marked)
            m_screen.text(0, rr.y, "✓", base.withFg(m_theme.accent).with(AttrBold));
        x += m_screen.text(x, rr.y, num + (now ? " ▶ " : jbool(row, "fromRadio") ? " ◌ " : "   "), now ? st : base.withFg(m_theme.dim));
        const std::string len = formatTime(jdouble(row, "length"));
        // NP-64: the groups, as Roon's list names them: previously queued (dimmed), Now playing, Upcoming.
        std::string group;
        if (!q.skipped && (di == 0 || jstr(m->row(disp[size_t(di - 1)].idx), "kind") != kind) && (kind == "played" || kind == "now" || kind == "upcoming"))
            group = kind == "played" ? "Previously queued" : kind == "now" ? "Now playing" : "Upcoming";
        const int groupW = group.empty() ? 0 : displayWidth(group) + 2;
        if (groupW)
            m_screen.text(r.w - displayWidth(len) - 2 - groupW, rr.y, group, base.withFg(m_theme.accent));
        const int lenX = r.w - displayWidth(len) - 2 - groupW;
        const int avail = lenX - x - 2;
        std::string title = s(row, "title");
        if (jbool(row, "favorite"))
            title += " ♥";
        if (jbool(row, "thumbsUp") || kind == "thumbsUp")
            title += " 👍";
        if (!jbool(row, "available"))
            title += " Unavailable";
        else if (jbool(row, "corrupt"))
            title += " Corrupt";
        if (jint(row, "partCount") > 1)
            title += now && jint(row, "currentPart") ? " (Part " + std::to_string(jint(row, "currentPart")) + " of " + std::to_string(jint(row, "partCount")) + ")" : " (" + std::to_string(jint(row, "partCount")) + " parts)";
        const int titleW = std::min(avail, std::max(avail / 2, displayWidth(title)));
        const int used = m_screen.text(x, rr.y, client2::truncateCols(title, titleW), st);
        if (avail - used > 4)
            m_screen.text(x + used + 2, rr.y, client2::truncateCols(s(row, "artist"), avail - used - 2), base.withFg(m_theme.dim));
        m_screen.text(r.w - displayWidth(len) - 2, rr.y, len, base.withFg(m_theme.dim));
    }
    if (detail && m_queue.sel < count) {
        const QRow &q = disp[size_t(m_queue.sel)];
        const Json &row = m->row(q.idx);
        std::string d;
        if (q.skipped) {
            d = "Enter: expand or collapse";
        } else {
            if (jstr(row, "kind") == "played" || jint(row, "playedPercent") > 0)
                d += "Played " + std::to_string(jint(row, "playedPercent")) + "%" + (s(row, "playedBy").empty() ? "" : " by " + s(row, "playedBy")) + (s(row, "lastPlayed").empty() ? "" : " " + s(row, "lastPlayed"));
            if (!s(row, "addedBy").empty())
                d += (d.empty() ? "" : "  ·  ") + std::string("Added by ") + s(row, "addedBy");
            if (!s(row, "album").empty())
                d += (d.empty() ? "" : "  ·  ") + s(row, "album");
            if (jbool(row, "hasLyrics"))
                d += "  ·  l lyrics";
            if (jbool(row, "viewParts") && feature("queueParts"))
                d += "  ·  w parts";
        }
        m_screen.text(1, list.y + list.h, d, dim, r.w - 2);
    }
}

void App::queueActivate(int di)
{
    const std::vector<QRow> disp = queueDisplay();
    const client2::Model *m = m_store.findModel("queue");
    if (di < 0 || di >= int(disp.size()) || !m || !m->hasRow(disp[size_t(di)].idx))
        return;
    const QRow &q = disp[size_t(di)];
    const std::string id = jstr(m->row(q.idx), "id");
    if (q.skipped) {
        if (!m_queueOpen.erase(id))
            m_queueOpen.insert(id);
        return;
    }
    m_ipc.call("queueFrom", Json{{"id", id}});
}

void App::openQueueRowMenu()
{
    const std::vector<QRow> disp = queueDisplay();
    const client2::Model *m = m_store.findModel("queue");
    if (m_queue.sel < 0 || m_queue.sel >= int(disp.size()) || !m || !m->hasRow(disp[size_t(m_queue.sel)].idx))
        return;
    const QRow &q = disp[size_t(m_queue.sel)];
    const Json row = m->row(q.idx);
    const std::string id = jstr(row, "id");
    std::vector<MenuItem> items;
    auto act = [this, id](const char *a) { return [this, id, a] { m_ipc.call("itemAction", Json{{"kind", "queue"}, {"oid", id}, {"action", a}, {"args", Json::object()}}); }; };
    if (q.skipped) {
        items.push_back({m_queueOpen.count(id) ? "Collapse" : "Expand", 0, [this, id] { if (!m_queueOpen.erase(id)) m_queueOpen.insert(id); }});
    } else {
        if (jstr(row, "kind") != "now")
            items.push_back({"Play this now", 0, act("playNow")});
        items.push_back({"Play from here", 0, act("playFromHere")});
        items.push_back({"Remove", 0, act("remove")});
        if (jbool(row, "viewParts") && feature("queueParts"))
            items.push_back({"View parts...", 0, [this, id] { openQueueParts(id); }});
        if (jbool(row, "fromRadio") && jbool(m_store.prop("radioInfo"), "supportsFeedback")) {
            items.push_back({"Thumbs up", 0, [this, id] { m_ipc.call("radioThumb", Json{{"id", id}, {"up", true}}); }});
            items.push_back({"Thumbs down...", 0, [this, id] { openRadioFeedback(id); }});
        }
    }
    openMenu("Queue item", std::move(items));
}

void App::openRadioFeedback(const std::string &id)
{
    m_ipc.call("radioThumbDown", Json{{"id", id}});
    auto send = [this, id](const char *key) { m_ipc.call("radioFeedback", Json{{"id", id}, {"key", key}}); };
    std::vector<MenuItem> items = {
        {"I don't like this track", 0, [send] { send("dislike"); }},
        {"I don't want to hear this right now", 0, [send] { send("not_right_now"); }},
        {"This doesn't fit", 0, nullptr, true, true},
        {"Not related", 0, [send] { send("bad_for_seed"); }},
        {"Bad for radio", 0, [send] { send("bad_for_radio"); }},
        {"Holiday music", 0, [send] { send("holiday"); }},
    };
    openMenu("Roon Radio feedback", std::move(items));
}

void App::openRadioMenu()
{
    const Json &ri = m_store.prop("radioInfo");
    std::vector<MenuItem> items;
    items.push_back({std::string(jbool(ri, "explicitFilter") ? "[x] " : "[ ] ") + "Filter explicit content in Roon Radio", 0, [this, on = jbool(ri, "explicitFilter")] { m_ipc.call("setRadioExplicitFilter", Json{{"on", !on}}); }, jbool(ri, "supportsExplicitFilter")});
    items.push_back({std::string(jbool(ri, "libraryOnly") ? "[x] " : "[ ] ") + "Limit Roon Radio to library", 0, [this, on = jbool(ri, "libraryOnly")] { m_ipc.call("setRadioLibraryOnly", Json{{"on", !on}}); }, jbool(ri, "supportsLibraryOnly")});
    items.push_back({"Copy Roon Radio Debug ID", 0, [this, id = jstr(ri, "debugId")] {
                         copyText(id);
                         showMessage("Copied to clipboard.", 2500);
                     }, !jstr(ri, "debugId").empty()});
    openMenu("Roon Radio", std::move(items));
}

void App::openQueueParts(const std::string &id)
{
    m_ipc.call("queueParts", Json{{"id", id}});
    pushPanel("Parts", [this](std::vector<PRow> &rows) {
        const Json &qp = m_store.prop("queueParts");
        if (jbool(qp, "gone")) {
            rows.push_back(pText("This item left the queue.", true));
            return;
        }
        if (jbool(qp, "loading") || !qp.is_object()) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        rows.push_back(pHead(s(qp, "title")));
        for (const char *who : {"composers", "performers"})
            for (const auto &p : jget(qp, who)) {
                const std::string key = jstr(p, "key");
                rows.push_back(pItem(std::string(who) == "composers" ? "Composed by " + s(p, "name") : "Performed by " + s(p, "name"), "", [this, key] {
                    closePanels();
                    openArtist(key);
                }));
            }
        for (const auto &p : jget(qp, "parts")) {
            const std::string pid = jstr(p, "id");
            std::string title = s(p, "title");
            if (!jbool(p, "available"))
                title += " Unavailable";
            else if (jbool(p, "corrupt"))
                title += " Corrupt";
            rows.push_back(pItem((jbool(p, "playing") ? "▶ " : "") + title, formatTime(jdouble(p, "length")), [this, pid] {
                m_ipc.call("itemAction", Json{{"kind", "queuePart"}, {"oid", pid}, {"action", "playNow"}, {"args", Json::object()}});
            }, [this, pid, playing = jbool(p, "playing")] {
                std::vector<MenuItem> items;
                if (!playing)
                    items.push_back({"Play this now", 0, [this, pid] { m_ipc.call("itemAction", Json{{"kind", "queuePart"}, {"oid", pid}, {"action", "playNow"}, {"args", Json::object()}}); }});
                items.push_back({"Play from here", 0, [this, pid] { m_ipc.call("itemAction", Json{{"kind", "queuePart"}, {"oid", pid}, {"action", "playFromHere"}, {"args", Json::object()}}); }});
                openMenu("Part", std::move(items));
            }));
        }
    }, "Enter: play this part   M: menu   Esc: close", [this] { m_ipc.call("queuePartsClear"); });
}

void App::openBeTheDj()
{
    m_ipc.call("radioRecommendation", Json{{"on", true}});
    pushPanel("Be the DJ", [this](std::vector<PRow> &rows) {
        const Json &rr = m_store.prop("radioRecommendation");
        const Json &items = jget(rr, "items");
        if (!items.is_array() || items.size() < 2) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        rows.push_back(pText("Music Similar to " + s(m_store.prop("radioInfo"), "seed"), true));
        for (int i = 0; i < 2; ++i) {
            const Json it = items[size_t(i)];
            const std::string id = jstr(it, "id");
            rows.push_back(pItem(s(it, "title") + (s(it, "artist").empty() ? "" : " - " + s(it, "artist")), formatTime(jdouble(it, "length")), [this, id, t = jstr(it, "title")] {
                m_ipc.call("radioAddToQueue", Json{{"id", id}});
                m_radioAdded = sanitize(t);
                popPanel();
            }, [this, it] {
                closePanels();
                openAlbum(jstr(it, "albumKey"));
            }));
            if (i == 0)
                rows.push_back(pText("VS", true));
        }
        if (jbool(rr, "reloadable"))
            rows.push_back(pItem("Reload suggestions", "", [this, i0 = jstr(items[0], "id"), i1 = jstr(items[1], "id")] { m_ipc.call("radioPickAnother", Json{{"ids", Json::array({i1, i0})}}); }));
    }, "Enter: add this one to the queue   M: open its album   Esc: close", [this] { m_ipc.call("radioRecommendation", Json{{"on", m_view == View::Queue}}); });
}

void App::queueSelectMenu()
{
    const client2::Model *m = m_store.findModel("queue");
    if (!m)
        return;
    const std::vector<QRow> disp = queueDisplay();
    const std::string me = [this] {
        for (const auto &p : m_store.prop("profiles"))
            if (jstr(p, "id") == m_store.propStr("profileId"))
                return jstr(p, "name");
        return std::string();
    }();
    auto pick = [this, m](std::function<bool(int, const Json &)> pred) {
        return [this, m, pred] {
            m_qMarked.clear();
            for (int i = 0; i < m->count(); ++i)
                if (m->hasRow(i) && pred(i, m->row(i)))
                    m_qMarked.insert(jstr(m->row(i), "id"));
            scheduleRender();
        };
    };
    const int cur = m_queue.sel < int(disp.size()) ? disp[size_t(m_queue.sel)].idx : -1;
    std::vector<MenuItem> items;
    items.push_back({"Select all", 0, pick([](int, const Json &) { return true; })});
    items.push_back({"Select none", 0, [this] { m_qMarked.clear(); }});
    items.push_back({"Select played", 0, pick([](int, const Json &r) { return jstr(r, "kind") == "played"; })});
    items.push_back({"Select skipped", 0, pick([](int, const Json &r) { return jstr(r, "kind") == "skipped"; })});
    items.push_back({"Select from here", 0, pick([cur](int i, const Json &) { return i >= cur; })});
    items.push_back({"Select added by me", 0, pick([me](int, const Json &r) { return jstr(r, "addedBy") == me; })});
    items.push_back({"Select added by others", 0, pick([me](int, const Json &r) { return !jstr(r, "addedBy").empty() && jstr(r, "addedBy") != me; })});
    openMenu("Select", std::move(items));
}

bool App::handleQueue(const InputEvent &e)
{
    const int k = e.key;
    const bool ctrl = e.mods & ModCtrl;
    const int pageH = std::max(1, m_screen.rows() - 10);
    const std::vector<QRow> disp = queueDisplay();
    const int count = int(disp.size());
    const client2::Model *m = m_store.findModel("queue");
    if (k == KeyDown || k == 'j')
        m_queue.move(1, count);
    else if (k == KeyUp || k == 'k')
        m_queue.move(-1, count);
    else if (k == KeyPageDown || (ctrl && k == 'd'))
        m_queue.move(pageH, count);
    else if (k == KeyPageUp || (ctrl && k == 'u'))
        m_queue.move(-pageH, count);
    else if (k == 'g' || k == KeyHome)
        m_queue.sel = 0;
    else if (k == 'G' || k == KeyEnd)
        m_queue.sel = std::max(0, count - 1);
    else if (k == 'H') {   // the button that scrolls back to the current row
        const client2::Model *qm = m_store.findModel("queue");
        for (int i = 0; i < int(disp.size()); ++i)
            if (qm && qm->hasRow(disp[size_t(i)].idx) && (jstr(qm->row(disp[size_t(i)].idx), "kind") == "now" || jbool(qm->row(disp[size_t(i)].idx), "current"))) {
                m_queue.sel = i;
                m_queue.top = std::max(0, i - 2);
                break;
            }
    } else if (k == 'c')
        m_ipc.call("clearQueueAuto");
    else if (k == 'o')
        openItemMenu("queueAll", "", Json{{"context", "queue"}});
    else if (k == ';')
        openRadioMenu();
    else if (k == 'b' && jbool(m_store.prop("radioInfo"), "supportsLibraryOnly"))
        m_ipc.call("setRadioLibraryOnly", Json{{"on", !jbool(m_store.prop("radioInfo"), "libraryOnly")}});
    else if (k == 'B')
        openBeTheDj();
    else if (k == 'a' || k == 'A') {
        const Json &item = jget(m_store.prop("radioRecommendation"), "item");
        if (!item.is_object())
            return true;
        if (k == 'a') {
            m_ipc.call("radioAddToQueue", Json{{"id", jstr(item, "id")}});
            m_radioAdded = s(item, "title");
        } else {
            m_ipc.call("radioPickAnother", Json{{"id", jstr(item, "id")}});
            if (jbool(m_store.prop("radioInfo"), "supportsFeedback"))
                openRadioFeedback(jstr(item, "id"));
        }
    } else if (k == 'r') {
        const Json &ri = m_store.prop("radioInfo");
        if (jbool(ri, "running"))
            m_ipc.call("endRadio");
        else if (jbool(ri, "paused"))
            showMessage("Roon Radio is paused while loop is on.");
        else
            m_ipc.call("radio", Json{{"on", !jbool(ri, "auto")}, {"zone", jstr(zone(), "id")}});
    } else if (k == 'V') {
        queueSelectMenu();
    } else if (k == KeyEscape && !m_qMarked.empty()) {
        m_qMarked.clear();
    } else if (!m || count == 0 || m_queue.sel >= count) {
        return false;
    } else {
        const QRow &q = disp[size_t(m_queue.sel)];
        const bool has = m->hasRow(q.idx);
        const std::string id = has ? jstr(m->row(q.idx), "id") : std::string();
        if (k == KeyEnter) {
            queueActivate(m_queue.sel);
        } else if (k == 'w') {
            openQueueRowMenu();
        } else if (k == 'v' && has && !q.skipped) {
            if (!m_qMarked.erase(id))
                m_qMarked.insert(id);
        } else if (k == 'y' && has && !q.skipped) {   // Roon's performers list of a queue row
            std::vector<MenuItem> items;
            for (const auto &a : jget(m->row(q.idx), "artists")) {
                const std::string key = jstr(a, "key");
                items.push_back({s(a, "name"), 0, [this, key] { openArtist(key); }});
            }
            if (items.empty())
                showMessage("No artists on this row.");
            else
                openMenu("Performers", std::move(items));
        } else if (k == 'M' && has && !q.skipped) {
            openRowMenu(m->row(q.idx), "queue", "queue", Json{{"queueItem", id}});
        } else if (k == 'l' && has && jbool(m->row(q.idx), "hasLyrics")) {
            m_ipc.call("trackAction", Json{{"oid", jstr(m->row(q.idx), "trackOid")}, {"action", "lyrics"}});
        } else if (!m_qMarked.empty() && (k == 'N' || k == 'E')) {
            Json ids = Json::array();
            for (int i = 0; m && i < m->count(); ++i)
                if (m->hasRow(i) && m_qMarked.count(jstr(m->row(i), "id")))
                    ids.push_back(jstr(m->row(i), "id"));
            m_ipc.call("queueMoveTo", Json{{"ids", ids}, {"to", k == 'N' ? "next" : "end"}});
            m_qMarked.clear();
        } else if ((k == 'd' || k == KeyDelete || k == 'x') && has) {
            if (!m_qMarked.empty()) {
                for (const auto &mid : std::set<std::string>(m_qMarked))
                    m_ipc.call("removeQueueItem", Json{{"id", mid}});
                m_qMarked.clear();
            } else if (!q.skipped) {
                m_ipc.call("removeQueueItem", Json{{"id", id}});
            }
        } else if ((k == 'J' || k == 'K') && has && !q.skipped) {
            const int to = m_queue.sel + (k == 'J' ? 1 : -1);
            if (to >= 0 && to < count && !disp[size_t(to)].skipped && m->hasRow(disp[size_t(to)].idx)) {
                m_ipc.call("moveQueueItem", Json{{"id", id}, {"on", jstr(m->row(disp[size_t(to)].idx), "id")}});
                m_queue.sel = to;
            }
        } else {
            return false;
        }
    }
    return true;
}

void App::drawQueueBar(const Rect &r)
{
    if (m_qMarked.empty() || m_view != View::Queue)
        return;
    const std::string line = " " + std::to_string(m_qMarked.size()) + " selected  N next  E end  d remove  V select  M menu  Esc";
    const Rect b{0, r.y + r.h - 1, r.w, 1};
    m_screen.fill(b, Style{}.withBg(m_theme.accent));
    m_screen.text(0, b.y, line, Style{}.withBg(m_theme.accent).withFg(0xFFFFFF).with(AttrBold), r.w);
}

} // namespace loom::tui
