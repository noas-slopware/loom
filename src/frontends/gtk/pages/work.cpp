// Composition (work) page (DMS WorkPage.qml parity): header with the play split, heart and ⋯;
// description, Top performers, popular works, then All recordings with Roon's controls
// (Library / heart filters, VIEW Albums | Recordings, SORT BY, Only complete recordings, Filter)
// loaded in windows as the page scrolls.
#include "browse.h"
#include "../spacing.h"
#include "detail_more.h"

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

GtkWidget *buildHero(const StateP &st, JsonObject *w)
{
    if (jstr(w, "title").empty() && !jstr(w, "error").empty())
        return statusPage("loom-composition-symbolic", jstr(w, "error"));
    if (GtkWidget *sp = detailStatusPage(w))   // Roon's not found / network / deleted texts
        return sp;
    GtkWidget *hero = vbox(sp::s);
    if (!jstr(w, "year").empty())
        gtk_box_append(GTK_BOX(hero), label(jstr(w, "year"), {"dim-label", "heading"}));
    GtkWidget *t = label(jstr(w, "title"), {st->narrow ? "title-1" : "hero-title"});
    gtk_label_set_wrap(GTK_LABEL(t), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(t), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(t), 1);
    copyOnHold(t, jstr(w, "title"));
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
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(buttons), sp::s);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(buttons), sp::s);
        gtk_widget_set_margin_top(buttons, sp::m);
        adw_wrap_box_append(ADW_WRAP_BOX(buttons), playSplit("work", [](const std::string &how) { S().call("playWork", J{{"how", how}}); }));
        GtkWidget *heart = heartButton(jbool(w, "favorite"), [](bool on) {
            S().call("itemAction", J{{"kind", "work"}, {"oid", ""}, {"action", on ? "favorite" : "unfavorite"}, {"args", J()}});
        });
        gtk_widget_remove_css_class(heart, "flat");
        adw_wrap_box_append(ADW_WRAP_BOX(buttons), heart);
        st->heart = heart;
        g_object_add_weak_pointer(G_OBJECT(heart), reinterpret_cast<gpointer *>(&st->heart));
        GtkWidget *more = iconButton("view-more-symbolic", "More", {"circular"});
        J hint{{"title", jstr(w, "title")}, {"subtitle", jstr(w, "year")}, {"context", "workPage"}};
        onClick(more, [more, hint] { openItemMenu(more, "work", "", hint); });
        adw_wrap_box_append(ADW_WRAP_BOX(buttons), more);
        gtk_box_append(GTK_BOX(hero), buttons);
    }
    return hero;
}

GtkWidget *field(const std::string &name, GtkWidget *content)
{
    GtkWidget *c = vbox(sp::xs);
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
    // Roon's recording menu (kind performance): Go to album, Export...; the play actions follow it.
    const int index = int(jint(r, "index", 0));
    const std::string oid = jstr(r, "oid"), title = jstr(r, "title"), albumKey = jstr(r, "albumKey");
    GtkWidget *mb = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_widget_set_name(mb, "recording-more");
    J hint{{"title", title}, {"subtitle", jstr(r, "performers")}, {"image", jstr(r, "image")}, {"context", "workRecording"}, {"albumKey", albumKey},
           {"recordingIndex", index}};
    gtk_widget_set_sensitive(mb, !oid.empty());
    onClick(mb, [mb, oid, hint] { openItemMenu(mb, "performance", oid, hint); });
    return mb;
}

GtkWidget *recordingRow(JsonObject *r, bool narrow)
{
    GtkWidget *row = gtk_list_box_row_new();
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
    gtk_widget_add_css_class(row, "track-row");
    const int index = int(jint(r, "index", 0));
    setRowActivate(row, [index] { S().call("playRecording", J{{"index", index}, {"how", "now"}}); });

    GtkWidget *outer = vbox(sp::m);
    gtk_widget_add_css_class(outer, "rec-row");
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), outer);
    GtkWidget *top = hbox(sp::m);
    GtkWidget *art = cover(jstr(r, "image"), narrow ? 48 : 56);
    gtk_widget_set_valign(art, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(top), art);
    GtkWidget *tcol = vbox(sp::xs);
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
        if (jstr(r, "albumKey").empty())
            return field("APPEARS ON", wrapped(label(album)));
        // the album link opens the album with this recording's track(s) highlighted (Roon's highlight_performance_id)
        std::string hl;
        JsonArray *oids = jarr(r, "oids");
        for (guint i = 0; i < jlen(oids); ++i)
            hl += (hl.empty() ? "" : ",") + jstrAt(oids, i);
        if (hl.empty())
            hl = jstr(r, "trackKey");
        GtkWidget *l = gtk_button_new_with_label(album.c_str());
        addClasses(l, {"flat", "link"});
        gtk_widget_set_halign(l, GTK_ALIGN_START);
        gtk_widget_set_name(l, "recording-album-link");
        if (GtkWidget *child = gtk_button_get_child(GTK_BUTTON(l))) {
            gtk_label_set_wrap(GTK_LABEL(child), TRUE);
            gtk_label_set_xalign(GTK_LABEL(child), 0);
        }
        const std::string albumKey = jstr(r, "albumKey");
        onClick(l, [albumKey, hl] { app().go("album", {{"key", albumKey}, {"highlight", hl}}); });
        return field("APPEARS ON", l);
    };
    // "Conducted by", "Featuring", and "Composed by" only when the composers differ from the work's
    auto extraCredits = [&]() -> GtkWidget * {
        GtkWidget *box = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(box), sp::xl);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(box), sp::s);
        bool any = false;
        for (const auto &[title, member] : std::vector<std::pair<const char *, const char *>>{{"CONDUCTED BY", "conductedBy"}, {"FEATURING", "featuring"}, {"COMPOSED BY", "composedBy"}}) {
            std::string v = jstr(r, member);
            if (JsonArray *ppl = jarr(r, member); v.empty() && jlen(ppl))   // the artist's recording rows carry people lists
                for (guint i = 0; i < jlen(ppl); ++i)
                    v += (v.empty() ? "" : ", ") + jstr(jat(ppl, i), "name");
            if (v.empty())
                continue;
            if (std::string(member) == "composedBy") {
                bool same = true;
                JsonArray *cs = jarr(S().propObj("work"), "composers");
                for (guint i = 0; i < jlen(cs); ++i)
                    same = same && v.find(jstr(jat(cs, i), "name")) != std::string::npos;
                if (jlen(cs) && same)
                    continue;
            }
            adw_wrap_box_append(ADW_WRAP_BOX(box), field(title, wrapped(label(v))));
            any = true;
        }
        if (!any) {
            g_object_ref_sink(box);
            g_object_unref(box);
            return nullptr;
        }
        return box;
    };
    const std::string performedTitle = jstr(r, "performedLabel").empty() ? std::string("PERFORMED") : [&] { gchar *u = g_utf8_strup(jstr(r, "performedLabel").c_str(), -1); std::string out = u; g_free(u); return out; }();
    const std::string performedText = jstr(r, "performedText").empty() ? jstr(r, "performed") : jstr(r, "performedText");
    GtkWidget *end = hbox(sp::toolbar);
    gtk_widget_set_valign(end, narrow ? GTK_ALIGN_START : GTK_ALIGN_CENTER);
    const std::string len = jnum(r, "length") > 0 ? fmtTime(jnum(r, "length")) : std::string();
    if (!len.empty())
        gtk_box_append(GTK_BOX(end), label(len, {"dim-label", "numeric"}));
    gtk_box_append(GTK_BOX(end), recordingMenu(r, row));
    if (!narrow) {
        GtkWidget *cols = hbox(sp::l);
        gtk_box_set_homogeneous(GTK_BOX(cols), TRUE);
        gtk_widget_set_hexpand(cols, TRUE);
        gtk_widget_set_valign(cols, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(cols), performedBy());
        gtk_box_append(GTK_BOX(cols), appearsOn());
        if (performedText.empty()) {
            GtkWidget *gap = vbox(0);
            gtk_widget_set_hexpand(gap, TRUE);
            gtk_box_append(GTK_BOX(cols), gap);
        } else {
            gtk_box_append(GTK_BOX(cols), field(performedTitle, wrapped(label(performedText))));
        }
        gtk_box_append(GTK_BOX(top), cols);
        gtk_box_append(GTK_BOX(top), end);
        gtk_box_append(GTK_BOX(outer), top);
        if (GtkWidget *extra = extraCredits())
            gtk_box_append(GTK_BOX(outer), extra);
    } else {
        gtk_box_append(GTK_BOX(top), end);
        gtk_box_append(GTK_BOX(outer), top);
        gtk_box_append(GTK_BOX(outer), performedBy());
        gtk_box_append(GTK_BOX(outer), appearsOn());
        if (!performedText.empty())
            gtk_box_append(GTK_BOX(outer), field(performedTitle, wrapped(label(performedText))));
        if (GtkWidget *extra = extraCredits())
            gtk_box_append(GTK_BOX(outer), extra);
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
        JsonObject *vw = jobj(w, "view");
        const bool narrowed = !jstr(vw, "text").empty() || jbool(vw, "library") || jbool(vw, "favorites") || jlen(jarr(vw, "focus")) > 0;
        if (!narrowed)   // nothing at all: Roon's "Recordings unavailable" / "Albums unavailable"
            return statusPage(albums ? "media-optical-cd-audio-symbolic" : "loom-composition-symbolic", albums ? "Albums unavailable" : "Recordings unavailable",
                              "Make sure your storage device is connected or check your internet connection and streaming services settings.");
        return statusPage(albums ? "media-optical-cd-audio-symbolic" : "loom-composition-symbolic", albums ? "No albums match." : "No recordings match.");
    }
    GtkWidget *col = vbox(sp::m);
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
        setMargins(sp, sp::m);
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
        st->slots->add([st] { return sigOf(workNow(st), {"tags", "parts", "texts", "topConductors", "topEnsembles", "total", "recordings"}); },
                       [st]() -> GtkWidget * { return workExtras(workNow(st)); });
        st->slots->add([st] { return sigOf(workNow(st), {"topPerformers"}); },
                       [st]() -> GtkWidget * { return peopleShelf("Top performers", jarr(workNow(st), "topPerformers")); });
        st->slots->add([st] { return sigOf(workNow(st), {"moreForm", "composers"}); }, [st]() -> GtkWidget * {
            JsonObject *w = workNow(st);
            JsonObject *more = jobj(w, "moreForm");
            const std::string composer = jstr(jat(jarr(w, "composers"), 0), "name");
            const std::string form = jstr(more, "form");
            const std::string title = !form.empty() ? "Popular " + pluralForm(form) + (composer.empty() ? "" : " by " + composer) : "More by " + composer;
            // DT-95: "View all" opens the composer's Compositions tab with this form selected
            const std::string composerKey = jstr(jat(jarr(w, "composers"), 0), "key");
            std::function<void()> viewAll;
            if (!form.empty() && !composerKey.empty())
                viewAll = [composerKey, form] { openComposerCompositions(composerKey, form); };
            return worksShelf(title, jarr(more, "works"), viewAll);
        });

        // All recordings: heading, controls, results
        GtkWidget *head = label("All recordings", {"title-2"}, 0.5f);
        gtk_widget_set_name(head, "work-recordings");
        GtkWidget *recHead = vbox(sp::group);   // the heading and its controls: a heading to what it heads is 12
        gtk_box_append(GTK_BOX(holder), recHead);
        gtk_box_append(GTK_BOX(recHead), head);
        st->heading = head;
        GtkWidget *bar = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(bar), sp::s);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(bar), sp::s);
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
        GtkWidget *ft = focusToggle(focusOpen("work"), 0, [st](bool on) {
            focusOpen("work") = on;
            st->slots->refresh();
        });
        adw_wrap_box_append(ADW_WRAP_BOX(bar), ft);
        gtk_widget_set_halign(bar, GTK_ALIGN_FILL);
        gtk_box_append(GTK_BOX(recHead), bar);
        st->bar = bar;
        st->slots->add([st] { return sigOf(workNow(st), {"focus", "focusCounts", "view"}) + (focusOpen("work") ? "o" : "c"); }, [st]() -> GtkWidget * {
            JsonObject *w = workNow(st);
            if (!w || !focusOpen("work"))
                return nullptr;
            return detailFocusPanel(jarr(w, "focus"), jobj(w, "view"), [st](const Jv &focus, const Jv &modes) {
                if (JsonObject *w = workNow(st))
                    change(w, {{"focus", focus}, {"modes", modes}});
            });
        });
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
    GtkWidget *holder = vbox(sp::xl);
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
