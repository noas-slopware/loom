// Roon's zone picker rows, Zone grouping ("Currently in zone", "Add to zone", "Why?", Zone info), Transfer zone, the
// sleep timer and Zone settings (name, crossfade, leveling, the zone's audio devices). popups.broo.
#include "zones.h"
#include "spacing.h"

#include "app.h"
#include "player.h"
#include "pages/pages.h"
#include "pages/settings.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

JsonObject *zoneById(const std::string &id)
{
    JsonArray *zones = S().propArr("zones");
    for (guint i = 0; i < jlen(zones); ++i)
        if (jstr(jat(zones, i), "id") == id)
            return jat(zones, i);
    return nullptr;
}

std::string endpointName(JsonObject *o)
{
    const std::string n = jhas(o, "endpointName") ? jstr(o, "endpointName") : jstr(o, "name");
    return n.empty() ? "Unnamed" : n;
}

// Roon's $zone_plus_count_name: the first endpoint's name, "+ N" for the rest.
std::string zonePlusCountName(JsonObject *z)
{
    JsonArray *outs = jarr(z, "outputs");
    if (!jlen(outs))
        return jstr(z, "name");
    std::string n = endpointName(jat(outs, 0));
    if (jlen(outs) > 1)
        n += " + " + std::to_string(jlen(outs) - 1);
    return n;
}

// Title and subtitle of a zone's now playing (Roon: track title, or the channel's name; "Nothing playing").
std::pair<std::string, std::string> zoneNowPlaying(JsonObject *z)
{
    if (jstr(z, "mode") == "Channel") {
        JsonObject *ch = jobj(z, "channel");
        return {jstr(ch, "name"), jstr(ch, "mainPerformer").empty() ? jstr(ch, "title") : jstr(ch, "title") + " by " + jstr(ch, "mainPerformer")};
    }
    JsonObject *np = jobj(z, "nowPlaying");
    if (!np || jstr(np, "title").empty())
        return {"Nothing playing", ""};
    return {jstr(np, "title"), jstr(np, "artist")};
}

// An entry that renames an endpoint on Enter (placeholder "Unnamed").
GtkWidget *endpointNameEntry(JsonObject *o)
{
    GtkWidget *e = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(e), "Unnamed");
    gtk_editable_set_text(GTK_EDITABLE(e), jstr(o, "endpointName").c_str());
    gtk_widget_set_name(e, ("endpoint-name-" + jstr(o, "id")).c_str());
    gtk_widget_set_hexpand(e, TRUE);
    const std::string id = jstr(o, "id");
    on(e, "activate", [e, id] { S().call("outputRename", J{{"output", id}, {"name", std::string(gtk_editable_get_text(GTK_EDITABLE(e)))}}); });
    return e;
}

// One endpoint of a zone row: its name (or the rename field when it has none), the private badge, the unavailable
// marker, and the device line under it (ZN-02 to ZN-06).
GtkWidget *endpointLines(JsonObject *o, bool editable, bool renameWhenEmpty = false)
{
    GtkWidget *box = vbox(0);
    GtkWidget *line = hbox(sp::xs);
    if (editable || (renameWhenEmpty && jstr(o, "endpointName").empty()))
        gtk_box_append(GTK_BOX(line), endpointNameEntry(o));
    else {
        GtkWidget *n = label(endpointName(o), {"caption"});
        gtk_label_set_ellipsize(GTK_LABEL(n), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(line), n);
    }
    if (jbool(o, "isPrivate")) {
        GtkWidget *p = gtk_image_new_from_icon_name("changes-prevent-symbolic");
        gtk_widget_set_tooltip_text(p, "Private audio output");
        gtk_widget_add_css_class(p, "dim-label");
        gtk_box_append(GTK_BOX(line), p);
    }
    if (!jbool(o, "available", true)) {
        GtkWidget *u = gtk_image_new_from_icon_name("dialog-error-symbolic");
        gtk_widget_set_tooltip_text(u, "Zone is not available");
        gtk_widget_add_css_class(u, "error");
        gtk_box_append(GTK_BOX(line), u);
    }
    gtk_box_append(GTK_BOX(box), line);
    if (!jstr(o, "device").empty()) {
        GtkWidget *d = label(jstr(o, "device"), {"dim-label", "caption"});
        gtk_label_set_ellipsize(GTK_LABEL(d), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(box), d);
    }
    return box;
}

GtkWidget *playPauseFor(JsonObject *z)
{
    const bool playing = jstr(z, "state") == "playing";
    GtkWidget *pp = iconButton(playing ? "media-playback-pause-symbolic" : "media-playback-start-symbolic", playing ? "Pause" : "Play", {"flat", "circular"});
    gtk_widget_set_valign(pp, GTK_ALIGN_CENTER);
    gtk_widget_set_sensitive(pp, jobj(z, "nowPlaying") != nullptr || jstr(z, "mode") == "Channel");
    const std::string id = jstr(z, "id");
    onClick(pp, [id] { S().call("playpause", J{{"zone", id}}); });
    return pp;
}

AdwDialog *pageDialog(const char *title, int width, GtkWidget **pageOut, GtkWidget **headerOut = nullptr)
{
    AdwDialog *dlg = adw_dialog_new();
    adw_dialog_set_title(dlg, title);
    adw_dialog_set_content_width(dlg, width);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    GtkWidget *page = adw_preferences_page_new();
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(dlg, tv);
    *pageOut = page;
    if (headerOut)
        *headerOut = hb;
    return dlg;
}

GtkWidget *prefGroup(GtkWidget *page, const char *title, const char *description = nullptr)
{
    GtkWidget *g = adw_preferences_group_new();
    if (title)
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), title);
    if (description)
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), description);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    return g;
}

// Rows a preferences group rebuilds (the group keeps them in "rows").
std::vector<GtkWidget *> &groupRows(GtkWidget *g)
{
    auto *rows = static_cast<std::vector<GtkWidget *> *>(g_object_get_data(G_OBJECT(g), "rows"));
    if (!rows) {
        rows = new std::vector<GtkWidget *>;
        g_object_set_data_full(G_OBJECT(g), "rows", rows, +[](gpointer p) { delete static_cast<std::vector<GtkWidget *> *>(p); });
    }
    return *rows;
}
// The boxed list a group keeps for custom rows (rows run their setRowActivate function).
GtkWidget *groupList(GtkWidget *g)
{
    auto *lb = static_cast<GtkWidget *>(g_object_get_data(G_OBJECT(g), "list"));
    if (!lb) {
        lb = boxedList();
        g_object_set_data(G_OBJECT(g), "list", lb);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), lb);
    }
    return lb;
}
void clearGroup(GtkWidget *g)
{
    for (GtkWidget *r : groupRows(g))
        adw_preferences_group_remove(ADW_PREFERENCES_GROUP(g), r);
    groupRows(g).clear();
    if (auto *lb = static_cast<GtkWidget *>(g_object_get_data(G_OBJECT(g), "list")))
        clearChildren(lb);
}
void groupAdd(GtkWidget *g, GtkWidget *row)
{
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    groupRows(g).push_back(row);
}

// A row whose child is any box (zone rows with several endpoint lines).
GtkWidget *boxRow(GtkWidget *child, bool activatable)
{
    GtkWidget *row = gtk_list_box_row_new();
    setMargins(child, sp::s, sp::m, sp::s, sp::m);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), child);
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), activatable);
    return row;
}

} // namespace

const char *zoneIconName(const std::string &k)
{
    if (k == "headphones" || k == "earbuds")
        return "audio-headphones-symbolic";
    if (k == "laptop" || k == "desk" || k == "desk2" || k == "desk3")
        return "computer-symbolic";
    if (k == "phone")
        return "phone-symbolic";
    if (k == "tablet")
        return "tablet-symbolic";
    if (k == "tv" || k == "theater" || k == "theater2" || k == "hometheater")
        return "tv-symbolic";
    if (k == "car")
        return "audio-card-symbolic";
    return "audio-speakers-symbolic";
}

// ============================================================================================
// popup_zone_picker
// ============================================================================================
void fillZonePicker(GtkWidget *box, GtkWidget *pop)
{
    clearChildren(box);
    const std::string cur = S().propStr("currentZoneId");
    JsonArray *zones = S().propArr("zonesStable");
    if (!jlen(zones))
        zones = S().propArr("zones");
    if (!jlen(zones)) {
        // ZN-12: no zones at all
        GtkWidget *msg = markupLabel("You don't have any zones! Go to <a href=\"loom://settings-audio\">Audio Setup</a> and configure your Audio devices.", {}, 0.0f);
        gtk_label_set_wrap(GTK_LABEL(msg), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(msg), 32);
        gtk_widget_set_name(msg, "zones-none");
        setMargins(msg, sp::m);
        g_signal_connect(msg, "activate-link", cb(+[](GtkLabel *, const char *, gpointer p) -> gboolean {
            gtk_popover_popdown(GTK_POPOVER(p));
            openSettings("audio");
            return TRUE;
        }), pop);
        gtk_box_append(GTK_BOX(box), msg);
        return;
    }
    GtkWidget *list = boxedList();
    for (guint i = 0; i < jlen(zones); ++i) {
        JsonObject *zo = jat(zones, i);
        // the stable list may lag: take the live zone when there is one
        if (JsonObject *live = zoneById(jstr(zo, "id")))
            zo = live;
        const std::string id = jstr(zo, "id");
        const bool isCur = id == cur;
        GtkWidget *h = hbox(sp::m);
        GtkWidget *icon = gtk_image_new_from_icon_name(zoneIconName(jstr(zo, "iconKey")));
        gtk_image_set_pixel_size(GTK_IMAGE(icon), 24);
        gtk_widget_set_valign(icon, GTK_ALIGN_START);
        gtk_widget_set_margin_top(icon, sp::xs);
        gtk_box_append(GTK_BOX(h), icon);
        GtkWidget *texts = vbox(sp::xs);
        gtk_widget_set_hexpand(texts, TRUE);
        GtkWidget *name = label(jstr(zo, "name"), isCur ? std::initializer_list<const char *>{"heading"} : std::initializer_list<const char *>{"body"});
        gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(texts), name);
        auto [t, sub] = zoneNowPlaying(zo);
        if (t != "Nothing playing") {
            GtkWidget *np = label(sub.empty() ? t : t + " · " + sub, {"dim-label", "caption"});
            gtk_label_set_ellipsize(GTK_LABEL(np), PANGO_ELLIPSIZE_END);
            gtk_box_append(GTK_BOX(texts), np);
        }
        JsonArray *outs = jarr(zo, "outputs");
        for (guint k = 0; k < jlen(outs); ++k)
            gtk_box_append(GTK_BOX(texts), endpointLines(jat(outs, k), false, true));
        gtk_box_append(GTK_BOX(h), texts);
        gtk_box_append(GTK_BOX(h), playPauseFor(zo));
        if (isCur) {
            GtkWidget *check = gtk_image_new_from_icon_name("object-select-symbolic");
            gtk_widget_add_css_class(check, "accent");
            gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
            gtk_box_append(GTK_BOX(h), check);
        }
        GtkWidget *row = boxRow(h, true);
        gtk_widget_set_name(row, ("zone-row-" + id).c_str());
        setRowActivate(row, [pop, id] {
            S().setProp("currentZoneId", Jv(id));
            gtk_popover_popdown(GTK_POPOVER(pop));
        });
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 520);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), list);
    gtk_box_append(GTK_BOX(box), sw);

    // RAAT on this machine (Loom's own endpoint)
    JsonObject *raat = S().propObj("raatEndpoint");
    if (jbool(raat, "compiled")) {
        GtkWidget *rl = gtk_list_box_new();
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(rl), GTK_SELECTION_NONE);
        gtk_widget_add_css_class(rl, "boxed-list");
        GtkWidget *row = adw_switch_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "This device (RAAT)");
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jbool(raat, "running") ? ("Active · " + (jstr(raat, "backend").empty() ? std::string("pipewire") : jstr(raat, "backend"))).c_str() : "Off");
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("audio-headphones-symbolic"));
        adw_switch_row_set_active(ADW_SWITCH_ROW(row), jbool(raat, "enabled"));
        on(row, "notify::active", [row] { S().call("setRaatEndpoint", J{{"enabled", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(row)))}}); });
        gtk_list_box_append(GTK_LIST_BOX(rl), row);
        gtk_box_append(GTK_BOX(box), rl);
    }

    GtkWidget *btns = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(btns), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(btns), sp::s);
    adw_wrap_box_set_justify_last_line(ADW_WRAP_BOX(btns), ADW_JUSTIFY_NONE);
    gtk_widget_set_halign(btns, GTK_ALIGN_END);
    gtk_widget_set_margin_top(btns, sp::s);
    bool anyPlaying = false;
    for (guint i = 0; i < jlen(zones); ++i)
        anyPlaying = anyPlaying || jstr(jat(zones, i), "state") == "playing";
    auto footer = [&](const char *icon, const char *text, const char *name) {
        GtkWidget *b = gtk_button_new();
        GtkWidget *c = adw_button_content_new();
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), icon);
        adw_button_content_set_label(ADW_BUTTON_CONTENT(c), text);
        gtk_button_set_child(GTK_BUTTON(b), c);
        gtk_widget_set_name(b, name);
        adw_wrap_box_append(ADW_WRAP_BOX(btns), b);
        return b;
    };
    GtkWidget *pa = footer("media-playback-pause-symbolic", "Pause all", "zones-pause-all");
    gtk_widget_set_sensitive(pa, anyPlaying);
    onClick(pa, [pop] {
        S().call("pauseAllZones");
        gtk_popover_popdown(GTK_POPOVER(pop));
    });
    // ZN-11: "Group" when the zone's first endpoint has something to link with
    JsonObject *cz = S().currentZone();
    if (cz && jbool(cz, "canGroup", jlen(jarr(jat(jarr(cz, "outputs"), 0), "linkCandidates")) > 0)) {
        GtkWidget *gr = footer("insert-link-symbolic", "Group", "zones-group");
        onClick(gr, [pop] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            openGroupZones();
        });
    }
    gtk_box_append(GTK_BOX(box), btns);
}

// ============================================================================================
// dialog_group_zones, win_group_endpoint_unavailable, win_endpoint_description
// ============================================================================================
namespace {
struct GroupState {
    std::string zoneId;
    std::set<std::string> ticked;      // output ids of the zone's own endpoints (but the first) and the candidates
    bool saving = false;
    gint64 opSeq = -1;
};
} // namespace

void openGroupZones()
{
    JsonObject *z0 = S().currentZone();
    if (!z0)
        return;
    auto st = std::make_shared<GroupState>();
    st->zoneId = jstr(z0, "id");
    JsonArray *outs0 = jarr(z0, "outputs");
    for (guint i = 1; i < jlen(outs0); ++i)
        st->ticked.insert(jstr(jat(outs0, i), "id"));
    st->opSeq = jint(S().propObj("zoneOp"), "seq", -1);

    GtkWidget *page, *hb;
    AdwDialog *dlg = pageDialog("Zone grouping", 440, &page, &hb);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    gtk_widget_set_name(cancel, "group-cancel");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), cancel);
    GtkWidget *save = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(save, "suggested-action");
    gtk_widget_set_name(save, "group-save");
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), save);
    GtkWidget *ungroup = gtk_button_new_with_label("Ungroup");
    gtk_widget_set_name(ungroup, "group-ungroup");
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), ungroup);
    onClick(cancel, [dlg] { adw_dialog_close(dlg); });

    GtkWidget *status = adw_preferences_group_new();
    GtkWidget *spin = hbox(sp::s);
    gtk_box_append(GTK_BOX(spin), adw_spinner_new());
    GtkWidget *spinText = label("Linking...", {"dim-label"});
    gtk_box_append(GTK_BOX(spin), spinText);
    gtk_widget_set_halign(spin, GTK_ALIGN_CENTER);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(status), spin);
    gtk_widget_set_visible(status, FALSE);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(status));
    GtkWidget *gCur = prefGroup(page, "Currently in zone");
    GtkWidget *gAdd = prefGroup(page, "Add to zone");
    GtkWidget *gNo = prefGroup(page, nullptr);

    auto build = std::make_shared<std::function<void()>>();
    *build = [st, gCur, gAdd, gNo, ungroup, build] {
        JsonObject *z = zoneById(st->zoneId);
        clearGroup(gCur);
        clearGroup(gAdd);
        clearGroup(gNo);
        if (!z)
            return;
        JsonArray *outs = jarr(z, "outputs");
        gtk_widget_set_visible(ungroup, jlen(outs) > 1);
        auto tickRow = [&](GtkWidget *g, GtkWidget *content, const std::vector<std::string> &ids, const std::string &name) {
            GtkWidget *h = hbox(sp::m);
            GtkWidget *check = gtk_check_button_new();
            const bool on = !ids.empty() && std::all_of(ids.begin(), ids.end(), [&](const std::string &o) { return st->ticked.count(o) > 0; });
            gtk_check_button_set_active(GTK_CHECK_BUTTON(check), on);
            gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
            gtk_widget_set_can_target(check, FALSE);
            gtk_box_append(GTK_BOX(h), check);
            gtk_widget_set_hexpand(content, TRUE);
            gtk_box_append(GTK_BOX(h), content);
            GtkWidget *row = boxRow(h, true);
            gtk_widget_set_name(row, name.c_str());
            setRowActivate(row, [st, ids, on, build] {
                for (const auto &o : ids)
                    on ? (void)st->ticked.erase(o) : (void)st->ticked.insert(o);
                // rebuild after this row's handler has returned (the rebuild destroys the row)
                g_idle_add_once(+[](gpointer p) {
                    auto *b = static_cast<std::shared_ptr<std::function<void()>> *>(p);
                    (**b)();
                    delete b;
                }, new std::shared_ptr<std::function<void()>>(build));
            });
            gtk_list_box_append(GTK_LIST_BOX(groupList(g)), row);
        };
        // the zone's own endpoints; the first one stays (Roon's $skip)
        for (guint i = 1; i < jlen(outs); ++i) {
            JsonObject *o = jat(outs, i);
            tickRow(gCur, endpointLines(o, true), {jstr(o, "id")}, "group-current-" + jstr(o, "id"));
        }
        gtk_widget_set_visible(gCur, jlen(outs) > 1);
        // link candidates of the first endpoint, by zone
        std::vector<std::string> candZones;
        std::map<std::string, std::vector<std::string>> candOutputs;
        JsonArray *cands = jarr(jat(outs, 0), "linkCandidates");
        std::set<std::string> own;
        for (guint i = 0; i < jlen(outs); ++i)
            own.insert(jstr(jat(outs, i), "id"));
        for (guint i = 0; i < jlen(cands); ++i) {
            const std::string zid = jstr(jat(cands, i), "zone"), oid = jstr(jat(cands, i), "output");
            if (zid == st->zoneId || own.count(oid))
                continue;
            if (!candOutputs.count(zid))
                candZones.push_back(zid);
            candOutputs[zid].push_back(oid);
        }
        for (const std::string &zid : candZones) {
            JsonObject *cz = zoneById(zid);
            if (!cz)
                continue;
            GtkWidget *content = hbox(sp::s);
            GtkWidget *texts = vbox(sp::xs);
            gtk_widget_set_hexpand(texts, TRUE);
            auto [t, sub] = zoneNowPlaying(cz);
            GtkWidget *tl = label(t, {t == "Nothing playing" ? "dim-label" : "body"});
            gtk_label_set_ellipsize(GTK_LABEL(tl), PANGO_ELLIPSIZE_END);
            gtk_box_append(GTK_BOX(texts), tl);
            if (!sub.empty()) {
                GtkWidget *sl = label(sub, {"dim-label", "caption"});
                gtk_label_set_ellipsize(GTK_LABEL(sl), PANGO_ELLIPSIZE_END);
                gtk_box_append(GTK_BOX(texts), sl);
            }
            JsonArray *co = jarr(cz, "outputs");
            for (guint k = 0; k < jlen(co); ++k)
                gtk_box_append(GTK_BOX(texts), endpointLines(jat(co, k), false));
            gtk_box_append(GTK_BOX(content), texts);
            gtk_box_append(GTK_BOX(content), playPauseFor(cz));
            tickRow(gAdd, content, candOutputs[zid], "group-add-" + zid);
        }
        gtk_widget_set_visible(gAdd, !candZones.empty());
        // the rest can't join (ZN-24)
        std::vector<std::string> no;
        JsonArray *zones = S().propArr("zones");
        for (guint i = 0; i < jlen(zones); ++i) {
            const std::string zid = jstr(jat(zones, i), "id");
            if (zid != st->zoneId && !candOutputs.count(zid))
                no.push_back(zid);
        }
        if (!no.empty()) {
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), no.size() == 1 ? "1 zone can't be grouped here." : (std::to_string(no.size()) + " zones can't be grouped here.").c_str());
            GtkWidget *why = gtk_button_new_with_label("Why?");
            addClasses(why, {"flat"});
            gtk_widget_set_valign(why, GTK_ALIGN_CENTER);
            gtk_widget_set_name(why, "group-why");
            onClick(why, [no] { openGroupWhy(no); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), why);
            groupAdd(gNo, row);
        }
        gtk_widget_set_visible(gNo, !no.empty());
    };
    (*build)();
    S().watch(page, "zones", [build] { (*build)(); }, false);
    auto finish = [st, dlg, status, spinText] {
        JsonObject *op = S().propObj("zoneOp");
        if (!st->saving || jint(op, "seq", -1) == st->opSeq || jstr(op, "op") != "link")
            return;
        const std::string state = jstr(op, "state");
        gtk_label_set_text(GTK_LABEL(spinText), jstr(op, "text").empty() ? "Linking..." : jstr(op, "text").c_str());
        if (state == "done")
            adw_dialog_close(dlg);
        else if (state == "failed") {
            st->saving = false;
            gtk_widget_set_visible(status, FALSE);
            app().toast(jstr(op, "error").empty() ? "Couldn't group these zones." : jstr(op, "error"));
        }
    };
    S().watch(page, "zoneOp", finish, false);
    onClick(save, [st, status] {
        JsonObject *z = zoneById(st->zoneId);
        std::vector<std::string> outs;
        if (JsonObject *first = jat(jarr(z, "outputs"), 0))
            outs.push_back(jstr(first, "id"));
        for (const auto &o : st->ticked)
            outs.push_back(o);
        st->saving = true;
        gtk_widget_set_visible(status, TRUE);
        S().call("group", J{{"zone", st->zoneId}, {"outputs", Jv::strings(outs)}});
    });
    onClick(ungroup, [st, status] {
        st->saving = true;
        gtk_widget_set_visible(status, TRUE);
        S().call("ungroup", J{{"zone", st->zoneId}});
    });
    app().present(dlg);
}

void openGroupWhy(const std::vector<std::string> &zoneIds)
{
    GtkWidget *page;
    AdwDialog *dlg = pageDialog("Zone grouping", 420, &page);
    GtkWidget *g = prefGroup(page, nullptr, "The following can't be grouped with the currently selected zone:");
    for (const std::string &zid : zoneIds) {
        JsonObject *z = zoneById(zid);
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(z, "name").empty() ? "Unnamed" : jstr(z, "name").c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name(zoneIconName(jstr(z, "iconKey"))));
        GtkWidget *info = iconButton("help-about-symbolic", "Zone info", {"flat", "circular"});
        gtk_widget_set_valign(info, GTK_ALIGN_CENTER);
        gtk_widget_set_name(info, ("why-info-" + zid).c_str());
        onClick(info, [zid] { openZoneInfo(zid); });
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), info);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    GtkWidget *g2 = prefGroup(page, nullptr);
    GtkWidget *box = vbox(sp::m);
    GtkWidget *t1 = label("It is only possible to group zones with other zones of the same type (e.g., AirPlay with AirPlay)", {});
    gtk_label_set_wrap(GTK_LABEL(t1), TRUE);
    GtkWidget *t2 = label("Zones that use RAAT (like Roon Bridge or Roon Ready devices) can be linked with each other, "
                              "unless they're configured as Private zones.", {});
    gtk_label_set_wrap(GTK_LABEL(t2), TRUE);
    gtk_box_append(GTK_BOX(box), t1);
    gtk_box_append(GTK_BOX(box), t2);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), box);
    app().present(dlg);
}

void openZoneInfo(const std::string &zoneId)
{
    GtkWidget *page;
    AdwDialog *dlg = pageDialog("Zone info", 420, &page);
    GtkWidget *gName = prefGroup(page, nullptr);
    GtkWidget *gEps = prefGroup(page, "Zones");
    auto build = [zoneId, gName, gEps] {
        JsonObject *z = zoneById(zoneId);
        clearGroup(gName);
        clearGroup(gEps);
        JsonArray *outs = jarr(z, "outputs");
        gtk_widget_set_visible(gName, jlen(outs) > 1);
        if (jlen(outs) > 1) {
            GtkWidget *e = adw_entry_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(e), ("Grouped zone name (" + zonePlusCountName(z) + ")").c_str());
            gtk_editable_set_text(GTK_EDITABLE(e), jstr(z, "name") == zonePlusCountName(z) ? "" : jstr(z, "name").c_str());
            adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(e), TRUE);
            gtk_widget_set_name(e, "zoneinfo-grouped-name");
            const std::string zoid = jstr(z, "zoneOid");
            on(e, "apply", [e, zoid] { S().call("renameAudioZone", J{{"zoneOid", zoid}, {"name", std::string(gtk_editable_get_text(GTK_EDITABLE(e)))}}); });
            groupAdd(gName, e);
        }
        for (guint i = 0; i < jlen(outs); ++i) {
            JsonObject *o = jat(outs, i);
            GtkWidget *ex = adw_expander_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(ex), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ex), jstr(o, "typeText").empty() ? "Networked Audio device" : jstr(o, "typeText").c_str());
            std::string sub = jstr(o, "device");
            if (!jstr(o, "deviceInfo").empty())
                sub += (sub.empty() ? "" : " · ") + jstr(o, "deviceInfo");
            adw_expander_row_set_subtitle(ADW_EXPANDER_ROW(ex), esc(sub).c_str());
            adw_expander_row_set_expanded(ADW_EXPANDER_ROW(ex), TRUE);
            if (!jbool(o, "available", true))
                gtk_widget_add_css_class(ex, "dim-label");
            GtkWidget *nameRow = adw_entry_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(nameRow), "Zone name");
            gtk_editable_set_text(GTK_EDITABLE(nameRow), jstr(o, "endpointName").c_str());
            adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(nameRow), TRUE);
            gtk_widget_set_name(nameRow, ("zoneinfo-name-" + jstr(o, "id")).c_str());
            const std::string id = jstr(o, "id");
            on(nameRow, "apply", [nameRow, id] { S().call("outputRename", J{{"output", id}, {"name", std::string(gtk_editable_get_text(GTK_EDITABLE(nameRow)))}}); });
            adw_expander_row_add_row(ADW_EXPANDER_ROW(ex), nameRow);
            groupAdd(gEps, ex);
        }
    };
    build();
    app().present(dlg);
}

// ============================================================================================
// dialog_transfer_zone
// ============================================================================================
void openTransfer()
{
    JsonObject *src = S().currentZone();
    if (!src)
        return;
    const std::string from = jstr(src, "id");
    GtkWidget *page;
    AdwDialog *dlg = pageDialog("Transfer zone", 420, &page);
    GtkWidget *gSrc = prefGroup(page, nullptr);
    {
        GtkWidget *h = hbox(sp::m);
        GtkWidget *icon = gtk_image_new_from_icon_name(zoneIconName(jstr(src, "iconKey")));
        gtk_image_set_pixel_size(GTK_IMAGE(icon), 32);
        gtk_widget_set_valign(icon, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(h), icon);
        GtkWidget *texts = vbox(sp::xs);
        gtk_box_append(GTK_BOX(texts), label(jstr(src, "name"), {"heading"}));
        JsonArray *outs = jarr(src, "outputs");
        for (guint i = 0; i < jlen(outs); ++i)
            gtk_box_append(GTK_BOX(texts), endpointLines(jat(outs, i), false));
        gtk_box_append(GTK_BOX(h), texts);
        setMargins(h, sp::xs);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(gSrc), h);
    }
    GtkWidget *status = hbox(sp::s);
    gtk_box_append(GTK_BOX(status), adw_spinner_new());
    gtk_box_append(GTK_BOX(status), label("Transferring...", {"dim-label"}));
    gtk_widget_set_halign(status, GTK_ALIGN_CENTER);
    gtk_widget_set_visible(status, FALSE);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(gSrc), status);
    GtkWidget *g = prefGroup(page, "Transfer to");
    JsonArray *zones = S().propArr("zonesStable");
    if (!jlen(zones))
        zones = S().propArr("zones");
    auto seq = std::make_shared<gint64>(jint(S().propObj("zoneOp"), "seq", -1));
    auto busy = std::make_shared<bool>(false);
    for (guint i = 0; i < jlen(zones); ++i) {
        JsonObject *z = zoneById(jstr(jat(zones, i), "id"));
        if (!z || jstr(z, "id") == from)
            continue;
        const std::string id = jstr(z, "id");
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(z, "name").c_str());
        auto [t, sub] = zoneNowPlaying(z);
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), (sub.empty() ? t : t + " · " + sub).c_str());
        adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 1);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name(zoneIconName(jstr(z, "iconKey"))));
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), playPauseFor(z));
        gtk_widget_set_name(row, ("transfer-to-" + id).c_str());
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        on(row, "activated", [status, busy, id] {
            *busy = true;
            gtk_widget_set_visible(status, TRUE);
            S().call("transfer", J{{"to", id}});
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    S().watch(page, "zoneOp", [dlg, status, busy, seq] {
        JsonObject *op = S().propObj("zoneOp");
        if (!*busy || jstr(op, "op") != "transfer" || jint(op, "seq", -1) == *seq)
            return;
        if (jstr(op, "state") == "done")
            adw_dialog_close(dlg);
        else if (jstr(op, "state") == "failed") {
            *busy = false;
            gtk_widget_set_visible(status, FALSE);
            AdwDialog *err = adw_alert_dialog_new("Error", jstr(op, "error").empty() ? "Could not transfer zone." : jstr(op, "error").c_str());
            adw_alert_dialog_add_response(ADW_ALERT_DIALOG(err), "ok", "OK");
            app().present(err);
        }
    }, false);
    app().present(dlg);
}

// ============================================================================================
// dialog_zone_timer
// ============================================================================================
void openSleepTimer()
{
    GtkWidget *page;
    AdwDialog *dlg = pageDialog("Sleep timer", 420, &page);
    GtkWidget *g = prefGroup(page, nullptr);
    static const int kStops[] = {15, 30, 45, 60, 120};
    static const char *kLabels[] = {"15 min", "30 min", "45 min", "1 hr", "2 hrs"};
    GtkWidget *box = vbox(sp::m);
    GtkWidget *zoneName = label(jstr(S().currentZone(), "name"), {"heading"}, 0.5f);
    gtk_box_append(GTK_BOX(box), zoneName);
    JsonArray *outs = jarr(S().currentZone(), "outputs");
    if (jlen(outs) > 1)
        for (guint i = 0; i < jlen(outs); ++i)
            gtk_box_append(GTK_BOX(box), endpointLines(jat(outs, i), true));
    GtkWidget *scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 4, 1);
    gtk_scale_set_draw_value(GTK_SCALE(scale), FALSE);
    gtk_range_set_round_digits(GTK_RANGE(scale), 0);
    for (int i = 0; i < 5; ++i)
        gtk_scale_add_mark(GTK_SCALE(scale), i, GTK_POS_BOTTOM, nullptr);
    gtk_widget_set_name(scale, "sleep-slider");
    gtk_box_append(GTK_BOX(box), scale);
    GtkWidget *labels = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_set_homogeneous(GTK_BOX(labels), TRUE);
    std::vector<GtkWidget *> stopButtons;
    for (int i = 0; i < 5; ++i) {
        GtkWidget *b = gtk_button_new_with_label(kLabels[i]);
        addClasses(b, {"flat", "caption"});
        gtk_widget_set_name(b, (std::string("sleep-stop-") + std::to_string(kStops[i])).c_str());
        onClick(b, [scale, i] { gtk_range_set_value(GTK_RANGE(scale), i); });
        gtk_box_append(GTK_BOX(labels), b);
        stopButtons.push_back(b);
    }
    gtk_box_append(GTK_BOX(box), labels);
    GtkWidget *statusLine = label("", {"dim-label", "caption"}, 0.5f);
    gtk_widget_set_name(statusLine, "sleep-status");
    gtk_box_append(GTK_BOX(box), statusLine);
    GtkWidget *set = gtk_button_new_with_label("Set sleep timer");
    addClasses(set, {"pill", "suggested-action"});
    gtk_widget_set_halign(set, GTK_ALIGN_CENTER);
    gtk_widget_set_name(set, "sleep-set");
    GtkWidget *cancel = gtk_button_new_with_label("Cancel sleep timer");
    addClasses(cancel, {"pill", "destructive-action"});
    gtk_widget_set_halign(cancel, GTK_ALIGN_CENTER);
    gtk_widget_set_name(cancel, "sleep-cancel");
    gtk_box_append(GTK_BOX(box), set);
    gtk_box_append(GTK_BOX(box), cancel);
    setMargins(box, sp::s);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), box);
    // the slider starts at the stop of the last duration
    {
        const gint64 mins = jint(S().propObj("zoneSettings"), "sleepMinutes", 30);
        int idx = 1;
        for (int i = 0; i < 5; ++i)
            if (kStops[i] == mins)
                idx = i;
        gtk_range_set_value(GTK_RANGE(scale), idx);
    }
    onClick(set, [scale, dlg] {
        const int idx = std::clamp(int(std::lround(gtk_range_get_value(GTK_RANGE(scale)))), 0, 4);
        S().call("zoneSetting", J{{"key", "sleep"}, {"value", kStops[idx]}});
        adw_dialog_close(dlg);
    });
    onClick(cancel, [] { S().call("zoneSetting", J{{"key", "sleep"}, {"value", 0}}); });
    auto update = [scale, labels, statusLine, set, cancel] {
        JsonObject *zs = S().propObj("zoneSettings");
        const bool pendingEnd = jbool(zs, "sleepPendingAtTrackEnd") || jbool(S().currentZone(), "sleepPendingAtTrackEnd");
        const bool running = jbool(zs, "sleepOn") || pendingEnd;
        gtk_widget_set_sensitive(scale, !running);
        gtk_widget_set_sensitive(labels, !running);
        gtk_widget_set_visible(set, !running);
        gtk_widget_set_visible(cancel, running);
        std::string text;
        if (pendingEnd)
            text = "Playback will stop at the end of this track";
        else if (running) {
            const std::string until = jstr(zs, "sleepUntil");
            GDateTime *dt = until.empty() ? nullptr : g_date_time_new_from_iso8601(until.c_str(), nullptr);
            gint64 mins = jint(zs, "sleepMinutes", 0);
            if (dt) {
                GDateTime *now = g_date_time_new_now_utc();
                mins = std::max<gint64>(0, gint64(std::lround(double(g_date_time_difference(dt, now)) / G_TIME_SPAN_MINUTE)));
                g_date_time_unref(now);
                g_date_time_unref(dt);
            }
            text = mins == 1 ? "Playback stops in 1 minute" : "Playback stops in " + std::to_string(mins) + " minutes";
        }
        gtk_label_set_text(GTK_LABEL(statusLine), text.c_str());
        gtk_widget_set_visible(statusLine, running);
    };
    S().watchMany(page, {"zoneSettings", "currentZone"}, update);
    // the minutes count down while the dialog is open (one update a minute, dropped with the dialog)
    const guint timer = g_timeout_add_seconds(30, +[](gpointer p) -> gboolean {
        (*static_cast<std::function<void()> *>(p))();
        return G_SOURCE_CONTINUE;
    }, new std::function<void()>(update));
    onDestroy(page, [timer] { g_source_remove(timer); });
    adw_dialog_set_focus(dlg, scale);   // not a name field: nothing selected on open
    app().present(dlg);
}

// ============================================================================================
// dialog_zone_settings
// ============================================================================================
namespace {
GtkWidget *comboRow(const char *title, const std::vector<std::string> &labels, const char *name)
{
    GtkWidget *row = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    GtkStringList *sl = gtk_string_list_new(nullptr);
    for (const auto &l : labels)
        gtk_string_list_append(sl, l.c_str());
    adw_combo_row_set_model(ADW_COMBO_ROW(row), G_LIST_MODEL(sl));
    g_object_unref(sl);
    gtk_widget_set_name(row, name);
    return row;
}
bool g_limitsTip = false;
} // namespace

void openZoneSettings()
{
    GtkWidget *page;
    AdwDialog *dlg = pageDialog("Zone settings", 440, &page);
    GtkWidget *g1 = prefGroup(page, nullptr);
    GtkWidget *name = adw_entry_row_new();
    adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(name), TRUE);
    gtk_widget_set_name(name, "zone-name");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), name);
    auto commit = [name] {
        if (!g_object_get_data(G_OBJECT(name), "edited"))
            return;
        gchar *n = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(name))));
        S().call("zoneSetting", J{{"key", "name"}, {"value", std::string(n)}});   // "" = back to the default name
        g_free(n);
        g_object_set_data(G_OBJECT(name), "edited", nullptr);
    };
    on(name, "apply", commit);
    on(name, "entry-activated", commit);
    on(name, "changed", [name] {
        if (!g_object_get_data(G_OBJECT(name), "updating"))
            g_object_set_data(G_OBJECT(name), "edited", GINT_TO_POINTER(1));
    });
    on(dlg, "closed", commit);

    GtkWidget *g2 = prefGroup(page, nullptr);
    std::vector<std::string> cf;
    for (int i = 0; i <= 10; ++i)
        cf.push_back(i == 1 ? "1 second" : std::to_string(i) + " seconds");
    GtkWidget *cross = comboRow("Crossfade time", cf, "zone-crossfade");
    GtkWidget *lev = comboRow("Volume leveling", {"Off", "Auto", "Track", "Album"}, "zone-leveling");
    std::vector<std::string> tgt{"-14LUFS (Default)"};
    for (int i = 15; i <= 25; ++i)
        tgt.push_back("-" + std::to_string(i) + "LUFS");
    GtkWidget *target = comboRow("Target volume level", tgt, "zone-leveling-target");
    std::vector<std::string> def{"No Adjustment"};
    for (int i = 1; i <= 24; ++i)
        def.push_back("-" + std::to_string(i) + "dB");
    GtkWidget *unknown = comboRow("Volume adjustment when loudness is unknown", def, "zone-leveling-default");
    adw_action_row_set_title_lines(ADW_ACTION_ROW(unknown), 2);
    for (GtkWidget *w : {cross, lev, target, unknown})
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), w);
    // Roon's leveling values: Off 0, Track 1, Album 2, Auto 3; the dropdown lists Off, Auto, Track, Album
    static const int kLevValue[] = {0, 3, 1, 2};
    auto *updating = new bool(false);
    g_object_set_data_full(G_OBJECT(page), "upd", updating, +[](gpointer p) { delete static_cast<bool *>(p); });
    on(cross, "notify::selected", [cross, updating] {
        if (!*updating)
            S().call("zoneSetting", J{{"key", "crossfade"}, {"value", int(adw_combo_row_get_selected(ADW_COMBO_ROW(cross)))}});
    });
    on(lev, "notify::selected", [lev, updating] {
        if (!*updating)
            S().call("zoneSetting", J{{"key", "leveling"}, {"value", kLevValue[std::min<guint>(3, adw_combo_row_get_selected(ADW_COMBO_ROW(lev)))]}});
    });
    on(target, "notify::selected", [target, updating] {
        if (!*updating)
            S().call("zoneSetting", J{{"key", "levelingTarget"}, {"value", -14 - int(adw_combo_row_get_selected(ADW_COMBO_ROW(target)))}});
    });
    on(unknown, "notify::selected", [unknown, updating] {
        if (!*updating)
            S().call("zoneSetting", J{{"key", "levelingDefault"}, {"value", -int(adw_combo_row_get_selected(ADW_COMBO_ROW(unknown)))}});
    });
    S().watchMany(page, {"zoneSettings", "currentZone"}, [name, cross, lev, target, unknown, updating] {
        JsonObject *zs = S().propObj("zoneSettings");
        JsonObject *z = S().currentZone();
        *updating = true;
        const bool grouped = jlen(jarr(z, "outputs")) > 1;
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(name), (std::string(grouped ? "Grouped zone name" : "Zone name") + " (" + zonePlusCountName(z) + ")").c_str());
        if (!g_object_get_data(G_OBJECT(name), "edited")) {
            g_object_set_data(G_OBJECT(name), "updating", GINT_TO_POINTER(1));
            gtk_editable_set_text(GTK_EDITABLE(name), jstr(zs, "name").c_str());
            g_object_set_data(G_OBJECT(name), "updating", nullptr);
        }
        const bool analysis = jbool(zs, "analysisSupported", true);
        gtk_widget_set_visible(cross, analysis);
        gtk_widget_set_visible(lev, analysis);
        adw_combo_row_set_selected(ADW_COMBO_ROW(cross), guint(std::clamp<gint64>(jint(zs, "crossfade", 0), 0, 10)));
        const gint64 lv = jint(zs, "leveling", 0);
        adw_combo_row_set_selected(ADW_COMBO_ROW(lev), lv == 3 ? 1 : lv == 1 ? 2 : lv == 2 ? 3 : 0);
        gtk_widget_set_visible(target, jbool(zs, "supportsLevelingTarget") || jbool(z, "supportsLevelingTarget"));
        gtk_widget_set_visible(unknown, jbool(zs, "supportsLevelingDefault") || jbool(z, "supportsLevelingDefault"));
        const double t = jhas(zs, "levelingTarget") ? jnum(zs, "levelingTarget", -14) : jnum(z, "levelingTarget", -14);
        adw_combo_row_set_selected(ADW_COMBO_ROW(target), guint(std::clamp(int(std::lround(-t)) - 14, 0, 11)));
        const double d = jhas(zs, "levelingDefault") ? jnum(zs, "levelingDefault", 0) : jnum(z, "levelingDefault", 0);
        adw_combo_row_set_selected(ADW_COMBO_ROW(unknown), guint(std::clamp(int(std::lround(-d)), 0, 24)));
        *updating = false;
    });
    addZoneSetupGroups(page);
    adw_dialog_set_focus(dlg, cross);   // not the Zone name entry: nothing selected, no keyboard, on open
    if (g_limitsTip) {
        g_limitsTip = false;
        // ZN-45: scroll to the first Volume Limits button and point at it
        g_timeout_add_once(400, +[](gpointer p) {
            std::function<GtkWidget *(GtkWidget *)> find = [&](GtkWidget *w) -> GtkWidget * {
                if (!w)
                    return nullptr;
                if (g_strcmp0(gtk_widget_get_name(w), "zone-volumelimits") == 0)
                    return w;
                for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
                    if (GtkWidget *f = find(c))
                        return f;
                return nullptr;
            };
            GtkWidget *btn = find(GTK_WIDGET(p));
            if (!btn)
                return;
            gtk_widget_grab_focus(btn);
            GtkWidget *tip = gtk_popover_new();
            GtkWidget *t = label("Set volume limits here", {"heading"});
            setMargins(t, sp::s);
            gtk_popover_set_child(GTK_POPOVER(tip), t);
            gtk_popover_set_autohide(GTK_POPOVER(tip), TRUE);
            gtk_widget_add_css_class(tip, "limits-tip");
            gtk_widget_set_parent(tip, btn);
            gtk_widget_set_name(tip, "zone-limits-tip");
            on(tip, "closed", [tip] { g_idle_add_once(+[](gpointer w) { gtk_widget_unparent(GTK_WIDGET(w)); }, tip); });
            gtk_popover_popup(GTK_POPOVER(tip));
        }, page);
    }
    app().present(dlg);
}

void openZoneSettingsWithLimitsTip()
{
    g_limitsTip = true;
    openZoneSettings();
}

// Zone menu "Device setup" (ZN-17): one endpoint opens Device setup; several open "Choose a zone" (ZN-19) first.
void openZoneDeviceSetup()
{
    JsonArray *eps = jarr(S().propObj("zoneSetup"), "endpoints");
    if (jlen(eps) == 1) {
        openDeviceSetupFor(jstr(jat(eps, 0), "oid"));
        return;
    }
    GtkWidget *page;
    AdwDialog *dlg = pageDialog("Choose a zone", 400, &page);
    GtkWidget *g = prefGroup(page, nullptr);
    GtkWidget *filter = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(filter), "Filter");
    gtk_widget_set_name(filter, "choose-zone-filter");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), filter);
    GtkWidget *list = prefGroup(page, "All");
    auto build = [filter, list, dlg] {
        clearGroup(list);
        const std::string f = lower(gtk_editable_get_text(GTK_EDITABLE(filter)));
        JsonArray *eps = jarr(S().propObj("zoneSetup"), "endpoints");
        for (guint i = 0; i < jlen(eps); ++i) {
            JsonObject *ep = jat(eps, i);
            const std::string name = jstr(ep, "name").empty() ? "Unnamed" : jstr(ep, "name");
            JsonObject *dev = audioDeviceByOid(jstr(ep, "deviceOid"));
            const std::string devName = jstr(dev, "name");
            if (!f.empty() && lower(name + " " + devName).find(f) == std::string::npos)
                continue;
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), name.c_str());
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), devName.c_str());
            GtkWidget *art = cover(jstr(jobj(ep, "product"), "lineArt"), 40, CoverShape::Square, "audio-speakers-symbolic");
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), art);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            const std::string oid = jstr(ep, "oid");
            gtk_widget_set_name(row, ("choose-zone-" + oid).c_str());
            on(row, "activated", [dlg, oid] {
                adw_dialog_close(dlg);
                openDeviceSetupFor(oid);
            });
            groupAdd(list, row);
        }
    };
    on(filter, "changed", build);
    build();
    app().present(dlg);
}

// Screenshot hooks (--key "|open=<name>").
namespace {
const bool kShotHooks = [] {
    auto &h = pageShotHooks();
    h["groupzones"] = [] { openGroupZones(); return (GtkWidget *)nullptr; };
    h["groupwhy"] = [] {
        std::vector<std::string> ids;
        JsonArray *zones = S().propArr("zones");
        for (guint i = 1; i < jlen(zones); ++i)
            ids.push_back(jstr(jat(zones, i), "id"));
        openGroupWhy(ids);
        return (GtkWidget *)nullptr;
    };
    h["zoneinfo"] = [] { openZoneInfo(S().propStr("currentZoneId")); return (GtkWidget *)nullptr; };
    h["transfer"] = [] { openTransfer(); return (GtkWidget *)nullptr; };
    h["zonesettings-tip"] = [] { openZoneSettingsWithLimitsTip(); return (GtkWidget *)nullptr; };
    h["choosezone"] = [] { openZoneDeviceSetup(); return (GtkWidget *)nullptr; };
    return true;
}();
} // namespace

} // namespace loom::gtk
