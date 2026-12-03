#include "queueextras.h"
#include "spacing.h"

#include "app.h"
#include "nowplaying.h"
#include "widgets.h"
#include "pages/pages.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

GtkWidget *unparentOnClose(GtkWidget *pop, GtkWidget *anchor)
{
    gtk_widget_set_parent(pop, anchor);
    on(pop, "closed", [pop] { g_idle_add_once(+[](gpointer w) { gtk_widget_unparent(GTK_WIDGET(w)); }, pop); });
    return pop;
}

// "ADDED TO QUEUE", the title, and an arrow to the queue (radio_alert.open_queue).
void addedToQueue(const std::string &title)
{
    GtkWidget *row = hbox(sp::m);
    gtk_box_append(GTK_BOX(row), gtk_image_new_from_icon_name("view-list-symbolic"));
    GtkWidget *t = vbox(0);
    gtk_box_append(GTK_BOX(t), label("ADDED TO QUEUE", {"caption-heading"}));
    gtk_box_append(GTK_BOX(t), label(title, {}));
    gtk_box_append(GTK_BOX(row), t);
    gtk_widget_set_name(row, "radio-added");
    AdwToast *toast = adw_toast_new("");
    adw_toast_set_custom_title(toast, row);
    adw_toast_set_button_label(toast, "Go to queue");
    g_signal_connect(toast, "button-clicked", cb(+[](AdwToast *, gpointer) { app().openNowPlaying("queue"); }), nullptr);
    if (app().toasts)
        adw_toast_overlay_add_toast(app().toasts, toast);
}

// One recommendation: cover (opens the album), title (the work's when there is one), artist line, thumbs.
GtkWidget *recCard(JsonObject *it, GtkWidget *anchorForFeedback, bool vertical)
{
    GtkWidget *card = gtk_box_new(vertical ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, sp::m);
    const std::string id = jstr(it, "id"), albumKey = jstr(it, "albumKey");
    const std::string title = jstr(it, "workTitle").empty() ? jstr(it, "title") : jstr(it, "workTitle");
    GtkWidget *art = cover(jstr(it, "image"), vertical ? 140 : 48);
    gtk_widget_set_cursor_from_name(art, "pointer");
    gtk_widget_set_name(art, ("radio-rec-cover-" + id).c_str());
    onActivate(art, [albumKey] {
        app().closeNowPlaying();
        app().openAlbum(albumKey);
    });
    gtk_box_append(GTK_BOX(card), art);
    GtkWidget *t = vbox(0);
    gtk_widget_set_hexpand(t, TRUE);
    gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
    GtkWidget *tl = label(title, {"heading"}, vertical ? 0.5f : 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(tl), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(tl), 1);
    gtk_box_append(GTK_BOX(t), tl);
    GtkWidget *al = label(jstr(it, "artist"), {"dim-label", "caption"}, vertical ? 0.5f : 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(al), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(al), 1);
    gtk_box_append(GTK_BOX(t), al);
    gtk_box_append(GTK_BOX(card), t);
    GtkWidget *btns = hbox(sp::toolbar);
    gtk_widget_set_halign(btns, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(btns, GTK_ALIGN_CENTER);
    GtkWidget *up = iconButton("loom-thumbs-up-symbolic", "Add to queue", {"flat", "circular", "thumb"});
    gtk_widget_set_name(up, ("radio-rec-add-" + id).c_str());
    onClick(up, [id, title] {
        S().call("radioAddToQueue", J{{"id", id}});
        addedToQueue(title);
    });
    gtk_box_append(GTK_BOX(btns), up);
    GtkWidget *down = iconButton("loom-thumbs-down-symbolic", "Pick another", {"flat", "circular", "thumb"});
    gtk_widget_set_name(down, ("radio-rec-another-" + id).c_str());
    onClick(down, [down, id, title, anchorForFeedback] {
        S().call("radioPickAnother", J{{"id", id}});
        if (jbool(S().propObj("radioInfo"), "supportsFeedback"))
            openRadioFeedbackPopup(anchorForFeedback ? anchorForFeedback : down, id, title);
    });
    gtk_box_append(GTK_BOX(btns), down);
    gtk_box_append(GTK_BOX(card), btns);
    return card;
}

} // namespace

GtkWidget *radioRecommendationCard()
{
    GtkWidget *box = vbox(sp::s);
    gtk_widget_set_name(box, "radio-recommendation");
    // Roon builds its swim browser only while something shows it
    on(box, "map", [] { S().call("radioRecommendation", J{{"on", true}}); });
    on(box, "unmap", [] { S().call("radioRecommendation", J{{"on", false}}); });
    S().watchMany(box, {"radioRecommendation", "radioInfo"}, [box] {
        clearChildren(box);
        JsonObject *rr = S().propObj("radioRecommendation");
        JsonObject *it = jobj(rr, "item");
        const bool show = it && !jbool(rr, "loading") && jbool(S().propObj("radioInfo"), "running");
        gtk_widget_set_visible(box, show);
        if (!show)
            return;
        gtk_box_append(GTK_BOX(box), recCard(it, box, false));
    });
    return box;
}

void openRadioFeedbackPopup(GtkWidget *anchor, const std::string &id, const std::string &title)
{
    GtkWidget *pop = gtk_popover_new();
    gtk_popover_set_autohide(GTK_POPOVER(pop), FALSE);
    GtkWidget *box = vbox(sp::s);
    setMargins(box, sp::s);
    GtkWidget *head = hbox(sp::s);
    GtkWidget *msg = markupLabel("Skipped <b>" + esc(title) + "</b>. Tell us why:");
    gtk_label_set_wrap(GTK_LABEL(msg), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(msg), 32);
    gtk_widget_set_hexpand(msg, TRUE);
    gtk_box_append(GTK_BOX(head), msg);
    GtkWidget *x = iconButton("window-close-symbolic", "Dismiss", {"flat", "circular"});
    gtk_widget_set_name(x, "radio-feedback-dismiss");
    gtk_box_append(GTK_BOX(head), x);
    gtk_box_append(GTK_BOX(box), head);
    auto send = [pop, id](const char *key) {
        S().call("radioFeedback", J{{"id", id}, {"key", key}});
        gtk_popover_popdown(GTK_POPOVER(pop));
    };
    auto item = [&](GtkWidget *into, const char *text, const char *key) {
        GtkWidget *b = gtk_button_new_with_label(text);
        addClasses(b, {"flat"});
        gtk_label_set_xalign(GTK_LABEL(gtk_button_get_child(GTK_BUTTON(b))), 0.0f);
        gtk_widget_set_name(b, (std::string("radio-feedback-") + key).c_str());
        onClick(b, [send, key] { send(key); });
        gtk_box_append(GTK_BOX(into), b);
    };
    item(box, "I don't like this track", "dislike");
    item(box, "I don't want to hear this right now", "not_right_now");
    GtkWidget *fit = gtk_expander_new("This doesn't fit");
    gtk_widget_set_name(fit, "radio-feedback-fit");
    GtkWidget *sub = vbox(sp::xs);
    item(sub, "Not related", "bad_for_seed");
    item(sub, "Bad for radio", "bad_for_radio");
    item(sub, "Holiday music", "holiday");
    gtk_expander_set_child(GTK_EXPANDER(fit), sub);
    gtk_box_append(GTK_BOX(box), fit);
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_widget_set_name(pop, "radio-feedback");
    onClick(x, [pop] { gtk_popover_popdown(GTK_POPOVER(pop)); });
    unparentOnClose(pop, anchor);
    // times out like Roon's thumbdown_timer
    g_object_ref(pop);
    g_timeout_add_seconds_once(20, +[](gpointer p) {
        if (gtk_widget_get_parent(GTK_WIDGET(p)))
            gtk_popover_popdown(GTK_POPOVER(p));
        g_object_unref(p);
    }, pop);
    gtk_popover_popup(GTK_POPOVER(pop));
}

void openBeTheDj()
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Be the DJ");
    adw_dialog_set_content_width(d, 520);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *body = vbox(sp::m);
    setMargins(body, sp::m, sp::l, sp::l, sp::l);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), body);
    adw_dialog_set_child(d, tv);
    S().call("radioRecommendation", J{{"on", true}});
    S().watchMany(body, {"radioRecommendation", "radioInfo"}, [body, d] {
        clearChildren(body);
        JsonObject *rr = S().propObj("radioRecommendation");
        JsonArray *items = jarr(rr, "items");
        if (jlen(items) < 2) {
            gtk_box_append(GTK_BOX(body), spinnerPage());
            return;
        }
        GtkWidget *seed = label("Music Similar to " + jstr(S().propObj("radioInfo"), "seed"), {"dim-label"}, 0.5f);
        gtk_label_set_wrap(GTK_LABEL(seed), TRUE);
        gtk_box_append(GTK_BOX(body), seed);
        GtkWidget *vs = hbox(sp::m);
        gtk_box_set_homogeneous(GTK_BOX(vs), FALSE);
        GtkWidget *a = recCard(jat(items, 0), nullptr, true), *b = recCard(jat(items, 1), nullptr, true);
        gtk_widget_set_hexpand(a, TRUE);
        gtk_widget_set_hexpand(b, TRUE);
        gtk_box_append(GTK_BOX(vs), a);
        GtkWidget *v = label("VS", {"title-2"});
        gtk_widget_set_valign(v, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(vs), v);
        gtk_box_append(GTK_BOX(vs), b);
        gtk_box_append(GTK_BOX(body), vs);
        if (jbool(rr, "reloadable")) {
            GtkWidget *reload = gtk_button_new_with_label("Reload suggestions");
            addClasses(reload, {"flat"});
            gtk_widget_set_halign(reload, GTK_ALIGN_CENTER);
            gtk_widget_set_name(reload, "dj-reload");
            const std::string i0 = jstr(jat(items, 0), "id"), i1 = jstr(jat(items, 1), "id");
            onClick(reload, [i0, i1] { S().call("radioPickAnother", J{{"ids", Jv::strings({i1, i0})}}); });
            gtk_box_append(GTK_BOX(body), reload);
        }
        (void)d;
    });
    app().present(d);
}

// ============================================================================================
// the "Coming up" bar and the play toast
// ============================================================================================
namespace {
struct Bar {
    GtkWidget *anchor = nullptr, *pop = nullptr, *box = nullptr;
    std::string dismissedFor;   // the item the user closed the bar for
    bool asking = false;        // radioRecommendation {on} sent
    bool counted = false;       // radioPopups.count raised for this item
    gint64 lastSeq = -1;
    std::string shownSig;          // what the card shows (rebuilt only when it changes)
    GtkWidget *countdown = nullptr;
};

void barUpdate(Bar *b)
{
    JsonObject *ri = S().propObj("radioInfo");
    JsonObject *z = S().currentZone();
    JsonObject *qi = S().propObj("queueInfo");
    JsonObject *pops = S().propObj("radioPopups");
    const double left = jnum(qi, "lengthSecondsRemaining") - S().position();
    const bool eligible = jbool(ri, "running") && jstr(z, "mode") != "Channel" && (jstr(z, "loop").empty() || jstr(z, "loop") == "disabled")
                          && jstr(z, "state") == "playing" && !jbool(pops, "hideRadioPopup");
    const bool soon = eligible && left > 0 && left <= 30;
    if (eligible && left > 0 && left <= 60 && !b->asking) {
        b->asking = true;
        S().call("radioRecommendation", J{{"on", true}});
    } else if ((!eligible || left > 60) && b->asking) {
        b->asking = false;
        S().call("radioRecommendation", J{{"on", false}});
    }
    JsonObject *rr = S().propObj("radioRecommendation");
    JsonObject *it = jobj(rr, "item");
    const std::string id = jstr(it, "id");
    const bool show = soon && it && !jbool(rr, "loading") && id != b->dismissedFor;
    if (!show) {
        if (gtk_widget_get_visible(b->pop))
            gtk_popover_popdown(GTK_POPOVER(b->pop));
        b->shownSig.clear();
        return;
    }
    const int secs = std::max(1, int(std::lround(left)));
    const std::string countText = "Coming up in " + std::to_string(secs) + (secs == 1 ? " second" : " seconds");
    const std::string sig = id + "|" + std::to_string(jint(pops, "count", 0) >= 3 && !jbool(pops, "hideDisablePopup"));
    if (sig == b->shownSig && b->countdown && gtk_widget_get_visible(b->pop)) {
        gtk_label_set_text(GTK_LABEL(b->countdown), countText.c_str());   // a tick only moves the count
        return;
    }
    b->shownSig = sig;
    clearChildren(b->box);
    GtkWidget *head = hbox(sp::s);
    GtkWidget *t = label(countText, {"caption-heading"});
    b->countdown = t;
    gtk_widget_set_hexpand(t, TRUE);
    gtk_box_append(GTK_BOX(head), t);
    GtkWidget *x = iconButton("window-close-symbolic", "Dismiss", {"flat", "circular"});
    gtk_widget_set_name(x, "radio-bar-dismiss");
    onClick(x, [b, id] {
        b->dismissedFor = id;
        gtk_popover_popdown(GTK_POPOVER(b->pop));
    });
    gtk_box_append(GTK_BOX(head), x);
    gtk_box_append(GTK_BOX(b->box), head);
    gtk_box_append(GTK_BOX(b->box), recCard(it, b->anchor, false));
    // after a few bars, Roon asks whether to keep them
    if (jint(pops, "count", 0) >= 3 && !jbool(pops, "hideDisablePopup")) {
        GtkWidget *q = label("Disable Roon Radio notifications? You can turn them back on in Settings > Setup.", {"caption"});
        gtk_label_set_wrap(GTK_LABEL(q), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(q), 36);
        gtk_box_append(GTK_BOX(b->box), q);
        GtkWidget *row = hbox(sp::s);
        GtkWidget *off = gtk_button_new_with_label("Disable Roon Radio notifications");
        GtkWidget *keep = gtk_button_new_with_label("Keep notifications enabled");
        addClasses(off, {"flat", "caption"});
        addClasses(keep, {"flat", "caption"});
        gtk_widget_set_name(off, "radio-popups-disable");
        gtk_widget_set_name(keep, "radio-popups-keep");
        onClick(off, [] {
            J v(S().propObj("radioPopups"));
            v.set("hideRadioPopup", true);
            S().setSetting("radioPopups", Jv(v));
        });
        onClick(keep, [] {
            J v(S().propObj("radioPopups"));
            v.set("hideDisablePopup", true);
            S().setSetting("radioPopups", Jv(v));
        });
        gtk_box_append(GTK_BOX(row), off);
        gtk_box_append(GTK_BOX(row), keep);
        gtk_box_append(GTK_BOX(b->box), row);
    }
    if (!gtk_widget_get_visible(b->pop)) {
        if (!b->counted) {
            b->counted = true;
            J v(pops);
            v.set("count", int(jint(pops, "count", 0) + 1));
            S().setSetting("radioPopups", Jv(v));
        }
        gtk_popover_popup(GTK_POPOVER(b->pop));
    }
}
} // namespace

void installRadioAlerts(GtkWidget *mini)
{
    auto *b = new Bar;
    b->anchor = mini;
    b->pop = gtk_popover_new();
    gtk_popover_set_autohide(GTK_POPOVER(b->pop), FALSE);
    gtk_popover_set_position(GTK_POPOVER(b->pop), GTK_POS_TOP);
    gtk_widget_set_name(b->pop, "radio-coming-up");
    b->box = vbox(sp::s);
    setMargins(b->box, sp::s);
    gtk_widget_set_size_request(b->box, 340, -1);
    gtk_popover_set_child(GTK_POPOVER(b->pop), b->box);
    gtk_widget_set_parent(b->pop, mini);
    g_object_set_data_full(G_OBJECT(mini), "radio-bar", b, +[](gpointer p) { delete static_cast<Bar *>(p); });
    S().watchMany(mini, {"radioInfo", "queueInfo", "radioRecommendation", "radioPopups", "currentZone"}, [b] {
        JsonObject *rr = S().propObj("radioRecommendation");
        if (jstr(jobj(rr, "item"), "id") != b->dismissedFor && !b->dismissedFor.empty() && jobj(rr, "item"))
            b->counted = false;
        barUpdate(b);
    });
    S().onEvent(mini, "tick", [b](JsonObject *) { barUpdate(b); });
    // the play toast: Roon's text with "Undo" while the zone can undo
    S().watch(mini, "playFeedback", [b] {
        JsonObject *pf = S().propObj("playFeedback");
        const gint64 seq = jint(pf, "seq", -1);
        if (seq == b->lastSeq || jstr(pf, "text").empty())
            return;
        const bool first = b->lastSeq < 0;
        b->lastSeq = seq;
        if (first)
            return;   // the value already there at startup is old news
        AdwToast *t = adw_toast_new(jstr(pf, "text").c_str());
        const std::string zone = jstr(pf, "zone");
        if (jbool(pf, "undo")) {
            adw_toast_set_button_label(t, "Undo");
            auto *z = new std::string(zone);
            g_signal_connect_data(t, "button-clicked", cb(+[](AdwToast *, gpointer p) {
                S().call("undo", J{{"zone", *static_cast<std::string *>(p)}});
            }), z, +[](gpointer p, GClosure *) { delete static_cast<std::string *>(p); }, GConnectFlags(0));
        }
        if (app().toasts)
            adw_toast_overlay_add_toast(app().toasts, t);
    });
}

// ============================================================================================
// track windows
// ============================================================================================
namespace {
AdwDialog *windowDialog(const std::string &title, GtkWidget **bodyOut, int height = 640)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, title.c_str());
    adw_dialog_set_content_width(d, 520);
    adw_dialog_set_content_height(d, height);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *clamp = adw_clamp_new();
    GtkWidget *body = vbox(sp::m);
    setMargins(body, sp::m, sp::l, sp::xl, sp::l);
    adw_clamp_set_child(ADW_CLAMP(clamp), body);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), clamp);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(d, tv);
    *bodyOut = body;
    return d;
}

std::string albumLink(JsonObject *s)
{
    const std::string key = jstr(s, "albumKey"), title = jstr(s, "albumTitle");
    if (title.empty())
        return {};
    return "on " + (key.empty() ? esc(title) : "<a href=\"" + esc(href("album", key)) + "\">" + esc(title) + "</a>");
}

void lyricsWindow(JsonObject *s)
{
    GtkWidget *body;
    AdwDialog *d = windowDialog("Lyrics", &body);
    gtk_box_append(GTK_BOX(body), label("Lyrics for", {"dim-label", "caption-heading"}, 0.5f));
    gtk_box_append(GTK_BOX(body), label(jstr(s, "title"), {"title-3"}, 0.5f));
    if (std::string al = albumLink(s); !al.empty())
        gtk_box_append(GTK_BOX(body), linkLabel(al, {}, 0.5f));
    GtkWidget *size = gtk_drop_down_new_from_strings((const char *[]){"Normal text size", "Large text size", "Extra-large text size", nullptr});
    gtk_widget_set_halign(size, GTK_ALIGN_CENTER);
    gtk_widget_set_name(size, "lyrics-size");
    gtk_box_append(GTK_BOX(body), size);
    const std::string text = jstr(s, "text");
    GtkWidget *l = label(text.empty() ? "No lyrics found for this track" : text, {text.empty() ? "dim-label" : "body"}, 0.5f);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
    gtk_label_set_selectable(GTK_LABEL(l), TRUE);
    gtk_widget_set_name(l, "lyrics-text");
    gtk_box_append(GTK_BOX(body), l);
    on(size, "notify::selected", [size, l] {
        const guint i = gtk_drop_down_get_selected(GTK_DROP_DOWN(size));
        for (const char *c : {"body", "title-4", "title-2"})
            gtk_widget_remove_css_class(l, c);
        gtk_widget_add_css_class(l, i == 0 ? "body" : i == 1 ? "title-4" : "title-2");
    });
    std::string byline = jstr(s, "byline");
    if (byline.empty() && !jstr(s, "author").empty())
        byline = " - " + jstr(s, "author") + (jstr(s, "publisher").empty() ? "" : " (" + jstr(s, "publisher") + ")");
    if (!byline.empty())
        gtk_box_append(GTK_BOX(body), label(byline, {"dim-label"}, 0.5f));
    if (!text.empty()) {
        const std::string url = jstr(s, "licenseUrl").empty() ? "http://www.lyricfind.com" : jstr(s, "licenseUrl");
        gtk_box_append(GTK_BOX(body), label(jstr(s, "licensedBy").empty() ? "Lyrics Licensed & Provided by LyricFind" : jstr(s, "licensedBy"), {"dim-label", "caption"}, 0.5f));
        gtk_box_append(GTK_BOX(body), linkLabel("<a href=\"" + esc(url) + "\">" + esc(url) + "</a>", {"caption"}, 0.5f));
    }
    // closes when the zone changes
    const std::string zone = S().propStr("currentZoneId");
    S().watch(body, "currentZoneId", [d, zone] {
        if (S().propStr("currentZoneId") != zone)
            adw_dialog_close(d);
    }, false);
    on(d, "closed", [] { S().call("clearTrackSheet"); });
    app().present(d);
}

void creditsWindow(JsonObject *s)
{
    GtkWidget *body;
    AdwDialog *d = windowDialog("Track credits", &body);
    on(d, "closed", [] { S().call("clearTrackSheet"); });
    gtk_box_append(GTK_BOX(body), label("Track credits for", {"dim-label", "caption-heading"}));
    gtk_box_append(GTK_BOX(body), label(jstr(s, "title"), {"title-3"}));
    if (std::string al = albumLink(s); !al.empty())
        gtk_box_append(GTK_BOX(body), linkLabel(al));
    if (GtkWidget *by = creditLine(jarr(s, "mainPerformers"), "by"))
        gtk_box_append(GTK_BOX(body), by);
    GtkWidget *sortRow = hbox(sp::s);
    gtk_box_append(GTK_BOX(sortRow), label("Sort by", {"dim-label"}));
    GtkWidget *sort = gtk_drop_down_new_from_strings((const char *[]){"Name", "Role", nullptr});
    gtk_widget_set_name(sort, "credits-sort");
    gtk_box_append(GTK_BOX(sortRow), sort);
    gtk_box_append(GTK_BOX(body), sortRow);
    GtkWidget *lists = vbox(sp::m);
    gtk_box_append(GTK_BOX(body), lists);
    J held(s);
    auto build = [lists, sort, held] {
        clearChildren(lists);
        JsonObject *s = held.obj();
        const bool byRole = gtk_drop_down_get_selected(GTK_DROP_DOWN(sort)) == 1;
        JsonArray *credits = jarr(s, "credits");
        std::vector<std::string> order;
        std::map<std::string, std::vector<JsonObject *>> groups;
        for (guint i = 0; i < jlen(credits); ++i) {
            JsonObject *c = jat(credits, i);
            const std::string g = byRole ? "Credits" : (jstr(c, "section").empty() ? "Composers and performers" : jstr(c, "section"));
            if (!groups.count(g))
                order.push_back(g);
            groups[g].push_back(c);
        }
        for (const std::string &g : order) {
            auto &v = groups[g];
            std::stable_sort(v.begin(), v.end(), [byRole](JsonObject *a, JsonObject *b) {
                return byRole ? jstr(a, "role") < jstr(b, "role") : jstr(a, "name") < jstr(b, "name");
            });
            GtkWidget *grp = adw_preferences_group_new();
            adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(grp), esc(g).c_str());
            for (JsonObject *c : v) {
                GtkWidget *row = adw_action_row_new();
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(c, "name").c_str());
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(c, "role").c_str());
                const std::string key = jstr(c, "key"), oid = jstr(c, "oid"), name = jstr(c, "name");
                if (jstr(c, "role") == "Label") {
                    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
                    on(row, "activated", [name] { openLabelBrowser(name); });
                } else if (!key.empty() || !oid.empty()) {
                    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
                    on(row, "activated", [key, oid] {
                        app().closeNowPlaying();
                        key.empty() ? app().openArtistByOid(oid) : app().openArtist(key);
                    });
                }
                adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), row);
            }
            gtk_box_append(GTK_BOX(lists), grp);
        }
        JsonArray *rel = jarr(s, "releaseInformation");
        if (jlen(rel)) {
            GtkWidget *grp = adw_preferences_group_new();
            adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(grp), "Release information");
            for (guint i = 0; i < jlen(rel); ++i) {
                JsonObject *r = jat(rel, i);
                GtkWidget *row = adw_action_row_new();
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "name").c_str());
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(r, "role").c_str());
                if (!jstr(r, "label").empty() || jstr(r, "role") == "Label") {
                    // DT-28: a Label row opens the album browser with the label Focus
                    const std::string name = jstr(r, "label").empty() ? jstr(r, "name") : jstr(r, "label");
                    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
                    gtk_widget_set_name(row, "credits-label-row");
                    on(row, "activated", [name] { openLabelBrowser(name); });
                }
                adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), row);
            }
            gtk_box_append(GTK_BOX(lists), grp);
        }
    };
    on(sort, "notify::selected", build);
    build();
    app().present(d);
}

std::string numText(double v, const char *unit)
{
    char b[48];
    g_snprintf(b, sizeof b, "%g%s", std::round(v * 100) / 100, unit);
    return b;
}

void fileInfoWindow(JsonObject *s)
{
    JsonObject *f = jobj(s, "file");
    GtkWidget *body;
    AdwDialog *d = windowDialog("File info", &body);
    on(d, "closed", [] { S().call("clearTrackSheet"); });
    gtk_box_append(GTK_BOX(body), label(jstr(s, "title"), {"title-3"}));
    GtkWidget *g = adw_preferences_group_new();
    gtk_box_append(GTK_BOX(body), g);
    auto row = [g](const char *title, const std::string &value) {
        if (value.empty())
            return (GtkWidget *)nullptr;
        GtkWidget *r = adw_action_row_new();
        gtk_widget_add_css_class(r, "property");
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(r), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), title);
        adw_action_row_set_subtitle(ADW_ACTION_ROW(r), esc(value).c_str());
        adw_action_row_set_subtitle_selectable(ADW_ACTION_ROW(r), TRUE);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), r);
        return r;
    };
    if (!f) {
        row("File info", "No info");
        app().present(d);
        return;
    }
    row("Source", jstr(f, "source"));
    if (!jbool(f, "inLibrary", true))
        row("Library", "Track not in your library");
    const std::string path = jstr(f, "path");
    if (GtkWidget *p = row(jstr(f, "localPath").empty() ? "Storage location" : "Path to file", path)) {
        GtkWidget *copy = iconButton("edit-copy-symbolic", "Copy file path to clipboard", {"flat", "circular"});
        gtk_widget_set_valign(copy, GTK_ALIGN_CENTER);
        gtk_widget_set_name(copy, "fileinfo-copy");
        onClick(copy, [copy, path] {
            gdk_clipboard_set_text(gtk_widget_get_clipboard(copy), path.c_str());
            app().toast("Copied to clipboard");
        });
        adw_action_row_add_suffix(ADW_ACTION_ROW(p), copy);
        const std::string dir = jstr(f, "directory");
        if (!dir.empty() && !jstr(f, "localPath").empty()) {
            GtkWidget *open = iconButton("folder-open-symbolic", "Open file location", {"flat", "circular"});
            gtk_widget_set_valign(open, GTK_ALIGN_CENTER);
            gtk_widget_set_name(open, "fileinfo-open");
            onClick(open, [dir] { app().openUri("file://" + dir); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(p), open);
        }
    }
    row("Format", jstr(f, "formatText").empty() ? jstr(f, "format") : jstr(f, "formatText"));
    if (jnum(f, "sampleRate") > 0)
        row("Sample rate", numText(jnum(f, "sampleRate") / 1000.0, " kHz"));
    if (jint(f, "bitsPerSample", 0) > 0)
        row("Bits per sample", std::to_string(jint(f, "bitsPerSample", 0)));
    if (jint(f, "channels", 0) > 0)
        row("Channels", std::to_string(jint(f, "channels", 0)));
    if (jint(f, "bitrate", 0) > 0)
        row("Bitrate", std::to_string(jint(f, "bitrate", 0)) + " kbps");
    row("Created", jstr(f, "created"));
    row("Modified", jstr(f, "modified"));
    row("Added", jstr(f, "added"));
    row("File comment", jstr(f, "comment"));
    if (jbool(f, "corrupt"))
        row("Corrupt", "Yes");
    if (JsonObject *vl = jobj(f, "volumeLeveling")) {
        GtkWidget *vg = adw_preferences_group_new();
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(vg), esc(jstr(vl, "label").empty() ? "Volume leveling" : jstr(vl, "label")).c_str());
        gtk_box_append(GTK_BOX(body), vg);
        for (auto [t, k] : {std::pair<const char *, const char *>{"Track gain", "trackGainDb"}, {"Album gain", "albumGainDb"}, {"Track peak", "trackPeakDb"}, {"Album peak", "albumPeakDb"}})
            if (jmember(vl, k)) {
                GtkWidget *r = adw_action_row_new();
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), t);
                adw_action_row_set_subtitle(ADW_ACTION_ROW(r), numText(jnum(vl, k), " dB").c_str());
                adw_preferences_group_add(ADW_PREFERENCES_GROUP(vg), r);
            }
        if (jmember(f, "loudnessRange")) {
            GtkWidget *r = adw_action_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), "Dynamic range (R128)");
            adw_action_row_set_subtitle(ADW_ACTION_ROW(r), numText(jnum(f, "loudnessRange"), " LU").c_str());
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(vg), r);
        }
    }
    JsonArray *tags = jarr(f, "fileTags");
    if (jlen(tags)) {
        GtkWidget *b = gtk_button_new_with_label("File tags");
        addClasses(b, {"pill"});
        gtk_widget_set_halign(b, GTK_ALIGN_START);
        gtk_widget_set_name(b, "fileinfo-tags");
        J held(f);
        onClick(b, [held] {
            GtkWidget *tb;
            AdwDialog *td = windowDialog("File tags", &tb, 560);
            GtkWidget *tg = adw_preferences_group_new();
            JsonArray *tags = jarr(held.obj(), "fileTags");
            for (guint i = 0; i < jlen(tags); ++i) {
                GtkWidget *r = adw_action_row_new();
                gtk_widget_add_css_class(r, "property");
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(r), FALSE);
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), jstr(jat(tags, i), "key").c_str());
                adw_action_row_set_subtitle(ADW_ACTION_ROW(r), esc(jstr(jat(tags, i), "value")).c_str());
                adw_action_row_set_subtitle_selectable(ADW_ACTION_ROW(r), TRUE);
                adw_preferences_group_add(ADW_PREFERENCES_GROUP(tg), r);
            }
            gtk_box_append(GTK_BOX(tb), tg);
            app().present(td);
        });
        gtk_box_append(GTK_BOX(body), b);
    }
    const std::string svc = jstr(f, "viewOnServiceUrl");
    if (!svc.empty()) {
        GtkWidget *b = gtk_button_new_with_label(("View on " + jstr(f, "source")).c_str());
        addClasses(b, {"pill"});
        gtk_widget_set_halign(b, GTK_ALIGN_START);
        onClick(b, [svc] { app().openUri(svc); });
        gtk_box_append(GTK_BOX(body), b);
    }
    app().present(d);
}
} // namespace

namespace {
const bool kShotHooks = [] {
    pageShotHooks()["dj"] = [] {
        openBeTheDj();
        return (GtkWidget *)nullptr;
    };
    return true;
}();
} // namespace

bool showTrackWindow(JsonObject *s)
{
    const std::string kind = jstr(s, "kind");
    if (kind == "lyrics")
        lyricsWindow(s);
    else if (kind == "credits")
        creditsWindow(s);
    else if (kind == "info" && jobj(s, "file") && jlen(jarr(s, "items")) <= 1)
        fileInfoWindow(s);
    else
        return false;
    return true;
}

} // namespace loom::gtk
