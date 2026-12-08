// Row browsers: the generic lazy row list plus My Tracks, Compositions, History, Listen Later,
// Live Radio, My Live Radio, Tags and a tag's page. Ported as they were (page agents refine them).
#include "lists.h"
#include "../spacing.h"

#include "../menus.h"

namespace loom::gtk {

namespace {
Store &S() { return app().store; }

struct RowW {
    GtkWidget *box, *cover, *title, *sub, *trail, *more;
    LoomRow *item = nullptr;
};

struct ListData {
    RowListOptions opts;
    std::string modelId;
};
} // namespace

void activateRow(JsonObject *row)
{
    App &a = app();
    const std::string kind = jstr(row, "kind");
    if (kind == "album")
        a.openAlbum(jstr(row, "key"));
    else if (kind == "artist")
        a.openArtist(jstr(row, "key"));
    else if (kind == "genre")
        a.openGenre(jstr(row, "title"));
    else if (kind == "tag")
        a.openTag(jstr(row, "key"));
    else if (kind == "work")
        a.openWork(jstr(row, "key"));
    else if (kind == "playlist")
        a.openPlaylist(jstr(row, "oid").empty() ? jstr(row, "key") : jstr(row, "oid"));
    else
        S().call("activateRow", J(row));
}

void trackMenuFor(GtkWidget *anchor, JsonObject *row, const std::string &context, const J &extra)
{
    // A row says what it is (Listen Later, tag and search rows mix kinds); tracks are the default.
    std::string kind = jstr(row, "kind");
    static const char *kinds[] = {"album", "artist", "composer", "playlist", "work", "tag", "genre", "station", "mix", "performance"};
    bool known = false;
    for (const char *k : kinds)
        known = known || kind == k;
    if (!known)
        kind = "track";
    J hint{{"context", context}, {"title", jstr(row, "title")}, {"subtitle", jstr(row, "subtitle")}, {"image", jstr(row, "image")}};
    if (kind == "album" && !jstr(row, "key").empty())
        hint.set("albumKey", jstr(row, "key"));
    if (kind == "track" && !jstr(row, "albumKey").empty())
        hint.set("albumKey", jstr(row, "albumKey"));
    if (kind == "station")
        hint.set("stationKey", jstr(row, "key"));
    if (JsonObject *x = extra.obj()) {
        GList *members = json_object_get_members(x);
        for (GList *it = members; it; it = it->next) {
            const char *k = static_cast<const char *>(it->data);
            hint.set(k, Jv(json_node_copy(json_object_get_member(x, k))));
        }
        g_list_free(members);
    }
    openItemMenu(anchor, kind, jstr(row, "oid"), hint);
}

GtkWidget *rowListView(const std::string &modelId, const RowListOptions &opts)
{
    auto *ld = new ListData{opts, modelId};
    GtkListItemFactory *f = gtk_signal_list_item_factory_new();
    g_signal_connect(f, "setup", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer ud) {
        auto *ld = static_cast<ListData *>(ud);
        auto *r = new RowW;
        r->box = hbox(sp::m);
        setMargins(r->box, sp::s, sp::s, sp::s, sp::s);
        if (ld->opts.covers) {
            r->cover = ld->opts.round ? avatar("", "", 40) : cover("", 40, CoverShape::Square, ld->opts.placeholderIcon);
            gtk_box_append(GTK_BOX(r->box), r->cover);
        } else {
            r->cover = nullptr;
        }
        GtkWidget *col = vbox(0);
        gtk_widget_set_hexpand(col, TRUE);
        gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
        r->title = label("");
        r->sub = label("", {"dim-label", "caption"});
        for (GtkWidget *l : {r->title, r->sub}) {
            gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
            gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
            gtk_box_append(GTK_BOX(col), l);
        }
        gtk_box_append(GTK_BOX(r->box), col);
        r->trail = label("", {"dim-label", "numeric"}, 1.0f);
        gtk_box_append(GTK_BOX(r->box), r->trail);
        r->more = nullptr;
        if (ld->opts.more) {
            r->more = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
            onClick(r->more, [ld, r] {
                if (JsonObject *o = loom_row_get(r->item))
                    ld->opts.more(r->more, o);
            });
            gtk_box_append(GTK_BOX(r->box), r->more);
        }
        if (ld->opts.more)
            onContextMenu(r->box, [ld, r](double x, double y) {
                JsonObject *o = loom_row_get(r->item);
                if (o && !jstr(o, "oid").empty())
                    atPointer(r->box, x, y, [&] { ld->opts.more(r->box, o); });
            });
        g_object_set_data_full(G_OBJECT(r->box), "roww", r, +[](gpointer p) { delete static_cast<RowW *>(p); });
        gtk_list_item_set_child(GTK_LIST_ITEM(obj), r->box);
    }), ld);
    g_signal_connect(f, "bind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer ud) {
        auto *ld = static_cast<ListData *>(ud);
        auto *item = GTK_LIST_ITEM(obj);
        auto *r = static_cast<RowW *>(g_object_get_data(G_OBJECT(gtk_list_item_get_child(item)), "roww"));
        r->item = LOOM_ROW(gtk_list_item_get_item(item));
        JsonObject *o = loom_row_get(r->item);
        std::string title = jstr(o, "title").empty() ? jstr(o, "name") : jstr(o, "title");
        std::string a = jstr(o, "artist").empty() ? jstr(o, "subtitle") : jstr(o, "artist");
        std::string b = !jstr(o, "albumTitle").empty() ? jstr(o, "albumTitle") : !jstr(o, "album").empty() ? jstr(o, "album") : jstr(o, "detail");
        const std::string sub = !a.empty() && !b.empty() ? a + " · " + b : a.empty() ? b : a;
        gtk_label_set_text(GTK_LABEL(r->title), title.c_str());
        gtk_label_set_text(GTK_LABEL(r->sub), sub.c_str());
        gtk_widget_set_visible(r->sub, !sub.empty());
        std::string trail = jstr(o, "trailing");
        if (trail.empty() && jnum(o, "length") > 0)
            trail = fmtTime(jnum(o, "length"));
        gtk_label_set_text(GTK_LABEL(r->trail), trail.c_str());
        if (r->cover) {
            if (ld->opts.round)
                avatarSet(r->cover, title, jstr(o, "image"));
            else
                coverSetKey(r->cover, jstr(o, "image"));
        }
        if (r->more)
            gtk_widget_set_visible(r->more, o && !jstr(o, "oid").empty());
    }), ld);
    GtkSelectionModel *sel = GTK_SELECTION_MODEL(gtk_no_selection_new(G_LIST_MODEL(g_object_ref(S().list(modelId, opts.sectionRole)))));
    GtkWidget *lv = gtk_list_view_new(sel, f);
    gtk_widget_add_css_class(lv, "navigation-sidebar");
    gtk_widget_add_css_class(lv, "row-list");
    gtk_list_view_set_single_click_activate(GTK_LIST_VIEW(lv), TRUE);
    if (!opts.sectionRole.empty()) {
        GtkListItemFactory *hf = gtk_signal_list_item_factory_new();
        g_signal_connect(hf, "setup", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
            GtkWidget *l = label("", {"heading"});
            setMargins(l, sp::l, sp::s, sp::s, sp::s);
            gtk_list_header_set_child(GTK_LIST_HEADER(obj), l);
        }), nullptr);
        g_signal_connect(hf, "bind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer ud) {
            auto *ld = static_cast<ListData *>(ud);
            auto *h = GTK_LIST_HEADER(obj);
            gtk_label_set_text(GTK_LABEL(gtk_list_header_get_child(h)), jstr(loom_row_get(LOOM_ROW(gtk_list_header_get_item(h))), ld->opts.sectionRole.c_str()).c_str());
        }), ld);
        gtk_list_view_set_header_factory(GTK_LIST_VIEW(lv), hf);
        g_object_unref(hf);
    }
    g_signal_connect(lv, "activate", cb(+[](GtkListView *, guint pos, gpointer ud) {
        auto *ld = static_cast<ListData *>(ud);
        JsonObject *o = S().model(ld->modelId)->row(int(pos));
        if (o && ld->opts.activate)
            ld->opts.activate(o);
    }), ld);
    g_object_set_data_full(G_OBJECT(lv), "ld", ld, +[](gpointer p) { delete static_cast<ListData *>(p); });
    return lv;
}

static Page browserPage(const NavArgs &args, const std::string &title, const std::string &modelId, const std::string &noun, GtkWidget *view,
                        GtkWidget *empty, std::function<void()> load, GtkWidget *topBar)
{
    Page p = makePage(args, title, {false, 0});
    if (topBar)
        adw_toolbar_view_add_top_bar(p.toolbar, topBar);
    GtkWidget *sw = nullptr, *content = nullptr;
    if (GTK_IS_GRID_VIEW(view)) {
        content = gridScroller(view);
        sw = GTK_WIDGET(gridScrollerWindow(content));
    } else {
        sw = content = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_widget_set_vexpand(sw, TRUE);
        if (GTK_IS_LIST_VIEW(view)) {
            GtkWidget *clamp = adw_clamp_scrollable_new();
            adw_clamp_scrollable_set_maximum_size(ADW_CLAMP_SCROLLABLE(clamp), 1100);
            adw_clamp_scrollable_set_child(ADW_CLAMP_SCROLLABLE(clamp), view);
            gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), clamp);
        } else {
            gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), view);
        }
    }
    GtkWidget *stack = stateStack(content, empty);
    p.setContent(stack, GTK_SCROLLED_WINDOW(sw));
    auto update = [p, stack, modelId, title, noun](const ModelChange &) {
        Model *m = S().model(modelId);
        stateSet(stack, m->count() > 0 ? "content" : (m->known && !m->loading) ? "empty" : "loading");
        // Roon: "N of M artists" while a filter, the heart or Focus narrows the browser (M: the library's count)
        const int n = std::max(m->total, m->count());
        const std::string page = modelId == "artists" ? "artists" : modelId == "library:composers" ? "composers" : std::string();
        JsonObject *v = page.empty() ? nullptr : jobj(S().propObj("browserViews"), page.c_str());
        const bool narrowed = v && (!jstr(v, "filter").empty() || jbool(v, "favorites") || jlen(jarr(v, "focus")) > 0);
        const gint64 all = page.empty() ? 0 : jint(jobj(S().propObj("home"), "stats"), page.c_str(), 0);
        p.setTitle(adw_window_title_get_title(p.title), !m->known || noun.empty() ? ""
                                                        : narrowed && all > n ? fmtThousands(n) + " of " + fmtThousands(all) + " " + noun
                                                                              : fmtThousands(n) + " " + noun);
    };
    S().watchModel(stack, modelId, update);
    S().watch(stack, "browserViews", [update] { update({}); }, false);
    update({});
    if (load)
        p.onShowing(load);
    return p;
}

Page listPage(const NavArgs &args, const std::string &title, const std::string &modelId, const std::string &noun, const RowListOptions &opts,
              GtkWidget *empty, std::function<void()> load, GtkWidget *topBar)
{
    return browserPage(args, title, modelId, noun, rowListView(modelId, opts), empty, std::move(load), topBar);
}

Page gridPage(const NavArgs &args, const std::string &title, const std::string &modelId, const std::string &noun, const CellOptions &cell,
              GtkWidget *empty, std::function<void()> load, GtkWidget *topBar)
{
    return browserPage(args, title, modelId, noun, cellGrid(modelId, cell), empty, std::move(load), topBar);
}

// ============================================================================================
// shared helpers (lists.h)
// ============================================================================================
namespace {
constexpr const char *kListsCssRaw = R"css(
.result-row { padding: $s; }
/* a row's hover highlight reaches 6 px past its content on every side, so the flow takes that back in a negative margin and the content itself sits on the gutter */
flowbox.result-flow { margin: -$s; }
flowbox.result-flow > flowboxchild { border-radius: 10px; padding: 0; }
flowbox.result-flow > flowboxchild:hover { background-color: alpha(currentColor, 0.06); }
.result-badge { background-color: alpha(currentColor, 0.10); border-radius: 5px; padding: 0 6px; font-size: 0.72em; font-weight: 700; min-height: 16px; }
.top-result { padding: 18px; border-radius: 16px; }
.top-result:hover { background-color: alpha(currentColor, 0.04); }
.top-kind { background-color: alpha(@accent_bg_color, 0.16); color: @accent_color; border-radius: 9999px; padding: 2px 12px; font-weight: 600; }
.focus-panel { border-radius: 14px; background-color: alpha(currentColor, 0.05); }
.focus-panel button.focus-value { padding: 5px 8px; min-height: 0; font-weight: normal; border-radius: 8px; }
.focus-panel button.focus-value.applied label.focus-name { color: @accent_color; font-weight: 700; }
.focus-panel button.focus-head { padding: 4px 6px; min-height: 0; }
.focus-panel .focus-title { font-size: 0.78em; font-weight: 700; letter-spacing: 0.8px; }
.focus-chip { background-color: alpha(@accent_bg_color, 0.16); border-radius: 9999px; padding: 0 2px; min-height: 28px; }
.focus-chip.exclude { background-color: alpha(@error_bg_color, 0.20); }
.focus-chip button { min-height: 24px; min-width: 24px; padding: 0; margin: 2px 0; }
.focus-chip label { font-weight: 600; }
.tag-badge { border-radius: 14px; background-color: alpha(@accent_bg_color, 0.14); color: @accent_color; }
columnview.lib-table > listview > row { padding: 0; }
columnview.lib-table > header > button { font-weight: 700; }
.table-head-title { font-weight: 700; }
togglebutton.chip-toggle:checked { background-color: @accent_bg_color; color: @accent_fg_color; }
)css";
} // namespace

void listsStyle()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css, sp::expand(kListsCssRaw).c_str());
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
}

// --- actions ---------------------------------------------------------------------------------
Actions::Actions() : m_group(g_simple_action_group_new()) {}
Actions::Actions(const Actions &o) : m_group(G_SIMPLE_ACTION_GROUP(g_object_ref(o.m_group))) {}
Actions &Actions::operator=(const Actions &o)
{
    if (this != &o) {
        g_object_unref(m_group);
        m_group = G_SIMPLE_ACTION_GROUP(g_object_ref(o.m_group));
    }
    return *this;
}
Actions::~Actions() { g_object_unref(m_group); }

namespace {
template <typename Fn>
void connectAction(GSimpleAction *a, const char *signal, Fn fn, GCallback tramp)
{
    auto *f = new Fn(std::move(fn));
    g_signal_connect_data(a, signal, tramp, f, +[](gpointer d, GClosure *) { delete static_cast<Fn *>(d); }, GConnectFlags(0));
}
} // namespace

void Actions::add(const char *name, std::function<void()> fn)
{
    GSimpleAction *a = g_simple_action_new(name, nullptr);
    connectAction(a, "activate", std::move(fn), cb(+[](GSimpleAction *, GVariant *, gpointer d) { (*static_cast<std::function<void()> *>(d))(); }));
    g_action_map_add_action(G_ACTION_MAP(m_group), G_ACTION(a));
    g_object_unref(a);
}

void Actions::radio(const char *name, const std::string &initial, std::function<void(const std::string &)> fn)
{
    GSimpleAction *a = g_simple_action_new_stateful(name, G_VARIANT_TYPE_STRING, g_variant_new_string(initial.c_str()));
    connectAction(a, "activate", std::move(fn), cb(+[](GSimpleAction *act, GVariant *param, gpointer d) {
        if (!param)
            return;
        g_simple_action_set_state(act, param);
        (*static_cast<std::function<void(const std::string &)> *>(d))(g_variant_get_string(param, nullptr));
    }));
    g_action_map_add_action(G_ACTION_MAP(m_group), G_ACTION(a));
    g_object_unref(a);
}

void Actions::toggle(const char *name, bool initial, std::function<void(bool)> fn)
{
    GSimpleAction *a = g_simple_action_new_stateful(name, nullptr, g_variant_new_boolean(initial));
    connectAction(a, "change-state", std::move(fn), cb(+[](GSimpleAction *act, GVariant *value, gpointer d) {
        g_simple_action_set_state(act, value);
        (*static_cast<std::function<void(bool)> *>(d))(g_variant_get_boolean(value));
    }));
    g_action_map_add_action(G_ACTION_MAP(m_group), G_ACTION(a));
    g_object_unref(a);
}

void Actions::setRadio(const char *name, const std::string &value)
{
    if (GAction *a = g_action_map_lookup_action(G_ACTION_MAP(m_group), name))
        g_simple_action_set_state(G_SIMPLE_ACTION(a), g_variant_new_string(value.c_str()));
}

void Actions::setToggle(const char *name, bool on)
{
    if (GAction *a = g_action_map_lookup_action(G_ACTION_MAP(m_group), name))
        g_simple_action_set_state(G_SIMPLE_ACTION(a), g_variant_new_boolean(on));
}

void Actions::setEnabled(const char *name, bool on)
{
    if (GAction *a = g_action_map_lookup_action(G_ACTION_MAP(m_group), name))
        g_simple_action_set_enabled(G_SIMPLE_ACTION(a), on);
}

void Actions::install(GtkWidget *w, const char *prefix) { gtk_widget_insert_action_group(w, prefix, G_ACTION_GROUP(m_group)); }

void menuItem(GMenu *menu, const std::string &labelText, const std::string &action, const char *target)
{
    GMenuItem *it = g_menu_item_new(labelText.c_str(), nullptr);
    if (target)
        g_menu_item_set_action_and_target_value(it, action.c_str(), g_variant_new_string(target));
    else
        g_menu_item_set_action_and_target_value(it, action.c_str(), nullptr);
    g_menu_append_item(menu, it);
    g_object_unref(it);
}

// --- rows ------------------------------------------------------------------------------------
ResultRow resultRow(const std::string &image, const std::string &titleText, const std::string &line2, const ResultOpts &opts)
{
    ResultRow r;
    r.root = hbox(sp::m);
    gtk_widget_add_css_class(r.root, "result-row");
    GtkWidget *art = opts.round ? avatar(titleText, image, opts.art) : cover(image, opts.art, CoverShape::Square, opts.placeholder);
    if (!opts.trackKey.empty()) {
        GtkWidget *ov = gtk_overlay_new();
        gtk_overlay_set_child(GTK_OVERLAY(ov), art);
        gtk_widget_set_valign(ov, GTK_ALIGN_CENTER);
        GtkWidget *scrim = gtk_center_box_new();
        gtk_widget_add_css_class(scrim, "cover-playing");
        GtkWidget *bars = nowPlayingBars();
        gtk_widget_add_css_class(bars, "on-cover");
        gtk_center_box_set_center_widget(GTK_CENTER_BOX(scrim), bars);
        gtk_widget_set_can_target(scrim, FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), scrim);
        const std::string key = opts.trackKey;
        auto update = [scrim, key] { gtk_widget_set_visible(scrim, isNowPlaying(key)); };
        app().store.watch(scrim, "nowPlayingInfo", update);
        gtk_box_append(GTK_BOX(r.root), ov);
    } else {
        gtk_widget_set_valign(art, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(r.root), art);
    }
    r.lines = vbox(sp::xs);
    gtk_widget_set_hexpand(r.lines, TRUE);
    gtk_widget_set_valign(r.lines, GTK_ALIGN_CENTER);
    r.title = label(titleText);
    gtk_label_set_ellipsize(GTK_LABEL(r.title), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(r.title), 1);
    gtk_box_append(GTK_BOX(r.lines), r.title);
    if (!line2.empty()) {
        GtkWidget *l2 = label(line2, {"dim-label", "caption"});
        gtk_label_set_ellipsize(GTK_LABEL(l2), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(l2), 1);
        gtk_box_append(GTK_BOX(r.lines), l2);
    }
    gtk_box_append(GTK_BOX(r.root), r.lines);
    r.trail = hbox(sp::s);
    gtk_widget_set_valign(r.trail, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(r.root), r.trail);
    if (opts.play) {
        r.playButton = iconButton("media-playback-start-symbolic", "Play now", {"flat", "circular"});
        gtk_widget_set_valign(r.playButton, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(r.root), r.playButton);
    } else if (opts.playSlot) {
        // the Play button's room, empty: a list of playable and other rows keeps its trailing buttons in one column
        GtkWidget *slot = iconButton("media-playback-start-symbolic", "", {"flat", "circular"});
        gtk_widget_set_opacity(slot, 0);
        gtk_widget_set_can_target(slot, FALSE);
        gtk_widget_set_focusable(slot, FALSE);
        gtk_widget_set_can_focus(slot, FALSE);
        gtk_accessible_update_state(GTK_ACCESSIBLE(slot), GTK_ACCESSIBLE_STATE_HIDDEN, TRUE, -1);
        gtk_widget_set_valign(slot, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(r.root), slot);
    }
    if (opts.menu) {
        r.more = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
        gtk_widget_set_valign(r.more, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(r.root), r.more);
    }
    return r;
}

GtkWidget *resultFlow(int maxPerLine, int minChildWidth)
{
    GtkWidget *fb = gtk_flow_box_new();
    gtk_widget_add_css_class(fb, "result-flow");
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(fb), 1);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), guint(maxPerLine));
    gtk_flow_box_set_activate_on_single_click(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), 0);                 // the rows' own 6 px above and below make the 12 between them
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::m);   // + 6 + 6 of padding: 24 between the contents of two columns
    g_object_set_data(G_OBJECT(fb), "min-width", GINT_TO_POINTER(minChildWidth));
    g_signal_connect(fb, "child-activated", cb(+[](GtkFlowBox *, GtkFlowBoxChild *child, gpointer) {
        if (auto *fn = static_cast<std::function<void()> *>(g_object_get_data(G_OBJECT(child), "loom-activate"))) {
            auto f = *fn;
            f();
        }
    }), nullptr);
    return fb;
}

void flowAdd(GtkWidget *flow, GtkWidget *row, std::function<void()> fn)
{
    const int minW = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(flow), "min-width"));
    if (minW > 0)
        gtk_widget_set_size_request(row, minW, -1);
    gtk_flow_box_append(GTK_FLOW_BOX(flow), row);
    if (fn)
        setRowActivate(gtk_widget_get_parent(row), std::move(fn));
}

GtkWidget *cellsFlow()
{
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 20);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(fb), 2);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::cell);   // the cell gap of every grid
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::cell);   // the cell gap of every grid
    gtk_flow_box_set_activate_on_single_click(GTK_FLOW_BOX(fb), FALSE);
    return fb;
}

GtkWidget *sourceBadges(JsonArray *sources)
{
    GtkWidget *box = hbox(sp::toolbar);
    for (guint i = 0; i < jlen(sources); ++i) {
        const std::string s = jstrAt(sources, i);
        if (s == "library") {   // Roon: library copies say "Local"
            GtkWidget *b = label("Local", {"result-badge"});
            gtk_widget_set_tooltip_text(b, "In your library");
            gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
            gtk_box_append(GTK_BOX(box), b);
            continue;
        }
        // Settings' album badges hide a service's indicator (show_album_tidal / _qobuz / _kkbox / _nugs)
        const char *pref = s == "tidal" ? "albumTidal" : s == "qobuz" ? "albumQobuz" : s == "kkbox" ? "albumKkbox" : s == "nugs" ? "albumNugs" : nullptr;
        if (pref && !app().store.pref(pref, true))
            continue;
        // Roon's indicator names (search results): "Qobuz", "Tidal", "KKBox"; nugs has its own
        const char *name = s == "tidal" ? "Tidal" : s == "qobuz" ? "Qobuz" : s == "kkbox" ? "KKBox" : s == "nugs" ? "nugs.net" : nullptr;
        if (!name)
            continue;
        GtkWidget *b = label(name, {"result-badge"});
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(box), b);
    }
    gtk_widget_set_visible(box, gtk_widget_get_first_child(box) != nullptr);
    return box;
}

// --- misc ------------------------------------------------------------------------------------
GtkWidget *delayedEntry(const std::string &placeholder, int delayMs, std::function<void(const std::string &)> changed)
{
    GtkWidget *e = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(e), placeholder.c_str());
    gtk_search_entry_set_search_delay(GTK_SEARCH_ENTRY(e), guint(delayMs));
    auto *fn = new std::function<void(const std::string &)>(std::move(changed));
    g_object_set_data_full(G_OBJECT(e), "delayed-fn", fn, +[](gpointer d) { delete static_cast<std::function<void(const std::string &)> *>(d); });
    g_object_set_data_full(G_OBJECT(e), "delayed-last", g_strdup(""), g_free);
    g_signal_connect(e, "search-changed", cb(+[](GtkSearchEntry *entry, gpointer) {
        const char *now = gtk_editable_get_text(GTK_EDITABLE(entry));
        const char *last = static_cast<const char *>(g_object_get_data(G_OBJECT(entry), "delayed-last"));
        if (!g_strcmp0(now, last))
            return;
        g_object_set_data_full(G_OBJECT(entry), "delayed-last", g_strdup(now), g_free);
        if (auto *f = static_cast<std::function<void(const std::string &)> *>(g_object_get_data(G_OBJECT(entry), "delayed-fn"))) {
            auto fcopy = *f;
            fcopy(now);
        }
    }), nullptr);
    return e;
}

void delayedEntrySet(GtkWidget *entry, const std::string &text)
{
    g_object_set_data_full(G_OBJECT(entry), "delayed-last", g_strdup(text.c_str()), g_free);
    gtk_editable_set_text(GTK_EDITABLE(entry), text.c_str());
}

std::vector<std::string> stateList(const char *group, const char *key, bool *found)
{
    std::vector<std::string> out;
    gsize n = 0;
    GError *err = nullptr;
    gchar **v = g_key_file_get_string_list(app().state, group, key, &n, &err);
    if (found)
        *found = err == nullptr;
    if (err)
        g_error_free(err);
    for (gsize i = 0; v && i < n; ++i)
        out.emplace_back(v[i]);
    g_strfreev(v);
    return out;
}

void stateSetList(const char *group, const char *key, const std::vector<std::string> &v)
{
    std::vector<const char *> p;
    for (const auto &s : v)
        p.push_back(s.c_str());
    g_key_file_set_string_list(app().state, group, key, p.data(), p.size());
    app().saveState();
}

bool stateBool(const char *group, const char *key, bool def)
{
    GError *err = nullptr;
    const bool v = g_key_file_get_boolean(app().state, group, key, &err);
    if (err) {
        g_error_free(err);
        return def;
    }
    return v;
}

void stateSetBool(const char *group, const char *key, bool v)
{
    g_key_file_set_boolean(app().state, group, key, v);
    app().saveState();
}

GtkWidget *blockHeading(const std::string &text)
{
    GtkWidget *l = label(text, {"title-3"});
    gtk_widget_set_margin_top(l, sp::s);
    return l;
}

void promptDialog(const std::string &heading, const std::string &body, const std::string &placeholder, const std::string &initial,
                  const std::string &confirm, std::function<void(const std::string &)> ok)
{
    AdwDialog *d = adw_alert_dialog_new(heading.c_str(), body.empty() ? nullptr : body.c_str());
    GtkWidget *e = gtk_entry_new();
    gtk_widget_set_name(e, "prompt-entry");
    gtk_entry_set_placeholder_text(GTK_ENTRY(e), placeholder.c_str());
    gtk_editable_set_text(GTK_EDITABLE(e), initial.c_str());
    gtk_entry_set_activates_default(GTK_ENTRY(e), TRUE);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), e);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "ok", confirm.c_str(), nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "ok");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    auto blank = [](const char *t) { return std::string(t).find_first_not_of(" \t") == std::string::npos; };
    adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", !blank(gtk_editable_get_text(GTK_EDITABLE(e))));
    on(e, "changed", [d, e, blank] { adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", !blank(gtk_editable_get_text(GTK_EDITABLE(e)))); });
    auto *fn = new std::function<void(const std::string &)>(std::move(ok));
    g_object_set_data(G_OBJECT(d), "entry", e);
    g_signal_connect_data(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer data) {
        if (g_strcmp0(resp, "ok"))
            return;
        auto *entry = GTK_EDITABLE(g_object_get_data(G_OBJECT(dlg), "entry"));
        std::string t = gtk_editable_get_text(entry);
        const size_t a = t.find_first_not_of(" \t"), b = t.find_last_not_of(" \t");
        if (a == std::string::npos)
            return;
        (*static_cast<std::function<void(const std::string &)> *>(data))(t.substr(a, b - a + 1));
    }), fn, +[](gpointer d, GClosure *) { delete static_cast<std::function<void(const std::string &)> *>(d); }, GConnectFlags(0));
    app().present(d);
    gtk_widget_grab_focus(e);
}

} // namespace loom::gtk
