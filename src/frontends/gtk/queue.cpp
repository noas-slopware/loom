#include "queue.h"
#include "spacing.h"
#include "queueextras.h"

#include "app.h"
#include "menus.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <unordered_map>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

std::string loopNext(const std::string &cur)
{
    if (cur.empty() || cur == "disabled")
        return "loop";
    if (cur == "loop")
        return "loop_one";
    return "disabled";
}

struct QueueView;

struct QRow {
    GtkWidget *root, *header, *group, *groupLabel, *groupBtn, *box, *cover, *bars, *title, *sub, *len, *more, *handle, *thumb, *thumbDown;
    GtkWidget *status = nullptr, *played = nullptr, *heart = nullptr, *lyrics = nullptr, *radioIcon = nullptr;
    std::string id;
    std::string groupId;
    std::string item;   // what it is bound to: a `shown` entry
    QueueView *q = nullptr;
    double lastX = -1, lastY = -1;   // where the row was last pressed (the row menu opens there)
};

struct QueueView {
    GtkWidget *root = nullptr, *list = nullptr, *scroll = nullptr, *jump = nullptr, *count = nullptr, *clear = nullptr, *bars = nullptr, *selLabel = nullptr;
    GtkWidget *stack = nullptr, *radioBox = nullptr, *playedPill = nullptr, *hint = nullptr;
    GtkStringList *items = nullptr;
    std::vector<std::string> shown;                 // what the list shows: "h:now", "h:upcoming", "g:<id>:<n>", "r:<id>"
    std::unordered_map<std::string, int> index;     // row id -> index in the queue model
    std::set<std::string> sel;                      // selected row ids
    std::set<std::string> expanded;                 // skipped groups (by first row id) that are open
    std::set<QRow *> bound;
    bool autoScrolling = false, userScrolled = false;
    std::string currentId;
};

JsonObject *rowAt(int i) { return S().model("queue")->row(i); }

std::string kindOf(JsonObject *o)
{
    const std::string k = jstr(o, "kind");
    if (!k.empty())
        return k;
    return jbool(o, "current") ? "now" : jbool(o, "played") ? "played" : "upcoming";
}

int queueCurrent()
{
    Model *m = S().model("queue");
    for (int i = 0; i < m->count(); ++i)
        if (kindOf(m->row(i)) == "now" || jbool(m->row(i), "current"))
            return i;
    return -1;
}

std::string remainingText()
{
    JsonObject *qi = S().propObj("queueInfo");
    if (jbool(qi, "liveRadio"))
        return "Live radio playing";
    const gint64 n = jint(qi, "trackCountRemaining", 0);
    if (n <= 0)
        return "Nothing queued";
    return (n == 1 ? std::string("1 track") : std::to_string(n) + " tracks") + " remaining (" + fmtTime(jnum(qi, "lengthSecondsRemaining")) + ")";
}

// --- the list ---------------------------------------------------------------------------------
std::vector<std::string> buildShown(QueueView *q)
{
    Model *m = S().model("queue");
    std::vector<std::string> v;
    q->index.clear();
    bool seenNow = false, seenUp = false;
    for (int i = 0; i < m->count(); ++i) {
        JsonObject *o = m->row(i);
        if (!o)
            continue;
        const std::string id = jstr(o, "id"), k = kindOf(o);
        q->index[id] = i;
        if (k == "skipped") {
            // consecutive skipped rows are one group
            int j = i;
            while (j < m->count() && m->row(j) && kindOf(m->row(j)) == "skipped")
                ++j;
            v.push_back("g:" + id + ":" + std::to_string(j - i));
            for (int t = i; t < j; ++t) {
                q->index[jstr(m->row(t), "id")] = t;
                if (q->expanded.count(id))
                    v.push_back("r:" + jstr(m->row(t), "id"));
            }
            i = j - 1;
            continue;
        }
        if (k == "now" && !seenNow) {
            v.push_back("h:now");
            seenNow = true;
        }
        if ((k == "upcoming" || k == "thumbsUp") && !seenUp) {
            v.push_back("h:upcoming");
            seenUp = true;
        }
        v.push_back("r:" + id);
    }
    return v;
}

void refreshSelectionUi(QueueView *q);

// The profile in use (Roon's "Added by" names another profile; "Select added by me").
std::string myProfileName()
{
    const std::string id = S().propStr("profileId");
    JsonArray *ps = S().propArr("profiles");
    for (guint i = 0; i < jlen(ps); ++i)
        if (jstr(jat(ps, i), "oid") == id || jstr(jat(ps, i), "id") == id)
            return jstr(jat(ps, i), "name");
    return {};
}

// " today" / " yesterday" / " 3 days ago" / " on 2 December 2026" from an ISO date ("" = never)
std::string whenText(const std::string &iso)
{
    if (iso.empty())
        return {};
    GTimeZone *tz = g_time_zone_new_local();
    GDateTime *dt = g_date_time_new_from_iso8601(iso.c_str(), tz);
    g_time_zone_unref(tz);
    if (!dt)
        return {};
    GDateTime *now = g_date_time_new_now_local();
    const int days = int(g_date_time_difference(now, dt) / G_TIME_SPAN_DAY);
    std::string out;
    if (days <= 0)
        out = " today";
    else if (days == 1)
        out = " yesterday";
    else if (days < 7)
        out = " " + std::to_string(days) + " days ago";
    else {
        gchar *f = g_date_time_format(dt, "%-d %B %Y");
        out = std::string(" on ") + f;
        g_free(f);
    }
    g_date_time_unref(now);
    g_date_time_unref(dt);
    return out;
}

void updateRow(QRow *r)
{
    r->id.clear();
    r->groupId.clear();
    gtk_widget_set_visible(r->header, FALSE);
    gtk_widget_set_visible(r->group, FALSE);
    gtk_widget_set_visible(r->box, FALSE);
}

void toggleSelect(QueueView *q, const std::string &id)
{
    if (id.empty())
        return;
    if (!q->sel.erase(id))
        q->sel.insert(id);
    refreshSelectionUi(q);
}

void bindItem(QRow *r, const std::string &item)
{
    QueueView *q = r->q;
    updateRow(r);
    if (item.size() < 2)
        return;
    if (item[0] == 'h') {
        gtk_label_set_text(GTK_LABEL(r->header), item == "h:now" ? "Now playing" : "Upcoming");
        gtk_widget_set_visible(r->header, TRUE);
        return;
    }
    if (item[0] == 'g') {
        const size_t c = item.find(':', 2);
        r->groupId = item.substr(2, c - 2);
        const int n = std::atoi(item.c_str() + c + 1);
        gtk_label_set_text(GTK_LABEL(r->groupLabel), n == 1 ? "1 skipped item" : (std::to_string(n) + " skipped items").c_str());
        gtk_button_set_label(GTK_BUTTON(r->groupBtn), q->expanded.count(r->groupId) ? "Collapse" : "Expand");
        gtk_widget_set_visible(r->group, TRUE);
        return;
    }
    const std::string id = item.substr(2);
    auto it = q->index.find(id);
    JsonObject *o = it == q->index.end() ? nullptr : rowAt(it->second);
    r->id = id;
    gtk_widget_set_visible(r->box, TRUE);
    gtk_widget_set_name(r->box, ("q-row-" + id).c_str());
    const std::string k = kindOf(o);
    const bool current = k == "now", radio = jbool(o, "fromRadio"), skipped = k == "skipped";
    gtk_label_set_text(GTK_LABEL(r->title), jstr(o, "title").c_str());
    // "Unavailable" / "Corrupt" after the title
    std::string st = !jbool(o, "available", true) ? "Unavailable" : "";
    if (jbool(o, "corrupt"))
        st += (st.empty() ? "" : " · ") + std::string("Corrupt");
    gtk_label_set_text(GTK_LABEL(r->status), st.c_str());
    gtk_widget_set_visible(r->status, !st.empty());
    // the artist line (people are links), "Added by <profile>" when someone else added it
    std::string sub = jlen(jarr(o, "artists")) ? peopleMarkup(jarr(o, "artists")) : esc(jstr(o, "artist"));
    const std::string me = myProfileName();
    const std::string who = !jstr(o, "addedBy").empty() && jstr(o, "addedBy") != me ? "Added by " + jstr(o, "addedBy") : "";
    if (!who.empty())
        sub += (sub.empty() ? "" : " · ") + esc(who);
    if (skipped)
        sub += (sub.empty() ? "" : " · ") + std::string("Skipped");
    linkLabelSet(r->sub, sub);
    // "Played <percent> by <profile> <when>"
    std::string pl;
    if (jint(o, "playedPercent", 0) > 0 && (k == "played" || skipped || current))
        pl = "Played " + std::to_string(jint(o, "playedPercent", 0)) + "% by " + jstr(o, "playedBy") + whenText(jstr(o, "lastPlayed"));
    gtk_label_set_text(GTK_LABEL(r->played), pl.c_str());
    gtk_widget_set_visible(r->played, !pl.empty());
    gtk_widget_set_visible(r->radioIcon, radio);
    const gint64 parts = jint(o, "partCount", 1);
    gtk_label_set_text(GTK_LABEL(r->len), parts > 1 ? (std::to_string(parts) + " parts").c_str() : fmtTime(jnum(o, "length")).c_str());
    heartSet(r->heart, jbool(o, "favorite"));
    gtk_widget_set_visible(r->heart, !windowCollapsed());   // a phone keeps the title room; the heart is in the row menu
    gtk_widget_set_name(r->heart, ("queue-heart-" + id).c_str());
    gtk_widget_set_visible(r->lyrics, jbool(o, "hasLyrics") && !windowCollapsed());
    gtk_widget_set_name(r->lyrics, ("queue-lyrics-" + id).c_str());
    coverSetKey(r->cover, jstr(o, "image"));
    gtk_widget_set_visible(r->bars, current);
    // the current track has no handle, but keeps its room: its time, heart and More sit in the same columns as every other row's
    gtk_widget_set_opacity(r->handle, current ? 0.0 : 1.0);
    gtk_widget_set_can_target(r->handle, !current);
    gtk_widget_set_tooltip_text(r->handle, "Drag to reorder");
    gtk_widget_set_visible(r->more, o != nullptr);
    const bool thumbable = radio && !current && !skipped;
    gtk_widget_set_visible(r->thumb, thumbable);
    gtk_widget_set_visible(r->thumbDown, radio && !skipped && jbool(S().propObj("radioInfo"), "supportsFeedback"));
    gtk_widget_set_name(r->thumbDown, ("queue-thumbdown-" + id).c_str());
    gtk_widget_set_name(r->thumb, ("queue-thumb-" + id).c_str());
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(r->thumb), k == "thumbsUp" || jbool(o, "thumbsUp"));
    auto cls = [&](const char *c, bool on) {
        if (on)
            gtk_widget_add_css_class(r->box, c);
        else
            gtk_widget_remove_css_class(r->box, c);
    };
    cls("played", k == "played" || skipped);
    cls("current", current);
    cls("selected", q->sel.count(id) > 0);
}

void replaceItems(QueueView *q, const std::vector<std::string> &v)
{
    // The rows on screen show their row's data as it is now (kind, current, heart...): a changed row keeps its entry.
    auto rebindShown = [q] {
        for (QRow *r : std::vector<QRow *>(q->bound.begin(), q->bound.end()))
            bindItem(r, r->item);
    };
    if (v == q->shown) {
        rebindShown();
        return;
    }
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(q->scroll));
    const double keep = gtk_adjustment_get_value(adj);
    // Only the part that changed is spliced: the queue arrives a block (125 rows) at a time and changes a row or two while it
    // plays, and replacing the whole list made GTK unbind and rebind every row each time; a long queue kept a core busy
    // for seconds (#20).
    const std::vector<std::string> &old = q->shown;
    size_t head = 0;
    while (head < old.size() && head < v.size() && old[head] == v[head])
        ++head;
    size_t tail = 0;
    while (tail < old.size() - head && tail < v.size() - head && old[old.size() - 1 - tail] == v[v.size() - 1 - tail])
        ++tail;
    std::vector<const char *> raw;
    for (size_t i = head; i < v.size() - tail; ++i)
        raw.push_back(v[i].c_str());
    raw.push_back(nullptr);
    const guint removed = guint(old.size() - head - tail);
    q->shown = v;   // raw points into v (the caller's), alive for the splice
    gtk_string_list_splice(q->items, guint(head), removed, raw.data());
    rebindShown();
    if (keep > 0) {
        struct Hold {
            GtkAdjustment *adj;
            double v;
        };
        g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, +[](gpointer p) -> gboolean {
            auto *h = static_cast<Hold *>(p);
            gtk_adjustment_set_value(h->adj, h->v);
            return G_SOURCE_REMOVE;
        }, new Hold{GTK_ADJUSTMENT(g_object_ref(adj)), keep}, +[](gpointer p) {
            auto *h = static_cast<Hold *>(p);
            g_object_unref(h->adj);
            delete h;
        });
    }
}

// "Scroll up to see previously queued items" while the list follows the playing track; once scrolled away, the pills at the
// bottom: "Jump to played items", and the one saying where it takes you.
void queuePills(QueueView *q)
{
    if (!q->playedPill || !q->scroll)
        return;
    int hpos = -1;
    for (size_t i = 0; i < q->shown.size(); ++i)
        if (q->shown[i] == "h:now")
            hpos = int(i);
    // rows before the playing header: the played ones (and the played heading)
    const bool played = hpos > 0;
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(q->scroll));
    const double rowH = 52, value = gtk_adjustment_get_value(adj), page = gtk_adjustment_get_page_size(adj);
    const double target = hpos * rowH;
    gtk_widget_set_visible(q->playedPill, played && q->userScrolled && value > rowH);
    gtk_widget_set_visible(q->hint, played && !q->userScrolled && page > 0);
    if (played && value + page < target + rowH)
        gtk_button_set_label(GTK_BUTTON(q->jump), "Jump to upcoming");
    else
        gtk_button_set_label(GTK_BUTTON(q->jump), "Jump to now playing");
}

void queueJump(QueueView *q)
{
    const int cur = queueCurrent();
    if (cur < 0)
        return;
    const std::string id = jstr(rowAt(cur), "id");
    int pos = -1;
    for (size_t i = 0; i < q->shown.size(); ++i)
        if (q->shown[i] == "r:" + id)
            pos = int(i);
    if (pos < 0)
        return;
    q->autoScrolling = true;
    // Roon opens the queue at the playing track with a little of what played above it: scroll so
    // the target row lands at the bottom and the playing one sits two rows from the top.
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(q->scroll));
    const int visible = std::max(3, int(gtk_adjustment_get_page_size(adj) / 52.0));
    const int last = int(q->shown.size()) - 1;
    gtk_list_view_scroll_to(GTK_LIST_VIEW(q->list), guint(std::min(last, pos + visible - 3)), GTK_LIST_SCROLL_NONE, nullptr);
    q->userScrolled = false;
    gtk_widget_set_visible(q->jump, FALSE);
    queuePills(q);
    g_timeout_add_full(G_PRIORITY_DEFAULT, 400, +[](gpointer root) -> gboolean {
        static_cast<QueueView *>(g_object_get_data(G_OBJECT(root), "q"))->autoScrolling = false;
        return G_SOURCE_REMOVE;
    }, g_object_ref(q->root), g_object_unref);
}

// After the list has its rows; the queue view stays alive until then.
void queueJumpSoon(QueueView *q)
{
    g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, +[](gpointer root) -> gboolean {
        queueJump(static_cast<QueueView *>(g_object_get_data(G_OBJECT(root), "q")));
        return G_SOURCE_REMOVE;
    }, g_object_ref(q->root), g_object_unref);
}

// --- selection --------------------------------------------------------------------------------
std::vector<std::string> selectedInOrder(QueueView *q)
{
    std::vector<std::string> out;
    Model *m = S().model("queue");
    for (int i = 0; i < m->count(); ++i) {
        const std::string id = jstr(m->row(i), "id");
        if (q->sel.count(id))
            out.push_back(id);
    }
    return out;
}

void refreshSelectionUi(QueueView *q)
{
    // drop ids that left the queue
    for (auto it = q->sel.begin(); it != q->sel.end();)
        it = q->index.count(*it) ? std::next(it) : q->sel.erase(it);
    const size_t n = q->sel.size();
    gtk_stack_set_visible_child_name(GTK_STACK(q->bars), n ? "selection" : "header");
    gtk_label_set_text(GTK_LABEL(q->selLabel), (std::to_string(n) + " selected").c_str());
    for (QRow *r : q->bound) {
        if (r->id.empty())
            continue;
        if (q->sel.count(r->id))
            gtk_widget_add_css_class(r->box, "selected");
        else
            gtk_widget_remove_css_class(r->box, "selected");
    }
}

GtkWidget *selectionBar(QueueView *q)
{
    GtkWidget *bar = hbox(sp::toolbar);
    setMargins(bar, 0, sp::s, 0, sp::s);
    GtkWidget *close = iconButton("window-close-symbolic", "Clear selection", {"flat", "circular"});
    gtk_widget_set_name(close, "queue-sel-close");
    onClick(close, [q] {
        q->sel.clear();
        refreshSelectionUi(q);
    });
    gtk_box_append(GTK_BOX(bar), close);
    q->selLabel = label("", {"heading"});
    gtk_widget_set_hexpand(q->selLabel, TRUE);
    gtk_box_append(GTK_BOX(bar), q->selLabel);
    GtkWidget *move = gtk_menu_button_new();
    gtk_widget_set_name(move, "queue-sel-move");
    GtkWidget *mc = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(mc), "go-down-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(mc), "Move");
    gtk_menu_button_set_child(GTK_MENU_BUTTON(move), mc);
    addClasses(move, {"flat"});
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *pb = vbox(sp::xs);
    setMargins(pb, sp::s);
    for (const auto &[text, to, name] : {std::tuple<const char *, const char *, const char *>{"Move to next", "next", "queue-move-next"}, {"Move to end", "end", "queue-move-end"}}) {
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "menu-entry"});
        gtk_button_set_child(GTK_BUTTON(b), label(text));
        gtk_widget_set_name(b, name);
        const std::string dest = to;
        onClick(b, [q, pop, dest] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            const auto ids = selectedInOrder(q);
            if (!ids.empty())
                S().call("queueMoveTo", J{{"ids", Jv::strings(ids)}, {"to", dest}});
        });
        gtk_box_append(GTK_BOX(pb), b);
    }
    gtk_popover_set_child(GTK_POPOVER(pop), pb);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(move), pop);
    gtk_box_append(GTK_BOX(bar), move);
    GtkWidget *selMenu = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(selMenu), "view-more-symbolic");
    addClasses(selMenu, {"flat", "circular"});
    gtk_widget_set_tooltip_text(selMenu, "Select");
    gtk_widget_set_name(selMenu, "queue-sel-menu");
    GtkWidget *smPop = gtk_popover_new();
    GtkWidget *smBox = vbox(sp::xs);
    setMargins(smBox, sp::s);
    gtk_popover_set_child(GTK_POPOVER(smPop), smBox);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(selMenu), smPop);
    on(smPop, "show", [q, smBox, smPop] {
        clearChildren(smBox);
        Model *m = S().model("queue");
        const std::string me = myProfileName();
        bool others = false, anyPlayed = false;
        for (int i = 0; i < m->count(); ++i) {
            JsonObject *o = m->row(i);
            others = others || (!jstr(o, "addedBy").empty() && jstr(o, "addedBy") != me);
            anyPlayed = anyPlayed || kindOf(o) == "played";
        }
        auto item = [&](const char *text, const char *name, std::function<bool(int, JsonObject *)> pick, bool replace = true) {
            GtkWidget *b = gtk_button_new_with_label(text);
            addClasses(b, {"flat"});
            gtk_label_set_xalign(GTK_LABEL(gtk_button_get_child(GTK_BUTTON(b))), 0.0f);
            gtk_widget_set_name(b, name);
            onClick(b, [q, smPop, pick, replace] {
                gtk_popover_popdown(GTK_POPOVER(smPop));
                Model *m = S().model("queue");
                if (replace)
                    q->sel.clear();
                for (int i = 0; i < m->count(); ++i)
                    if (JsonObject *o = m->row(i); o && pick(i, o))
                        q->sel.insert(jstr(o, "id"));
                refreshSelectionUi(q);
            });
            gtk_box_append(GTK_BOX(smBox), b);
        };
        item("Select all", "queue-select-all", [](int, JsonObject *) { return true; });
        item("Select none", "queue-select-none", [](int, JsonObject *) { return false; });
        if (anyPlayed)
            item("Select played", "queue-select-played", [](int, JsonObject *o) { return kindOf(o) == "played"; });
        item("Select skipped", "queue-select-skipped", [](int, JsonObject *o) { return kindOf(o) == "skipped"; });
        if (!q->sel.empty()) {
            int first = INT32_MAX;
            for (const std::string &id : q->sel)
                if (auto it = q->index.find(id); it != q->index.end())
                    first = std::min(first, it->second);
            item("Select from here", "queue-select-from", [first](int i, JsonObject *) { return i >= first; });
        }
        if (others) {
            item("Select added by me", "queue-select-mine", [me](int, JsonObject *o) { return jstr(o, "addedBy") == me || jstr(o, "addedBy").empty(); });
            item("Select added by others", "queue-select-others", [me](int, JsonObject *o) { return !jstr(o, "addedBy").empty() && jstr(o, "addedBy") != me; });
        }
    });
    gtk_box_append(GTK_BOX(bar), selMenu);
    GtkWidget *rm = iconButton("user-trash-symbolic", "Remove from queue", {"flat", "circular"});
    gtk_widget_set_name(rm, "queue-sel-remove");
    onClick(rm, [q] {
        for (const std::string &id : selectedInOrder(q))
            S().call("itemAction", J{{"kind", "queue"}, {"oid", id}, {"action", "remove"}, {"args", J()}});
        q->sel.clear();
        refreshSelectionUi(q);
    });
    gtk_box_append(GTK_BOX(bar), rm);
    return bar;
}

// ============================================================================================
// Roon Radio
// ============================================================================================
GtkWidget *yesNoSwitch(bool on, bool sensitive, std::function<void(bool)> set, const char *name)
{
    GtkWidget *row = hbox(sp::s);
    GtkWidget *sw = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(sw), on);
    gtk_widget_set_sensitive(sw, sensitive);
    gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
    gtk_widget_set_name(sw, name);
    GtkWidget *txt = label(on ? "Yes" : "No", {"dim-label"});
    gtk_box_append(GTK_BOX(row), sw);
    gtk_box_append(GTK_BOX(row), txt);
    // A click asks Roon for the other state; the radioInfo diff redraws the panel.
    g_signal_connect_data(sw, "state-set", cb(+[](GtkSwitch *s, gboolean state, gpointer ud) -> gboolean {
        (*static_cast<std::function<void(bool)> *>(ud))(state);
        gtk_switch_set_state(s, state);
        return TRUE;
    }), new std::function<void(bool)>(std::move(set)), +[](gpointer p, GClosure *) { delete static_cast<std::function<void(bool)> *>(p); }, GConnectFlags(0));
    return row;
}

} // namespace

std::string currentRadioRowId()
{
    Model *m = S().model("queue");
    for (int i = 0; i < m->count(); ++i) {
        JsonObject *o = m->row(i);
        if (o && kindOf(o) == "now" && jbool(o, "fromRadio"))
            return jstr(o, "id");
    }
    return {};
}

GtkWidget *radioFeedbackButton(std::function<std::string()> rowId, bool follow)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "loom-thumbs-down-symbolic");
    addClasses(mb, {"flat", "circular", "thumb"});
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(mb, "I don't like this track");
    gtk_widget_set_name(mb, "radio-thumbdown");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(sp::xs);
    setMargins(box, sp::s);
    auto item = [&](const char *text, const char *key) {
        GtkWidget *b = gtk_button_new_with_label(text);
        addClasses(b, {"flat"});
        gtk_widget_set_name(b, (std::string("radio-feedback-") + key).c_str());
        const std::string k = key;
        onClick(b, [pop, rowId, k] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            const std::string id = rowId();
            if (!id.empty())
                S().call("radioFeedback", J{{"id", id}, {"key", k}});
        });
        if (GtkWidget *l = gtk_button_get_child(GTK_BUTTON(b)); GTK_IS_LABEL(l))
            gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
        gtk_box_append(GTK_BOX(box), b);
    };
    item("I don't like this track", "dislike");
    item("I don't want to hear this right now", "not_right_now");
    GtkWidget *head = label("This doesn't fit", {"dim-label", "caption-heading"});
    setMargins(head, sp::s, sp::m, sp::xs, sp::m);
    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(box), head);
    item("Not related", "bad_for_seed");
    item("Bad for radio", "bad_for_radio");
    item("Holiday music", "holiday");
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    auto update = [mb, rowId] {
        gtk_widget_set_visible(mb, jbool(S().propObj("radioInfo"), "supportsFeedback") && !rowId().empty());
    };
    if (follow) {
        S().watchMany(mb, {"radioInfo"}, update);
        S().watchModel(mb, "queue", [update](const ModelChange &) { update(); });
    }
    return mb;
}

int appendRadioMenuItems(GtkWidget *box, std::function<void()> afterClick)
{
    JsonObject *ri = S().propObj("radioInfo");
    int n = 0;
    auto toggle = [&](const char *text, const char *name, bool on, const char *method) {
        GtkWidget *b = gtk_check_button_new_with_label(text);
        gtk_check_button_set_active(GTK_CHECK_BUTTON(b), on);
        gtk_widget_set_name(b, name);
        addClasses(b, {"menu-entry"});
        setMargins(b, sp::xs, sp::m, sp::xs, sp::m);
        const std::string m = method;
        g_signal_connect_data(b, "toggled", cb(+[](GtkCheckButton *c, gpointer ud) {
            auto *p = static_cast<std::pair<std::string, std::function<void()>> *>(ud);
            S().call(p->first, J{{"on", bool(gtk_check_button_get_active(c))}});
            if (p->second)
                p->second();
        }), new std::pair<std::string, std::function<void()>>(m, afterClick), +[](gpointer p, GClosure *) {
            delete static_cast<std::pair<std::string, std::function<void()>> *>(p);
        }, GConnectFlags(0));
        gtk_box_append(GTK_BOX(box), b);
        ++n;
    };
    if (jbool(ri, "supportsExplicitFilter"))
        toggle("Filter explicit content in Roon Radio", "radio-explicit", jbool(ri, "explicitFilter"), "setRadioExplicitFilter");
    if (jbool(ri, "supportsLibraryOnly"))
        toggle("Limit Roon Radio to library", "radio-library", jbool(ri, "libraryOnly"), "setRadioLibraryOnly");
    const std::string debug = jstr(ri, "debugId");
    if (!debug.empty()) {
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "menu-entry"});
        gtk_button_set_child(GTK_BUTTON(b), label("Copy Roon Radio Debug ID"));
        gtk_widget_set_name(b, "radio-debug");
        onClick(b, [debug, afterClick] {
            gdk_clipboard_set_text(gdk_display_get_clipboard(gdk_display_get_default()), debug.c_str());
            app().toast("Copied to clipboard.");
            if (afterClick)
                afterClick();
        });
        gtk_box_append(GTK_BOX(box), b);
        ++n;
    }
    return n;
}

namespace {

void radioRebuild(QueueView *q)
{
    clearChildren(q->radioBox);
    JsonObject *ri = S().propObj("radioInfo");
    if (!ri) {
        gtk_widget_set_visible(q->radioBox, FALSE);
        return;
    }
    gtk_widget_set_visible(q->radioBox, TRUE);
    const bool running = jbool(ri, "running");
    GtkWidget *head = hbox(sp::toolbar);
    GtkWidget *t = label("Roon Radio", {"heading"});
    gtk_widget_set_hexpand(t, TRUE);
    gtk_box_append(GTK_BOX(head), t);
    // the ⋮ menu: Roon's radio switches
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-symbolic");
    addClasses(mb, {"flat", "circular"});
    gtk_widget_set_tooltip_text(mb, "More");
    gtk_widget_set_name(mb, "radio-more");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *pb = vbox(sp::xs);
    setMargins(pb, sp::s);
    if (!appendRadioMenuItems(pb, [pop] { gtk_popover_popdown(GTK_POPOVER(pop)); }))
        gtk_widget_set_visible(mb, FALSE);
    gtk_popover_set_child(GTK_POPOVER(pop), pb);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    gtk_box_append(GTK_BOX(head), mb);
    gtk_box_append(GTK_BOX(q->radioBox), head);

    // Roon ends the radio by switching "auto" (auto_swim) off, so its Yes / No switch stays while the radio runs (NP-77);
    // the End button below is Loom's own.
    const bool paused = jbool(ri, "paused");
    const bool channel = jbool(ri, "channel") || !jstr(ri, "channel").empty();   // a live radio channel has no auto switch to turn
    if (!running) {
        GtkWidget *txt = label(paused ? "Paused when loop is on" : "Automatically pick music based on your queue", {"dim-label", "caption"});
        gtk_label_set_wrap(GTK_LABEL(txt), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(txt), 1);
        gtk_box_append(GTK_BOX(q->radioBox), txt);
    }
    gtk_box_append(GTK_BOX(q->radioBox), yesNoSwitch(jbool(ri, "auto"), !paused && !channel, [](bool on) { S().call("radio", J{{"on", on}}); }, "radio-auto"));
    if (!running)
        return;
    GtkWidget *seed = label(jstr(ri, "seed"), {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(seed), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(seed), 1);
    gtk_widget_set_name(seed, "radio-seed");
    if (jstr(ri, "status") == "loading") {
        GtkWidget *row = hbox(sp::s);
        GtkWidget *sp = adw_spinner_new();
        gtk_widget_set_size_request(sp, 16, 16);
        gtk_box_append(GTK_BOX(row), sp);
        gtk_widget_set_hexpand(seed, TRUE);
        gtk_box_append(GTK_BOX(row), seed);
        gtk_box_append(GTK_BOX(q->radioBox), row);
    } else {
        gtk_box_append(GTK_BOX(q->radioBox), seed);
    }
    GtkWidget *row = hbox(sp::s);
    if (jbool(ri, "supportsLibraryOnly")) {
        GtkWidget *lo = label("Limit Roon Radio to library", {"caption"});
        gtk_widget_set_hexpand(lo, TRUE);
        gtk_label_set_wrap(GTK_LABEL(lo), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(lo), 1);
        gtk_box_append(GTK_BOX(row), lo);
        gtk_box_append(GTK_BOX(row), yesNoSwitch(jbool(ri, "libraryOnly"), true, [](bool on) { S().call("setRadioLibraryOnly", J{{"on", on}}); }, "radio-library-switch"));
    } else {
        gtk_box_append(GTK_BOX(row), spacer());
    }
    gtk_box_append(GTK_BOX(q->radioBox), row);
    gtk_box_append(GTK_BOX(q->radioBox), radioRecommendationCard());
    GtkWidget *btns = hbox(sp::s);
    GtkWidget *end = gtk_button_new_with_label("End");
    gtk_widget_set_name(end, "radio-end");
    onClick(end, [] { S().call("endRadio"); });
    gtk_box_append(GTK_BOX(btns), end);
    GtkWidget *dj = gtk_button_new_with_label("Be the DJ");
    gtk_widget_set_name(dj, "radio-dj");
    onClick(dj, [] { openBeTheDj(); });
    gtk_box_append(GTK_BOX(btns), dj);
    gtk_box_append(GTK_BOX(q->radioBox), btns);
}

} // namespace

GtkWidget *queuePage()
{
    auto *q = new QueueView;
    q->root = vbox(sp::s);
    g_object_set_data_full(G_OBJECT(q->root), "q", q, +[](gpointer p) { delete static_cast<QueueView *>(p); });

    // header: remaining text, Clear upcoming / Clear all, loop, shuffle, ⋮
    q->bars = gtk_stack_new();
    GtkWidget *bar = hbox(sp::toolbar);
    setMargins(bar, 0, sp::s, 0, sp::s);
    q->count = label("", {"heading"});
    gtk_widget_set_hexpand(q->count, TRUE);
    gtk_label_set_ellipsize(GTK_LABEL(q->count), PANGO_ELLIPSIZE_END);
    gtk_label_set_xalign(GTK_LABEL(q->count), 0.0f);
    gtk_widget_set_name(q->count, "queue-count");
    gtk_box_append(GTK_BOX(bar), q->count);
    q->clear = gtk_button_new();
    addClasses(q->clear, {"flat", "queue-clear"});
    gtk_widget_set_name(q->clear, "queue-clear");
    gtk_widget_set_valign(q->clear, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(bar), q->clear);
    onClick(q->clear, [] { S().call("clearQueueAuto"); });
    GtkGesture *lp = gtk_gesture_long_press_new();   // long-press clears too, like Roon
    g_signal_connect(lp, "pressed", cb(+[](GtkGestureLongPress *g, double, double, gpointer) {
        gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
        S().call("clearQueueAuto");
    }), nullptr);
    gtk_widget_add_controller(q->clear, GTK_EVENT_CONTROLLER(lp));
    GtkWidget *loop = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(loop), "media-playlist-repeat-symbolic");
    gtk_widget_add_css_class(loop, "flat");
    GtkWidget *shuf = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(shuf), "media-playlist-shuffle-symbolic");
    gtk_widget_add_css_class(shuf, "flat");
    gtk_widget_set_tooltip_text(shuf, "Shuffle");
    GtkWidget *more = iconButton("view-more-symbolic", "Queue", {"flat"});
    gtk_widget_set_name(more, "queue-more");
    onClick(more, [more] { openItemMenu(more, "queueAll", "", J{{"title", "Queue"}}); });
    gtk_box_append(GTK_BOX(bar), loop);
    gtk_box_append(GTK_BOX(bar), shuf);
    gtk_box_append(GTK_BOX(bar), more);
    gtk_stack_add_named(GTK_STACK(q->bars), bar, "header");
    gtk_stack_add_named(GTK_STACK(q->bars), selectionBar(q), "selection");
    gtk_box_append(GTK_BOX(q->root), q->bars);
    // A toggle shows the zone's state; clicking asks Roon for the other state (the click's own
    // toggling is undone, the zone update sets it).
    g_signal_connect(loop, "clicked", cb(+[](GtkButton *b, gpointer) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b)));
        S().call("loop", J{{"mode", loopNext(jstr(S().currentZone(), "loop"))}});
    }), nullptr);
    g_signal_connect(shuf, "clicked", cb(+[](GtkButton *b, gpointer) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b)));
        S().call("shuffle", J{{"on", !jbool(S().currentZone(), "shuffle")}});
    }), nullptr);

    // list
    q->items = gtk_string_list_new(nullptr);
    GtkListItemFactory *f = gtk_signal_list_item_factory_new();
    g_signal_connect(f, "setup", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer ud) {
        auto *q = static_cast<QueueView *>(ud);
        auto *r = new QRow;
        r->q = q;
        r->root = vbox(0);
        r->header = label("", {"heading", "dim-label"});
        setMargins(r->header, sp::m, sp::s, sp::xs, sp::s);
        gtk_box_append(GTK_BOX(r->root), r->header);
        // skipped group
        r->group = hbox(sp::s);
        setMargins(r->group, sp::s, sp::s, sp::s, sp::s);   // on the 6 px text edge of the rows and headings
        gtk_widget_add_css_class(r->group, "queue-group");
        r->groupLabel = label("", {"dim-label"});
        gtk_widget_set_hexpand(r->groupLabel, TRUE);
        gtk_box_append(GTK_BOX(r->group), r->groupLabel);
        r->groupBtn = gtk_button_new_with_label("Expand");
        addClasses(r->groupBtn, {"flat"});
        gtk_widget_set_name(r->groupBtn, "queue-group-toggle");
        gtk_box_append(GTK_BOX(r->group), r->groupBtn);
        gtk_box_append(GTK_BOX(r->root), r->group);
        onClick(r->groupBtn, [r] {
            if (r->groupId.empty())
                return;
            if (!r->q->expanded.erase(r->groupId))
                r->q->expanded.insert(r->groupId);
            replaceItems(r->q, buildShown(r->q));
            refreshSelectionUi(r->q);
        });
        // row
        r->box = hbox(sp::m);
        gtk_widget_add_css_class(r->box, "queue-row");
        setMargins(r->box, sp::s, 0, sp::s, 0);   // its own 6 px of padding (style.cpp) put the cover on the column's text edge, the selection reaching past it
        GtkWidget *ov = gtk_overlay_new();
        r->cover = cover("", 40);
        gtk_overlay_set_child(GTK_OVERLAY(ov), r->cover);
        r->bars = nowPlayingBars();
        gtk_widget_add_css_class(r->bars, "on-cover");
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), r->bars);
        gtk_box_append(GTK_BOX(r->box), ov);
        GtkWidget *text = vbox(0);
        gtk_widget_set_hexpand(text, TRUE);
        gtk_widget_set_valign(text, GTK_ALIGN_CENTER);
        r->title = label("", {"queue-title"});
        gtk_label_set_ellipsize(GTK_LABEL(r->title), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(r->title), 1);
        r->status = label("", {"error", "caption-heading"});
        GtkWidget *tline = hbox(sp::s);
        gtk_widget_set_hexpand(r->title, TRUE);
        gtk_box_append(GTK_BOX(tline), r->title);
        gtk_box_append(GTK_BOX(tline), r->status);
        r->sub = linkLabel("", {"dim-label", "caption"});
        gtk_label_set_ellipsize(GTK_LABEL(r->sub), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(r->sub), 1);
        gtk_label_set_wrap(GTK_LABEL(r->sub), FALSE);
        GtkWidget *pline = hbox(sp::xs);
        r->radioIcon = gtk_image_new_from_icon_name("loom-radio-symbolic");
        gtk_image_set_pixel_size(GTK_IMAGE(r->radioIcon), 12);
        gtk_widget_set_tooltip_text(r->radioIcon, "Roon Radio");
        addClasses(r->radioIcon, {"dim-label"});
        r->played = label("", {"dim-label", "caption"});
        gtk_label_set_ellipsize(GTK_LABEL(r->played), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(r->played), 1);
        gtk_box_append(GTK_BOX(pline), r->radioIcon);
        gtk_box_append(GTK_BOX(pline), r->played);
        gtk_box_append(GTK_BOX(text), tline);
        gtk_box_append(GTK_BOX(text), r->sub);
        gtk_box_append(GTK_BOX(text), pline);
        gtk_box_append(GTK_BOX(r->box), text);
        r->lyrics = iconButton("loom-lyrics-symbolic", "View lyrics", {"flat", "circular"});
        gtk_widget_set_valign(r->lyrics, GTK_ALIGN_CENTER);
        onClick(r->lyrics, [r] {
            auto it = r->q->index.find(r->id);
            if (JsonObject *o = it == r->q->index.end() ? nullptr : rowAt(it->second))
                S().call("trackAction", J{{"oid", jstr(o, "trackOid")}, {"action", "lyrics"}});
        });
        gtk_box_append(GTK_BOX(r->box), r->lyrics);
        r->len = label("", {"dim-label", "caption", "numeric"}, 1.0f);
        gtk_box_append(GTK_BOX(r->box), r->len);
        r->heart = heartButton(false, [r](bool on) {
            auto it = r->q->index.find(r->id);
            if (JsonObject *o = it == r->q->index.end() ? nullptr : rowAt(it->second))
                S().call("trackAction", J{{"oid", jstr(o, "trackOid")}, {"action", on ? "favorite" : "unfavorite"}});
        }, true);
        gtk_widget_set_valign(r->heart, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(r->box), r->heart);
        r->thumb = gtk_toggle_button_new();
        gtk_button_set_icon_name(GTK_BUTTON(r->thumb), "loom-thumbs-up-symbolic");
        addClasses(r->thumb, {"flat", "circular", "thumb"});
        gtk_widget_set_tooltip_text(r->thumb, "Thumbs up");
        gtk_widget_set_valign(r->thumb, GTK_ALIGN_CENTER);
        gtk_widget_set_name(r->thumb, "queue-thumb");
        gtk_box_append(GTK_BOX(r->box), r->thumb);
        // Roon decides: the click asks, the queue diff sets the state.
        g_signal_connect(r->thumb, "clicked", cb(+[](GtkButton *b, gpointer ud) {
            auto *r = static_cast<QRow *>(ud);
            const bool now = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b));
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), !now);
            if (!r->id.empty())
                S().call("radioThumb", J{{"id", r->id}, {"up", now}});
        }), r);
        r->thumbDown = radioFeedbackButton([r] { return r->id; }, false);   // the row decides when it shows
        gtk_widget_set_name(r->thumbDown, "queue-thumbdown");
        gtk_box_append(GTK_BOX(r->box), r->thumbDown);
        r->more = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
        gtk_box_append(GTK_BOX(r->box), r->more);
        r->handle = gtk_image_new_from_icon_name("list-drag-handle-symbolic");
        gtk_widget_add_css_class(r->handle, "dim-label");
        gtk_widget_set_cursor_from_name(r->handle, "grab");
        gtk_box_append(GTK_BOX(r->box), r->handle);
        gtk_box_append(GTK_BOX(r->root), r->box);
        g_object_set_data_full(G_OBJECT(r->root), "qrow", r, +[](gpointer p) { delete static_cast<QRow *>(p); });
        onClick(r->more, [r] {
            auto it = r->q->index.find(r->id);
            JsonObject *o = it == r->q->index.end() ? nullptr : rowAt(it->second);
            if (o)
                openItemMenu(r->more, "queue", r->id, J{{"title", jstr(o, "title")}, {"subtitle", jstr(o, "artist")}, {"image", jstr(o, "image")}, {"current", kindOf(o) == "now"}});
        });
        GtkGesture *press = gtk_gesture_click_new();
        gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(press), GDK_BUTTON_PRIMARY);
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(press), GTK_PHASE_CAPTURE);
        g_signal_connect(press, "pressed", cb(+[](GtkGestureClick *, int, double x, double y, gpointer ud) {
            auto *r = static_cast<QRow *>(ud);
            r->lastX = x;
            r->lastY = y;
        }), r);
        gtk_widget_add_controller(r->box, GTK_EVENT_CONTROLLER(press));
        // Right-click and long-press select the row (Roon's selection bar); ctrl/shift-click too.
        onContextMenu(r->box, [r](double, double) { toggleSelect(r->q, r->id); });
        GtkGesture *mod = gtk_gesture_click_new();
        gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(mod), GDK_BUTTON_PRIMARY);
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(mod), GTK_PHASE_CAPTURE);
        g_signal_connect(mod, "pressed", cb(+[](GtkGestureClick *g, int, double, double, gpointer ud) {
            auto *r = static_cast<QRow *>(ud);
            const auto state = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(g));
            if ((state & (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) && !r->id.empty()) {
                gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
                toggleSelect(r->q, r->id);
            }
        }), r);
        gtk_widget_add_controller(r->box, GTK_EVENT_CONTROLLER(mod));
        // Drag a row by its handle and drop it on another (Roon's queue reorder).
        GtkDragSource *src = gtk_drag_source_new();
        gtk_drag_source_set_actions(src, GDK_ACTION_MOVE);
        g_signal_connect(src, "prepare", cb(+[](GtkDragSource *, double, double, gpointer ud) -> GdkContentProvider * {
            auto *r = static_cast<QRow *>(ud);
            if (r->id.empty() || !gtk_widget_get_can_target(r->handle))
                return nullptr;
            // a selected row drags the whole selection (the current item can't be dragged)
            std::string ids = r->id;
            if (r->q->sel.count(r->id)) {
                ids.clear();
                for (const std::string &s : selectedInOrder(r->q)) {
                    auto it = r->q->index.find(s);
                    if (it != r->q->index.end() && kindOf(rowAt(it->second)) == "now")
                        continue;
                    ids += (ids.empty() ? "" : ",") + s;
                }
            }
            GValue v = G_VALUE_INIT;
            g_value_init(&v, G_TYPE_STRING);
            g_value_set_string(&v, ids.c_str());
            GdkContentProvider *p = gdk_content_provider_new_for_value(&v);
            g_value_unset(&v);
            return p;
        }), r);
        g_signal_connect(src, "drag-begin", cb(+[](GtkDragSource *, GdkDrag *drag, gpointer ud) {
            auto *r = static_cast<QRow *>(ud);
            if (!r->q->sel.count(r->id) || r->q->sel.size() < 2)
                return;
            GtkWidget *pill = label(std::to_string(r->q->sel.size()) + " selected", {"heading", "osd", "drag-pill"});
            setMargins(pill, sp::s);
            gtk_drag_icon_set_child(GTK_DRAG_ICON(gtk_drag_icon_get_for_drag(drag)), pill);
        }), r);
        gtk_widget_add_controller(r->handle, GTK_EVENT_CONTROLLER(src));
        GtkDropTarget *drop = gtk_drop_target_new(G_TYPE_STRING, GDK_ACTION_MOVE);
        g_signal_connect(drop, "drop", cb(+[](GtkDropTarget *, const GValue *value, double, double y, gpointer ud) -> gboolean {
            auto *r = static_cast<QRow *>(ud);
            const char *from = g_value_get_string(value);
            if (!from || r->id.empty() || r->id == from)
                return FALSE;
            const std::string list = from;
            if (list.find(',') == std::string::npos) {
                S().call("moveQueueItem", J{{"id", list}, {"on", r->id}});
                return TRUE;
            }
            std::vector<std::string> ids;
            gchar **parts = g_strsplit(list.c_str(), ",", -1);
            for (gchar **p = parts; *p; ++p)
                if (r->id != *p)
                    ids.push_back(*p);
            g_strfreev(parts);
            const bool after = y > gtk_widget_get_height(r->box) / 2.0;
            S().call("queueMoveItems", J{{"ids", Jv::strings(ids)}, {"where", after ? "after" : "before"}, {"relativeTo", r->id}});
            return TRUE;
        }), r);
        gtk_widget_add_controller(r->box, GTK_EVENT_CONTROLLER(drop));
        gtk_list_item_set_child(GTK_LIST_ITEM(obj), r->root);
    }), q);
    g_signal_connect(f, "bind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
        auto *item = GTK_LIST_ITEM(obj);
        auto *r = static_cast<QRow *>(g_object_get_data(G_OBJECT(gtk_list_item_get_child(item)), "qrow"));
        const char *s = gtk_string_object_get_string(GTK_STRING_OBJECT(gtk_list_item_get_item(item)));
        r->q->bound.insert(r);
        const std::string it = s ? s : "";
        r->item = it;
        gtk_list_item_set_activatable(item, it.size() > 1 && it[0] != 'h');
        bindItem(r, it);
    }), nullptr);
    g_signal_connect(f, "unbind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
        auto *r = static_cast<QRow *>(g_object_get_data(G_OBJECT(gtk_list_item_get_child(GTK_LIST_ITEM(obj))), "qrow"));
        r->q->bound.erase(r);
        r->id.clear();
    }), nullptr);
    GtkSelectionModel *sel = GTK_SELECTION_MODEL(gtk_no_selection_new(G_LIST_MODEL(g_object_ref(q->items))));
    q->list = gtk_list_view_new(sel, f);
    gtk_list_view_set_single_click_activate(GTK_LIST_VIEW(q->list), TRUE);
    gtk_widget_add_css_class(q->list, "queue-list");
    gtk_widget_add_css_class(q->list, "navigation-sidebar");
    gtk_widget_set_name(q->list, "queue-list");
    g_signal_connect(q->list, "activate", cb(+[](GtkListView *, guint pos, gpointer ud) {
        auto *q = static_cast<QueueView *>(ud);
        if (pos >= q->shown.size())
            return;
        const std::string &s = q->shown[pos];
        if (s.size() < 3 || s[0] != 'r')
            return;
        const std::string id = s.substr(2);
        if (!q->sel.empty()) {
            toggleSelect(q, id);   // while rows are selected a click picks more
            return;
        }
        // Roon: clicking a queue row opens its row menu (Play this now / Play from here / Remove)
        for (QRow *r : q->bound)
            if (r->id == id && gtk_widget_get_mapped(r->box)) {
                const bool pointer = r->lastX >= 0;
                const double x = pointer ? r->lastX : 24, y = pointer ? r->lastY : gtk_widget_get_height(r->box) / 2.0;
                r->lastX = r->lastY = -1;
                auto it = q->index.find(id);
                JsonObject *o = it == q->index.end() ? nullptr : rowAt(it->second);
                openQueueRowMenu(r->box, x, y, id, o && kindOf(o) == "now", o && jbool(o, "viewParts"), o ? jstr(o, "albumKey") : std::string());
                break;
            }
    }), q);
    q->scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(q->scroll), q->list);
    gtk_widget_set_vexpand(q->scroll, TRUE);
    GtkWidget *ov = gtk_overlay_new();
    gtk_overlay_set_child(GTK_OVERLAY(ov), q->scroll);
    q->jump = gtk_button_new_with_label("Jump to now playing");
    addClasses(q->jump, {"pill", "osd"});
    gtk_widget_set_visible(q->jump, FALSE);
    onClick(q->jump, [q] { queueJump(q); });
    q->playedPill = gtk_button_new_with_label("Jump to played items");
    addClasses(q->playedPill, {"pill", "osd"});
    gtk_widget_set_name(q->playedPill, "queue-jump-played");
    gtk_widget_set_visible(q->playedPill, FALSE);
    onClick(q->playedPill, [q] {
        q->userScrolled = true;
        gtk_list_view_scroll_to(GTK_LIST_VIEW(q->list), 0, GTK_LIST_SCROLL_NONE, nullptr);
    });
    GtkWidget *pills = adw_wrap_box_new();   // on a phone they go under each other
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(pills), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(pills), sp::s);
    adw_wrap_box_set_align(ADW_WRAP_BOX(pills), 0.5f);
    gtk_widget_set_halign(pills, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(pills, GTK_ALIGN_END);
    gtk_widget_set_margin_bottom(pills, sp::m);
    adw_wrap_box_append(ADW_WRAP_BOX(pills), q->playedPill);
    adw_wrap_box_append(ADW_WRAP_BOX(pills), q->jump);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), pills);
    q->hint = label("Scroll up to see previously queued items", {"dim-label", "caption"}, 0.5f);
    gtk_widget_set_name(q->hint, "queue-hint");
    setMargins(q->hint, 0, sp::s, 0, sp::s);   // the queue's 6 px edge, as its header line and rows
    gtk_widget_set_visible(q->hint, FALSE);
    gtk_box_append(GTK_BOX(q->root), q->hint);   // above the list, under the header (moved there below)
    {
        GtkAdjustment *vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(q->scroll));
        g_signal_connect(vadj, "value-changed", cb(+[](GtkAdjustment *, gpointer ud) { queuePills(static_cast<QueueView *>(ud)); }), q);
        g_signal_connect(vadj, "changed", cb(+[](GtkAdjustment *, gpointer ud) { queuePills(static_cast<QueueView *>(ud)); }), q);
    }
    GtkWidget *empty = statusPage("view-list-symbolic", "Nothing queued", "Go find something to play!");
    q->stack = stateStack(ov, empty);
    gtk_box_append(GTK_BOX(q->root), q->stack);
    // Her own scrolling (wheel, touchpad) stops following the playing track until she jumps back.
    GtkEventController *qsc = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    gtk_event_controller_set_propagation_phase(qsc, GTK_PHASE_CAPTURE);
    on(qsc, "scroll-begin", [q] {
        q->userScrolled = true;
        gtk_widget_set_visible(q->jump, queueCurrent() >= 0);
        queuePills(q);
    });
    g_signal_connect(qsc, "scroll", cb(+[](GtkEventControllerScroll *, double, double, gpointer ud) -> gboolean {
        auto *q = static_cast<QueueView *>(ud);
        q->userScrolled = true;
        gtk_widget_set_visible(q->jump, queueCurrent() >= 0);
        queuePills(q);
        return FALSE;
    }), q);
    gtk_widget_add_controller(q->scroll, qsc);

    {
        GtkEventController *keys = gtk_event_controller_key_new();
        g_signal_connect(keys, "key-pressed", cb(+[](GtkEventControllerKey *, guint key, guint, GdkModifierType mods, gpointer ud) -> gboolean {
            auto *q = static_cast<QueueView *>(ud);
            if (key == GDK_KEY_Delete && !q->sel.empty()) {
                for (const std::string &id : selectedInOrder(q))
                    S().call("itemAction", J{{"kind", "queue"}, {"oid", id}, {"action", "remove"}, {"args", J()}});
                q->sel.clear();
                refreshSelectionUi(q);
                return TRUE;
            }
            if ((mods & GDK_CONTROL_MASK) && (key == GDK_KEY_a || key == GDK_KEY_d)) {
                q->sel.clear();
                if (key == GDK_KEY_a)
                    for (const auto &[id, i] : q->index)
                        q->sel.insert(id);
                refreshSelectionUi(q);
                return TRUE;
            }
            return FALSE;
        }), q);
        gtk_widget_add_controller(q->root, keys);
    }

    // Roon Radio, at the bottom of the queue
    q->radioBox = vbox(sp::s);
    gtk_widget_add_css_class(q->radioBox, "card");
    gtk_widget_add_css_class(q->radioBox, "radio-panel");
    gtk_widget_set_name(q->radioBox, "radio-panel");
    setMargins(q->radioBox, sp::s, sp::s, sp::s, sp::s);
    gtk_box_append(GTK_BOX(q->root), q->radioBox);
    S().watch(q->radioBox, "radioInfo", [q] { radioRebuild(q); });

    S().watch(q->root, "currentZone", [loop, shuf] {
        JsonObject *z = S().currentZone();
        const std::string lp = jstr(z, "loop");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(loop), !lp.empty() && lp != "disabled");
        gtk_button_set_icon_name(GTK_BUTTON(loop), lp == "loop_one" ? "media-playlist-repeat-song-symbolic" : "media-playlist-repeat-symbolic");
        gtk_widget_set_tooltip_text(loop, lp == "loop_one" ? "Loop one" : lp == "loop" ? "Loop" : "Loop off");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(shuf), jbool(z, "shuffle"));
    });
    auto infoUpdate = [q] {
        gtk_label_set_text(GTK_LABEL(q->count), remainingText().c_str());
        const std::string cl = jstr(S().propObj("queueInfo"), "clearLabel");
        gtk_widget_set_visible(q->clear, !cl.empty());
        gtk_button_set_label(GTK_BUTTON(q->clear), cl.c_str());
    };
    S().watch(q->root, "queueInfo", infoUpdate);
    auto modelUpdate = [q](const ModelChange &c) {
        Model *m = S().model("queue");
        if (c.reset)
            S().ensureAll("queue");
        replaceItems(q, buildShown(q));
        refreshSelectionUi(q);
        queuePills(q);
        stateSet(q->stack, m->count() > 0 ? "content" : (m->known ? "empty" : "loading"));
        const int cur = queueCurrent();
        const std::string id = cur >= 0 ? jstr(m->row(cur), "id") : "";
        if (id != q->currentId) {
            q->currentId = id;
            if (!q->userScrolled && cur >= 0)
                queueJumpSoon(q);
        }
    };
    S().watchModel(q->root, "queue", modelUpdate);
    S().ensureAll("queue");
    modelUpdate(ModelChange{false, 0, 0, 0});
    on(q->root, "map", [q] {
        q->userScrolled = false;
        queueJumpSoon(q);
    });
    return q->root;
}

} // namespace loom::gtk
