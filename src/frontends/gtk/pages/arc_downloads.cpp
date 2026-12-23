// ARC's Downloads (Your downloads, Smart Downloads, the queue) and the Smart Downloads page. Downloads play and open without the
// Roon Server.
#include "../arc.h"
#include "../menus.h"
#include "../muse.h"
#include "../spacing.h"
#include "pages.h"
#include "settings.h"

#include <algorithm>
#include <cmath>

namespace loom::gtk {

namespace {
Store &S() { return app().store; }
namespace words = arcwords;

const words::Words kSorts = {{"dateDownloaded", "Date downloaded"}, {"fileSize", "File size"}, {"downloadFormat", "Download format"}};

struct Dl {
    Page p;
    std::string tab = "manual", sort = "dateDownloaded", drawn;
    GtkWidget *list = nullptr, *notice = nullptr, *noticeText = nullptr, *noticeIcon = nullptr, *count = nullptr, *sortBtn = nullptr, *line = nullptr;
    GtkWidget *empty = nullptr, *queue = nullptr;
    AdwToggle *queueToggle = nullptr;
};

struct RowParts {
    std::string key;
    GtkWidget *text, *state, *bar;
};

std::vector<JsonObject *> shownRows(const Dl &d)
{
    std::vector<JsonObject *> out;
    Model *m = S().model("arc:downloads");
    for (int i = 0; i < m->count(); ++i) {
        JsonObject *r = m->row(i);
        const bool done = jstr(r, "status") == "completed";
        if (r && (d.tab == "queued" ? !done : done && jstr(r, "mode") == d.tab))
            out.push_back(r);
    }
    // Newest and biggest first; the queue keeps its order.
    if (d.tab != "queued")
        std::stable_sort(out.begin(), out.end(), [&](JsonObject *a, JsonObject *b) {
            if (d.sort == "fileSize")
                return jnum(a, "sizeBytes") > jnum(b, "sizeBytes");
            if (d.sort == "downloadFormat")
                return jstr(a, "format") < jstr(b, "format");
            return jstr(a, "completedAt") > jstr(b, "completedAt");
        });
    return out;
}

std::string detail(JsonObject *r)
{
    const bool done = jstr(r, "status") == "completed";
    std::string out = jstr(r, "objectType") == "playlist" ? "Playlist" : "";
    auto add = [&out](const std::string &t) {
        if (!t.empty())
            out += (out.empty() ? "" : " · ") + t;
    };
    add(jstr(r, "subtitle"));
    const gint64 n = jint(r, "tracksTotal", 0);
    if (!done && n)
        add(std::to_string(n) + (n == 1 ? " track" : " tracks"));
    if (done)
        out += "\n" + (jstr(r, "format").empty() ? words::text(words::kQuality, jstr(r, "quality")) : jstr(r, "format")) + " · " + words::bytes(jnum(r, "sizeBytes"));
    else if (jstr(r, "status") == "failed")
        out += "\n" + arc::statusText(r);
    return out;
}

// A finished one has the album's or playlist's own menu; the queue's rows have theirs.
void rowMenu(GtkWidget *anchor, const std::string &type, const std::string &id)
{
    JsonObject *r = arc::downloadOf(type, id);
    if (!r)
        return;
    if (jstr(r, "status") == "completed") {
        openItemMenu(anchor, type, id, J{{"title", jstr(r, "title")}, {"subtitle", jstr(r, "subtitle")}, {"image", jstr(r, "image")}});
        return;
    }
    GtkWidget *pop = gtk_popover_new();
    adaptivePopover(pop, jstr(r, "title"));
    GtkWidget *box = vbox(0);
    auto entry = [&](const char *text, std::function<void()> fn) {
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "menu-entry"});
        gtk_button_set_child(GTK_BUTTON(b), label(text));
        onClick(b, [pop, fn] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            fn();
        });
        gtk_box_append(GTK_BOX(box), b);
    };
    if (jstr(r, "status") == "failed")
        entry("Try again", [type, id] { arc::download(type, id); });
    else if (jstr(r, "mode") == "smart")
        entry("Keep in downloads", [type, id] { arc::download(type, id); });
    entry("Remove from downloads", [type, id] { arc::removeDownload(type, id); });
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_widget_set_parent(pop, anchor);
    on(pop, "closed", [pop] {
        g_idle_add(+[](gpointer w) -> gboolean {
            gtk_widget_unparent(GTK_WIDGET(w));
            return G_SOURCE_REMOVE;
        }, pop);
    });
    gtk_popover_popup(GTK_POPOVER(pop));
}

GtkWidget *downloadRow(JsonObject *r)
{
    const std::string type = jstr(r, "objectType"), id = jstr(r, "objectId");
    GtkWidget *row = gtk_list_box_row_new();
    GtkWidget *h = hbox(sp::m);
    setMargins(h, sp::s, sp::m, sp::s, sp::m);
    gtk_box_append(GTK_BOX(h), cover(jstr(r, "image"), 56, CoverShape::Square, type == "playlist" ? "loom-playlist-symbolic" : "media-optical-cd-audio-symbolic"));
    GtkWidget *col = vbox(sp::xs);
    gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(col, TRUE);
    GtkWidget *title = label(jstr(r, "title"));
    GtkWidget *text = label("", {"dim-label", "caption"});
    for (GtkWidget *l : {title, text}) {
        gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(col), l);
    }
    GtkWidget *bar = gtk_progress_bar_new();
    gtk_box_append(GTK_BOX(col), bar);
    gtk_box_append(GTK_BOX(h), col);
    GtkWidget *state = label("", {"dim-label", "numeric"});
    gtk_box_append(GTK_BOX(h), state);
    GtkWidget *more = iconButton("view-more-symbolic", "More", {"flat", "circular"});
    gtk_widget_set_valign(more, GTK_ALIGN_CENTER);
    onClick(more, [more, type, id] { rowMenu(more, type, id); });
    gtk_box_append(GTK_BOX(h), more);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), h);
    setRowActivate(row, [type, id] {
        if (type == "album")
            app().openAlbum(id);
        else
            app().openPlaylist(id);
    });
    onContextMenu(row, [more, type, id](double, double) { rowMenu(more, type, id); });
    g_object_set_data_full(G_OBJECT(row), "parts", new RowParts{type + "/" + id, text, state, bar}, +[](gpointer p) { delete static_cast<RowParts *>(p); });
    return row;
}

void updateRow(GtkWidget *row)
{
    auto *p = static_cast<RowParts *>(g_object_get_data(G_OBJECT(row), "parts"));
    const size_t slash = p->key.find('/');
    JsonObject *r = arc::downloadOf(p->key.substr(0, slash), p->key.substr(slash + 1));
    if (!r)
        return;
    const std::string s = jstr(r, "status");
    gtk_label_set_text(GTK_LABEL(p->text), detail(r).c_str());
    if (s == "failed")
        gtk_widget_add_css_class(p->text, "error");
    else
        gtk_widget_remove_css_class(p->text, "error");
    gtk_label_set_text(GTK_LABEL(p->state), s == "completed" || s == "failed" ? "" : arc::statusText(r).c_str());
    gtk_widget_set_visible(p->bar, s == "inProgress");
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(p->bar), std::clamp(jnum(r, "progress"), 0.0, 1.0));
}

void draw(Dl *d)
{
    JsonObject *dl = arc::obj("downloads"), *n = jobj(dl, "counts");
    const auto rows = shownRows(*d);
    // The rows are made again only when other ones are shown: a running download ticks many times a second.
    std::string keys = d->tab + d->sort;
    double bytes = 0;
    for (JsonObject *r : rows) {
        keys += "|" + jstr(r, "objectType") + "/" + jstr(r, "objectId") + jstr(r, "image") + jstr(r, "title");
        bytes += jnum(r, "sizeBytes");
    }
    if (keys != d->drawn) {
        d->drawn = keys;
        clearChildren(d->list);
        for (JsonObject *r : rows)
            gtk_list_box_append(GTK_LIST_BOX(d->list), downloadRow(r));
    }
    for (GtkWidget *w = gtk_widget_get_first_child(d->list); w; w = gtk_widget_get_next_sibling(w))
        updateRow(w);
    const gint64 waiting = jint(n, "queued", 0) + jint(n, "failed", 0);
    adw_toggle_set_label(d->queueToggle, waiting ? ("Queue (" + std::to_string(waiting) + ")").c_str() : "Queue");
    const std::string st = jstr(dl, "state");
    const char *note = st == "paused" ? "Downloads are paused." : st == "outOfStorage" ? "Downloads stopped: there isn't enough free space."
                       : st == "noConnectivity" ? "You're offline. The queue goes on when your Roon Server is reachable again."
                       : st == "noWifiConnectivity" ? "Waiting for Wi-Fi." : nullptr;
    gtk_widget_set_visible(d->notice, note && jint(n, "queued", 0) > 0);
    gtk_label_set_text(GTK_LABEL(d->noticeText), note ? note : "");
    gtk_image_set_from_icon_name(GTK_IMAGE(d->noticeIcon), st == "outOfStorage" ? "dialog-warning-symbolic" : "dialog-information-symbolic");
    gtk_widget_set_visible(d->line, !rows.empty());
    gtk_widget_set_visible(d->list, !rows.empty());
    gtk_widget_set_visible(d->sortBtn, d->tab != "queued");
    gtk_label_set_text(GTK_LABEL(d->count), (std::to_string(rows.size()) + (rows.size() == 1 ? " item" : " items") + (d->tab == "queued" ? "" : " · " + words::bytes(bytes))).c_str());
    const bool smartOff = d->tab == "smart" && !jbool(jobj(dl, "smart"), "enabled");
    const std::string want = rows.empty() ? d->tab + (smartOff ? "-off" : "") : "";
    if (g_strcmp0(gtk_widget_get_name(d->empty), ("empty-" + want).c_str()) != 0) {
        gtk_widget_set_name(d->empty, ("empty-" + want).c_str());
        clearChildren(d->empty);
        if (want == "queued")
            gtk_box_append(GTK_BOX(d->empty), statusPage("document-save-symbolic", "Nothing in the queue"));
        else if (smartOff && !want.empty())
            gtk_box_append(GTK_BOX(d->empty), statusPage("document-save-symbolic", "No Smart Downloads yet", "Smart Downloads keep your favorite music on this device by themselves.",
                                                         "Set up Smart Downloads", [] { app().go("smartdownloads"); }));
        else if (want == "smart")
            gtk_box_append(GTK_BOX(d->empty), statusPage("document-save-symbolic", "No Smart Downloads yet"));
        else if (want == "manual")
            gtk_box_append(GTK_BOX(d->empty), statusPage("document-save-symbolic", "You haven't downloaded anything yet",
                                                         "Choose Download in the menu of an album or a playlist, and it plays without a connection.", "Browse albums", [] { app().go("albums"); }));
    }
}

GtkWidget *menuWith(const std::vector<std::pair<std::string, std::string>> &items, GSimpleActionGroup *actions, GtkWidget *button, const char *prefix)
{
    GMenu *m = g_menu_new();
    for (const auto &[text, action] : items)
        g_menu_append(m, text.c_str(), action.c_str());
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(button), G_MENU_MODEL(m));
    g_object_unref(m);
    if (actions)
        gtk_widget_insert_action_group(button, prefix, G_ACTION_GROUP(actions));
    return button;
}

GSimpleAction *action(GSimpleActionGroup *g, const char *name, std::function<void()> fn)
{
    GSimpleAction *a = g_simple_action_new(name, nullptr);
    on(a, "activate", std::move(fn));
    g_action_map_add_action(G_ACTION_MAP(g), G_ACTION(a));
    g_object_unref(a);
    return a;
}
} // namespace

AdwNavigationPage *pageArcDownloads(const NavArgs &args)
{
    auto *d = new Dl;
    d->p = makePage(args, "Downloads", PageOptions{true, 860});
    if (!args.get("tab").empty())
        d->tab = args.get("tab");
    g_object_set_data_full(G_OBJECT(d->p.page), "downloads", d, +[](gpointer p) { delete static_cast<Dl *>(p); });
    gtk_box_set_spacing(GTK_BOX(d->p.body), sp::m);

    // header: pause, retry and the two clean-ups
    GtkWidget *more = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(more), "view-more-symbolic");
    gtk_widget_set_tooltip_text(more, "More");
    gtk_widget_set_name(more, "arc-downloads-menu");
    GSimpleActionGroup *acts = g_simple_action_group_new();
    action(acts, "smart", [] { app().go("smartdownloads"); });
    action(acts, "pause", [] { arc::call("setDownloadsPaused", J{{"on", !jbool(arc::obj("downloads"), "paused")}}); });
    GSimpleAction *retry = action(acts, "retry", [] { arc::call("retryFailedDownloads"); });
    GSimpleAction *failed = action(acts, "failed", [] { arc::call("removeFailedDownloads"); });
    GSimpleAction *queued = action(acts, "queued", [] {
        sui::confirm("Remove queued downloads?", "Everything waiting to download is taken off the queue.", "Remove", true, [] { arc::call("removeQueuedDownloads"); });
    });
    menuWith({}, acts, more, "dl");
    g_object_unref(acts);
    adw_header_bar_pack_end(ADW_HEADER_BAR(d->p.header), more);

    GtkWidget *tabs = adw_toggle_group_new();
    for (const auto &[name, text] : {std::pair{"manual", "Your downloads"}, std::pair{"smart", "Smart Downloads"}, std::pair{"queued", "Queue"}}) {
        AdwToggle *t = adw_toggle_new();
        adw_toggle_set_name(t, name);
        adw_toggle_set_label(t, text);
        adw_toggle_group_add(ADW_TOGGLE_GROUP(tabs), t);
        if (!strcmp(name, "queued"))
            d->queueToggle = t;
    }
    adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(tabs), d->tab.c_str());
    gtk_widget_set_name(tabs, "arc-downloads-tabs");
    adw_toggle_group_set_can_shrink(ADW_TOGGLE_GROUP(tabs), TRUE);
    gtk_widget_set_halign(tabs, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(d->p.body), tabs);
    on(tabs, "notify::active-name", [d, tabs] {
        const char *n = adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(tabs));
        d->tab = n ? n : "manual";
        draw(d);
    });

    d->notice = hbox(sp::m);
    addClasses(d->notice, {"card"});
    d->noticeIcon = gtk_image_new();
    setMargins(d->noticeIcon, sp::m, 0, sp::m, sp::m);
    d->noticeText = label("");
    gtk_label_set_wrap(GTK_LABEL(d->noticeText), TRUE);
    setMargins(d->noticeText, sp::m, sp::m, sp::m, 0);
    gtk_box_append(GTK_BOX(d->notice), d->noticeIcon);
    gtk_box_append(GTK_BOX(d->notice), d->noticeText);
    gtk_box_append(GTK_BOX(d->p.body), d->notice);

    d->line = hbox(sp::m);
    d->count = label("", {"dim-label", "numeric"});
    gtk_widget_set_hexpand(d->count, TRUE);
    gtk_box_append(GTK_BOX(d->line), d->count);
    d->sortBtn = gtk_menu_button_new();
    gtk_widget_add_css_class(d->sortBtn, "flat");
    GSimpleActionGroup *sa = g_simple_action_group_new();
    GSimpleAction *by = g_simple_action_new_stateful("by", G_VARIANT_TYPE_STRING, g_variant_new_string(d->sort.c_str()));
    g_signal_connect(by, "activate", cb(+[](GSimpleAction *a, GVariant *v, gpointer ud) {
        auto *d = static_cast<Dl *>(ud);
        g_simple_action_set_state(a, v);
        d->sort = g_variant_get_string(v, nullptr);
        gtk_menu_button_set_label(GTK_MENU_BUTTON(d->sortBtn), words::text(kSorts, d->sort).c_str());
        draw(d);
    }), d);
    g_action_map_add_action(G_ACTION_MAP(sa), G_ACTION(by));
    g_object_unref(by);
    std::vector<std::pair<std::string, std::string>> sorts;
    for (const auto &w : kSorts)
        sorts.push_back({w.text, std::string("sort.by::") + w.value});
    menuWith(sorts, sa, d->sortBtn, "sort");
    g_object_unref(sa);
    gtk_menu_button_set_label(GTK_MENU_BUTTON(d->sortBtn), words::text(kSorts, d->sort).c_str());
    gtk_widget_set_tooltip_text(d->sortBtn, "Sort");
    gtk_box_append(GTK_BOX(d->line), d->sortBtn);
    gtk_box_append(GTK_BOX(d->p.body), d->line);
    d->list = boxedList();
    gtk_widget_set_name(d->list, "arc-downloads-list");
    gtk_box_append(GTK_BOX(d->p.body), d->list);
    d->empty = vbox(0);
    gtk_box_append(GTK_BOX(d->p.body), d->empty);

    auto paused = std::make_shared<int>(-1);
    S().watch(d->list, "arc:downloads", [d, more, retry, failed, queued, paused] {
        JsonObject *dl = arc::obj("downloads"), *n = jobj(dl, "counts");
        g_simple_action_set_enabled(retry, jint(n, "failed", 0) > 0);
        g_simple_action_set_enabled(failed, jint(n, "failed", 0) > 0);
        g_simple_action_set_enabled(queued, jint(n, "queued", 0) > 0);
        if (const int p = jbool(dl, "paused"); p != *paused) {
            *paused = p;
            menuWith({{"Smart Downloads", "dl.smart"}, {p ? "Resume downloads" : "Pause downloads", "dl.pause"}, {"Retry failed downloads", "dl.retry"},
                      {"Remove failed downloads", "dl.failed"}, {"Remove queued downloads", "dl.queued"}}, nullptr, more, "dl");
        }
        draw(d);
    });
    S().watchModel(d->list, "arc:downloads", [d](const ModelChange &) { draw(d); });
    return d->p.page;
}

// The switch, how much storage they may take (with how long that music lasts) and the quality.
AdwNavigationPage *pageArcSmartDownloads(const NavArgs &args)
{
    Page p = makePage(args, "Smart Downloads", PageOptions{true, 640});
    arc::call("smartDownloadsEstimate");
    GtkWidget *g = muse::group();
    GtkWidget *sw = sui::switchRow(g, "Smart Downloads", "Your favorite music, downloaded automatically.", [] { return jbool(jobj(arc::obj("downloads"), "smart"), "enabled"); },
                                   [](bool v) { arc::call("setSmartDownloads", J{{"enabled", v}}); }, {"arc:downloads"});
    GtkWidget *status = sui::actionRow("");
    GtkWidget *icon = gtk_image_new();
    adw_action_row_add_prefix(ADW_ACTION_ROW(status), icon);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), status);
    gtk_box_append(GTK_BOX(p.body), g);

    GtkWidget *room = muse::group("Storage");
    GtkWidget *card = vbox(sp::s);
    addClasses(card, {"card"});
    GtkWidget *in = vbox(sp::s);
    setMargins(in, sp::l);
    gtk_box_append(GTK_BOX(card), in);
    GtkWidget *top = hbox(sp::m), *length = label("", {"title-4"}), *free = label("", {"dim-label", "numeric"});
    gtk_label_set_wrap(GTK_LABEL(length), TRUE);
    gtk_widget_set_hexpand(length, TRUE);
    gtk_box_append(GTK_BOX(top), length);
    gtk_box_append(GTK_BOX(top), free);
    gtk_box_append(GTK_BOX(in), top);
    GtkWidget *scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 1, 0.001);
    gtk_scale_set_draw_value(GTK_SCALE(scale), FALSE);
    gtk_accessible_update_property(GTK_ACCESSIBLE(scale), GTK_ACCESSIBLE_PROPERTY_LABEL, "Storage for Smart Downloads", -1);
    gtk_widget_set_name(scale, "arc-smart-storage");
    gtk_box_append(GTK_BOX(in), scale);
    GtkWidget *foot = hbox(sp::m), *take = label("", {"numeric"}), *most = label("", {"dim-label", "numeric"});
    gtk_widget_set_hexpand(take, TRUE);
    gtk_box_append(GTK_BOX(foot), take);
    gtk_box_append(GTK_BOX(foot), most);
    gtk_box_append(GTK_BOX(in), foot);
    GtkWidget *fun = label("");
    gtk_label_set_wrap(GTK_LABEL(fun), TRUE);
    gtk_box_append(GTK_BOX(in), fun);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(room), card);
    gtk_box_append(GTK_BOX(p.body), room);

    GtkWidget *q = muse::group("Quality");
    arc::wordRow(q, "Download quality", "The same setting as in Settings, for every download.", words::kQuality, [] { return jstr(arc::obj("downloads"), "quality"); },
                 [](const std::string &v) { arc::call("setDownloadSettings", J{{"quality", v}}); }, {"arc:downloads"});
    gtk_box_append(GTK_BOX(p.body), q);

    struct Held {
        double pos = -1;       // where the user put the slider, until arcd has it
        guint timer = 0;
        int pick = g_random_int_range(0, 2);
        bool own = false;      // the slider is being set from the prop
    };
    auto *h = new Held;
    g_object_set_data_full(G_OBJECT(scale), "held", h, +[](gpointer d) {
        auto *x = static_cast<Held *>(d);
        if (x->timer)
            g_source_remove(x->timer);
        delete x;
    });
    struct Range {
        double lo, hi;
    };
    auto range = [] {
        JsonObject *sd = jobj(arc::obj("downloads"), "smart");
        const double lo = jnum(sd, "minBytes", 5368709120.0);
        return Range{lo, std::max(lo + 1, jnum(sd, "maxBytes", lo))};
    };
    auto update = [=] {
        JsonObject *dl = arc::obj("downloads"), *sd = jobj(dl, "smart");
        const Range r = range();
        const bool on = jbool(sd, "enabled"), noSpace = jhas(sd, "enoughSpace") && !jbool(sd, "enoughSpace"), blocked = jbool(sd, "blocked");
        gtk_widget_set_sensitive(sw, on || jbool(sd, "enoughSpace"));
        gtk_widget_set_visible(status, on || noSpace);
        gtk_image_set_from_icon_name(GTK_IMAGE(icon), noSpace ? "dialog-warning-symbolic" : blocked ? "media-playback-pause-symbolic" : "object-select-symbolic");
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(status), noSpace ? "Not enough free space" : blocked ? "Waiting" : "Up to date");
        std::string sub;
        if (noSpace)
            sub = "Smart Downloads need at least " + std::to_string(std::lround(jnum(sd, "requiredFreeBytes", 10e9) / 1e9)) + " GB of free space.";
        else if (blocked)
            sub = "They run on Wi-Fi with enough battery, when nothing else is downloading.";
        else if (const std::string at = jstr(sd, "lastUpdate"); !at.empty()) {
            // a time stamp in ms or an ISO date
            GDateTime *t = at.find('-') == std::string::npos ? g_date_time_new_from_unix_local(gint64(jnum(sd, "lastUpdate") / 1000)) : g_date_time_new_from_iso8601(at.c_str(), nullptr);
            if (t) {
                GDateTime *l = g_date_time_to_local(t);
                gchar *text = g_date_time_format(l, "%x, %H:%M");
                sub = std::string("Last update: ") + text + ".";
                g_free(text);
                g_date_time_unref(l);
                g_date_time_unref(t);
            }
        }
        sui::setSubtitle(status, sub);
        if (h->pos < 0) {
            h->own = true;
            gtk_range_set_value(GTK_RANGE(scale), words::smartPos(jnum(sd, "maxTotalContentSize", r.lo), r.lo, r.hi));
            h->own = false;
        }
        const double budget = h->pos < 0 ? jnum(sd, "maxTotalContentSize", r.lo) : words::smartBytes(h->pos, r.lo, r.hi);
        const double per = jnum(jobj(sd, "bytesPerSecond"), jstr(dl, "quality").c_str()), secs = per > 0 ? budget / per : 0;
        gtk_widget_set_sensitive(scale, r.hi > r.lo + 1e9);
        gtk_label_set_text(GTK_LABEL(length), (secs > 0 ? words::durationOfMusic(secs) : words::bytes(budget)).c_str());
        gtk_label_set_text(GTK_LABEL(free), (words::bytes(jnum(jobj(dl, "storage"), "freeBytes")) + " free").c_str());
        gtk_label_set_text(GTK_LABEL(take), words::bytes(budget).c_str());
        gtk_label_set_text(GTK_LABEL(most), ("up to " + words::bytes(r.hi)).c_str());
        gtk_widget_set_visible(fun, secs > 0);
        gtk_label_set_text(GTK_LABEL(fun), (words::funLine(secs, h->pick) + ".").c_str());
    };
    S().watch(card, "arc:downloads", update);
    // The slider sends once it has stood still for a moment.
    struct Send {
        Held *h;
        GtkWidget *scale;
        std::function<Range()> range;
    };
    on(scale, "value-changed", [=] {
        if (h->own)
            return;
        h->pos = gtk_range_get_value(GTK_RANGE(scale));
        update();
        if (h->timer)
            g_source_remove(h->timer);
        h->timer = g_timeout_add_full(G_PRIORITY_DEFAULT, 400, +[](gpointer d) -> gboolean {
            auto *s = static_cast<Send *>(d);
            const Range r = s->range();
            const double pos = s->h->pos;
            s->h->timer = 0;
            arc::requestFor(s->scale, "setSmartDownloads", J{{"maxTotalContentSize", words::smartBytes(pos, r.lo, r.hi)}}, [held = s->h, pos](bool ok, JsonNode *v) {
                if (held->pos == pos)
                    held->pos = -1;
                if (!ok)
                    app().toast(jstr(v));
            });
            return G_SOURCE_REMOVE;
        }, new Send{h, scale, range}, +[](gpointer d) { delete static_cast<Send *>(d); });
    });
    return p.page;
}

} // namespace loom::gtk
