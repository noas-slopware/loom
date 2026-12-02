// Roon's view-all pages over a list the opening page already holds (component_view_all_generic, _also_from,
// _collaboration_albums / _tracks, _performing_music_of, _related_artists, _in_their_prime, component_all_albums,
// component_artist_toptracks: GMS_go_viewall*, main.broo:1818-2047) and the Daily Mix page (component_mix_details).
#include "pages.h"
#include "../spacing.h"

#include "../menus.h"
#include "browse.h"
#include "detail_more.h"
#include "lists.h"
#include "table.h"

#include <adwaita.h>

#include <algorithm>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

// prop "<prop>" member path "a.b" (arrays by index not needed)
JsonNode *pathNode(JsonObject *root, const std::string &path)
{
    JsonNode *n = nullptr;
    JsonObject *o = root;
    size_t at = 0;
    while (o) {
        const size_t dot = path.find('.', at);
        const std::string k = path.substr(at, dot == std::string::npos ? std::string::npos : dot - at);
        n = jmember(o, k.c_str());
        if (dot == std::string::npos)
            return n;
        at = dot + 1;
        // an array member followed by an index ("discography.3.albums")
        if (JsonArray *arr = jarr(n); arr && at < path.size() && g_ascii_isdigit(path[at])) {
            const size_t d2 = path.find('.', at);
            const guint idx = guint(std::atoi(path.substr(at, d2 == std::string::npos ? std::string::npos : d2 - at).c_str()));
            JsonNode *el = idx < jlen(arr) ? json_array_get_element(arr, idx) : nullptr;
            if (d2 == std::string::npos)
                return el;
            o = jobj(el);
            at = d2 + 1;
            continue;
        }
        o = jobj(n);
    }
    return nullptr;
}

bool matches(JsonObject *row, const std::string &f)
{
    if (f.empty())
        return true;
    const std::string t = lower(jstr(row, "title") + " " + jstr(row, "name") + " " + jstr(row, "artist") + " " + jstr(row, "albumTitle"));
    return t.find(lower(f)) != std::string::npos;
}

} // namespace

// args: prop (artist | album | work), field (a member path), kind (albums | people | tracks | sections), title, subtitle,
// yearLabels ("1": serif year label per row, "In their prime")
AdwNavigationPage *pageViewAll(const NavArgs &args)
{
    Page p = makePage(args, args.get("title"));
    p.setTitle(args.get("title"), args.get("subtitle"));
    const std::string prop = args.get("prop"), field = args.get("field"), kind = args.get("kind");
    GtkWidget *filter = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(filter), "Filter");
    gtk_widget_set_name(filter, "viewall-filter");
    gtk_widget_set_halign(filter, GTK_ALIGN_START);
    gtk_widget_set_size_request(filter, 280, -1);
    gtk_box_append(GTK_BOX(p.body), filter);
    GtkWidget *holder = vbox(sp::l);
    gtk_box_append(GTK_BOX(p.body), holder);
    // "/" focuses the filter
    GtkEventController *keys = gtk_event_controller_key_new();
    g_signal_connect(keys, "key-pressed", cb(+[](GtkEventControllerKey *, guint key, guint, GdkModifierType, gpointer f) -> gboolean {
        if (key != GDK_KEY_slash)
            return FALSE;
        gtk_widget_grab_focus(GTK_WIDGET(f));
        return TRUE;
    }), filter);
    gtk_widget_add_controller(p.widget(), keys);
    auto render = [holder, filter, prop, field, kind, args] {
        clearChildren(holder);
        const std::string f = gtk_editable_get_text(GTK_EDITABLE(filter));
        JsonNode *node = pathNode(S().propObj(prop), field);
        JsonArray *rows = jarr(node);
        if (kind == "sections") {   // [{heading, people}] lists (Related artists)
            for (guint i = 0; i < jlen(rows); ++i) {
                JsonObject *s = jat(rows, i);
                JsonArray *people = jarr(s, "people");
                std::vector<JsonObject *> keep;
                for (guint k = 0; k < jlen(people); ++k)
                    if (matches(jat(people, k), f))
                        keep.push_back(jat(people, k));
                if (keep.empty())
                    continue;
                gtk_box_append(GTK_BOX(holder), label(jstr(s, "heading"), {"title-4"}));
                GtkWidget *fb = cellsFlow();
                CellOptions o;
                o.round = true;
                o.kind = "artist";
                o.size = 140;
                for (JsonObject *r : keep)
                    flowAppend(fb, albumCell(r, o));
                gtk_box_append(GTK_BOX(holder), fb);
            }
            return;
        }
        if (kind == "tracks") {
            GtkWidget *list = boxedList();
            for (guint i = 0; i < jlen(rows); ++i) {
                JsonObject *t = jat(rows, i);
                if (!matches(t, f))
                    continue;
                TrackRowOptions o;
                o.showCover = true;
                o.context = "tracks";
                const std::string oid = jstr(t, "oid");
                o.activate = [oid] { S().call("trackAction", J{{"oid", oid}, {"action", "now"}}); };
                gtk_list_box_append(GTK_LIST_BOX(list), trackRow(t, o));
            }
            gtk_box_append(GTK_BOX(holder), list);
            return;
        }
        std::vector<JsonObject *> keep;
        for (guint i = 0; i < jlen(rows); ++i)
            if (matches(jat(rows, i), f))
                keep.push_back(jat(rows, i));
        if (args.get("yearLabels") == "1") {
            // In their prime: one row per year with the year as a label
            std::string year;
            std::vector<JsonObject *> run;
            auto flush = [&] {
                if (run.empty())
                    return;
                gtk_box_append(GTK_BOX(holder), label(year, {"title-2"}));
                gtk_box_append(GTK_BOX(holder), albumFlow(run, 150));
                run.clear();
            };
            for (JsonObject *r : keep) {
                const std::string y = jstr(r, "year");
                if (y != year)
                    flush();
                year = y;
                run.push_back(r);
            }
            flush();
            return;
        }
        if (kind == "people") {
            GtkWidget *fb = cellsFlow();
            CellOptions o;
            o.round = true;
            o.kind = "artist";
            o.size = 140;
            o.open = composerPersonOpener(prop, field);
            for (JsonObject *r : keep)
                flowAppend(fb, albumCell(r, o));
            gtk_box_append(GTK_BOX(holder), fb);
            return;
        }
        gtk_box_append(GTK_BOX(holder), albumFlow(keep, 168));
        if (keep.empty())
            gtk_box_append(GTK_BOX(holder), statusPage("system-search-symbolic", f.empty() ? "Nothing here." : "No matches for \"" + f + "\""));
    };
    on(filter, "search-changed", render);
    S().watch(holder, prop, render);
    return p.page;
}

// ============================================================================================
// component_mix_details
// ============================================================================================
namespace {
void saveMixDialog(const std::string &oid)
{
    JsonObject *mix = S().propObj("mix");
    AdwDialog *d = adw_alert_dialog_new("Rename playlist", nullptr);
    GtkWidget *box = vbox(sp::s);
    GtkWidget *name = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(name), "Name");
    gtk_editable_set_text(GTK_EDITABLE(name), jstr(mix, "saveName").c_str());
    gtk_widget_set_name(name, "savemix-name");
    gtk_box_append(GTK_BOX(box), name);
    // the folder ("All playlists" is the root)
    GtkStringList *sl = gtk_string_list_new(nullptr);
    gtk_string_list_append(sl, "All playlists");
    auto folders = std::make_shared<std::vector<std::string>>(1, std::string());
    JsonArray *fs = S().propArr("playlistFolders");
    for (guint i = 0; i < jlen(fs); ++i) {
        gtk_string_list_append(sl, jstr(jat(fs, i), "name").c_str());
        folders->push_back(jstr(jat(fs, i), "id").empty() ? jstr(jat(fs, i), "oid") : jstr(jat(fs, i), "id"));
    }
    GtkWidget *row = hbox(sp::s);
    gtk_box_append(GTK_BOX(row), label("Select Folder", {"dim-label"}));
    GtkWidget *dd = gtk_drop_down_new(G_LIST_MODEL(sl), nullptr);
    gtk_widget_set_name(dd, "savemix-folder");
    gtk_widget_set_hexpand(dd, TRUE);
    gtk_box_append(GTK_BOX(row), dd);
    gtk_box_append(GTK_BOX(box), row);
    GtkWidget *err = label("", {"error"});
    gtk_widget_set_visible(err, FALSE);
    gtk_box_append(GTK_BOX(box), err);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), box);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "cancel", "Cancel");
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "save", "Save");
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "save", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    struct Ctx {
        std::string oid;
        GtkWidget *name, *dd, *err;
        std::shared_ptr<std::vector<std::string>> folders;
    };
    auto *c = new Ctx{oid, name, dd, err, folders};
    g_object_set_data_full(G_OBJECT(d), "ctx", c, +[](gpointer p) { delete static_cast<Ctx *>(p); });
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *, const char *r, gpointer p) {
        auto *c = static_cast<Ctx *>(p);
        if (g_strcmp0(r, "save") != 0)
            return;
        gchar *n = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(c->name))));
        const guint sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(c->dd));
        J a{{"oid", c->oid}, {"name", std::string(n)}};
        if (sel > 0 && sel < c->folders->size())
            a.set("folder", (*c->folders)[sel]);
        if (n[0] == 0)
            app().toast("Enter a valid name");
        else
            S().call("saveMix", a);
        g_free(n);
    }), c);
    app().present(d);
}
} // namespace

namespace {
const bool kShotHooks = [] {
    auto &h = pageShotHooks();
    h["mixpage"] = [] {
        app().go("mix", {{"oid", jstr(S().propObj("mix"), "oid")}});
        return (GtkWidget *)nullptr;
    };
    h["heyday"] = [] {
        app().go("viewall", {{"prop", "artist"}, {"field", "heyday.albums"}, {"kind", "albums"}, {"title", "In their prime"}, {"yearLabels", "1"}});
        return (GtkWidget *)nullptr;
    };
    h["related"] = [] {
        app().go("viewall", {{"prop", "artist"}, {"field", "related"}, {"kind", "sections"}, {"title", "Related artists"}});
        return (GtkWidget *)nullptr;
    };
    return true;
}();
} // namespace

namespace {
GtkWidget *mixClipped(GtkWidget *l)
{
    gtk_label_set_wrap(GTK_LABEL(l), FALSE);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    gtk_widget_set_hexpand(l, TRUE);
    return l;
}

void mixLinkInto(GtkWidget *l, const std::string &kind, const std::string &name, const std::string &key)
{
    linkLabelSet(l, key.empty() ? esc(name) : "<a href=\"" + esc(href(kind, key)) + "\">" + esc(name) + "</a>");
}

std::string mixArtist(JsonObject *r) { return jstr(r, "artist").empty() ? jstr(r, "subtitle") : jstr(r, "artist"); }
std::string mixAlbum(JsonObject *r) { return !jstr(r, "albumTitle").empty() ? jstr(r, "albumTitle") : !jstr(r, "album").empty() ? jstr(r, "album") : jstr(r, "detail"); }

// Roon's mix track list (DT-128): Title (cover, title), Artist and Album (links), Length (or "N parts"), More.
std::vector<TableColumn> mixColumns(const std::shared_ptr<bool> &narrow, std::function<void(GtkWidget *, JsonObject *)> menu)
{
    std::vector<TableColumn> cols;
    cols.push_back({"title", "Title", 0, true, false, [narrow]() {
        auto *c = new TableCell;
        GtkWidget *row = hbox(sp::m);
        setMargins(row, sp::s, sp::s, sp::s, sp::s);
        GtkWidget *art = cover("", 40, CoverShape::Square, "audio-x-generic-symbolic");
        gtk_widget_set_valign(art, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(row), art);
        GtkWidget *texts = vbox(sp::xs);
        gtk_widget_set_valign(texts, GTK_ALIGN_CENTER);
        gtk_widget_set_hexpand(texts, TRUE);
        GtkWidget *title = mixClipped(label(""));
        GtkWidget *sub = mixClipped(label("", {"dim-label", "caption"}));
        gtk_box_append(GTK_BOX(texts), title);
        gtk_box_append(GTK_BOX(texts), sub);
        gtk_box_append(GTK_BOX(row), texts);
        c->root = row;
        auto update = [c, sub, narrow] {
            const std::string a = mixArtist(c->row), b = mixAlbum(c->row);
            const std::string s = a.empty() ? b : b.empty() ? a : a + " · " + b;
            gtk_label_set_text(GTK_LABEL(sub), s.c_str());
            gtk_widget_set_visible(sub, *narrow && !s.empty());   // the columns say it on a wide window
        };
        c->bind = [c, art, title, update](JsonObject *r, guint) {
            coverSetKey(art, jstr(r, "image"));
            gtk_label_set_text(GTK_LABEL(title), jstr(r, "title").c_str());
            gtk_widget_set_tooltip_text(title, jstr(r, "title").c_str());
            update();
        };
        c->refresh = update;
        return c;
    }});
    cols.push_back({"artist", "Artist", 240, false, false, []() {
        auto *c = new TableCell;
        GtkWidget *l = mixClipped(linkLabel("", {"dim-label"}));
        c->root = l;
        c->bind = [l](JsonObject *r, guint) { mixLinkInto(l, "artist", mixArtist(r), jstr(r, "artistKey")); };
        return c;
    }});
    cols.push_back({"album", "Album", 240, false, false, []() {
        auto *c = new TableCell;
        GtkWidget *l = mixClipped(linkLabel("", {"dim-label"}));
        c->root = l;
        c->bind = [l](JsonObject *r, guint) { mixLinkInto(l, "album", mixAlbum(r), jstr(r, "albumKey")); };
        return c;
    }});
    cols.push_back({"length", "Length", 72, false, false, []() {
        auto *c = new TableCell;
        GtkWidget *l = label("", {"dim-label", "numeric"}, 1.0f);
        gtk_widget_set_margin_end(l, sp::s);
        c->root = l;
        c->bind = [l](JsonObject *r, guint) {
            std::string t = jstr(r, "trailing");   // "N parts" for a multi-part performance
            if (t.empty() && jnum(r, "length") > 0)
                t = fmtTime(jnum(r, "length"));
            gtk_label_set_text(GTK_LABEL(l), t.c_str());
        };
        return c;
    }});
    cols.push_back({"more", "", 56, false, false, [menu]() {
        auto *c = new TableCell;
        GtkWidget *b = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
        c->root = b;
        onClick(b, [c, b, menu] {
            if (c->row)
                menu(b, c->row);
        });
        c->bind = [b](JsonObject *r, guint) { gtk_widget_set_visible(b, r && !jstr(r, "oid").empty()); };   // a row without an object has no menu
        return c;
    }});
    return cols;
}
} // namespace

AdwNavigationPage *pageMix(const NavArgs &args)
{
    Page p = makePage(args, "Daily Mix");
    const std::string oid = args.get("oid");
    GtkWidget *holder = vbox(sp::l);
    gtk_box_append(GTK_BOX(p.body), holder);
    // DT-128: the tracks under Roon's column labels "Title", "Artist", "Album", "Length", in columns that line up with them (a phone's
    // rows are two lines, title over artist and album, without the labels).
    auto narrow = std::make_shared<bool>(false);
    auto menu = [](GtkWidget *anchor, JsonObject *r) {
        if (r && !jstr(r, "oid").empty())   // as the list had it: a row without an object has no menu
            trackMenuFor(anchor, r, "mix");
    };
    Table table = tableNew("list:mixItems", mixColumns(narrow, menu), [oid](JsonObject *r, guint) {
        // a tap plays the mix from this row (PlayMix from_index), as Roon's `from_mix=` / `from_mixitem=`
        if (jhas(r, "index"))
            S().call("playHome", J{{"kind", "mix"}, {"oid", oid}, {"how", "now"}, {"from", jint(r, "index", 0)}});
        else
            S().call("trackAction", J{{"oid", jstr(r, "oid")}, {"action", "now"}});
    });
    tableSetContext(table, menu);
    GtkWidget *tracks = table.scroller;
    gtk_widget_set_name(table.view, "mix-items");
    gtk_widget_remove_css_class(table.view, "page-block");   // it sits in the page body, which has the gutter already
    gtk_widget_set_size_request(tracks, -1, 480);
    gtk_widget_set_visible(tracks, FALSE);
    gtk_box_append(GTK_BOX(p.body), tracks);
    p.onLayout(table.view, [table, narrow](bool n) {
        *narrow = n;
        tableSetVisible(table, "artist", !n);
        tableSetVisible(table, "album", !n);
        tableShowHeader(table, !n);
        tableRefresh(table);
    });
    p.onShowing([oid] { S().call("openMix", J{{"oid", oid}}); });
    onDestroy(holder, [] { S().call("mixClear"); });
    auto build = std::make_shared<std::function<void()>>();
    *build = [p, holder, oid, tracks] {
        clearChildren(holder);
        gtk_widget_set_visible(tracks, FALSE);
        JsonObject *m = S().propObj("mix");
        if (!m || (jstr(m, "oid") != oid && !jstr(m, "oid").empty()) || jbool(m, "loading")) {
            gtk_box_append(GTK_BOX(holder), spinnerPage());
            return;
        }
        if (!jstr(m, "error").empty()) {
            gtk_box_append(GTK_BOX(holder), statusPage("dialog-warning-symbolic", jstr(m, "error")));
            return;
        }
        p.setTitle(jstr(m, "title"), "Daily Mix");
        // a phone: the cover above the texts, smaller, so the hero is never wider than the window
        const bool narrow = windowCollapsed();
        GtkWidget *hero = narrow ? vbox(sp::m) : hbox(sp::xl);
        GtkWidget *art = cover(jstr(m, "image"), narrow ? 160 : 220, CoverShape::Square, "loom-playlist-symbolic", "large");
        gtk_widget_set_halign(art, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(hero), art);
        GtkWidget *info = vbox(sp::s);
        gtk_widget_set_valign(info, GTK_ALIGN_END);
        gtk_widget_set_hexpand(info, TRUE);
        gtk_box_append(GTK_BOX(info), label("DAILY MIX", {"caption-heading", "accent"}));
        GtkWidget *t = label(jstr(m, "title"), {"hero-title"});
        gtk_label_set_wrap(GTK_LABEL(t), TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(t), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_max_width_chars(GTK_LABEL(t), 1);
        gtk_box_append(GTK_BOX(info), t);
        std::string touch;
        JsonArray *ts = jarr(m, "touchstones");
        for (guint i = 0; i < jlen(ts); ++i) {
            const std::string n = jstr(jat(ts, i), "name").empty() ? jstrAt(ts, i) : jstr(jat(ts, i), "name");
            touch += (touch.empty() ? "" : ", ") + n;
        }
        if (!touch.empty()) {
            GtkWidget *tl = label(touch, {"dim-label"});
            gtk_label_set_wrap(GTK_LABEL(tl), TRUE);
            gtk_label_set_max_width_chars(GTK_LABEL(tl), 1);
            gtk_box_append(GTK_BOX(info), tl);
        }
        const gint64 n = jint(m, "trackCount", 0);
        std::string counts = jstr(m, "counts").empty() ? (n == 1 ? std::string("1 track") : std::to_string(n) + " tracks") : jstr(m, "counts");
        if (jint(m, "lengthSeconds", 0) > 0)
            counts += " / " + fmtLength(double(jint(m, "lengthSeconds", 0)));
        gtk_box_append(GTK_BOX(info), label(counts, {"dim-label"}));
        GtkWidget *btns = hbox(sp::s);
        gtk_box_append(GTK_BOX(btns), playSplit("mix", [oid](const std::string &how) { S().call("playHome", J{{"kind", "mix"}, {"oid", oid}, {"how", how}}); }));
        GtkWidget *save = gtk_button_new_with_label("Save");
        addClasses(save, {"pill"});
        gtk_widget_set_name(save, "mix-save");
        onClick(save, [oid] { saveMixDialog(oid); });
        gtk_box_append(GTK_BOX(btns), save);
        GtkWidget *more = iconButton("view-more-symbolic", "More", {"circular"});
        onClick(more, [more, oid] { openItemMenu(more, "mix", oid, J{{"title", jstr(S().propObj("mix"), "title")}}); });
        gtk_box_append(GTK_BOX(btns), more);
        gtk_box_append(GTK_BOX(info), btns);
        if (!jstr(m, "saveError").empty())
            gtk_box_append(GTK_BOX(info), label(jstr(m, "saveError"), {"error"}));
        gtk_box_append(GTK_BOX(hero), info);
        gtk_box_append(GTK_BOX(holder), hero);
        if (!jstr(m, "itemsError").empty())
            gtk_box_append(GTK_BOX(holder), label(jstr(m, "itemsError"), {"error"}));
        gtk_widget_set_visible(tracks, TRUE);
        S().ensureAll("list:mixItems");
    };
    S().watch(holder, "mix", [build] { (*build)(); });
    onCollapsedChanged(holder, [build] { (*build)(); });
    return p.page;
}

} // namespace loom::gtk
