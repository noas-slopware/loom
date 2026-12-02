#include "focus.h"

#include "lists.h"

#include <algorithm>
#include <map>

#include "home_more.h"
#include "settings.h"
#include <memory>

namespace loom::gtk::focus {

namespace {

Store &S() { return app().store; }

// The browser the functions below work on: "albums" (prop albumsView) or a browserViews page. The public
// entry points set it from their `page` argument for the time they run.
std::string g_page = "albums";
struct PageScope {
    std::string prev;
    explicit PageScope(const std::string &page) : prev(g_page)
    {
        if (!page.empty())
            g_page = page;   // "" keeps the page the caller is already working on
    }
    ~PageScope() { g_page = prev; }
};

JsonObject *view()
{
    if (g_page == "albums")
        return S().propObj("albumsView");
    return jobj(S().propObj("browserViews"), g_page.c_str());
}

// What the Focus panel says about a value it counts: albums, tracks, artists, ...
const char *thingOf()
{
    return g_page == "tracks" ? "tracks" : g_page == "artists" ? "artists" : g_page == "composers" ? "composers" : g_page == "works" ? "compositions" : "albums";
}

// Columns that hold one value: picking another replaces it.
bool singleColumn(const std::string &column, const std::string &id)
{
    return column == "decade" || column == "mostplayed" || column == "played" || column == "added" || (column == "rating" && id != "picks");
}

std::string chipText(const std::string &column, JsonObject *value)
{
    if (column == "mostplayed")
        return jstr(value, "id") + " Most played";
    if (column == "played")
        return jstr(value, "id") == "7300" ? "Played" : "Played in the last " + lower(jstr(value, "text"));
    if (column == "added")
        return "Added in the last " + lower(jstr(value, "text"));
    return jstr(value, "text");
}

bool isApplied(const std::string &column, const std::string &id)
{
    for (const J &x : applied())
        if (jstr(x.obj(), "column") == column && jstr(x.obj(), "id") == id)
            return true;
    return false;
}

std::string modeOf(const std::string &column)
{
    const std::string m = jstr(jobj(view(), "modes"), column.c_str());
    return m.empty() ? (column == "labels" ? "any" : "all") : m;
}

void applyRange(const std::string &columnId, const std::string &id, const std::string &text, int lo = 0, int hi = 0)
{
    auto f = applied();
    f.erase(std::remove_if(f.begin(), f.end(), [&](const J &x) { return jstr(x.obj(), "column") == columnId; }), f.end());
    J item{{"column", columnId}, {"id", id}, {"text", text}, {"exclude", false}};
    if (hi > 0) {
        item.set("min", lo);
        item.set("max", hi);
    }
    f.push_back(item);
    setApplied(f);
}

std::string isoDate(int daysAgo)
{
    GDateTime *now = g_date_time_new_now_local();
    GDateTime *then = g_date_time_add_days(now, -daysAgo);
    gchar *s = g_date_time_format(then, "%Y-%m-%d");
    std::string out = s ? s : "";
    g_free(s);
    g_date_time_unref(then);
    g_date_time_unref(now);
    return out;
}

bool validDate(const std::string &s)
{
    if (s.size() != 10 || s[4] != '-' || s[7] != '-')
        return false;
    for (size_t i = 0; i < 10; ++i)
        if (i != 4 && i != 7 && !g_ascii_isdigit(s[i]))
            return false;
    return true;
}

// --- the dialogs -----------------------------------------------------------------------------
AdwDialog *newDialog(const std::string &title, int width, int height, GtkWidget *content, GtkWidget *bottom, GtkWidget **headerOut = nullptr)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, title.c_str());
    adw_dialog_set_content_width(d, width);
    if (height > 0)
        adw_dialog_set_content_height(d, height);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    if (headerOut)
        *headerOut = hb;
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), content);
    if (bottom)
        adw_toolbar_view_add_bottom_bar(ADW_TOOLBAR_VIEW(tv), bottom);
    adw_dialog_set_child(d, tv);
    return d;
}

GtkWidget *bottomBar(std::initializer_list<GtkWidget *> buttons)
{
    GtkWidget *box = hbox(8);
    setMargins(box, 12);
    gtk_widget_set_halign(box, GTK_ALIGN_END);
    for (GtkWidget *b : buttons)
        gtk_box_append(GTK_BOX(box), b);
    return box;
}

void dateRangeDialog(JsonObject *column)
{
    const std::string minDate = jstr(column, "minDate"), maxDate = jstr(column, "maxDate");
    GtkWidget *box = vbox(12);
    setMargins(box, 18, 18, 6, 18);
    const std::string page = g_page;
    GtkWidget *note = label(std::string(thingOf() == std::string("albums") ? "Albums" : "Tracks") + " imported between two dates (YYYY-MM-DD).", {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(note), TRUE);
    gtk_box_append(GTK_BOX(box), note);
    GtkWidget *group = adw_preferences_group_new();
    GtkWidget *from = adw_entry_row_new(), *to = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(from), "From");
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(to), "To");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), from);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), to);
    gtk_box_append(GTK_BOX(box), group);
    std::string curFrom = minDate.empty() ? isoDate(365) : minDate, curTo = maxDate.empty() ? isoDate(0) : maxDate;
    for (const J &x : applied()) {
        const std::string id = jstr(x.obj(), "id");
        if (jstr(x.obj(), "column") == "added" && id.find("..") != std::string::npos) {
            curFrom = id.substr(0, id.find(".."));
            curTo = id.substr(id.find("..") + 2);
        }
    }
    gtk_editable_set_text(GTK_EDITABLE(from), curFrom.c_str());
    gtk_editable_set_text(GTK_EDITABLE(to), curTo.c_str());

    GtkWidget *presets = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(presets), 8);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(presets), 8);
    struct Preset {
        const char *label;
        int days;   // -1: this year, 0: all time
    };
    for (const Preset &p : {Preset{"Last 30 days", 30}, Preset{"Last 6 months", 182}, Preset{"This year", -1}, Preset{"All time", 0}}) {
        GtkWidget *b = gtk_button_new_with_label(p.label);
        addClasses(b, {"pill"});
        const int days = p.days;
        onClick(b, [from, to, days, minDate] {
            if (days == 0) {
                gtk_editable_set_text(GTK_EDITABLE(from), minDate.empty() ? isoDate(3650).c_str() : minDate.c_str());
                gtk_editable_set_text(GTK_EDITABLE(to), isoDate(0).c_str());
            } else if (days < 0) {
                GDateTime *now = g_date_time_new_now_local();
                gchar *y = g_date_time_format(now, "%Y-01-01");
                gtk_editable_set_text(GTK_EDITABLE(from), y);
                g_free(y);
                g_date_time_unref(now);
                gtk_editable_set_text(GTK_EDITABLE(to), isoDate(0).c_str());
            } else {
                gtk_editable_set_text(GTK_EDITABLE(from), isoDate(days).c_str());
                gtk_editable_set_text(GTK_EDITABLE(to), isoDate(0).c_str());
            }
        });
        adw_wrap_box_append(ADW_WRAP_BOX(presets), b);
    }
    gtk_box_append(GTK_BOX(box), presets);

    GtkWidget *apply = gtk_button_new_with_label("Apply");
    addClasses(apply, {"suggested-action", "pill"});
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    addClasses(cancel, {"pill"});
    auto check = [from, to, apply] {
        const bool ok = validDate(gtk_editable_get_text(GTK_EDITABLE(from))) && validDate(gtk_editable_get_text(GTK_EDITABLE(to)));
        gtk_widget_set_sensitive(apply, ok);
        for (GtkWidget *r : {from, to}) {
            if (validDate(gtk_editable_get_text(GTK_EDITABLE(r))))
                gtk_widget_remove_css_class(r, "error");
            else
                gtk_widget_add_css_class(r, "error");
        }
    };
    on(from, "changed", check);
    on(to, "changed", check);
    check();
    AdwDialog *d = newDialog(jstr(column, "title"), 460, 0, box, bottomBar({cancel, apply}));
    onClick(cancel, [d] { adw_dialog_close(d); });
    onClick(apply, [d, from, to, page] {
        PageScope sc(page);
        const std::string a = gtk_editable_get_text(GTK_EDITABLE(from)), b = gtk_editable_get_text(GTK_EDITABLE(to));
        applyRange("added", a + ".." + b, "Added " + a + " to " + b);
        adw_dialog_close(d);
    });
    app().present(d);
}

void intRangeDialog(JsonObject *column, JsonObject *value)
{
    const std::string id = jstr(value, "id").empty() ? jstr(column, "id") : jstr(value, "id");
    const char *unit = id == "disccount" ? "discs" : id == "albumcount" ? "albums" : id == "recordingcount" ? "recordings" : "tracks";
    std::string unitTitle = unit;
    unitTitle[0] = char(g_ascii_toupper(unitTitle[0]));
    const std::string dialogTitle = id == "disccount" ? "Disc count" : id == "trackcount" ? "Track count" : jstr(column, "title").empty() ? unitTitle + " count" : jstr(column, "title");
    const std::string page = g_page;
    const int lo = int(jint(value, "rangeMin", 1)), hi = std::max(lo + 1, int(jint(value, "rangeMax", 50)));
    int curMin = lo, curMax = hi;
    for (const J &x : applied())
        if (jstr(x.obj(), "column") == id) {
            curMin = std::clamp(int(jint(x.obj(), "min", lo)), lo, hi);
            curMax = std::clamp(int(jint(x.obj(), "max", hi)), curMin, hi);
        }
    GtkWidget *box = vbox(12);
    setMargins(box, 18, 18, 6, 18);
    GtkWidget *summary = label("", {"title-4", "accent"});
    gtk_box_append(GTK_BOX(box), summary);
    GtkWidget *minScale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, lo, hi, 1);
    GtkWidget *maxScale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, lo, hi, 1);
    for (GtkWidget *s : {minScale, maxScale}) {
        gtk_scale_set_digits(GTK_SCALE(s), 0);
        gtk_scale_set_draw_value(GTK_SCALE(s), FALSE);
        gtk_widget_set_hexpand(s, TRUE);
    }
    gtk_range_set_value(GTK_RANGE(minScale), curMin);
    gtk_range_set_value(GTK_RANGE(maxScale), curMax);
    GtkWidget *minLabel = label("", {"dim-label", "caption"}), *maxLabel = label("", {"dim-label", "caption"});
    gtk_box_append(GTK_BOX(box), minLabel);
    gtk_box_append(GTK_BOX(box), minScale);
    gtk_box_append(GTK_BOX(box), maxLabel);
    gtk_box_append(GTK_BOX(box), maxScale);
    auto sync = [=] {
        const int a = int(gtk_range_get_value(GTK_RANGE(minScale))), b = int(gtk_range_get_value(GTK_RANGE(maxScale)));
        gtk_label_set_text(GTK_LABEL(summary), (std::to_string(a) + " – " + std::to_string(b) + " " + unit).c_str());
        gtk_label_set_text(GTK_LABEL(minLabel), ("Minimum: " + std::to_string(a)).c_str());
        gtk_label_set_text(GTK_LABEL(maxLabel), ("Maximum: " + std::to_string(b)).c_str());
    };
    on(minScale, "value-changed", [=] {
        if (gtk_range_get_value(GTK_RANGE(maxScale)) < gtk_range_get_value(GTK_RANGE(minScale)))
            gtk_range_set_value(GTK_RANGE(maxScale), gtk_range_get_value(GTK_RANGE(minScale)));
        sync();
    });
    on(maxScale, "value-changed", [=] {
        if (gtk_range_get_value(GTK_RANGE(minScale)) > gtk_range_get_value(GTK_RANGE(maxScale)))
            gtk_range_set_value(GTK_RANGE(minScale), gtk_range_get_value(GTK_RANGE(maxScale)));
        sync();
    });
    sync();
    GtkWidget *apply = gtk_button_new_with_label("Apply");
    addClasses(apply, {"suggested-action", "pill"});
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    addClasses(cancel, {"pill"});
    AdwDialog *d = newDialog(dialogTitle, 420, 0, box, bottomBar({cancel, apply}));
    onClick(cancel, [d] { adw_dialog_close(d); });
    onClick(apply, [=] {
        PageScope sc(page);
        const int a = int(gtk_range_get_value(GTK_RANGE(minScale))), b = int(gtk_range_get_value(GTK_RANGE(maxScale)));
        applyRange(id, std::to_string(a) + "-" + std::to_string(b), unitTitle + ": " + std::to_string(a) + "–" + std::to_string(b), a, b);
        adw_dialog_close(d);
    });
    app().present(d);
}

struct MoreState {
    J column;
    std::string genreSort = "library";   // "library" (count down) or "alpha"
    GtkWidget *list = nullptr, *status = nullptr;
};

JsonObject *columnById(const std::string &id)
{
    JsonArray *cols = S().propArr("focusColumns");
    for (guint i = 0; i < jlen(cols); ++i)
        if (jstr(jat(cols, i), "id") == id)
            return jat(cols, i);
    return nullptr;
}

void listDialog(JsonObject *column)
{
    auto st = std::make_shared<MoreState>();
    st->column = J(column);
    const std::string cid = jstr(column, "id");
    const std::string page = g_page;
    const bool remote = jstr(column, "more") == "remote";

    GtkWidget *box = vbox(12);
    setMargins(box, 12, 18, 6, 18);
    GtkWidget *entry = nullptr;
    if (remote) {
        entry = delayedEntry("Search " + lower(jstr(column, "title")), 300, [cid](const std::string &t) { S().call("focusMore", J{{"column", cid}, {"filter", t}}); });
        gtk_box_append(GTK_BOX(box), entry);
    }
    st->list = boxedList();
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE);
    GtkWidget *inner = vbox(0);
    gtk_box_append(GTK_BOX(inner), st->list);
    st->status = label("", {"dim-label"}, 0.5f);
    gtk_widget_set_margin_top(st->status, 24);
    gtk_box_append(GTK_BOX(inner), st->status);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), inner);
    gtk_box_append(GTK_BOX(box), sw);

    std::weak_ptr<MoreState> weak = st;
    auto render = [weak, remote, cid, page] {
        auto s = weak.lock();
        if (!s)
            return;
        PageScope sc(page);
        clearChildren(s->list);
        JsonObject *col = columnById(cid);
        if (!col)
            col = s->column.obj();
        std::vector<JsonObject *> rows;
        bool loading = false;
        if (remote) {
            JsonObject *fm = S().propObj("focusMore");
            const bool mine = jstr(fm, "column") == cid;
            loading = !mine || jbool(fm, "loading");
            JsonArray *arr = mine ? jarr(fm, "rows") : nullptr;
            for (guint i = 0; i < jlen(arr); ++i)
                rows.push_back(jat(arr, i));
        } else {
            JsonArray *arr = jarr(col, "all");
            for (guint i = 0; i < jlen(arr); ++i)
                rows.push_back(jat(arr, i));
        }
        if (cid == "genres" && s->genreSort == "alpha")
            std::stable_sort(rows.begin(), rows.end(), [](JsonObject *a, JsonObject *b) {
                const int c = g_utf8_collate(jstr(a, "text").c_str(), jstr(b, "text").c_str());
                return c != 0 ? c < 0 : jint(a, "count", 0) > jint(b, "count", 0);
            });
        for (JsonObject *v : rows) {
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(v, "text").c_str());
            const bool range = jstr(v, "kind") == "range";
            const auto ap = applied();
            const bool on_ = range ? std::any_of(ap.begin(), ap.end(), [&](const J &x) { return jstr(x.obj(), "column") == jstr(v, "id"); })
                                   : isApplied(jstr(col, "id"), jstr(v, "id"));
            if (jint(v, "count", -1) >= 0)
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), label(std::to_string(jint(v, "count", 0)), {"dim-label", "numeric"}));
            if (on_) {
                GtkWidget *ic = gtk_image_new_from_icon_name("object-select-symbolic");
                gtk_widget_add_css_class(ic, "accent");
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), ic);
            }
            if (range)
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
            gtk_widget_set_sensitive(row, !jbool(v, "disabled"));
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            J colCopy(col), valCopy(v);
            setRowActivate(row, [colCopy, valCopy, page] { toggleValue(colCopy.obj(), valCopy.obj(), page); });
            gtk_list_box_append(GTK_LIST_BOX(s->list), row);
        }
        gtk_widget_set_visible(s->list, !rows.empty());
        gtk_widget_set_visible(s->status, rows.empty());
        gtk_label_set_text(GTK_LABEL(s->status), loading ? "Loading…" : "Nothing matches.");
    };

    GtkWidget *done = gtk_button_new_with_label("Done");
    addClasses(done, {"suggested-action", "pill"});
    GtkWidget *header = nullptr;
    AdwDialog *d = newDialog(jstr(column, "title"), 540, 640, box, bottomBar({done}), &header);
    onClick(done, [d] { adw_dialog_close(d); });
    if (cid == "genres") {
        GtkWidget *mb = gtk_menu_button_new();
        gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), "Sort by library");
        gtk_menu_button_set_always_show_arrow(GTK_MENU_BUTTON(mb), TRUE);
        auto *act = new Actions;
        act->radio("sort", "library", [weak, render, mb](const std::string &v) {
            if (auto s = weak.lock())
                s->genreSort = v;
            gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), v == "alpha" ? "Sort alphabetically" : "Sort by library");
            render();
        });
        GMenu *menu = g_menu_new();
        menuItem(menu, "Sort by library", "more.sort", "library");
        menuItem(menu, "Sort alphabetically", "more.sort", "alpha");
        gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(mb), G_MENU_MODEL(menu));
        g_object_unref(menu);
        act->install(mb, "more");
        adw_header_bar_pack_start(ADW_HEADER_BAR(header), mb);
        g_object_set_data_full(G_OBJECT(mb), "actions", act, +[](gpointer p) { delete static_cast<Actions *>(p); });
    }
    S().watchMany(st->list, {"focusMore", "albumsView", "browserViews", "focusColumns"}, render);
    if (remote)
        S().call("focusMore", J{{"column", cid}, {"filter", ""}});
    g_object_set_data_full(G_OBJECT(st->list), "more-state", new std::shared_ptr<MoreState>(st), +[](gpointer p) { delete static_cast<std::shared_ptr<MoreState> *>(p); });
    app().present(d);
}

// --- the panel -------------------------------------------------------------------------------
std::string pinKey() { return g_page == "albums" ? "pinned" : "pinned-" + g_page; }
std::vector<std::string> pinned() { return stateList("focus", pinKey().c_str()); }

void togglePin(const std::string &id)
{
    auto p = pinned();
    auto it = std::find(p.begin(), p.end(), id);
    if (it != p.end())
        p.erase(it);
    else
        p.push_back(id);
    stateSetList("focus", pinKey().c_str(), p);
}

struct Panel {
    std::string page = "albums";
    GtkWidget *row = nullptr, *scroller = nullptr, *left = nullptr, *right = nullptr;
    double restore = -1;
    GtkWidget *card = nullptr;
    std::function<void()> render;
};

GtkWidget *columnWidget(JsonObject *c, Panel *panel)
{
    const std::string cid = jstr(c, "id");
    const bool multi = jbool(c, "multi");
    const auto pins = pinned();
    const bool isPinned = std::find(pins.begin(), pins.end(), cid) != pins.end();
    GtkWidget *col = vbox(0);
    gtk_widget_set_size_request(col, 190, -1);

    // The header: its menu has Pin and, where Roon has it, Match all / Match any.
    GtkWidget *mb = gtk_menu_button_new();
    gtk_widget_add_css_class(mb, "flat");
    gtk_widget_add_css_class(mb, "focus-head");
    gtk_widget_set_halign(mb, GTK_ALIGN_START);
    GtkWidget *in = hbox(4);
    if (isPinned)
        gtk_box_append(GTK_BOX(in), gtk_image_new_from_icon_name("view-pin-symbolic"));
    gchar *up = g_utf8_strup(jstr(c, "title").c_str(), -1);
    GtkWidget *t = label(up, {"focus-title", "dim-label"});
    g_free(up);
    gtk_box_append(GTK_BOX(in), t);
    if (multi && modeOf(cid) == "any")
        gtk_box_append(GTK_BOX(in), label("any", {"result-badge"}));
    gtk_box_append(GTK_BOX(in), gtk_image_new_from_icon_name("pan-down-symbolic"));
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), in);
    gtk_widget_set_tooltip_text(mb, "Pin or match options");
    auto *acts = new Actions;
    acts->add("pin", [cid, panel] {
        PageScope sc(panel->page);
        togglePin(cid);   // local to this machine: the panel rebuilds itself, once the menu is closed
        auto *ref = new GWeakRef;
        g_weak_ref_init(ref, panel->card);
        g_idle_add_once(+[](gpointer d) {
            auto *r = static_cast<GWeakRef *>(d);
            if (GtkWidget *c = GTK_WIDGET(g_weak_ref_get(r))) {
                if (auto *p = static_cast<Panel *>(g_object_get_data(G_OBJECT(c), "panel")))
                    if (p->render)
                        p->render();
                g_object_unref(c);
            }
            g_weak_ref_clear(r);
            delete r;
        }, ref);
    });
    acts->radio("mode", modeOf(cid), [cid, panel](const std::string &m) {
        PageScope sc(panel->page);
        J modes(jobj(view(), "modes"));
        modes.set(cid.c_str(), m);
        changeView("modes", Jv(modes));
    });
    GMenu *menu = g_menu_new();
    GMenu *s1 = g_menu_new();
    menuItem(s1, isPinned ? "Unpin" : "Pin", "col.pin");
    g_menu_append_section(menu, nullptr, G_MENU_MODEL(s1));
    g_object_unref(s1);
    if (multi) {
        GMenu *s2 = g_menu_new();
        menuItem(s2, "Match all", "col.mode", "all");
        menuItem(s2, "Match any", "col.mode", "any");
        g_menu_append_section(menu, "Mode", G_MENU_MODEL(s2));
        g_object_unref(s2);
    }
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(mb), G_MENU_MODEL(menu));
    g_object_unref(menu);
    acts->install(mb, "col");
    g_object_set_data_full(G_OBJECT(mb), "actions", acts, +[](gpointer p) { delete static_cast<Actions *>(p); });
    gtk_box_append(GTK_BOX(col), mb);

    JsonArray *vals = jarr(c, "values");
    J colCopy(c);
    for (guint i = 0; i < jlen(vals); ++i) {
        JsonObject *v = jat(vals, i);
        const bool range = jstr(v, "kind") == "range";
        const std::string vid = jstr(v, "id");
        const auto ap = applied();
        const bool on_ = range ? std::any_of(ap.begin(), ap.end(), [&](const J &x) { return jstr(x.obj(), "column") == vid; }) : isApplied(cid, vid);
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "focus-value"});
        if (on_)
            gtk_widget_add_css_class(b, "applied");
        GtkWidget *bl = hbox(8);
        GtkWidget *name = label(jstr(v, "text"), {"focus-name"});
        gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(name), 1);
        gtk_widget_set_hexpand(name, TRUE);
        gtk_box_append(GTK_BOX(bl), name);
        if (jint(v, "count", -1) >= 0)
            gtk_box_append(GTK_BOX(bl), label(std::to_string(jint(v, "count", 0)), {"dim-label", "numeric", "caption"}));
        gtk_button_set_child(GTK_BUTTON(b), bl);
        gtk_widget_set_sensitive(b, !jbool(v, "disabled"));
        J vcopy(v);
        onClick(b, [colCopy, vcopy, panel] { toggleValue(colCopy.obj(), vcopy.obj(), panel->page); });
        gtk_box_append(GTK_BOX(col), b);
    }
    if (!jlen(vals) && !jstr(c, "empty").empty())
        gtk_box_append(GTK_BOX(col), label(jstr(c, "empty"), {"dim-label", "caption"}));
    if (!jstr(c, "more").empty()) {
        GtkWidget *more = gtk_button_new_with_label("View more");
        addClasses(more, {"flat", "focus-value"});
        gtk_widget_set_halign(more, GTK_ALIGN_START);
        gtk_widget_add_css_class(more, "accent");
        onClick(more, [colCopy, panel] { openMore(colCopy.obj(), panel->page); });
        gtk_box_append(GTK_BOX(col), more);
    }
    return col;
}

} // namespace

std::vector<J> applied(const std::string &page)
{
    PageScope sc(page);
    std::vector<J> out;
    JsonArray *f = jarr(view(), "focus");
    for (guint i = 0; i < jlen(f); ++i)
        out.emplace_back(jat(f, i));
    return out;
}

void setApplied(const std::vector<J> &items, const std::string &page)
{
    std::vector<Jv> v(items.begin(), items.end());
    changeView("focus", Jv::array(v), page);
}

// The Core takes a browser's whole view: albumsView by setProp, the others by `browserView {page, view}`.
void changeView(const char *key, const Jv &value, const std::string &page)
{
    PageScope sc(page);
    J v(view());
    v.set(key, value);
    if (g_page == "albums")
        S().setProp("albumsView", Jv(v));
    else
        S().call("browserView", J{{"page", g_page}, {"view", Jv(v)}});
}

JsonObject *viewOf(const std::string &page)
{
    PageScope sc(page);
    return view();
}

bool canExclude(JsonObject *f)
{
    const std::string c = jstr(f, "column"), id = jstr(f, "id");
    if (c == "trackcount" || c == "disccount")
        return false;
    return !(c == "inspector" && (id == "duplicates" || id == "hidden"));
}

void toggleValue(JsonObject *column, JsonObject *value, const std::string &page)
{
    PageScope sc(page);
    const std::string cid = jstr(column, "id");
    if (jstr(value, "kind") == "range") {
        intRangeDialog(column, value);
        return;
    }
    auto f = applied();
    const std::string id = jstr(value, "id");
    auto it = std::find_if(f.begin(), f.end(), [&](const J &x) { return jstr(x.obj(), "column") == cid && jstr(x.obj(), "id") == id; });
    if (it != f.end()) {
        f.erase(it);
    } else {
        if (singleColumn(cid, id))
            f.erase(std::remove_if(f.begin(), f.end(), [&](const J &x) { return jstr(x.obj(), "column") == cid && singleColumn(cid, jstr(x.obj(), "id")); }), f.end());
        f.push_back(J{{"column", cid}, {"id", id}, {"text", chipText(cid, value)}, {"exclude", false}});
    }
    setApplied(f);
}

GtkWidget *chip(size_t index, const std::string &page)
{
    PageScope sc(page);
    auto f = applied();
    if (index >= f.size())
        return nullptr;
    JsonObject *o = f[index].obj();
    GtkWidget *pair = hbox(0);
    addClasses(pair, {"focus-chip"});
    if (jbool(o, "exclude"))
        gtk_widget_add_css_class(pair, "exclude");
    const std::string signTip = !canExclude(o) ? std::string() : jbool(o, "exclude") ? std::string("Include these ") + thingOf() : std::string("Leave these ") + thingOf() + " out";
    GtkWidget *sign = iconButton(jbool(o, "exclude") ? "list-remove-symbolic" : "list-add-symbolic", signTip.c_str(), {"flat", "circular"});
    gtk_widget_set_sensitive(sign, canExclude(o));
    gtk_widget_set_valign(sign, GTK_ALIGN_CENTER);
    onClick(sign, [index, page] {
        auto f = applied(page);
        if (index < f.size()) {
            f[index].set("exclude", !jbool(f[index].obj(), "exclude"));
            setApplied(f, page);
        }
    });
    gtk_box_append(GTK_BOX(pair), sign);
    GtkWidget *t = label(jstr(o, "text"));
    gtk_widget_set_margin_start(t, 2);
    gtk_widget_set_margin_end(t, 2);
    gtk_box_append(GTK_BOX(pair), t);
    GtkWidget *x = iconButton("window-close-symbolic", "Remove", {"flat", "circular"});
    gtk_widget_set_valign(x, GTK_ALIGN_CENTER);
    onClick(x, [index, page] {
        auto f = applied(page);
        if (index < f.size()) {
            f.erase(f.begin() + long(index));
            setApplied(f, page);
        }
    });
    gtk_box_append(GTK_BOX(pair), x);
    return pair;
}

GtkWidget *panel(const std::string &page)
{
    listsStyle();
    auto *pn = new Panel;
    pn->page = page;
    GtkWidget *card = gtk_overlay_new();
    pn->card = card;
    gtk_widget_add_css_class(card, "focus-panel");
    pn->scroller = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(pn->scroller), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(pn->scroller), TRUE);
    pn->row = hbox(18);
    setMargins(pn->row, 12, 44, 12, 44);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(pn->scroller), pn->row);
    gtk_overlay_set_child(GTK_OVERLAY(card), pn->scroller);
    g_object_set_data_full(G_OBJECT(card), "panel", pn, +[](gpointer p) { delete static_cast<Panel *>(p); });

    GtkAdjustment *hadj = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(pn->scroller));
    for (int side = 0; side < 2; ++side) {
        GtkWidget *b = iconButton(side ? "go-next-symbolic" : "go-previous-symbolic", side ? "Scroll right" : "Scroll left", {"circular", "osd"});
        gtk_widget_set_halign(b, side ? GTK_ALIGN_END : GTK_ALIGN_START);
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        setMargins(b, 0, 6, 0, 6);
        gtk_overlay_add_overlay(GTK_OVERLAY(card), b);
        (side ? pn->right : pn->left) = b;
        GtkWidget *sc = pn->scroller;
        onClick(b, [hadj, sc, side] {
            const double page = gtk_adjustment_get_page_size(hadj) - 100;
            scrollTo(hadj, sc, std::clamp(gtk_adjustment_get_value(hadj) + (side ? page : -page), gtk_adjustment_get_lower(hadj), gtk_adjustment_get_upper(hadj) - gtk_adjustment_get_page_size(hadj)));
        });
    }
    auto arrows = [pn, hadj] {
        gtk_widget_set_sensitive(pn->left, gtk_adjustment_get_value(hadj) > 1);
        gtk_widget_set_sensitive(pn->right, gtk_adjustment_get_value(hadj) < gtk_adjustment_get_upper(hadj) - gtk_adjustment_get_page_size(hadj) - 1);
        const bool fits = gtk_adjustment_get_upper(hadj) <= gtk_adjustment_get_page_size(hadj) + 1;
        gtk_widget_set_visible(pn->left, !fits);
        gtk_widget_set_visible(pn->right, !fits);
    };
    on(hadj, "value-changed", arrows);
    g_signal_connect(hadj, "changed", cb(+[](GtkAdjustment *a, gpointer ud) {
        auto *p = static_cast<Panel *>(ud);
        if (p->restore >= 0) {
            gtk_adjustment_set_value(a, std::min(p->restore, gtk_adjustment_get_upper(a) - gtk_adjustment_get_page_size(a)));
            p->restore = -1;
        }
    }), pn);
    on(hadj, "changed", arrows);

    auto render = [pn, arrows] {
        PageScope sc(pn->page);
        pn->restore = gtk_adjustment_get_value(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(pn->scroller)));
        clearChildren(pn->row);
        // focusColumns belongs to the page named by focusPage (one panel at a time)
        const std::string fp = S().propStr("focusPage");
        JsonArray *cols = (fp.empty() ? std::string("albums") : fp) == pn->page ? S().propArr("focusColumns") : nullptr;
        if (!jlen(cols)) {
            GtkWidget *l = hbox(12);
            gtk_widget_set_halign(l, GTK_ALIGN_CENTER);
            gtk_box_append(GTK_BOX(l), adw_spinner_new());
            gtk_box_append(GTK_BOX(pn->row), l);
            pn->restore = -1;
            return;
        }
        // Pinned columns stay at the left, in the order they were pinned.
        const auto pins = pinned();
        std::vector<JsonObject *> ordered;
        for (const std::string &id : pins)
            for (guint i = 0; i < jlen(cols); ++i)
                if (jstr(jat(cols, i), "id") == id)
                    ordered.push_back(jat(cols, i));
        for (guint i = 0; i < jlen(cols); ++i)
            if (std::find(pins.begin(), pins.end(), jstr(jat(cols, i), "id")) == pins.end())
                ordered.push_back(jat(cols, i));
        for (JsonObject *c : ordered)
            gtk_box_append(GTK_BOX(pn->row), columnWidget(c, pn));
        arrows();
    };
    pn->render = render;
    S().watchMany(card, {"focusColumns", "focusPage", "albumsView", "browserViews"}, render);
    return card;
}

void openMore(JsonObject *column, const std::string &page)
{
    PageScope sc(page);
    const std::string more = jstr(column, "more");
    if (more == "daterange")
        dateRangeDialog(column);
    else if (more == "range")
        intRangeDialog(column, column);
    else
        listDialog(column);
}

namespace {
std::string g_editOid, g_editName;   // the smart playlist whose Focus the browser is editing
}

void smartPlaylistEditStart(const std::string &oid, const std::string &name)
{
    g_editOid = oid;
    g_editName = name;
}

void smartPlaylist(const std::string &page)
{
    PageScope sc(page);
    std::string desc;
    for (const J &f : applied(page))
        desc += (desc.empty() ? "" : ", ") + std::string(jbool(f.obj(), "exclude") ? "not " : "") + jstr(f.obj(), "text");
    const bool tracks = page == "tracks";
    promptDialog("Create Smart Playlist", std::string(tracks ? "Tracks" : "Albums") + " matching " + desc + ".", "Playlist name", {}, "Create", [tracks](const std::string &name) {
        S().call("createSmartPlaylist", tracks ? J{{"name", name}, {"page", "tracks"}} : J{{"name", name}});
    });
}

// "Try turning off favorites" and friends: what Roon says when the view matches nothing.
std::string emptyHint(const std::string &page)
{
    PageScope sc(page);
    JsonObject *v = view();
    const bool fav = jbool(v, "favorites"), foc = !applied(page).empty();
    if (!fav && !foc && !jstr(v, "filter").empty())
        return "Nothing matches that filter.";
    if (fav && foc)
        return "Try turning off favorites, or remove some focus criteria.";
    if (fav)
        return "Try turning off favorites.";
    if (foc)
        return "Try removing some focus criteria.";
    return {};
}

// --- the toolbar -----------------------------------------------------------------------------
namespace {
GtkWidget *labelledToggle(const char *icon, const std::string &text, const std::string &tooltip)
{
    GtkWidget *b = gtk_toggle_button_new();
    GtkWidget *in = hbox(6);
    GtkWidget *ic = gtk_image_new_from_icon_name(icon);
    gtk_box_append(GTK_BOX(in), ic);
    gtk_box_append(GTK_BOX(in), label(text));
    gtk_button_set_child(GTK_BUTTON(b), in);
    gtk_widget_set_tooltip_text(b, tooltip.c_str());
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    g_object_set_data(G_OBJECT(b), "icon", ic);
    return b;
}

struct Bar {
    std::string page;
    GtkWidget *left = nullptr, *fav = nullptr, *entry = nullptr, *smartHolder = nullptr;
    GtkWidget *empty = nullptr;
    std::string emptyBase;
    std::vector<GtkWidget *> chips;
    bool updating = false;
};
} // namespace

GtkWidget *browserBar(const Page &p, const BarSpec &spec)
{
    listsStyle();
    auto *bar = new Bar;
    bar->page = spec.page;
    bar->empty = spec.empty;
    bar->emptyBase = spec.emptyBase;
    const std::string page = spec.page;

    GtkWidget *box = vbox(0);
    g_object_set_data_full(G_OBJECT(box), "bar", bar, +[](gpointer d) { delete static_cast<Bar *>(d); });
    GtkWidget *tools = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    setMargins(tools, 6, 18, 8, 18);
    gtk_box_append(GTK_BOX(box), tools);
    GtkWidget *left = adw_wrap_box_new();
    bar->left = left;
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(left), 8);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(left), 8);
    gtk_widget_set_hexpand(left, TRUE);
    gtk_box_append(GTK_BOX(tools), left);
    GtkWidget *right = hbox(8);
    gtk_widget_set_valign(right, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(tools), right);

    if (spec.play) {
        GtkWidget *split = playSplit("albums", [page](const std::string &how) {
            if (page == "albums")
                S().call("playAlbumsView", J{{"how", how}});
            else
                S().call("playBrowserView", J{{"page", page}, {"how", how}});
        });
        gtk_widget_set_name(split, (page + "-play").c_str());
        adw_wrap_box_append(ADW_WRAP_BOX(left), split);
    }
    GtkWidget *focusBtn = nullptr, *revealer = nullptr;
    if (spec.focus) {
        focusBtn = labelledToggle("pan-end-symbolic", "Focus", "Focus (Ctrl+G)");
        gtk_widget_set_name(focusBtn, (page + "-focus-toggle").c_str());
        adw_wrap_box_append(ADW_WRAP_BOX(left), focusBtn);
    }
    if (spec.heart) {
        bar->fav = gtk_toggle_button_new();
        gtk_button_set_icon_name(GTK_BUTTON(bar->fav), "loom-heart-symbolic");
        gtk_widget_set_tooltip_text(bar->fav, "Favorites only");
        gtk_widget_set_valign(bar->fav, GTK_ALIGN_CENTER);
        gtk_widget_set_name(bar->fav, (page + "-heart").c_str());
        adw_wrap_box_append(ADW_WRAP_BOX(left), bar->fav);
        on(bar->fav, "toggled", [bar, page] {
            if (!bar->updating)
                changeView("favorites", Jv(bool(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(bar->fav)))), page);
        });
    }
    for (GtkWidget *w : spec.end)
        gtk_box_append(GTK_BOX(right), w);
    GtkWidget *filterBtn = labelledToggle("loom-filter-symbolic", "Filter", "Filter " + spec.noun);
    gtk_widget_set_name(filterBtn, (page + "-filter-toggle").c_str());
    gtk_box_append(GTK_BOX(right), filterBtn);

    // Filter: debounced, Escape closes it and clears the text.
    GtkWidget *entry = delayedEntry("Filter " + spec.noun, 300, [page](const std::string &t) { changeView("filter", Jv(t), page); });
    bar->entry = entry;
    gtk_widget_set_name(entry, (page + "-filter-entry").c_str());
    GtkWidget *eclamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(eclamp), 420);
    adw_clamp_set_child(ADW_CLAMP(eclamp), entry);
    GtkWidget *searchBar = gtk_search_bar_new();
    gtk_search_bar_set_child(GTK_SEARCH_BAR(searchBar), eclamp);
    gtk_search_bar_connect_entry(GTK_SEARCH_BAR(searchBar), GTK_EDITABLE(entry));
    g_object_bind_property(filterBtn, "active", searchBar, "search-mode-enabled", GBindingFlags(G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE));
    gtk_box_append(GTK_BOX(box), searchBar);
    on(searchBar, "notify::search-mode-enabled", [searchBar, entry, page] {
        if (!gtk_search_bar_get_search_mode(GTK_SEARCH_BAR(searchBar)) && gtk_editable_get_text(GTK_EDITABLE(entry))[0]) {
            delayedEntrySet(entry, "");
            changeView("filter", Jv(""), page);
        }
    });

    if (spec.focus) {
        revealer = gtk_revealer_new();
        GtkWidget *panelW = panel(page);
        setMargins(panelW, 0, 18, 8, 18);
        gtk_revealer_set_child(GTK_REVEALER(revealer), panelW);
        gtk_box_append(GTK_BOX(box), revealer);
        // Focus open: the Core recomputes the columns' counts only while somebody watches, one page at a time.
        on(focusBtn, "toggled", [focusBtn, revealer, page] {
            const bool open = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(focusBtn));
            gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), open);
            gtk_image_set_from_icon_name(GTK_IMAGE(g_object_get_data(G_OBJECT(focusBtn), "icon")), open ? "pan-down-symbolic" : "pan-end-symbolic");
            S().call("watchFocus", J{{"page", page}, {"on", open}});
        });
        g_signal_connect(p.page, "hidden", cb(+[](AdwNavigationPage *, gpointer f) {
            auto *btn = GTK_WIDGET(f);
            if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(btn)))
                S().call("watchFocus", J{{"page", *static_cast<std::string *>(g_object_get_data(G_OBJECT(btn), "focus-page"))}, {"on", false}});
        }), focusBtn);
        g_object_set_data_full(G_OBJECT(focusBtn), "focus-page", new std::string(page), +[](gpointer d) { delete static_cast<std::string *>(d); });
        p.onShowing([focusBtn, page] {
            if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(focusBtn)))
                S().call("watchFocus", J{{"page", page}, {"on", true}});
        });
        GtkShortcutController *sc = GTK_SHORTCUT_CONTROLLER(gtk_shortcut_controller_new());
        gtk_shortcut_controller_set_scope(sc, GTK_SHORTCUT_SCOPE_GLOBAL);
        gtk_shortcut_controller_add_shortcut(sc, gtk_shortcut_new(gtk_keyval_trigger_new(GDK_KEY_g, GDK_CONTROL_MASK),
                                             gtk_callback_action_new(+[](GtkWidget *, GVariant *, gpointer ud) -> gboolean {
            GtkWidget *btn = GTK_WIDGET(ud);
            if (!gtk_widget_get_mapped(btn))
                return FALSE;
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(btn), !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(btn)));
            return TRUE;
        }, focusBtn, nullptr)));
        gtk_widget_add_controller(GTK_WIDGET(p.page), GTK_EVENT_CONTROLLER(sc));
        if (p.args.get("focus") == "1")
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(focusBtn), TRUE);
    }

    p.onLayout(tools, [tools, right](bool narrow) {
        gtk_orientable_set_orientation(GTK_ORIENTABLE(tools), narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
        gtk_widget_set_halign(right, narrow ? GTK_ALIGN_START : GTK_ALIGN_END);
    });

    // The view changed (a click here, another client, "View tracks in library"): heart, chips, the box text, the empty state.
    auto update = [bar, page, entry, filterBtn, spec] {
        JsonObject *v = viewOf(page);
        if (bar->fav) {
            bar->updating = true;
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(bar->fav), jbool(v, "favorites"));
            gtk_button_set_icon_name(GTK_BUTTON(bar->fav), jbool(v, "favorites") ? "loom-heart-filled-symbolic" : "loom-heart-symbolic");
            bar->updating = false;
        }
        const std::string want = jstr(v, "filter");
        if (!gtk_widget_has_focus(gtk_widget_get_first_child(entry)) && want != gtk_editable_get_text(GTK_EDITABLE(entry))) {
            delayedEntrySet(entry, want);
            if (!want.empty())
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(filterBtn), TRUE);
        }
        if (spec.focus) {
            for (GtkWidget *w : bar->chips)
                adw_wrap_box_remove(ADW_WRAP_BOX(bar->left), w);
            bar->chips.clear();
            const auto f = applied(page);
            for (size_t i = 0; i < f.size(); ++i) {
                GtkWidget *c = chip(i, page);
                adw_wrap_box_append(ADW_WRAP_BOX(bar->left), c);
                bar->chips.push_back(c);
            }
            if (!g_editOid.empty() && (page == "albums" || page == "tracks")) {
                // LB-109: saving writes the open browser's criteria into the playlist (updateSmartPlaylist), then the playlist opens again
                GtkWidget *lbl = label("Editing the Focus of " + (g_editName.empty() ? std::string("this playlist") : g_editName), {"heading"});
                adw_wrap_box_append(ADW_WRAP_BOX(bar->left), lbl);
                bar->chips.push_back(lbl);
                GtkWidget *save = gtk_button_new_with_label("Save");
                addClasses(save, {"suggested-action", "pill-small"});
                gtk_widget_set_name(save, "smart-edit-save");
                gtk_widget_set_valign(save, GTK_ALIGN_CENTER);
                onClick(save, [page] {
                    const std::string oid = g_editOid;
                    g_editOid.clear();
                    S().call("updateSmartPlaylist", J{{"oid", oid}, {"page", page}});
                    app().openPlaylist(oid);
                });
                adw_wrap_box_append(ADW_WRAP_BOX(bar->left), save);
                bar->chips.push_back(save);
                GtkWidget *cancel = gtk_button_new_with_label("Cancel");
                addClasses(cancel, {"flat", "pill-small"});
                gtk_widget_set_name(cancel, "smart-edit-cancel");
                gtk_widget_set_valign(cancel, GTK_ALIGN_CENTER);
                onClick(cancel, [] {
                    const std::string oid = g_editOid;
                    g_editOid.clear();
                    app().openPlaylist(oid);
                });
                adw_wrap_box_append(ADW_WRAP_BOX(bar->left), cancel);
                bar->chips.push_back(cancel);
            } else if (!f.empty() && (page == "albums" || page == "tracks")) {
                GtkWidget *smart = gtk_button_new_with_label("Create Smart Playlist");
                gtk_widget_add_css_class(smart, "flat");
                gtk_widget_set_valign(smart, GTK_ALIGN_CENTER);
                onClick(smart, [page] { smartPlaylist(page); });
                adw_wrap_box_append(ADW_WRAP_BOX(bar->left), smart);
                bar->chips.push_back(smart);
            }
        }
        if (bar->empty) {
            const std::string hint = emptyHint(page);
            adw_status_page_set_description(ADW_STATUS_PAGE(bar->empty), esc(hint.empty() ? bar->emptyBase : hint).c_str());
            PageScope sc(page);
            const std::string filter = jstr(view(), "filter");
            if (!filter.empty()) {
                static const std::map<std::string, std::string> nouns{{"albums", "albums"}, {"artists", "artists"}, {"composers", "composers"},
                                                                      {"works", "compositions"}, {"tracks", "tracks"}, {"tags", "tags"},
                                                                      {"genres", "genres"}, {"playlists", "playlists"}};
                auto it = nouns.find(page);
                adw_status_page_set_title(ADW_STATUS_PAGE(bar->empty), (it != nouns.end() ? "No " + it->second + " match \"" + filter + "\""
                                                                                            : "No matches for \"" + filter + "\"").c_str());
            } else if (hint.empty()) {
                // nothing narrows the view: an offline storage location (Roon's library.storage_offline), else the empty library
                bool offline = false;
                JsonArray *items = jarr(S().propObj("alerts"), "items");
                for (guint i = 0; i < jlen(items); ++i)
                    offline = offline || jstr(jat(items, i), "kind") == "storage";
                static const std::map<std::string, std::string> lib{{"albums", "albums"}, {"tracks", "tracks"}, {"works", "compositions"},
                                                                    {"artists", "artists"}, {"composers", "composers"}};
                auto it = lib.find(page);
                GtkWidget *btn = nullptr;
                if (offline) {
                    adw_status_page_set_title(ADW_STATUS_PAGE(bar->empty), "It looks like one of your Storage locations could be offline.");
                    adw_status_page_set_description(ADW_STATUS_PAGE(bar->empty), "Go to Storage settings and make sure everything is connected.");
                    btn = gtk_button_new_with_label("Storage");
                    onClick(btn, [] { openSettings("storage"); });
                } else if (it != lib.end()) {
                    adw_status_page_set_title(ADW_STATUS_PAGE(bar->empty), ("You don't have any " + it->second + " in your library").c_str());
                    btn = gtk_button_new_with_label("Add Music");
                    onClick(btn, [] { openAddMusicDialog(); });
                }
                if (btn) {
                    addClasses(btn, {"pill", "suggested-action"});
                    gtk_widget_set_halign(btn, GTK_ALIGN_CENTER);
                    gtk_widget_set_name(btn, "empty-library-action");
                }
                adw_status_page_set_child(ADW_STATUS_PAGE(bar->empty), btn);
            }
        }
    };
    S().watchMany(box, {"albumsView", "browserViews", "alerts"}, update);
    return box;
}

} // namespace loom::gtk::focus
