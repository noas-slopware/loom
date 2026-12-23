// Roon's Live Radio pages (radiobrowser.broo, internetradiodetails.broo): the browser with its sections ("Recently played",
// "Local stations", "Popular stations", "Categories"), the language picker, the sort dropdowns and the "More" pages, a category's
// page, a station's page (badges, categories, Website, Keywords, Description, Streams with "Make default"), and the Add station
// flow ("Live Radio browser" / "Manually add station", then "Enter station URL"). docs/ipc-protocol.md "Live Radio" and
// "Streaming catalogs and Live Radio pages".
#include "lists.h"
#include "../spacing.h"

#include "../menus.h"
#include "../shell.h"

#include <adwaita.h>

#include <algorithm>
#include <memory>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

std::vector<JsonObject *> rowsOf(const std::string &model)
{
    std::vector<JsonObject *> out;
    Model *m = S().model(model);
    for (int i = 0; i < m->count(); ++i)
        if (JsonObject *r = m->row(i))
            out.push_back(r);
    return out;
}

// Roon's sort dropdowns: Popularity / Name (/ Frequency) and the direction (client-side, remembered like radio_browse_*_sort).
struct Sort {
    std::string key = "popularity";
    bool flip = false;
};

Sort loadSort(const std::string &id)
{
    Sort s;
    gchar *k = g_key_file_get_string(app().state, "radio", ("sort_" + id).c_str(), nullptr);
    if (k)
        s.key = k;
    g_free(k);
    s.flip = g_key_file_get_boolean(app().state, "radio", ("flip_" + id).c_str(), nullptr);
    return s;
}

void saveSort(const std::string &id, const Sort &s)
{
    g_key_file_set_string(app().state, "radio", ("sort_" + id).c_str(), s.key.c_str());
    g_key_file_set_boolean(app().state, "radio", ("flip_" + id).c_str(), s.flip);
    app().saveState();
}

std::string freqOf(JsonObject *r)
{
    if (!jstr(r, "frequency").empty())
        return jstr(r, "frequency");
    return jstr(r, "detail");
}

std::vector<JsonObject *> sorted(std::vector<JsonObject *> rows, const Sort &s)
{
    if (s.key == "name")
        std::stable_sort(rows.begin(), rows.end(), [](JsonObject *a, JsonObject *b) { return lower(jstr(a, "title")) < lower(jstr(b, "title")); });
    else if (s.key == "frequency")
        std::stable_sort(rows.begin(), rows.end(), [](JsonObject *a, JsonObject *b) { return std::atof(freqOf(a).c_str()) < std::atof(freqOf(b).c_str()); });
    if (s.flip)
        std::reverse(rows.begin(), rows.end());
    return rows;
}

GtkWidget *sortDropdown(const std::string &id, bool frequency, std::function<void()> changed)
{
    auto sort = std::make_shared<Sort>(loadSort(id));
    GtkWidget *box = hbox(sp::toolbar);
    GtkWidget *sortLabel = label("Sort by", {"dim-label", "caption"});
    gtk_box_append(GTK_BOX(box), sortLabel);
    auto place = [sortLabel] { gtk_widget_set_visible(sortLabel, !windowCollapsed()); };   // a phone keeps the room for the title
    place();
    onCollapsedChanged(sortLabel, place);
    const char *const withFreq[] = {"Popularity", "Name", "Frequency", nullptr};
    const char *const plain[] = {"Popularity", "Name", nullptr};
    GtkWidget *dd = gtk_drop_down_new_from_strings(frequency ? withFreq : plain);
    gtk_widget_set_name(dd, ("radio-sort-" + id).c_str());
    gtk_drop_down_set_selected(GTK_DROP_DOWN(dd), sort->key == "name" ? 1 : sort->key == "frequency" && frequency ? 2 : 0);
    gtk_box_append(GTK_BOX(box), dd);
    GtkWidget *dir = iconButton(sort->flip ? "view-sort-ascending-symbolic" : "view-sort-descending-symbolic", "Reverse the order", {"flat", "circular"});
    gtk_widget_set_name(dir, ("radio-sort-dir-" + id).c_str());
    gtk_box_append(GTK_BOX(box), dir);
    on(dd, "notify::selected", [dd, sort, id, changed] {
        const guint i = gtk_drop_down_get_selected(GTK_DROP_DOWN(dd));
        sort->key = i == 1 ? "name" : i == 2 ? "frequency" : "popularity";
        saveSort(id, *sort);
        changed();
    });
    onClick(dir, [dir, sort, id, changed] {
        sort->flip = !sort->flip;
        gtk_button_set_icon_name(GTK_BUTTON(dir), sort->flip ? "view-sort-ascending-symbolic" : "view-sort-descending-symbolic");
        saveSort(id, *sort);
        changed();
    });
    return box;
}

// A station tile: the picture with a play button, the name and the place; a click opens the station's page.
GtkWidget *stationTile(JsonObject *r)
{
    // The same cell every other grid has (a cover that fills its column, play on hover, title and subtitle, the right-click menu). Roon's
    // station tile: a click plays the station's default stream (as the play button does), the name opens the station's page.
    CellOptions o{false, 168, true, "station"};
    o.open = [](JsonObject *row) { S().call("activateRow", J(row)); };
    o.titleOpen = [](JsonObject *row) { app().go("radiostation", {{"key", jstr(row, "key")}}); };
    o.placeholder = "loom-radio-symbolic";
    auto *cell = new AlbumCell(o);
    cell->onPlay = [](JsonObject *row) { S().call("activateRow", J(row)); };
    J row(r);   // its menu is the station's, whatever kind the row says
    row.set("kind", "station");
    cell->set(row.obj());
    return cell->widget();
}

// A category card (radio_category_mask): the picture with the name over it; opens the category's page.
GtkWidget *categoryCard(JsonObject *c)
{
    GtkWidget *ov = gtk_overlay_new();
    gtk_widget_add_css_class(ov, "mix-card");
    gtk_widget_set_overflow(ov, GTK_OVERFLOW_HIDDEN);
    GtkWidget *bg = cover(jstr(c, "image"), 400, CoverShape::Square, "loom-radio-symbolic");
    gtk_widget_set_size_request(bg, 200, 112);
    gtk_widget_set_halign(bg, GTK_ALIGN_FILL);   // the tile is as wide as its column (a phone gets one column): the picture fills it
    gtk_widget_set_valign(bg, GTK_ALIGN_FILL);
    gtk_overlay_set_child(GTK_OVERLAY(ov), bg);
    GtkWidget *scrim = vbox(0);
    gtk_widget_add_css_class(scrim, "mix-scrim");
    gtk_widget_set_can_target(scrim, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), scrim);
    GtkWidget *t = label(jstr(c, "title"), {"title-4"});
    gtk_widget_set_valign(t, GTK_ALIGN_END);
    setMargins(t, sp::m);
    gtk_widget_set_can_target(t, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), t);
    GtkWidget *stop = focusWrap(ov);
    const std::string key = jstr(c, "key"), title = jstr(c, "title");
    onActivate(stop, [key, title] { app().go("radiocategory", {{"key", key}, {"title", title}}); });
    return stop;
}

GtkWidget *tilesFlow()
{
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 12);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::cell);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::cell);
    return fb;
}

// One section of a radio page: heading, the sort dropdown, More, then a row of tiles (the first `limit`).
struct Section {
    GtkWidget *root = nullptr, *body = nullptr;
};

Section section(const std::string &title, GtkWidget *extra, std::function<void()> more)
{
    Section s;
    s.root = vbox(sp::m);
    // The heading with its controls on one line; on a phone the controls (radius, sort, More) go under the heading, so the section
    // is never wider than the window.
    GtkWidget *head = hbox(sp::m);
    GtkWidget *t = label(title, {"title-3"});
    gtk_widget_set_hexpand(t, TRUE);
    gtk_box_append(GTK_BOX(head), t);
    GtkWidget *ctrls = hbox(sp::toolbar);
    if (extra)
        gtk_box_append(GTK_BOX(ctrls), extra);
    if (more) {
        GtkWidget *b = gtk_button_new_with_label("More");
        addClasses(b, {"flat"});
        gtk_widget_set_hexpand(b, TRUE);
        gtk_widget_set_halign(b, GTK_ALIGN_END);
        onClick(b, more);
        gtk_box_append(GTK_BOX(ctrls), b);
    }
    if (gtk_widget_get_first_child(ctrls))
        gtk_box_append(GTK_BOX(head), ctrls);
    auto place = [head, t, ctrls] {
        const bool narrow = windowCollapsed() && gtk_widget_get_first_child(ctrls) && gtk_widget_get_next_sibling(gtk_widget_get_first_child(ctrls));
        gtk_orientable_set_orientation(GTK_ORIENTABLE(head), narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
        gtk_box_set_spacing(GTK_BOX(head), narrow ? sp::s : sp::m);
        gtk_widget_set_halign(t, GTK_ALIGN_FILL);
    };
    place();
    onCollapsedChanged(head, place);
    gtk_box_append(GTK_BOX(s.root), head);
    s.body = tilesFlow();
    gtk_box_append(GTK_BOX(s.root), s.body);
    return s;
}

void fillStations(GtkWidget *flow, const std::vector<JsonObject *> &rows, size_t limit)
{
    clearChildren(flow);
    for (size_t i = 0; i < rows.size() && i < limit; ++i)
        flowAppend(flow, stationTile(rows[i]));
}

// The browser's state: the languages picked (they filter Local stations; the language list is the Core's).
// SV-56: the pick is one for the whole station browser: the page, its sections and the category pages all send it
// (loomd's liveradio, localradio, radiocategories and radiocategory* take `languages`).
std::set<std::string> &radioLanguages()
{
    static std::set<std::string> s;
    return s;
}
Jv languagesArg()
{
    return Jv::strings(std::vector<std::string>(radioLanguages().begin(), radioLanguages().end()));
}

struct Browser {
    std::set<std::string> &languages = radioLanguages();
    int radius = 100;
    std::string filter;
};

const int kRadii[] = {25, 50, 100, 250, 500};

bool radiusKm()
{
    const char *lc = g_getenv("LC_MEASUREMENT") ? g_getenv("LC_MEASUREMENT") : g_getenv("LANG") ? g_getenv("LANG") : "en_US";
    return stateBool("radio", "km", !hasPrefix(lc, "en_US"));
}

// "Local stations radius": one entry per radius, the choice is remembered (radio_local_distance) and reloads the list
GtkWidget *radiusPicker(const std::shared_ptr<Browser> &b, std::function<void()> changed)
{
    GtkWidget *mb = gtk_menu_button_new();
    addClasses(mb, {"flat"});
    gtk_widget_set_name(mb, "radio-radius");
    const char *unit = radiusKm() ? " kilometer radius" : " mile radius";
    gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), (std::to_string(b->radius) + unit).c_str());
    GtkWidget *pop = gtk_popover_new();
    adaptivePopover(pop, "Local stations radius");
    GtkWidget *box = vbox(sp::xs);
    setMargins(box, sp::s);
    gtk_box_append(GTK_BOX(box), label("Local stations radius", {"heading"}));
    for (int r : kRadii) {
        GtkWidget *it = gtk_button_new_with_label((std::to_string(r) + unit).c_str());
        addClasses(it, {"flat"});
        gtk_widget_set_name(it, ("radio-radius-" + std::to_string(r)).c_str());
        onClick(it, [mb, pop, b, r, unit, changed] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            b->radius = r;
            g_key_file_set_integer(app().state, "radio", "radius", r);
            app().saveState();
            gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), (std::to_string(r) + unit).c_str());
            changed();
        });
        gtk_box_append(GTK_BOX(box), it);
    }
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    return mb;
}

bool matchesFilter(JsonObject *r, const std::string &f)
{
    if (f.empty())
        return true;
    const std::string n = lower(f);
    for (const char *k : {"title", "subtitle", "detail"})
        if (lower(jstr(r, k)).find(n) != std::string::npos)
            return true;
    return false;
}

std::vector<JsonObject *> filtered(const std::vector<JsonObject *> &rows, const std::string &f)
{
    std::vector<JsonObject *> out;
    for (JsonObject *r : rows)
        if (matchesFilter(r, f))
            out.push_back(r);
    return out;
}

void loadLocal(const Browser &b)
{
    S().call("loadList", J{{"name", "localradio"}, {"radius", b.radius}, {"languages", languagesArg()}});
    S().fetchRows("list:localradio", 0, 100);
}

void loadPopularAndCategories()
{
    S().call("loadList", J{{"name", "liveradio"}, {"ordering", "popular"}, {"languages", languagesArg()}});
    S().call("loadList", J{{"name", "radiocategories"}, {"languages", languagesArg()}});
    for (const char *id : {"list:liveradio", "list:radiocategories"})
        S().fetchRows(id, 0, 100);
}

// The world button and its popup: "Languages", "Reset", one entry per language.
GtkWidget *languagePicker(const std::shared_ptr<Browser> &b, std::function<void()> changed)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_widget_set_name(mb, "radio-languages");
    GtkWidget *content = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(content), "preferences-desktop-locale-symbolic");
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), content);
    GtkWidget *pop = gtk_popover_new();
    adaptivePopover(pop, "Languages");
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    auto label_ = [b, content] {
        std::string t;
        for (const auto &l : b->languages)
            t += (t.empty() ? "" : ", ") + l;
        adw_button_content_set_label(ADW_BUTTON_CONTENT(content), t.empty() ? "Languages" : t.c_str());
    };
    label_();
    auto fill = std::make_shared<std::function<void()>>();
    *fill = [pop, b, changed, label_, fill] {
        GtkWidget *box = vbox(sp::xs);
        setMargins(box, sp::s);
        GtkWidget *head = hbox(sp::s);
        GtkWidget *h = label("Languages", {"heading"});
        gtk_widget_set_hexpand(h, TRUE);
        gtk_box_append(GTK_BOX(head), h);
        GtkWidget *reset = gtk_button_new_with_label("Reset");
        addClasses(reset, {"flat"});
        gtk_widget_set_name(reset, "radio-languages-reset");
        onClick(reset, [b, changed, label_, fill] {
            b->languages.clear();
            label_();
            changed();
            (*fill)();
        });
        gtk_box_append(GTK_BOX(head), reset);
        gtk_box_append(GTK_BOX(box), head);
        JsonArray *arr = jarr(S().propObj("liveRadio"), "languages");
        for (guint i = 0; i < jlen(arr); ++i) {
            const std::string lang = jstrAt(arr, i);
            GtkWidget *cbx = gtk_check_button_new_with_label(lang.c_str());
            gtk_check_button_set_active(GTK_CHECK_BUTTON(cbx), b->languages.count(lang) > 0);
            gtk_widget_set_name(cbx, ("radio-lang-" + std::to_string(i)).c_str());
            on(cbx, "toggled", [cbx, lang, b, changed, label_] {
                if (gtk_check_button_get_active(GTK_CHECK_BUTTON(cbx)))
                    b->languages.insert(lang);
                else
                    b->languages.erase(lang);
                label_();
                changed();
            });
            gtk_box_append(GTK_BOX(box), cbx);
        }
        GtkWidget *sw = gtk_scrolled_window_new();
        gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 360);
        gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
        gtk_popover_set_child(GTK_POPOVER(pop), sw);
    };
    S().watch(pop, "liveRadio", [fill] { (*fill)(); });
    return mb;
}

// "Add station" (dialog_add_or_browse): "Live Radio browser" or "Manually add station".
void addOrBrowse()
{
    AdwDialog *d = adw_alert_dialog_new("Add station", nullptr);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "browse", "Live Radio browser", "manual", "Manually add station", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "manual", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_prefer_wide_layout(ADW_ALERT_DIALOG(d), TRUE);
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer) {
        if (g_strcmp0(resp, "browse") == 0)
            app().go("liveradio");
        else if (g_strcmp0(resp, "manual") == 0)
            openAddStationUrl();
    }), nullptr);
    app().present(d);
}

} // namespace

// --- Enter station URL (dialog_add_channel) ----------------------------------------------------------------------------------
void openAddStationUrl()
{
    S().call("liveRadioAddErrorClear");
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Enter station URL");
    adw_dialog_set_content_width(d, 480);
    adw_dialog_set_follows_content_size(d, TRUE);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    GtkWidget *add = gtk_button_new_with_label("Add station");
    gtk_widget_add_css_class(add, "suggested-action");
    gtk_widget_set_name(add, "addstation-save");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), add);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::m, sp::l, sp::l, sp::l);
    GtkWidget *banner = adw_banner_new("");
    adw_banner_set_button_label(ADW_BANNER(banner), "Close");
    on(banner, "button-clicked", [] { S().call("liveRadioAddErrorClear"); });
    gtk_box_append(GTK_BOX(box), banner);
    GtkWidget *text = label("Enter the URL of any internet radio stream in MP3, AAC, or FLAC format. You can also enter links to TuneIn stations");
    gtk_label_set_wrap(GTK_LABEL(text), TRUE);
    gtk_box_append(GTK_BOX(box), text);
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    GtkWidget *url = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(url), "URL");
    gtk_widget_set_name(url, "addstation-url");
    GtkWidget *paste = iconButton("edit-paste-symbolic", "Paste from clipboard", {"flat", "circular"});
    gtk_widget_set_valign(paste, GTK_ALIGN_CENTER);
    gtk_widget_set_name(paste, "addstation-paste");
    adw_entry_row_add_suffix(ADW_ENTRY_ROW(url), paste);
    gtk_list_box_append(GTK_LIST_BOX(list), url);
    gtk_box_append(GTK_BOX(box), list);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), box);
    adw_dialog_set_child(d, tv);
    onClick(paste, [url] {
        GdkClipboard *c = gtk_widget_get_clipboard(url);
        gdk_clipboard_read_text_async(c, nullptr, +[](GObject *src, GAsyncResult *res, gpointer w) {
            if (char *t = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(src), res, nullptr)) {
                gtk_editable_set_text(GTK_EDITABLE(w), t);
                g_free(t);
            }
            g_object_unref(G_OBJECT(w));
        }, g_object_ref(url));
    });
    onClick(cancel, [d] { adw_dialog_close(d); });
    auto submit = [url] {
        const std::string u = gtk_editable_get_text(GTK_EDITABLE(url));
        if (!u.empty()) {
            S().call("liveRadioStationAdd", J{{"url", u}});
            busySpinner("Adding...", "liveRadio");
        }
    };
    onClick(add, submit);
    on(url, "entry-activated", submit);
    adw_entry_row_set_activates_default(ADW_ENTRY_ROW(url), FALSE);
    // the closable error banner (liveRadio.addError); on success the editor opens in create mode
    S().watch(banner, "liveRadio", [banner, d] {
        JsonObject *lr = S().propObj("liveRadio");
        JsonObject *err = jobj(lr, "addError");
        adw_banner_set_title(ADW_BANNER(banner), jstr(err, "text").c_str());
        adw_banner_set_revealed(ADW_BANNER(banner), !jstr(err, "text").empty());
        JsonObject *ed = jobj(lr, "stationEdit");
        if (jstr(ed, "mode") == "create" && !g_object_get_data(G_OBJECT(d), "handed")) {
            g_object_set_data(G_OBJECT(d), "handed", GINT_TO_POINTER(1));
            adw_dialog_close(d);
            openStationEditor("");
        }
    });
    app().present(d);
}

// --- the browser ----------------------------------------------------------------------------------------------------------------
AdwNavigationPage *pageLiveRadioBrowser(const NavArgs &args)
{
    listsStyle();
    Page p = makePage(args, "Live Radio", {true, 1400});
    auto b = std::make_shared<Browser>();
    if (const int saved = g_key_file_get_integer(app().state, "radio", "radius", nullptr); saved > 0)
        b->radius = saved;
    GtkWidget *top = hbox(sp::m);
    GtkWidget *addLink = gtk_button_new_with_label("Add station");
    addClasses(addLink, {"flat"});
    gtk_widget_set_name(addLink, "radio-add-station");
    onClick(addLink, [] { addOrBrowse(); });
    GtkWidget *errorBox = vbox(sp::s);
    gtk_widget_set_name(errorBox, "radio-error");
    auto renderAll = std::make_shared<std::function<void()>>();
    gtk_box_append(GTK_BOX(top), languagePicker(b, [b, renderAll] {
        loadLocal(*b);
        loadPopularAndCategories();
        (*renderAll)();
    }));
    gtk_box_append(GTK_BOX(top), spacer());
    gtk_box_append(GTK_BOX(top), addLink);
    gtk_box_append(GTK_BOX(p.body), top);
    gtk_box_append(GTK_BOX(p.body), errorBox);
    Section recent = section("Recently played", nullptr, [] { app().go("radioall", {{"section", "recent"}, {"title", "Recently played"}}); });
    GtkWidget *localExtra = hbox(sp::s);
    gtk_box_append(GTK_BOX(localExtra), radiusPicker(b, [b] { loadLocal(*b); }));
    gtk_box_append(GTK_BOX(localExtra), sortDropdown("local", true, [renderAll] { (*renderAll)(); }));
    Section local = section("Local stations", localExtra, [] { app().go("radioall", {{"section", "local"}, {"title", "Local stations"}}); });
    Section popular = section("Popular stations", sortDropdown("popular", false, [renderAll] { (*renderAll)(); }),
                              [] { app().go("radioall", {{"section", "popular"}, {"title", "Popular stations"}}); });
    Section cats = section("Categories", nullptr, {});
    for (Section *s : {&recent, &local, &popular, &cats}) {
        gtk_box_append(GTK_BOX(p.body), s->root);
    }
    gtk_widget_set_name(recent.root, "radio-recent");
    gtk_widget_set_name(local.root, "radio-local");
    gtk_widget_set_name(popular.root, "radio-popular");
    gtk_widget_set_name(cats.root, "radio-categories");
    {
        GtkWidget *entry = delayedEntry("Filter", 250, [b, renderAll](const std::string &t) {
            b->filter = t;
            (*renderAll)();
        });
        gtk_widget_set_name(entry, "radio-filter");
        GtkWidget *clamp = adw_clamp_new();
        adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 420);
        adw_clamp_set_child(ADW_CLAMP(clamp), entry);
        GtkWidget *bar = gtk_search_bar_new();
        gtk_search_bar_set_child(GTK_SEARCH_BAR(bar), clamp);
        gtk_search_bar_connect_entry(GTK_SEARCH_BAR(bar), GTK_EDITABLE(entry));
        adw_toolbar_view_add_top_bar(p.toolbar, bar);
        GtkWidget *toggle = headerButton("loom-filter-symbolic", "Filter", "Filter (/)", true);
        gtk_widget_set_name(toggle, "radio-filter-toggle");
        adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), toggle);
        g_object_bind_property(toggle, "active", bar, "search-mode-enabled", GBindingFlags(G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE));
    }
    *renderAll = [b, recent, local, popular, cats, errorBox] {
        const auto rec = filtered(rowsOf("list:recentradio"), b->filter), loc = filtered(sorted(rowsOf("list:localradio"), loadSort("local")), b->filter),
                   pop = filtered(sorted(rowsOf("list:liveradio"), loadSort("popular")), b->filter), cat = filtered(rowsOf("list:radiocategories"), b->filter);
        fillStations(recent.body, rec, 12);
        gtk_widget_set_visible(recent.root, !rec.empty());
        fillStations(local.body, loc, 12);
        gtk_widget_set_visible(local.root, !loc.empty());
        fillStations(popular.body, pop, 12);
        gtk_widget_set_visible(popular.root, !pop.empty());
        clearChildren(cats.body);
        for (JsonObject *c : cat)
            flowAppend(cats.body, categoryCard(c));
        gtk_widget_set_visible(cats.root, !cat.empty());
        // NetworkError / NetworkTimeout: one error in place of the sections; a language pick with nothing: Roon's line
        clearChildren(errorBox);
        bool network = false;
        if (JsonObject *ms = S().propObj("modelStatus"))
            for (const char *id : {"list:liveradio", "list:localradio", "list:radiocategories", "list:recentradio"})
                network = network || jbool(jobj(ms, id), "network");
        if (network)
            gtk_box_append(GTK_BOX(errorBox), statusPage("network-offline-symbolic", "Live Radio is unavailable", "Please check your internet connection."));
        else if (!b->filter.empty() && rec.empty() && loc.empty() && pop.empty() && cat.empty())
            gtk_box_append(GTK_BOX(errorBox), statusPage("system-search-symbolic", "No stations match \"" + b->filter + "\"."));
        else if (!b->languages.empty() && loc.empty() && S().model("list:localradio")->known)
            gtk_box_append(GTK_BOX(errorBox), statusPage("system-search-symbolic", "No stations match the current focus"));
        for (GtkWidget *w : {recent.root, local.root, popular.root, cats.root})
            if (network)
                gtk_widget_set_visible(w, FALSE);
        gtk_widget_set_visible(errorBox, gtk_widget_get_first_child(errorBox) != nullptr);   // an empty box would still take a 24 px gap of the page
    };
    for (const char *id : {"list:liveradio", "list:localradio", "list:recentradio", "list:radiocategories"})
        S().watchModel(p.body, id, [renderAll](const ModelChange &) { (*renderAll)(); });
    S().watch(p.body, "modelStatus", [renderAll] { (*renderAll)(); }, false);
    (*renderAll)();
    if (!app().shot.out.empty())   // screenshot hooks: --key "|open=add-station" / "|open=add-station-url"
    {
        pageShotHooks()["add-station"] = []() -> GtkWidget * {
            openAddStation();
            return nullptr;
        };
        pageShotHooks()["add-station-url"] = []() -> GtkWidget * {
            openAddStationUrl();
            return nullptr;
        };
    }
    p.onShowing([b] {
        S().call("loadList", J{{"name", "recentradio"}});
        S().fetchRows("list:recentradio", 0, 100);
        S().call("liveRadioLanguages", J{{"radius", b->radius}});
        loadLocal(*b);
        loadPopularAndCategories();
    });
    g_object_set_data_full(G_OBJECT(p.page), "radio-browser", new std::shared_ptr<Browser>(b), +[](gpointer d) { delete static_cast<std::shared_ptr<Browser> *>(d); });
    return p.page;
}

// --- a section's "More" page (GMS_go_viewall:channel): the whole list with the section's sort -----------------------------------
AdwNavigationPage *pageRadioAll(const NavArgs &args)
{
    listsStyle();
    const std::string sec = args.get("section"), category = args.get("category");
    Page p = makePage(args, args.get("title"), {true, 1400});
    const std::string model = sec == "recent" ? "list:recentradio" : sec == "local" ? "list:localradio" : sec == "categorylocal" ? "list:radiocategorylocal"
                              : sec == "categorystations" ? "list:radiocategorystations" : "list:liveradio";
    const std::string sortId = sec == "local" || sec == "categorylocal" ? "local" : "popular";
    GtkWidget *flow = tilesFlow();
    gtk_widget_set_name(flow, "radioall-flow");
    auto render = [flow, model, sortId, sec] {
        auto rows = rowsOf(model);
        if (sec != "recent")
            rows = sorted(rows, loadSort(sortId));
        fillStations(flow, rows, rows.size());
    };
    if (sec != "recent")
        adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), sortDropdown(sortId, sortId == "local", render));
    // a spinner while the list loads (the page was bare); Roon has no words of its own for a list that came back empty, so that shows the
    // empty list as before
    GtkWidget *states = stateStack(flow, vbox(0));
    gtk_box_append(GTK_BOX(p.body), states);
    auto state = [states, model] {
        Model *m = S().model(model);
        stateSet(states, m->count() > 0 || (m->known && !m->loading) ? "content" : "loading");
    };
    S().watchModel(flow, model, [render, state](const ModelChange &) { render(); state(); });
    state();
    render();
    S().fetchRows(model, 0, 200);
    (void)category;
    return p.page;
}

// --- a category's page (component_internetradio_category_details) ------------------------------------------------------------------
AdwNavigationPage *pageRadioCategory(const NavArgs &args)
{
    listsStyle();
    const std::string key = args.get("key");
    Page p = makePage(args, args.get("title").empty() ? "Live Radio" : args.get("title"), {true, 1400});
    GtkWidget *desc = label("", {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(desc), TRUE);
    gtk_box_append(GTK_BOX(p.body), desc);
    GtkWidget *status = vbox(0);
    gtk_box_append(GTK_BOX(p.body), status);
    auto renderAll = std::make_shared<std::function<void()>>();
    Section local = section("Local stations", sortDropdown("local", true, [renderAll] { (*renderAll)(); }),
                            [key] { app().go("radioall", {{"section", "categorylocal"}, {"title", "Local stations"}, {"category", key}}); });
    Section cats = section("Categories", nullptr, {});
    auto stationsTitle = std::make_shared<std::string>("Stations");
    Section stations = section("Stations", sortDropdown("popular", false, [renderAll] { (*renderAll)(); }),
                               [key, stationsTitle] { app().go("radioall", {{"section", "categorystations"}, {"title", *stationsTitle}, {"category", key}}); });
    for (Section *s : {&local, &cats, &stations}) {
        gtk_box_append(GTK_BOX(p.body), s->root);
    }
    *renderAll = [p, local, cats, stations, desc, status, stationsTitle] {
        JsonObject *rc = S().propObj("radioCategory");
        clearChildren(status);
        gtk_widget_set_visible(status, jbool(rc, "failed"));   // an empty box would still take a section gap of the page
        if (jbool(rc, "failed")) {
            gtk_box_append(GTK_BOX(status), statusPage("dialog-error-symbolic", "Error loading category",
                                                        jbool(rc, "network") ? "Please check your internet connection." : ""));
            for (GtkWidget *w : {local.root, cats.root, stations.root})
                gtk_widget_set_visible(w, FALSE);
            return;
        }
        if (!jstr(rc, "name").empty())
            p.setTitle(jstr(rc, "name"));
        gtk_label_set_text(GTK_LABEL(desc), jstr(rc, "description").c_str());
        gtk_widget_set_visible(desc, !jstr(rc, "description").empty());
        if (!jstr(rc, "stationsTitle").empty())
            *stationsTitle = jstr(rc, "stationsTitle");
        const auto loc = sorted(rowsOf("list:radiocategorylocal"), loadSort("local"));
        const auto st = sorted(rowsOf("list:radiocategorystations"), loadSort("popular"));
        const auto ch = rowsOf("list:radiocategorychildren");
        fillStations(local.body, loc, 12);
        gtk_widget_set_visible(local.root, !loc.empty());
        clearChildren(cats.body);
        for (JsonObject *c : ch)
            flowAppend(cats.body, categoryCard(c));
        gtk_widget_set_visible(cats.root, !ch.empty());
        fillStations(stations.body, st, 12);
        gtk_widget_set_visible(stations.root, !st.empty());
    };
    for (const char *id : {"list:radiocategorylocal", "list:radiocategorystations", "list:radiocategorychildren"})
        S().watchModel(p.body, id, [renderAll](const ModelChange &) { (*renderAll)(); });
    S().watch(p.body, "radioCategory", [renderAll] { (*renderAll)(); });
    auto loadCategory = [key] {
        S().call("loadList", J{{"name", "radiocategorylocal"}, {"category", key}, {"ordering", "location"}, {"languages", languagesArg()}});
        S().call("loadList", J{{"name", "radiocategorychildren"}, {"category", key}, {"languages", languagesArg()}});
        S().call("loadList", J{{"name", "radiocategorystations"}, {"category", key}, {"languages", languagesArg()}});
        for (const char *id : {"list:radiocategorylocal", "list:radiocategorystations", "list:radiocategorychildren"})
            S().fetchRows(id, 0, 100);
    };
    // the same world button sits on the category page (popup_radio_language_region_picker)
    {
        auto b = std::make_shared<Browser>();
        GtkWidget *pick = languagePicker(b, loadCategory);
        gtk_widget_set_halign(pick, GTK_ALIGN_START);
        GtkWidget *bar = hbox(sp::toolbar);   // the page's toolbar row, as wide as the column (the browser's has Add station at its end)
        gtk_box_append(GTK_BOX(bar), pick);
        gtk_box_prepend(GTK_BOX(p.body), bar);
        g_object_set_data_full(G_OBJECT(pick), "browser", new std::shared_ptr<Browser>(b), +[](gpointer d) { delete static_cast<std::shared_ptr<Browser> *>(d); });
    }
    p.onShowing([key, loadCategory] {
        S().call("radioCategoryOpen", J{{"key", key}});
        S().call("liveRadioLanguages", J{{"radius", 100}});
        loadCategory();
    });
    onDestroy(p.widget(), [] { S().call("radioCategoryClose"); });
    return p.page;
}

// --- a station's page (component_internetradio_details) ------------------------------------------------------------------------
AdwNavigationPage *pageRadioStation(const NavArgs &args)
{
    listsStyle();
    const std::string key = args.get("key");
    Page p = makePage(args, "Station", {true, 1000});
    GtkWidget *holder = vbox(sp::l);
    gtk_box_append(GTK_BOX(p.body), holder);
    auto render = [p, holder] {
        clearChildren(holder);
        JsonObject *s = S().propObj("radioStation");
        if (!s || jbool(s, "loading")) {
            gtk_box_append(GTK_BOX(holder), spinnerPage());
            return;
        }
        if (jbool(s, "failed")) {
            JsonObject *e = jobj(s, "error");
            gtk_box_append(GTK_BOX(holder), statusPage("dialog-error-symbolic", jstr(e, "title").empty() ? "Error loading station" : jstr(e, "title"), jstr(e, "text")));
            return;
        }
        p.setTitle(jstr(s, "name"));
        // header: the picture, the name (long press copies it), band and place, the badges, Add to library and ⋯
        GtkWidget *head = hbox(sp::xl);
        gtk_box_append(GTK_BOX(head), cover(jstr(s, "image"), 180, CoverShape::Square, "loom-radio-symbolic", "large"));
        GtkWidget *col = vbox(sp::s);
        gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
        GtkWidget *name = label(jstr(s, "name"), {"title-1"});
        gtk_label_set_wrap(GTK_LABEL(name), TRUE);
        gtk_widget_set_name(name, "station-name");
        const std::string nm = jstr(s, "name");
        GtkGesture *lp = gtk_gesture_long_press_new();
        on(lp, "pressed", [name, nm] {
            gdk_clipboard_set_text(gtk_widget_get_clipboard(name), nm.c_str());
            app().toast("Copied to clipboard");
        });
        gtk_widget_add_controller(name, GTK_EVENT_CONTROLLER(lp));
        gtk_box_append(GTK_BOX(col), name);
        for (const char *f : {"frequencyBand", "location"})
            if (!jstr(s, f).empty())
                gtk_box_append(GTK_BOX(col), label(jstr(s, f), {"dim-label"}));
        GtkWidget *badges = hbox(sp::s);
        if (jbool(s, "explicit") || jbool(s, "isExplicit"))
            gtk_box_append(GTK_BOX(badges), label("Explicit", {"cell-badge"}));
        if (jbool(s, "adFree"))
            gtk_box_append(GTK_BOX(badges), label("Ad-free", {"cell-badge"}));
        gtk_box_append(GTK_BOX(col), badges);
        GtkWidget *actions = hbox(sp::s);
        const std::string oid = jstr(s, "oid");
        if (!jbool(s, "inLibrary") && S().feature("liveRadioEdit")) {
            GtkWidget *add = gtk_button_new_with_label("Add to library");
            addClasses(add, {"pill", "suggested-action"});
            gtk_widget_set_name(add, "station-add-library");
            onClick(add, [oid] { S().call("stationLibrary", J{{"oid", oid}, {"add", true}}); });
            gtk_box_append(GTK_BOX(actions), add);
        }
        GtkWidget *more = iconButton("view-more-symbolic", "More", {"circular"});
        gtk_widget_set_name(more, "station-more");
        const J hint{{"title", nm}, {"subtitle", jstr(s, "location")}, {"image", jstr(s, "image")}, {"stationKey", jstr(s, "key")}};
        onClick(more, [more, oid, hint] { openItemMenu(more, "station", oid, hint); });
        gtk_box_append(GTK_BOX(actions), more);
        gtk_box_append(GTK_BOX(col), actions);
        gtk_box_append(GTK_BOX(head), col);
        gtk_box_append(GTK_BOX(holder), head);
        // categories, Website, Keywords, Description
        JsonArray *cats = jarr(s, "categories");
        if (jlen(cats)) {
            GtkWidget *wb = adw_wrap_box_new();
            adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(wb), sp::s);
            for (guint i = 0; i < jlen(cats); ++i) {
                JsonObject *c = jat(cats, i);
                GtkWidget *cbtn = gtk_button_new_with_label(jstr(c, "title").c_str());
                addClasses(cbtn, {"pill-small"});
                const std::string ck = jstr(c, "key"), ct = jstr(c, "title");
                onClick(cbtn, [ck, ct] { app().go("radiocategory", {{"key", ck}, {"title", ct}}); });
                adw_wrap_box_append(ADW_WRAP_BOX(wb), cbtn);
            }
            gtk_box_append(GTK_BOX(holder), wb);
        }
        auto fact = [holder](const char *title, GtkWidget *value) {
            GtkWidget *box = vbox(sp::xs);
            gtk_box_append(GTK_BOX(box), label(title, {"heading"}));
            gtk_box_append(GTK_BOX(box), value);
            gtk_box_append(GTK_BOX(holder), box);
        };
        if (!jstr(s, "website").empty()) {
            const std::string url = jstr(s, "website");
            GtkWidget *l = markupLabel("<a href=\"" + esc(url) + "\">" + esc(url) + "</a>");
            g_signal_connect(l, "activate-link", cb(+[](GtkLabel *, const char *uri, gpointer) -> gboolean {
                app().openUri(uri);
                return TRUE;
            }), nullptr);
            fact("Website", l);
        }
        JsonArray *kw = jarr(s, "keywords");
        if (jlen(kw)) {
            std::string t;
            for (guint i = 0; i < jlen(kw); ++i)
                t += (i ? ", " : "") + jstrAt(kw, i);
            GtkWidget *l = label(t, {"dim-label"});
            gtk_label_set_wrap(GTK_LABEL(l), TRUE);
            fact("Keywords", l);
        }
        if (!jstr(s, "description").empty()) {
            GtkWidget *l = label(jstr(s, "description"));
            gtk_label_set_wrap(GTK_LABEL(l), TRUE);
            fact("Description", l);
        }
        // Streams: play, the format, the URL, "Default stream" or "Make default"
        JsonArray *streams = jarr(s, "streams");
        if (jlen(streams)) {
            gtk_box_append(GTK_BOX(holder), label("Streams", {"title-3"}));
            GtkWidget *list = boxedList();
            gtk_widget_set_name(list, "station-streams");
            for (guint i = 0; i < jlen(streams); ++i) {
                JsonObject *st = jat(streams, i);
                const std::string soid = jstr(st, "oid");
                GtkWidget *row = adw_action_row_new();
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(st, "format").c_str());
                std::string sub = jstr(st, "url");
                if (!jbool(st, "available", true))
                    sub += "\n" + (jstr(st, "unavailableText").empty() ? std::string("This stream is unavailable in your country") : jstr(st, "unavailableText"));
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
                GtkWidget *play = iconButton("media-playback-start-symbolic", "Play", {"flat", "circular"});
                gtk_widget_set_valign(play, GTK_ALIGN_CENTER);
                gtk_widget_set_name(play, ("stream-play-" + std::to_string(i)).c_str());
                gtk_widget_set_sensitive(play, jbool(st, "available", true));
                onClick(play, [soid] { S().call("radioStreamPlay", J{{"oid", soid}}); });
                adw_action_row_add_prefix(ADW_ACTION_ROW(row), play);
                if (jbool(st, "default")) {
                    adw_action_row_add_suffix(ADW_ACTION_ROW(row), label("Default stream", {"dim-label", "caption"}));
                } else {
                    GtkWidget *mk = gtk_button_new_with_label("Make default");
                    addClasses(mk, {"flat"});
                    gtk_widget_set_valign(mk, GTK_ALIGN_CENTER);
                    gtk_widget_set_name(mk, ("stream-default-" + std::to_string(i)).c_str());
                    onClick(mk, [soid] { S().call("radioStreamDefault", J{{"oid", soid}}); });
                    adw_action_row_add_suffix(ADW_ACTION_ROW(row), mk);
                }
                gtk_list_box_append(GTK_LIST_BOX(list), row);
            }
            gtk_box_append(GTK_BOX(holder), list);
        }
    };
    S().watch(holder, "radioStation", render);
    p.onShowing([key] { S().call("radioStationOpen", J{{"key", key}}); });
    if (!app().shot.out.empty())   // screenshot hook: --key "key=<k>|open=station-edit"
        pageShotHooks()["station-edit"] = [key]() -> GtkWidget * {
            openStationEditor(key);
            return nullptr;
        };
    onDestroy(p.widget(), [] { S().call("radioStationClose"); });
    return p.page;
}

void openAddStation() { addOrBrowse(); }

} // namespace loom::gtk
