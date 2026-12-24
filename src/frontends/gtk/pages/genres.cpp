// Genres (a tile mosaic with Roon's sort), a genre's page (DMS GenrePage.qml parity), its MORE
// grids and the genre editor.
#include "browse.h"
#include "../spacing.h"
#include "../selection.h"
#include "focus.h"

#include "../menus.h"

#include <algorithm>

namespace loom::gtk {

namespace {
Store &S() { return app().store; }

// ---------------------------------------------------------------------------------------------
// Genre editor (Roon's genre ⋯ > Edit…): Parent genre and Description, each from the metadata or
// custom. Save writes only what changed.
// ---------------------------------------------------------------------------------------------
struct Editor {
    std::string name;
    AdwDialog *dialog = nullptr;
    GtkWidget *save, *stack, *parentSource, *parentMeta, *parentPick, *descSource, *descMeta, *descText;
    std::vector<std::pair<std::string, std::string>> choices;   // {oid, name} behind parentPick
    bool seeded = false, pickSeeded = false;
};

GtkWidget *sourceRow(const char *title)
{
    GtkWidget *row = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    const char *items[] = {"From metadata", "Custom", nullptr};
    GtkStringList *m = gtk_string_list_new(items);
    adw_combo_row_set_model(ADW_COMBO_ROW(row), G_LIST_MODEL(m));
    g_object_unref(m);
    return row;
}

void editorLayout(Editor *e)
{
    const bool pc = adw_combo_row_get_selected(ADW_COMBO_ROW(e->parentSource)) == 1;
    const bool dc = adw_combo_row_get_selected(ADW_COMBO_ROW(e->descSource)) == 1;
    gtk_widget_set_visible(e->parentMeta, !pc);
    gtk_widget_set_visible(e->parentPick, pc);
    gtk_widget_set_visible(e->descMeta, !dc);
    gtk_widget_set_visible(GTK_WIDGET(g_object_get_data(G_OBJECT(e->descText), "frame")), dc);
}

void editorSync(Editor *e)
{
    JsonObject *ed = S().propObj("genreEdit");
    if (!ed || jstr(ed, "name") != e->name)
        return;
    const bool failed = jbool(ed, "failed");
    const bool ready = !failed && !jbool(ed, "loading") && jhas(ed, "parentMeta");
    gtk_stack_set_visible_child_name(GTK_STACK(e->stack), ready ? "form" : failed ? "failed" : "loading");
    gtk_widget_set_sensitive(e->save, ready);
    if (!ready)
        return;
    // parent choices
    JsonArray *choices = jarr(ed, "choices");
    std::vector<std::pair<std::string, std::string>> now;
    for (guint i = 0; i < jlen(choices); ++i)
        now.emplace_back(jstr(jat(choices, i), "oid"), jstr(jat(choices, i), "name"));
    if (now != e->choices || !e->seeded) {
        e->choices = now;
        GtkStringList *m = gtk_string_list_new(nullptr);
        gtk_string_list_append(m, "No parent");
        for (const auto &c : now)
            gtk_string_list_append(m, c.second.c_str());
        adw_combo_row_set_model(ADW_COMBO_ROW(e->parentPick), G_LIST_MODEL(m));
        g_object_unref(m);
    }
    adw_action_row_set_subtitle(ADW_ACTION_ROW(e->parentMeta), jstr(ed, "parentMeta").empty() ? "No value" : jstr(ed, "parentMeta").c_str());
    adw_action_row_set_subtitle(ADW_ACTION_ROW(e->descMeta), esc(jstr(ed, "descriptionMeta").empty() ? "No value" : jstr(ed, "descriptionMeta")).c_str());
    if (!e->pickSeeded && !now.empty()) {
        e->pickSeeded = true;
        const std::string oid = jstr(ed, "parentEditOid");
        guint sel = 0;
        for (size_t i = 0; i < e->choices.size(); ++i)
            if (!oid.empty() && oid != "0" && e->choices[i].first == oid)
                sel = guint(i + 1);
        adw_combo_row_set_selected(ADW_COMBO_ROW(e->parentPick), sel);
    }
    if (!e->seeded) {
        e->seeded = true;
        adw_combo_row_set_selected(ADW_COMBO_ROW(e->parentSource), jbool(ed, "parentCustom") ? 1 : 0);
        adw_combo_row_set_selected(ADW_COMBO_ROW(e->descSource), jbool(ed, "descriptionCustom") ? 1 : 0);
        const std::string text = jbool(ed, "descriptionCustom") ? jstr(ed, "descriptionEdit") : jstr(ed, "descriptionMeta");
        gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(e->descText)), text.c_str(), -1);
        editorLayout(e);
    }
}

} // namespace

void openGenreEditor(const std::string &name, const std::string &oid)
{
    if (true) { openGenreEditorRoon(name, oid); return; }   // dialog_genre_edit (pickers2.cpp); the form below is the older one
    S().call("loadGenreEdit", oid.empty() ? J{{"name", name}} : J{{"oid", oid}});
    auto *e = new Editor;
    e->name = name;
    AdwDialog *d = adw_dialog_new();
    e->dialog = d;
    adw_dialog_set_title(d, "Genres editor");
    adw_dialog_set_content_width(d, 520);
    adw_dialog_set_follows_content_size(d, TRUE);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    e->save = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(e->save, "suggested-action");
    gtk_widget_set_sensitive(e->save, FALSE);
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), e->save);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(hb), adw_window_title_new("Genres editor", name.c_str()));
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);

    e->stack = gtk_stack_new();
    gtk_stack_add_named(GTK_STACK(e->stack), spinnerPage(), "loading");
    gtk_stack_add_named(GTK_STACK(e->stack), statusPage("dialog-warning-symbolic", "Roon didn't send this genre's details."), "failed");
    GtkWidget *form = vbox(sp::l);
    setMargins(form, sp::l, sp::l, sp::l, sp::l);

    GtkWidget *g1 = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g1), "Parent genre");
    e->parentSource = sourceRow("Value");
    e->parentMeta = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(e->parentMeta), "From metadata");
    e->parentPick = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(e->parentPick), "Parent");
    for (GtkWidget *r : {e->parentSource, e->parentMeta, e->parentPick})
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), r);
    gtk_box_append(GTK_BOX(form), g1);

    GtkWidget *g2 = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g2), "Description");
    e->descSource = sourceRow("Value");
    e->descMeta = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(e->descMeta), "From metadata");
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(e->descMeta), 8);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), e->descSource);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), e->descMeta);
    gtk_box_append(GTK_BOX(form), g2);
    e->descText = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(e->descText), GTK_WRAP_WORD_CHAR);
    setMargins(e->descText, sp::m);
    gtk_accessible_update_property(GTK_ACCESSIBLE(e->descText), GTK_ACCESSIBLE_PROPERTY_LABEL, "Custom description", -1);
    GtkWidget *frame = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(frame), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(frame), 160);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(frame), 260);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(frame), TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(frame), e->descText);
    gtk_widget_add_css_class(frame, "card");
    gtk_box_append(GTK_BOX(form), frame);
    g_object_set_data(G_OBJECT(e->descText), "frame", frame);
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll), 560);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), form);
    gtk_stack_add_named(GTK_STACK(e->stack), scroll, "form");
    gtk_stack_set_visible_child_name(GTK_STACK(e->stack), "loading");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), e->stack);
    adw_dialog_set_child(d, tv);

    on(e->parentSource, "notify::selected", [e] { editorLayout(e); });
    on(e->descSource, "notify::selected", [e] { editorLayout(e); });
    onClick(cancel, [d] { adw_dialog_close(d); });
    onClick(e->save, [e] {
        const bool pc = adw_combo_row_get_selected(ADW_COMBO_ROW(e->parentSource)) == 1;
        const bool dc = adw_combo_row_get_selected(ADW_COMBO_ROW(e->descSource)) == 1;
        const guint pick = adw_combo_row_get_selected(ADW_COMBO_ROW(e->parentPick));
        GtkTextBuffer *buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(e->descText));
        GtkTextIter a, b;
        gtk_text_buffer_get_bounds(buf, &a, &b);
        gchar *text = gtk_text_buffer_get_text(buf, &a, &b, FALSE);
        S().call("saveGenreEdit", J{{"parentCustom", pc},
                                    {"parentOid", pick > 0 && pick <= e->choices.size() ? e->choices[pick - 1].first : std::string()},
                                    {"descriptionCustom", dc},
                                    {"description", std::string(text)}});
        g_free(text);
        adw_dialog_close(e->dialog);
    });
    S().watch(e->stack, "genreEdit", [e] { editorSync(e); });
    g_object_weak_ref(G_OBJECT(d), +[](gpointer p, GObject *) { delete static_cast<Editor *>(p); }, e);
    editorLayout(e);
    app().present(d);
}

namespace {
// ---------------------------------------------------------------------------------------------
// the Genres page and the MORE grids
// ---------------------------------------------------------------------------------------------
Page tilePage(const NavArgs &args, const std::string &title, const std::string &modelId, const std::string &noun, GtkWidget *view, GtkWidget *empty,
              std::function<void()> load, GtkWidget *topBar)
{
    Page p = makePage(args, title, {false, 0});
    if (topBar)
        adw_toolbar_view_add_top_bar(p.toolbar, topBar);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), view);
    if (GtkWidget *vp = gtk_widget_get_ancestor(view, GTK_TYPE_VIEWPORT))
        gtk_scrollable_set_vscroll_policy(GTK_SCROLLABLE(vp), GTK_SCROLL_NATURAL);
    GtkWidget *stack = stateStack(sw, empty);
    p.setContent(stack, GTK_SCROLLED_WINDOW(sw));
    auto update = [p, stack, modelId, title, noun](const ModelChange &) {
        Model *m = S().model(modelId);
        stateSet(stack, m->count() > 0 ? "content" : (m->known && !m->loading) ? "empty" : "loading");
        p.setTitle(title, m->known ? fmtThousands(std::max(m->total, m->count())) + " " + noun : "");
    };
    S().watchModel(stack, modelId, update);
    update({});
    p.onShowing(load);
    return p;
}

// Description clamped to a few lines with Read more.
GtkWidget *description(const std::string &text, bool open, std::function<void()> toggle)
{
    GtkWidget *card = vbox(sp::s);
    gtk_widget_add_css_class(card, "card");
    setMargins(card, 0);
    GtkWidget *inner = vbox(sp::s);
    setMargins(inner, sp::l);
    GtkWidget *l = label(text, {"editorial-body"});
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    gtk_label_set_lines(GTK_LABEL(l), open ? -1 : 3);
    gtk_label_set_ellipsize(GTK_LABEL(l), open ? PANGO_ELLIPSIZE_NONE : PANGO_ELLIPSIZE_END);
    gtk_box_append(GTK_BOX(inner), l);
    if (open || text.size() > 200 || text.find('\n') != std::string::npos) {
        GtkWidget *b = gtk_button_new_from_icon_name(open ? "pan-up-symbolic" : "pan-down-symbolic");
        gtk_widget_set_tooltip_text(b, open ? "Show less" : "Show more");
        gtk_widget_set_name(b, "genre-description-toggle");
        addClasses(b, {"flat", "circular"});
        gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
        onClick(b, toggle);
        gtk_box_append(GTK_BOX(inner), b);
    }
    gtk_box_append(GTK_BOX(card), inner);
    return card;
}

struct GenreState {
    Page p;
    std::string name;
    bool built = false, narrow = false, descOpen = false;
    std::unique_ptr<Slots> head, rest;
};
using GenreP = std::shared_ptr<GenreState>;

JsonObject *genreNow(const GenreP &st)
{
    JsonObject *g = S().propObj("genre");
    return g && jstr(g, "name") == st->name ? g : nullptr;
}

GtkWidget *genreMenu(const std::string &name, const std::string &oid)
{
    // Roon's genre menu (Add to tag, Edit...): the item menu of the open genre
    GtkWidget *mb = iconButton("view-more-symbolic", "More", {"circular"});
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_widget_set_name(mb, "genre-more");
    gtk_widget_set_sensitive(mb, !oid.empty());   // the menu is about that genre object
    onClick(mb, [mb, name, oid] { openItemMenu(mb, "genre", oid, J{{"title", name}, {"subtitle", "Genre"}, {"context", "grid"}}); });
    return mb;
}

GtkWidget *buildGenreHero(const GenreP &st, JsonObject *g)
{
    const bool loading = !g || jbool(g, "loading");
    const bool missing = jbool(g, "missing");
    HeroSpec h;
    h.name = st->name;
    if (!loading && !missing) {
        const gint64 a = jint(g, "albumCount", 0), r = jint(g, "artistCount", 0);
        if (a > 0)
            h.meta = std::to_string(a) + (a == 1 ? " album" : " albums");
        if (r > 0)
            h.meta += (h.meta.empty() ? "" : " · ") + std::to_string(r) + (r == 1 ? " artist" : " artists");
        h.banner = jstr(g, "image");
        const std::string parent = jstr(g, "parent");
        if (!parent.empty())
            h.eyebrowMarkup = "Subgenre of <a href=\"" + esc(href("genre", parent)) + "\">" + esc(parent) + "</a>";
        const std::string name = st->name, goid = jstr(g, "oid");
        h.buttons = [name, goid](bool onImage) {
            GtkWidget *buttons = adw_wrap_box_new();
            adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(buttons), sp::s);
            adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(buttons), sp::s);
            adw_wrap_box_append(ADW_WRAP_BOX(buttons), playSplit("genre", [name](const std::string &how) { S().call("playGenre", J{{"name", name}, {"how", how}}); }));
            GtkWidget *more = genreMenu(name, goid);
            if (onImage)
                gtk_widget_add_css_class(more, "osd");
            adw_wrap_box_append(ADW_WRAP_BOX(buttons), more);
            return buttons;
        };
    }
    return heroBanner(h, st->narrow);
}

void updateGenre(const GenreP &st)
{
    JsonObject *g = genreNow(st);
    if (!g)
        return;
    if (!st->built) {
        st->built = true;
        GtkWidget *holder = GTK_WIDGET(g_object_get_data(G_OBJECT(st->p.page), "holder"));
        gtk_widget_set_visible(GTK_WIDGET(g_object_get_data(G_OBJECT(st->p.page), "loading")), FALSE);
        gtk_widget_set_visible(holder, TRUE);
        st->head = std::make_unique<Slots>(holder);
        st->head->add([st] { return sigOf(genreNow(st), {"image", "parent", "albumCount", "artistCount", "loading", "missing"}) + (st->narrow ? "n" : "w"); },
                      [st]() -> GtkWidget * { return buildGenreHero(st, genreNow(st)); });
        st->head->add([st] { return sigOf(genreNow(st), {"missing"}); }, [st]() -> GtkWidget * {
            if (!jbool(genreNow(st), "missing"))
                return nullptr;
            return statusPage("media-optical-cd-audio-symbolic", "The genre \"" + st->name + "\" was not found in your library.",
                              "It may have existed in the past, but your library no longer has any " + st->name + ".");
        });
        st->head->add([st] { return sigOf(genreNow(st), {"description"}) + (st->descOpen ? "o" : "c"); }, [st]() -> GtkWidget * {
            const std::string text = jstr(genreNow(st), "description");
            if (text.empty())
                return nullptr;
            return description(text, st->descOpen, [st] {
                st->descOpen = !st->descOpen;
                st->head->refresh();
            });
        });
        // LB-80 genre_library: two tiles. The first builds an album Focus with this genre and opens My Albums, the second the same for Artists.
        const std::string name = st->name;
        {
            GtkWidget *tiles = hbox(sp::m);
            gtk_box_set_homogeneous(GTK_BOX(tiles), TRUE);   // two halves of one width, whatever their labels
            gtk_widget_set_name(tiles, "genre-library-tiles");
            auto stack = [tiles] {   // a phone: one above the other, each with its whole name
                gtk_orientable_set_orientation(GTK_ORIENTABLE(tiles), windowCollapsed() ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
            };
            stack();
            onCollapsedChanged(tiles, stack);
            auto tile = [&](const char *title, const char *icon, const char *id, std::function<void()> fn) {
                GtkWidget *b = gtk_button_new();
                addClasses(b, {"card"});
                gtk_widget_set_hexpand(b, TRUE);
                gtk_widget_set_name(b, id);
                GtkWidget *in = hbox(sp::m);
                setMargins(in, sp::m);
                gtk_box_append(GTK_BOX(in), gtk_image_new_from_icon_name(icon));
                GtkWidget *l = label(title, {"heading"}, 0.0f);
                gtk_widget_set_hexpand(l, TRUE);
                gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);   // two halves of a phone's width: the words give way, not the page
                gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
                gtk_widget_set_tooltip_text(b, title);
                gtk_box_append(GTK_BOX(in), l);
                gtk_box_append(GTK_BOX(in), gtk_image_new_from_icon_name("go-next-symbolic"));
                gtk_button_set_child(GTK_BUTTON(b), in);
                onClick(b, std::move(fn));
                gtk_box_append(GTK_BOX(tiles), b);
            };
            const J focus = J{{"column", "genres"}, {"id", name}, {"text", name}, {"exclude", false}};
            tile("Albums in your library", "media-optical-cd-audio-symbolic", "genre-library-albums", [name, focus] {
                S().setProp("albumsView", J{{"focus", Jv::array({focus})}, {"favorites", false}, {"filter", ""}});
                app().go("albums");
            });
            tile("Artists in your library", "avatar-default-symbolic", "genre-library-artists", [name, focus] {
                S().call("browserView", J{{"page", "artists"}, {"view", J{{"focus", Jv::array({focus})}, {"favorites", false}, {"filter", ""}}}});
                app().go("artists");
            });
            gtk_box_append(GTK_BOX(holder), tiles);
        }
        // The same library queries as the MORE grids, as shelves of the first albums and artists.
        auto libShelf = [holder, name](const char *title, const std::string &model, bool round, std::function<void()> more) {
            Shelf s = shelf(title, more);
            gtk_box_append(GTK_BOX(holder), s.root);
            auto fill = [s, model, round](const ModelChange &) {
                Model *m = S().model(model);
                s.clear();
                for (int i = 0; i < std::min(m->count(), 24); ++i)
                    if (JsonObject *r = m->row(i))
                        s.add(albumCell(r, round ? CellOptions{true, 150, false, "artist"} : CellOptions{false, 168, true, "album"}));
                S().ensureRows(model, 0, 24);
                gtk_widget_set_visible(s.root, m->count() > 0);
            };
            S().watchModel(s.root, model, fill);
            fill({});
        };
        libShelf("Albums in your library", "library:genreAlbums", false, [name] { app().go("genrealbums", {{"name", name}}); });
        libShelf("Artists in your library", "library:genreArtists", true, [name] { app().go("genreartists", {{"name", name}}); });

        st->rest = std::make_unique<Slots>(holder);
        st->rest->add([st] { return sigOf(genreNow(st), {"newReleases"}); },
                      [st]() -> GtkWidget * { return releasesShelf("New releases for fans of " + st->name, jarr(genreNow(st), "newReleases")); });
        st->rest->add([st] { return sigOf(genreNow(st), {"recommended"}); },
                      [st]() -> GtkWidget * { return releasesShelf("Recommended albums", jarr(genreNow(st), "recommended")); });
        st->rest->add([st] { return sigOf(genreNow(st), {"recommendedArtists"}); },
                      [st]() -> GtkWidget * { return peopleShelf("Recommended artists", jarr(genreNow(st), "recommendedArtists")); });
        st->rest->add([st] { return sigOf(genreNow(st), {"topComposers"}); },
                      [st]() -> GtkWidget * { return peopleShelf("Top composers", jarr(genreNow(st), "topComposers")); });
        st->rest->add([st] { return sigOf(genreNow(st), {"worksByForm"}); }, [st]() -> GtkWidget * {
            JsonArray *forms = jarr(genreNow(st), "worksByForm");
            if (!jlen(forms))
                return nullptr;
            GtkWidget *box = vbox(sp::xl);
            for (guint i = 0; i < jlen(forms); ++i) {
                JsonObject *f = jat(forms, i);
                JsonArray *works = jarr(f, "works");
                if (!jlen(works))
                    continue;
                const std::string title = jstr(f, "title").empty() ? std::string("Notable compositions") : jstr(f, "title");
                const std::string gname = st->name, idx = std::to_string(i);
                Shelf s = shelf(title, [gname, idx, title] { app().go("genreworks", {{"name", gname}, {"form", idx}, {"title", title}}); });
                gtk_widget_set_name(s.root, "genre-notable-compositions");
                for (guint k = 0; k < jlen(works); ++k)
                    s.add(albumCell(jat(works, k), CellOptions{false, 150, false, "work"}));
                gtk_box_append(GTK_BOX(box), s.root);
            }
            return box;
        });
        st->rest->add([st] { return sigOf(genreNow(st), {"stations"}) + (st->narrow ? "n" : "w"); }, [st]() -> GtkWidget * {
            JsonArray *rows = jarr(genreNow(st), "stations");
            if (jlen(rows) == 0)
                return nullptr;
            GtkWidget *box = vbox(sp::m);
            gtk_box_append(GTK_BOX(box), label("Popular stations", {"title-4"}));
            GtkWidget *fb = gtk_flow_box_new();
            gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
            gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
            gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), st->narrow ? 1 : 3);
            gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::cell);
            gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::cell);
            for (guint i = 0; i < jlen(rows); ++i) {
                JsonObject *r = jat(rows, i);
                GtkWidget *b = gtk_button_new();
                gtk_widget_add_css_class(b, "card");
                gtk_widget_set_size_request(b, 240, -1);
                GtkWidget *row = hbox(sp::m);
                setMargins(row, sp::s);
                gtk_box_append(GTK_BOX(row), cover(jstr(r, "image"), 56, CoverShape::Square, "loom-radio-symbolic"));
                GtkWidget *col = vbox(sp::xs);
                gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
                gtk_widget_set_hexpand(col, TRUE);
                for (auto [t, cls] : {std::pair{jstr(r, "title"), "heading"}, std::pair{jstr(r, "subtitle"), "dim-label"}}) {
                    GtkWidget *l = label(t, {cls});
                    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
                    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
                    gtk_box_append(GTK_BOX(col), l);
                }
                gtk_box_append(GTK_BOX(row), col);
                gtk_button_set_child(GTK_BUTTON(b), row);
                J rowCopy(r);
                onClick(b, [rowCopy] { S().call("activateRow", rowCopy); });
                flowAppend(fb, b);
            }
            gtk_box_append(GTK_BOX(box), fb);
            return box;
        });
        st->rest->add([st] { return sigOf(genreNow(st), {"subgenres"}) + jsonText(jmember(S().propObj("subgenreOrder"), "order")) + jsonText(jmember(S().propObj("subgenreOrder"), "ascending")); },
                      [st]() -> GtkWidget * {
            JsonArray *subs = jarr(genreNow(st), "subgenres");
            if (jlen(subs) == 0)
                return nullptr;
            JsonObject *ord = S().propObj("subgenreOrder");
            const bool byName = jstr(ord, "order") == "name";
            const bool asc = jmember(ord, "ascending") ? jbool(jmember(ord, "ascending")) : false;
            std::vector<std::array<std::string, 3>> rows;
            std::vector<std::pair<gint64, std::string>> keyed;
            for (guint i = 0; i < jlen(subs); ++i)
                keyed.emplace_back(jint(jat(subs, i), "albums", 0), jstr(jat(subs, i), "name"));
            std::vector<guint> idx(jlen(subs));
            for (guint i = 0; i < idx.size(); ++i)
                idx[i] = i;
            std::stable_sort(idx.begin(), idx.end(), [&](guint a, guint b) {
                int d = byName ? g_utf8_collate(keyed[a].second.c_str(), keyed[b].second.c_str())
                               : (keyed[a].first != keyed[b].first ? (keyed[a].first < keyed[b].first ? -1 : 1) : g_utf8_collate(keyed[a].second.c_str(), keyed[b].second.c_str()));
                return asc ? d < 0 : d > 0;
            });
            for (guint i : idx) {
                const gint64 n = keyed[i].first;
                rows.push_back({keyed[i].second, jstr(jat(subs, i), "image"), std::to_string(n) + (n == 1 ? " album" : " albums")});
            }
            GtkWidget *box = vbox(sp::m);
            OptionsButton *ob = optionsButton("Sort subgenres");
            OptionSection sec{"order", "", {{"Number of albums", "albums", !byName, asc ? 1 : 0}, {"Genre name", "name", byName, asc ? 1 : 0}}};
            ob->set(byName ? "By genre name" : "By number of albums", {sec});
            ob->onChosen = [byName, asc](const std::string &, const std::string &value) {
                const bool same = (value == "name") == byName;
                S().setSetting("subgenreOrder", Jv(J{{"order", value}, {"ascending", same ? !asc : value == "name"}}));
            };
            gtk_box_append(GTK_BOX(box), sectionHeader("Subgenres", ob->widget));
            TileGrid grid = tileGrid([](const std::string &n) { app().openGenre(n); });
            grid.set(rows);
            gtk_box_append(GTK_BOX(box), grid.widget);
            return box;
        });
    }
    st->p.setTitle(st->name);
    st->head->refresh();
    st->rest->refresh();
}
} // namespace

AdwNavigationPage *pageGenres(const NavArgs &args)
{
    GtkWidget *empty = statusPage("view-grid-symbolic", "We didn't find any genres in your library");
    auto *sel = new Selection;
    GtkWidget *grid = genreModelGrid("list:genres", sel);
    Page p = tilePage(args, "Genres", "list:genres", "genres", grid, empty, [] {
        S().call("loadList", J{{"name", "genres"}});
        S().fetchRows("list:genres", 0, 125);
    }, nullptr);
    // On the page, not on the grid: the bar and the page's own clean-up still use it after the grid is gone.
    g_object_set_data_full(G_OBJECT(p.page), "selection", sel, +[](gpointer d) { delete static_cast<Selection *>(d); });
    attachSelection(p, *sel, "Select genres");
    // Roon filters this list itself (every word in the name); there is no heart or Focus on Genres.
    focus::BarSpec spec{"genres", "genres", false, false, false, {sortButton("genres")}, empty, ""};
    adw_toolbar_view_add_top_bar(p.toolbar, focus::browserBar(p, spec));
    return p.page;
}

AdwNavigationPage *pageGenreAlbums(const NavArgs &args)
{
    const std::string name = args.get("name");
    return gridPage(args, name, "library:genreAlbums", "albums", CellOptions{false, 168, true, "album"},
                    statusPage("media-optical-cd-audio-symbolic", "The genre \"" + name + "\" was not found in your library."),
                    [name] { S().call("genreAlbums", J{{"name", name}}); }).page;
}

AdwNavigationPage *pageGenre(const NavArgs &args)
{
    browseStyle();
    const std::string name = args.get("name");
    Page p = makePage(args, name, {true, 1200});
    pageNaturalHeight(p);
    auto st = std::make_shared<GenreState>();
    st->p = p;
    st->name = name;
    GtkWidget *loading = spinnerPage();
    GtkWidget *holder = vbox(sp::xl);
    gtk_widget_set_visible(holder, FALSE);
    gtk_box_append(GTK_BOX(p.body), loading);
    gtk_box_append(GTK_BOX(p.body), holder);
    g_object_set_data(G_OBJECT(p.page), "holder", holder);
    g_object_set_data(G_OBJECT(p.page), "loading", loading);
    p.onShowing([name] {
        S().call("openGenre", J{{"name", name}});
        S().call("genreAlbums", J{{"name", name}});
        S().call("genreArtists", J{{"name", name}});
    });
    onDestroy(holder, [st] {
        st->head.reset();
        st->rest.reset();
    });
    S().watch(holder, "genre", [st] { updateGenre(st); });
    S().watchMany(holder, {"subgenreOrder"}, [st] {
        if (st->built)
            st->rest->refresh();
    }, false);
    p.onLayout(holder, [st](bool narrow) {
        if (st->narrow == narrow)
            return;
        st->narrow = narrow;
        if (st->built)
            st->head->refresh();
    });
    return p.page;
}

// GMS_go_viewall:work for a genre's form: every work of that form (genre.worksByForm[form]).
AdwNavigationPage *pageGenreWorks(const NavArgs &args)
{
    Page p = makePage(args, args.get("title").empty() ? "Notable compositions" : args.get("title"), {true, 1400});
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 10);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::cell);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::cell);
    gtk_widget_set_name(fb, "genre-works");
    gtk_box_append(GTK_BOX(p.body), fb);
    const int form = std::atoi(args.get("form").c_str());
    auto render = [fb, form] {
        clearChildren(fb);
        JsonArray *forms = jarr(S().propObj("genre"), "worksByForm");
        JsonArray *works = form >= 0 && guint(form) < jlen(forms) ? jarr(jat(forms, guint(form)), "works") : nullptr;
        for (guint i = 0; i < jlen(works); ++i)
            flowAppend(fb, albumCell(jat(works, i), CellOptions{false, 150, false, "work"}));
    };
    S().watch(fb, "genre", render);
    return p.page;
}

} // namespace loom::gtk
