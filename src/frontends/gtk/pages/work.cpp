// Composition (work) page (DMS WorkPage.qml parity): header with the play split, heart and ⋯;
// description, Top performers, popular works, then All recordings with Roon's controls
// (Library / heart filters, VIEW Albums | Recordings, SORT BY, Only complete recordings, Filter)
// loaded in windows as the page scrolls.
#include "browse.h"

#include "../menus.h"

#include <algorithm>
#include <optional>

namespace loom::gtk {

namespace {
Store &S() { return app().store; }

struct Sort {
    std::string text, value;
    bool asc;
};

const std::vector<Sort> &recordingSorts()
{
    static const std::vector<Sort> v{{"Recording date", "Date", false}, {"Release date", "ReleaseDate", false}, {"Popularity", "Popularity", false}, {"Album", "AlbumTitle", true}};
    return v;
}
const std::vector<Sort> &albumSorts()
{
    static const std::vector<Sort> v{{"Date", "ReleaseDate", false}, {"Popularity", "Popularity", false}, {"Title", "Title", true}};
    return v;
}

struct State {
    Page p;
    std::string key;
    bool built = false;
    bool narrow = false;
    GtkWidget *heart = nullptr, *libBtn = nullptr, *favBtn = nullptr, *filter = nullptr, *heading = nullptr, *bar = nullptr;
    OptionsButton *viewBtn = nullptr;
    std::unique_ptr<Slots> slots;
};
using StateP = std::shared_ptr<State>;

JsonObject *workNow(const StateP &st)
{
    JsonObject *w = S().propObj("work");
    return w && jstr(w, "key") == st->key ? w : nullptr;
}
bool albumsView(JsonObject *w) { return jstr(jobj(w, "view"), "view") == "albums"; }

struct Current {
    const Sort *sort;
    bool asc;
};
Current currentSort(JsonObject *w)
{
    JsonObject *v = jobj(w, "view");
    const auto &sorts = albumsView(w) ? albumSorts() : recordingSorts();
    const Sort *cur = nullptr;
    for (const Sort &s : sorts)
        if (s.value == jstr(v, "ordering"))
            cur = &s;
    if (!cur)
        for (const Sort &s : sorts)
            if (s.value == "Popularity")
                cur = &s;
    JsonNode *a = jmember(v, "ascending");
    return {cur, a ? jbool(a) : cur->asc};
}

void change(JsonObject *w, const ViewDelta &delta) { S().call("workView", mergedView(jobj(w, "view"), delta)); }

void defer(std::function<void()> fn)
{
    g_idle_add_once(+[](gpointer p) {
        auto *f = static_cast<std::function<void()> *>(p);
        (*f)();
        delete f;
    }, new std::function<void()>(std::move(fn)));
}

GtkWidget *buildHero(const StateP &st, JsonObject *w)
{
    if (jstr(w, "title").empty() && !jstr(w, "error").empty())
        return statusPage("loom-composition-symbolic", jstr(w, "error"));
    GtkWidget *hero = vbox(6);
    if (!jstr(w, "year").empty())
        gtk_box_append(GTK_BOX(hero), label(jstr(w, "year"), {"dim-label", "heading"}));
    GtkWidget *t = label(jstr(w, "title"), {st->narrow ? "title-1" : "hero-title"});
    gtk_label_set_wrap(GTK_LABEL(t), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(t), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(t), 1);
    gtk_box_append(GTK_BOX(hero), t);
    if (GtkWidget *c = creditLine(jarr(w, "composers"), "Composed by")) {
        gtk_widget_add_css_class(c, "title-4");
        gtk_box_append(GTK_BOX(hero), c);
    }
    const gint64 rec = jint(w, "recordings", 0);
    if (rec > 0)
        gtk_box_append(GTK_BOX(hero), label(std::to_string(rec) + (rec == 1 ? " recording" : " recordings"), {"heading"}));
    std::string facts;
    const gint64 minutes = jint(w, "minutes", 0);
    for (const std::string &part : {jstr(w, "period"), jstr(w, "instrumentation"), jstr(w, "form"),
                                    minutes > 0 ? std::to_string(minutes) + (minutes == 1 ? " minute" : " minutes") : std::string()})
        if (!part.empty())
            facts += (facts.empty() ? "" : ", ") + part;
    if (!facts.empty()) {
        GtkWidget *f = label(facts, {"dim-label"});
        gtk_label_set_wrap(GTK_LABEL(f), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(f), 1);
        gtk_box_append(GTK_BOX(hero), f);
    }
    if (!jstr(w, "title").empty()) {
        GtkWidget *buttons = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(buttons), 8);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(buttons), 8);
        gtk_widget_set_margin_top(buttons, 10);
        adw_wrap_box_append(ADW_WRAP_BOX(buttons), playSplit("work", [](const std::string &how) { S().call("playWork", J{{"how", how}}); }));
        GtkWidget *heart = heartButton(jbool(w, "favorite"), [](bool on) {
            S().call("itemAction", J{{"kind", "work"}, {"oid", ""}, {"action", on ? "favorite" : "unfavorite"}, {"args", J()}});
        });
        gtk_widget_remove_css_class(heart, "flat");
        adw_wrap_box_append(ADW_WRAP_BOX(buttons), heart);
        st->heart = heart;
        g_object_add_weak_pointer(G_OBJECT(heart), reinterpret_cast<gpointer *>(&st->heart));
        GtkWidget *more = iconButton("view-more-symbolic", "More", {"circular"});
        J hint{{"title", jstr(w, "title")}, {"subtitle", jstr(w, "year")}};
        onClick(more, [more, hint] { openItemMenu(more, "work", "", hint); });
        adw_wrap_box_append(ADW_WRAP_BOX(buttons), more);
        gtk_box_append(GTK_BOX(hero), buttons);
    }
    return hero;
}

GtkWidget *field(const std::string &name, GtkWidget *content)
{
    GtkWidget *c = vbox(2);
    gtk_widget_set_hexpand(c, TRUE);
    gtk_box_append(GTK_BOX(c), label(name, {"dim-label", "field-name"}));
    gtk_box_append(GTK_BOX(c), content);
    return c;
}

GtkWidget *wrapped(GtkWidget *l)
{
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    return l;
}

GtkWidget *recordingMenu(JsonObject *r, GtkWidget *rowForAnchor)
{
    (void)rowForAnchor;
    const int index = int(jint(r, "index", 0));
    const std::string oid = jstr(r, "oid"), title = jstr(r, "title"), albumKey = jstr(r, "albumKey"), album = jstr(r, "album");
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-horizontal-symbolic");
    addClasses(mb, {"flat", "circular"});
    gtk_widget_set_tooltip_text(mb, "More");
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    GMenu *menu = g_menu_new();
    GMenu *play = g_menu_new();
    for (auto [text, how] : {std::pair<const char *, const char *>{"Play now", "now"}, {"Add next", "next"}, {"Queue", "queue"}}) {
        GMenuItem *it = g_menu_item_new(text, nullptr);
        g_menu_item_set_action_and_target_value(it, "rec.play", g_variant_new_string(how));
        g_menu_append_item(play, it);
        g_object_unref(it);
    }
    g_menu_append_section(menu, nullptr, G_MENU_MODEL(play));
    g_object_unref(play);
    GMenu *go = g_menu_new();
    g_menu_append(go, "Track menu…", "rec.track");
    if (!albumKey.empty()) {
        GMenuItem *it = g_menu_item_new(("Go to " + (album.empty() ? std::string("album") : album)).c_str(), nullptr);
        g_menu_item_set_action_and_target_value(it, "rec.album", g_variant_new_string(albumKey.c_str()));
        g_menu_append_item(go, it);
        g_object_unref(it);
    }
    JsonArray *people = jarr(r, "performerLinks");
    for (guint i = 0; i < jlen(people); ++i) {
        JsonObject *p = jat(people, i);
        if (jstr(p, "key").empty())
            continue;
        GMenuItem *it = g_menu_item_new(("Go to " + jstr(p, "name")).c_str(), nullptr);
        g_menu_item_set_action_and_target_value(it, "rec.artist", g_variant_new_string(jstr(p, "key").c_str()));
        g_menu_append_item(go, it);
        g_object_unref(it);
    }
    g_menu_append_section(menu, nullptr, G_MENU_MODEL(go));
    g_object_unref(go);
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(mb), G_MENU_MODEL(menu));
    g_object_unref(menu);

    GSimpleActionGroup *group = g_simple_action_group_new();
    auto add = [&](const char *name, const GVariantType *type, std::function<void(const std::string &)> fn) {
        GSimpleAction *a = g_simple_action_new(name, type);
        auto *f = new std::function<void(const std::string &)>(std::move(fn));
        g_signal_connect_data(a, "activate", cb(+[](GSimpleAction *, GVariant *param, gpointer ud) {
            (*static_cast<std::function<void(const std::string &)> *>(ud))(param ? g_variant_get_string(param, nullptr) : "");
        }), f, +[](gpointer p, GClosure *) { delete static_cast<std::function<void(const std::string &)> *>(p); }, GConnectFlags(0));
        g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(a));
        g_object_unref(a);
    };
    add("play", G_VARIANT_TYPE_STRING, [index](const std::string &how) { S().call("playRecording", J{{"index", index}, {"how", how}}); });
    add("album", G_VARIANT_TYPE_STRING, [](const std::string &k) { app().openAlbum(k); });
    add("artist", G_VARIANT_TYPE_STRING, [](const std::string &k) { app().openArtist(k); });
    add("track", nullptr, [mb, oid, title](const std::string &) {
        defer([mb, oid, title] { openItemMenu(mb, "track", oid, J{{"title", title}, {"context", "work"}}); });
    });
    gtk_widget_insert_action_group(mb, "rec", G_ACTION_GROUP(group));
    g_object_unref(group);
    return mb;
}

GtkWidget *recordingRow(JsonObject *r, bool narrow)
{
    GtkWidget *row = gtk_list_box_row_new();
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
    gtk_widget_add_css_class(row, "track-row");
    const int index = int(jint(r, "index", 0));
    setRowActivate(row, [index] { S().call("playRecording", J{{"index", index}, {"how", "now"}}); });

    GtkWidget *outer = vbox(10);
    gtk_widget_add_css_class(outer, "rec-row");
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), outer);
    GtkWidget *top = hbox(12);
    GtkWidget *art = cover(jstr(r, "image"), narrow ? 48 : 56);
    gtk_widget_set_valign(art, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(top), art);
    GtkWidget *tcol = vbox(2);
    gtk_widget_set_valign(tcol, GTK_ALIGN_CENTER);
    if (narrow)
        gtk_widget_set_hexpand(tcol, TRUE);
    else
        gtk_widget_set_size_request(tcol, 230, -1);
    if (!jstr(r, "released").empty())
        gtk_box_append(GTK_BOX(tcol), label(jstr(r, "released"), {"dim-label", "caption"}));
    gtk_box_append(GTK_BOX(tcol), wrapped(label(jstr(r, "title"), {"heading"})));
    if (!jbool(r, "complete"))
        gtk_box_append(GTK_BOX(tcol), label("Partial recording", {"dim-label", "caption"}));
    gtk_box_append(GTK_BOX(top), tcol);

    auto performedBy = [&]() -> GtkWidget * {
        JsonArray *links = jarr(r, "performerLinks");
        if (jlen(links))
            return field("PERFORMED BY", linkLabel(peopleMarkup(links), {"credit-line"}));
        return field("PERFORMED BY", wrapped(label(jstr(r, "performers"))));
    };
    auto appearsOn = [&]() -> GtkWidget * {
        const std::string album = jstr(r, "album");
        GtkWidget *l = jstr(r, "albumKey").empty() ? wrapped(label(album))
                                                    : linkLabel("<a href=\"" + esc(href("album", jstr(r, "albumKey"))) + "\">" + esc(album) + "</a>", {"credit-line"});
        return field("APPEARS ON", l);
    };
    GtkWidget *end = hbox(4);
    gtk_widget_set_valign(end, narrow ? GTK_ALIGN_START : GTK_ALIGN_CENTER);
    const std::string len = jnum(r, "length") > 0 ? fmtTime(jnum(r, "length")) : std::string();
    if (!len.empty())
        gtk_box_append(GTK_BOX(end), label(len, {"dim-label", "numeric"}));
    gtk_box_append(GTK_BOX(end), recordingMenu(r, row));
    if (!narrow) {
        GtkWidget *cols = hbox(18);
        gtk_box_set_homogeneous(GTK_BOX(cols), TRUE);
        gtk_widget_set_hexpand(cols, TRUE);
        gtk_widget_set_valign(cols, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(cols), performedBy());
        gtk_box_append(GTK_BOX(cols), appearsOn());
        if (jstr(r, "performed").empty()) {
            GtkWidget *gap = vbox(0);
            gtk_widget_set_hexpand(gap, TRUE);
            gtk_box_append(GTK_BOX(cols), gap);
        } else {
            gtk_box_append(GTK_BOX(cols), field("PERFORMED", wrapped(label(jstr(r, "performed")))));
        }
        gtk_box_append(GTK_BOX(top), cols);
        gtk_box_append(GTK_BOX(top), end);
        gtk_box_append(GTK_BOX(outer), top);
    } else {
        gtk_box_append(GTK_BOX(top), end);
        gtk_box_append(GTK_BOX(outer), top);
        gtk_box_append(GTK_BOX(outer), performedBy());
        gtk_box_append(GTK_BOX(outer), appearsOn());
        if (!jstr(r, "performed").empty())
            gtk_box_append(GTK_BOX(outer), field("PERFORMED", wrapped(label(jstr(r, "performed")))));
    }
    return row;
}

GtkWidget *buildResults(const StateP &st, JsonObject *w)
{
    const bool albums = albumsView(w);
    JsonArray *rows = jarr(w, albums ? "albums" : "rows");
    const bool loading = jbool(w, "loading") || jint(w, "total", -1) < 0;
    if (jlen(rows) == 0) {
        if (loading || !jhas(w, "total"))
            return spinnerPage();
        return statusPage(albums ? "media-optical-cd-audio-symbolic" : "loom-composition-symbolic", albums ? "No albums match." : "No recordings match.");
    }
    GtkWidget *col = vbox(12);
    if (albums) {
        std::vector<JsonObject *> list;
        for (guint i = 0; i < jlen(rows); ++i)
            list.push_back(jat(rows, i));
        gtk_box_append(GTK_BOX(col), albumFlow(list, st->narrow ? 150 : 168));
    } else {
        GtkWidget *lb = boxedList();
        for (guint i = 0; i < jlen(rows); ++i)
            gtk_list_box_append(GTK_LIST_BOX(lb), recordingRow(jat(rows, i), st->narrow));
        gtk_box_append(GTK_BOX(col), lb);
    }
    if (jbool(w, "loading")) {
        GtkWidget *sp = adw_spinner_new();
        gtk_widget_set_size_request(sp, 24, 24);
        setMargins(sp, 12);
        gtk_box_append(GTK_BOX(col), sp);
    }
    return col;
}

void syncToolbar(const StateP &st, JsonObject *w)
{
    JsonObject *v = jobj(w, "view");
    toggleButtonSet(st->libBtn, jbool(v, "library"));
    toggleButtonSet(st->favBtn, jbool(v, "favorites"));
    filterEntrySet(st->filter, jstr(v, "text"));
    const bool albums = albumsView(w);
    const Current cur = currentSort(w);
    OptionSection view{"view", "VIEW", {{"Albums", "albums", albums, -1}, {"Recordings", "recordings", !albums, -1}}};
    OptionSection sort{"sort", "SORT BY", {}};
    for (const Sort &s : albums ? albumSorts() : recordingSorts())
        sort.items.push_back({s.text, s.value, s.value == cur.sort->value, s.value == cur.sort->value ? (cur.asc ? 1 : 0) : -1});
    std::vector<OptionToggle> toggles;
    if (!albums)
        toggles.push_back({"Only complete recordings", "complete", jmember(v, "complete") ? jbool(jmember(v, "complete")) : true});
    st->viewBtn->set((albums ? "Albums" : "Recordings") + std::string(" by ") + lower(cur.sort->text), {view, sort}, toggles);
}

void update(const StateP &st)
{
    JsonObject *w = workNow(st);
    if (!w)
        return;
    if (!st->built) {
        st->built = true;
        GtkWidget *holder = GTK_WIDGET(g_object_get_data(G_OBJECT(st->p.page), "holder"));
        gtk_widget_set_visible(GTK_WIDGET(g_object_get_data(G_OBJECT(st->p.page), "loading")), FALSE);
        gtk_widget_set_visible(holder, TRUE);
        st->slots = std::make_unique<Slots>(holder);
        st->slots->add([st] {
            return sigOf(workNow(st), {"title", "year", "composers", "recordings", "period", "instrumentation", "form", "minutes", "error"}) + (st->narrow ? "n" : "w");
        }, [st]() -> GtkWidget * { return buildHero(st, workNow(st)); });
        st->slots->add([st] { return sigOf(workNow(st), {"texts", "blurb"}) + (st->narrow ? "n" : "w"); }, [st]() -> GtkWidget * {
            JsonObject *w = workNow(st);
            if (jlen(jarr(w, "texts")))
                return editorialCard(jarr(w, "texts"), {}, st->narrow);
            if (jstr(w, "blurb").empty())
                return nullptr;
            J text{{"text", jstr(w, "blurb")}, {"source", "Roon"}};
            JsonNode *arr = Jv::array({Jv(text)}).copy();
            GtkWidget *ed = editorialCard(jarr(arr), {}, st->narrow);
            json_node_unref(arr);
            return ed;
        });
        st->slots->add([st] { return sigOf(workNow(st), {"topPerformers"}); },
                       [st]() -> GtkWidget * { return peopleShelf("Top performers", jarr(workNow(st), "topPerformers")); });
        st->slots->add([st] { return sigOf(workNow(st), {"moreForm", "composers"}); }, [st]() -> GtkWidget * {
            JsonObject *w = workNow(st);
            JsonObject *more = jobj(w, "moreForm");
            const std::string composer = jstr(jat(jarr(w, "composers"), 0), "name");
            const std::string form = jstr(more, "form");
            const std::string title = !form.empty() ? "Popular " + pluralForm(form) + (composer.empty() ? "" : " by " + composer) : "More by " + composer;
            return worksShelf(title, jarr(more, "works"));
        });

        // All recordings: heading, controls, results
        GtkWidget *head = label("All recordings", {"title-2"}, 0.5f);
        gtk_widget_set_margin_top(head, 12);
        gtk_box_append(GTK_BOX(holder), head);
        st->heading = head;
        GtkWidget *bar = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(bar), 8);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(bar), 8);
        adw_wrap_box_set_justify(ADW_WRAP_BOX(bar), ADW_JUSTIFY_NONE);
        st->libBtn = toggleButton("folder-music-symbolic", "Library", "Only recordings in my library", [st](bool on) {
            if (JsonObject *w = workNow(st))
                change(w, {{"library", Jv(on)}});
        });
        st->favBtn = toggleButton("loom-heart-symbolic", "", "Only favourites", [st](bool on) {
            if (JsonObject *w = workNow(st))
                change(w, {{"favorites", Jv(on)}});
        });
        st->filter = filterEntry("Filter", [st](const std::string &t) {
            if (JsonObject *w = workNow(st))
                change(w, {{"text", Jv(t)}});
        });
        st->viewBtn = optionsButton("View and sort");
        st->viewBtn->onChosen = [st](const std::string &section, const std::string &value) {
            JsonObject *w = workNow(st);
            if (!w)
                return;
            const bool albums = albumsView(w);
            const Current cur = currentSort(w);
            if (section == "view") {
                if ((value == "albums") == albums)
                    return;
                const auto &other = value == "albums" ? albumSorts() : recordingSorts();
                const std::string ordering = jstr(jobj(w, "view"), "ordering");
                const bool keep = std::any_of(other.begin(), other.end(), [&](const Sort &s) { return s.value == ordering; });
                change(w, {{"view", Jv(value)}, {"ordering", Jv(keep ? ordering : std::string("Popularity"))}, {"ascending", std::nullopt}});
            } else if (value == cur.sort->value) {
                change(w, {{"ascending", Jv(!cur.asc)}});
            } else {
                change(w, {{"ordering", Jv(value)}, {"ascending", std::nullopt}});
            }
        };
        st->viewBtn->onToggled = [st](const std::string &) {
            if (JsonObject *w = workNow(st)) {
                JsonNode *c = jmember(jobj(w, "view"), "complete");
                change(w, {{"complete", Jv(c ? !jbool(c) : false)}});
            }
        };
        for (GtkWidget *x : {st->libBtn, st->favBtn, st->filter, st->viewBtn->widget})
            adw_wrap_box_append(ADW_WRAP_BOX(bar), x);
        gtk_widget_set_halign(bar, GTK_ALIGN_FILL);
        gtk_box_append(GTK_BOX(holder), bar);
        st->bar = bar;
        st->slots->add([st] { return sigOf(workNow(st), {"rows", "albums", "total", "loading"}) + jsonText(jmember(jobj(workNow(st), "view"), "view")) + (st->narrow ? "n" : "w"); },
                       [st]() -> GtkWidget * { return buildResults(st, workNow(st)); });
    }
    st->p.setTitle(jstr(w, "title"));
    const bool known = !jstr(w, "title").empty();
    gtk_widget_set_visible(st->heading, known);
    gtk_widget_set_visible(st->bar, known);
    syncToolbar(st, w);
    st->slots->refresh();
    if (st->heart)
        heartSet(st->heart, jbool(w, "favorite"));
}
} // namespace

AdwNavigationPage *pageWork(const NavArgs &args)
{
    browseStyle();
    Page p = makePage(args, "Composition", {true, 1200});
    pageNaturalHeight(p);
    auto st = std::make_shared<State>();
    st->p = p;
    st->key = args.get("key");
    GtkWidget *loading = spinnerPage();
    GtkWidget *holder = vbox(24);
    gtk_widget_set_visible(holder, FALSE);
    gtk_box_append(GTK_BOX(p.body), loading);
    gtk_box_append(GTK_BOX(p.body), holder);
    g_object_set_data(G_OBJECT(p.page), "holder", holder);
    g_object_set_data(G_OBJECT(p.page), "loading", loading);
    const std::string key = st->key;
    p.onShowing([key] { S().call("openWork", J{{"key", key}}); });
    onDestroy(holder, [st] { st->slots.reset(); });
    S().watch(holder, "work", [st] { update(st); });
    p.onLayout(holder, [st](bool narrow) {
        if (st->narrow == narrow)
            return;
        st->narrow = narrow;
        if (st->built)
            st->slots->refresh(true);
    });
    onNearEnd(p.scroll, holder, 800, [st] {
        JsonObject *w = workNow(st);
        if (w && jbool(w, "more") && !jbool(w, "loading"))
            S().call("workMore");
    });
    return p.page;
}

} // namespace loom::gtk
