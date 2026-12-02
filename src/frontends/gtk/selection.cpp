#include "selection.h"
#include "spacing.h"
#include "pages/settings.h"

#include "app.h"
#include "pages/pages.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>

namespace loom::gtk {

namespace {

Selection *g_active = nullptr;
bool g_testCtrl = false;

Store &S() { return app().store; }

// Copies every member of `src` into `dst`.
void mergeInto(J &dst, const J &src)
{
    JsonObject *o = src.obj();
    if (!o)
        return;
    GList *members = json_object_get_members(o);
    for (GList *it = members; it; it = it->next) {
        const char *k = static_cast<const char *>(it->data);
        dst.set(k, Jv(json_node_copy(json_object_get_member(o, k))));
    }
    g_list_free(members);
}

// One button of the play menu / the count menu: a flat row that closes its popover and runs fn.
GtkWidget *menuRow(const std::string &name, const std::string &text, GtkWidget *popover, std::function<void()> fn)
{
    GtkWidget *b = gtk_button_new();
    addClasses(b, {"flat"});
    gtk_button_set_child(GTK_BUTTON(b), label(text, {}, 0.0f));
    gtk_widget_set_name(b, name.c_str());
    onClick(b, [popover, fn] {
        gtk_popover_popdown(GTK_POPOVER(popover));
        fn();
    });
    return b;
}

GtkWidget *barButton(const char *icon, const std::string &text, const std::string &name, bool destructive, bool iconOnly)
{
    GtkWidget *b = gtk_button_new();
    GtkWidget *content = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(content), icon);
    if (!iconOnly)
        adw_button_content_set_label(ADW_BUTTON_CONTENT(content), text.c_str());
    gtk_button_set_child(GTK_BUTTON(b), content);
    gtk_widget_set_name(b, name.c_str());
    gtk_widget_set_tooltip_text(b, text.c_str());
    gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, text.c_str(), -1);
    if (destructive)
        addClasses(b, {"destructive-action"});
    return b;
}

} // namespace

void selectionTestCtrl(bool on) { g_testCtrl = on; }

namespace {
struct SelectKeys {
    GtkWidget *anchor;
    std::function<void()> all, none;
};
std::vector<SelectKeys> &selectKeys()
{
    static std::vector<SelectKeys> v;
    return v;
}
} // namespace

void registerSelectKeys(GtkWidget *anchor, std::function<void()> all, std::function<void()> none)
{
    selectKeys().push_back({anchor, std::move(all), std::move(none)});
    onDestroy(anchor, [anchor] {
        auto &v = selectKeys();
        v.erase(std::remove_if(v.begin(), v.end(), [anchor](const SelectKeys &k) { return k.anchor == anchor; }), v.end());
    });
}

bool runSelectKeys(bool all)
{
    auto &v = selectKeys();
    for (size_t i = v.size(); i-- > 0;) {
        if (!gtk_widget_get_mapped(v[i].anchor))
            continue;
        std::function<void()> fn = all ? v[i].all : v[i].none;   // the handler may change the list
        if (fn)
            fn();
        return fn != nullptr;
    }
    return false;
}

Selection::Selection() = default;

Selection::~Selection()
{
    if (g_active == this)
        g_active = nullptr;
}

// Only while its page is on screen: a selection left on under another page is not the one Ctrl+A or Escape mean.
Selection *Selection::active() { return g_active && g_active->m_bar && gtk_widget_get_mapped(g_active->m_bar) ? g_active : nullptr; }

size_t Selection::count() const
{
    if (!m_all)
        return ids.size();
    const int all = total ? total() : 0;
    return size_t(std::max(0, all - int(except.size())));
}

void Selection::setOn(bool on)
{
    if (m_on == on)
        return;
    m_on = on;
    if (on)
        g_active = this;
    else if (g_active == this)
        g_active = nullptr;
    if (!on) {
        ids.clear();
        except.clear();
        m_all = false;
        sendClear();
    }
    for (const Check &c : m_checks)
        if (g_object_get_data(G_OBJECT(c.w), "sel-follows-mode"))
            gtk_widget_set_visible(c.w, on);
    if (modeChanged)
        modeChanged(on);
    changed();
}

void Selection::set(const std::string &id, bool sel)
{
    if (sel && beforeSelect)
        beforeSelect(id);
    if (m_all) {
        if (sel)
            except.erase(id);
        else
            except.insert(id);
    } else if (sel) {
        ids.insert(id);
    } else {
        ids.erase(id);
    }
    changed();
}

bool Selection::ctrlClick(const std::string &id)
{
    // the keyboard's modifiers right now (a click handler runs inside the click); selectionTestCtrl lets a screenshot run press Ctrl
    GdkModifierType mods = GdkModifierType(0);
    if (GdkDisplay *d = gdk_display_get_default())
        if (GdkSeat *seat = gdk_display_get_default_seat(d))
            if (GdkDevice *kb = gdk_seat_get_keyboard(seat))
                mods = gdk_device_get_modifier_state(kb);
    if (g_testCtrl)
        mods = GdkModifierType(mods | GDK_CONTROL_MASK);
    if (!(mods & GDK_CONTROL_MASK) || id.empty())
        return false;
    if (!m_on)
        setOn(true);
    toggle(id);
    return true;
}

void Selection::selectAll()
{
    if (!page.empty() && total) {
        m_all = true;
        ids.clear();
        except.clear();
    } else if (allIds) {
        for (const std::string &id : allIds())
            if (!id.empty())
                ids.insert(id);
    }
    changed();
}

void Selection::selectNone()
{
    ids.clear();
    except.clear();
    m_all = false;
    changed();
}

void Selection::attach(GtkWidget *check, std::function<std::string()> id)
{
    m_checks.push_back({check, std::move(id)});
    onDestroy(check, [this, check] {
        m_checks.erase(std::remove_if(m_checks.begin(), m_checks.end(), [check](const Check &c) { return c.w == check; }), m_checks.end());
    });
    loom::gtk::on(check, "toggled", [this, check] {
        if (m_syncing)
            return;
        for (const Check &c : m_checks)
            if (c.w == check) {
                const std::string id = c.id();
                if (!id.empty())
                    set(id, gtk_check_button_get_active(GTK_CHECK_BUTTON(check)));
                return;
            }
    });
    m_syncing = true;
    gtk_check_button_set_active(GTK_CHECK_BUTTON(check), selected(m_checks.back().id()));
    m_syncing = false;
}

std::vector<std::string> Selection::ordered() const
{
    std::vector<std::string> out;
    if (m_all)
        return out;
    std::set<std::string> seen;
    if (allIds)
        for (const std::string &id : allIds())
            if (ids.count(id) && seen.insert(id).second)
                out.push_back(id);
    for (const std::string &id : ids)
        if (seen.insert(id).second)
            out.push_back(id);
    return out;
}

J Selection::target(bool item) const
{
    J t;
    if (m_all) {
        t.set("page", page).set("all", true).set("except", Jv::strings(std::vector<std::string>(except.begin(), except.end())));
        return t;
    }
    std::vector<std::string> oids;
    for (const std::string &id : ordered()) {
        const std::string oid = item && itemOid ? itemOid(id) : id;
        if (!oid.empty() && std::find(oids.begin(), oids.end(), oid) == oids.end())
            oids.push_back(oid);
    }
    t.set("oids", Jv::strings(oids));
    return t;
}

GtkWidget *Selection::button(const std::string &name) const
{
    std::function<GtkWidget *(GtkWidget *)> find = [&](GtkWidget *w) -> GtkWidget * {
        if (!w)
            return nullptr;
        if (name == gtk_widget_get_name(w))
            return w;
        for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
            if (GtkWidget *f = find(c))
                return f;
        return nullptr;
    };
    return find(m_bar);
}

void Selection::syncCheck(GtkWidget *check)
{
    for (const Check &c : m_checks)
        if (c.w == check) {
            m_syncing = true;
            gtk_check_button_set_active(GTK_CHECK_BUTTON(check), selected(c.id()));
            m_syncing = false;
        }
}

void Selection::changed()
{
    m_syncing = true;
    for (const Check &c : m_checks)
        gtk_check_button_set_active(GTK_CHECK_BUTTON(c.w), selected(c.id()));
    m_syncing = false;
    if (m_on)
        sendBar();
    redraw(false);
}

// --- loomd ---------------------------------------------------------------------------------------------------------------------------
// selectionBar {surface, kind, oids | page + all + except, hint: {smallscreen}} whenever the selection changes; one call per burst of changes.
void Selection::sendBar()
{
    if (m_pendingSend)
        return;
    m_pendingSend = 1;
    g_idle_add_once(+[](gpointer p) {
        auto *w = static_cast<std::pair<Selection *, std::weak_ptr<bool>> *>(p);
        if (!w->second.expired() && w->first->m_on) {
            Selection *self = w->first;
            self->m_pendingSend = 0;
            J a{{"surface", self->surface}, {"kind", self->kind}, {"hint", J{{"smallscreen", windowCollapsed()}}}};
            mergeInto(a, self->target(false));
            S().call("selectionBar", a);
            self->m_sent = true;
        } else if (!w->second.expired()) {
            w->first->m_pendingSend = 0;
        }
        delete w;
    }, new std::pair<Selection *, std::weak_ptr<bool>>(this, std::weak_ptr<bool>(m_alive)));
}

void Selection::sendClear()
{
    if (!m_sent)
        return;
    m_sent = false;
    if (S().connected())
        S().call("selectionBarClear");
}

// --- the bar -------------------------------------------------------------------------------------------------------------------------
// Draws the `selectionBar` prop and nothing else. While the prop is not the answer to this selection yet (it names another surface, or
// another count) the buttons stay as they were and go insensitive.
void Selection::redraw(bool force)
{
    if (!m_bar)
        return;
    JsonObject *p = S().propObj("selectionBar");
    const size_t n = count();
    const bool fresh = p && jstr(p, "surface") == surface && jstr(p, "kind") == kind && size_t(jint(p, "count", -1)) == n;
    // the count: the Core's text when it answers this selection, ours until then
    const std::string text = fresh && !jstr(p, "countText").empty() ? jstr(p, "countText") : std::to_string(n) + " selected";
    if (fresh) {
        // what the buttons are, without the numbers that change with every tick
        J copy(p);
        for (const char *k : {"count", "countText", "oids"})
            json_object_remove_member(copy.obj(), k);
        copy.set("collapsed", windowCollapsed());
        const std::string sig = copy.text();
        if (force || sig != m_sig) {
            m_sig = sig;
            clearChildren(m_end);
            clearChildren(m_start);
            const bool narrow = windowCollapsed();
            // start: stop selecting, the count (a menu on the browsers)
            GtkWidget *close = iconButton("window-close-symbolic", "Stop selecting", {"flat", "circular"});
            gtk_widget_set_name(close, "selection-close");
            onClick(close, [this] { setOn(false); });
            gtk_box_append(GTK_BOX(m_start), close);
            if (jbool(p, "selectAll")) {
                m_count = gtk_menu_button_new();
                gtk_widget_set_name(m_count, "sel-count");
                gtk_menu_button_set_always_show_arrow(GTK_MENU_BUTTON(m_count), TRUE);
                addClasses(m_count, {"flat"});
                gtk_menu_button_set_label(GTK_MENU_BUTTON(m_count), text.c_str());
                GtkWidget *box = vbox(0);
                gtk_widget_set_size_request(box, 160, -1);
                JsonArray *menu = jarr(p, "selectMenu");
                GtkWidget *pop = gtk_popover_new();
                for (guint i = 0; i < jlen(menu); ++i) {
                    JsonObject *e = jat(menu, i);
                    const std::string id = jstr(e, "id");
                    gtk_box_append(GTK_BOX(box), menuRow(id == "selectAll" ? "sel-select-all" : "sel-select-none", jstr(e, "label"), pop, [this, id] {
                        if (id == "selectAll")
                            selectAll();
                        else
                            selectNone();
                    }));
                }
                setMargins(box, sp::xs);
                gtk_popover_set_child(GTK_POPOVER(pop), box);
                if (!app().shot.out.empty())
                    gtk_popover_set_autohide(GTK_POPOVER(pop), FALSE);
                adaptivePopover(pop, "Selection");
                gtk_menu_button_set_popover(GTK_MENU_BUTTON(m_count), pop);
                gtk_box_append(GTK_BOX(m_start), m_count);
            } else {
                m_count = label(text, {"heading"});
                gtk_widget_set_name(m_count, "sel-count");
                gtk_widget_set_margin_start(m_count, sp::s);
                gtk_box_append(GTK_BOX(m_start), m_count);
            }
            // end, left to right: the surface's own buttons (Edit, Merge, Remove, Delete), the ⋯, Play
            auto surfaceButton = [&](const char *key, const char *icon, const char *name, bool destructive, std::function<void(JsonObject *)> fn) {
                JsonObject *b = jobj(p, key);
                if (!b)
                    return;
                GtkWidget *w = barButton(icon, jstr(b, "label"), name, destructive, narrow);
                gtk_widget_set_sensitive(w, jbool(b, "enabled", true));
                // a private copy: the prop is replaced when the selection changes
                g_object_set_data_full(G_OBJECT(w), "button", new J(b), +[](gpointer d) { delete static_cast<J *>(d); });
                onClick(w, [fn, w] { fn(static_cast<J *>(g_object_get_data(G_OBJECT(w), "button"))->obj()); });
                gtk_box_append(GTK_BOX(m_end), w);
            };
            surfaceButton("edit", "document-edit-symbolic", "sel-edit", false, [this](JsonObject *) {
                if (onEdit)
                    onEdit(*this);
            });
            surfaceButton("merge", "emblem-synchronizing-symbolic", "sel-merge", false, [this](JsonObject *b) { selectionMerge(*this, b); });
            surfaceButton("remove", "list-remove-symbolic", "sel-remove", false, [this](JsonObject *b) { selectionRemove(*this, b); });
            surfaceButton("delete", "user-trash-symbolic", "sel-delete", true, [this](JsonObject *b) { selectionDelete(*this, b); });
            if (jbool(p, "more")) {
                GtkWidget *more = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
                gtk_widget_set_name(more, "sel-more");
                onClick(more, [this, more] { selectionMore(*this, more); });
                gtk_box_append(GTK_BOX(m_end), more);
            }
            // Roon's play button: the user's Settings > Play actions list for the selection's kind (loomd's `play`), the first
            // entry the click, the others the dropdown; none left: Roon's "No Play actions available".
            JsonArray *play = jarr(p, "play");
            if (jlen(play) > 1) {
                GtkWidget *split = adw_split_button_new();
                gtk_widget_set_name(split, "sel-play");
                addClasses(split, {"suggested-action"});
                gtk_widget_set_valign(split, GTK_ALIGN_CENTER);
                adw_split_button_set_label(ADW_SPLIT_BUTTON(split), jstr(jat(play, 0), "label").c_str());
                adw_split_button_set_dropdown_tooltip(ADW_SPLIT_BUTTON(split), "More play options");
                GtkWidget *box = vbox(0);
                gtk_widget_set_size_request(box, 180, -1);
                GtkWidget *pop = gtk_popover_new();
                for (guint i = 1; i < jlen(play); ++i) {
                    JsonObject *e = jat(play, i);
                    const std::string how = jstr(e, "how");
                    gtk_box_append(GTK_BOX(box), menuRow("sel-play-" + how, jstr(e, "label"), pop, [this, how] { selectionPlay(*this, how); }));
                }
                setMargins(box, sp::xs);
                gtk_popover_set_child(GTK_POPOVER(pop), box);
                if (!app().shot.out.empty())
                    gtk_popover_set_autohide(GTK_POPOVER(pop), FALSE);
                adaptivePopover(pop, "Play");
                adw_split_button_set_popover(ADW_SPLIT_BUTTON(split), GTK_POPOVER(pop));
                const std::string first = jstr(jat(play, 0), "how");
                onClick(split, [this, first] { selectionPlay(*this, first); });
                gtk_box_append(GTK_BOX(m_end), split);
            } else if (jlen(play) == 1) {
                GtkWidget *one = gtk_button_new_with_label(jstr(jat(play, 0), "label").c_str());
                addClasses(one, {"suggested-action"});
                gtk_widget_set_valign(one, GTK_ALIGN_CENTER);
                gtk_widget_set_name(one, "sel-play");
                const std::string first = jstr(jat(play, 0), "how");
                onClick(one, [this, first] { selectionPlay(*this, first); });
                gtk_box_append(GTK_BOX(m_end), one);
            } else if (jarr(p, "play") && jint(p, "count", 1) > 0) {
                GtkWidget *none = gtk_button_new_with_label("No Play actions available");
                addClasses(none, {"flat"});
                gtk_widget_set_valign(none, GTK_ALIGN_CENTER);
                gtk_widget_set_tooltip_text(none, "Please visit Settings to customize Play actions");
                gtk_widget_set_name(none, "sel-play-none");
                onClick(none, [] { openSettings("playactions"); });
                gtk_box_append(GTK_BOX(m_end), none);
            }
        }
        // the count of this answer
        if (m_count && GTK_IS_MENU_BUTTON(m_count))
            gtk_menu_button_set_label(GTK_MENU_BUTTON(m_count), text.c_str());
        else if (m_count && GTK_IS_LABEL(m_count))
            gtk_label_set_text(GTK_LABEL(m_count), text.c_str());
        gtk_widget_set_sensitive(m_end, TRUE);
        return;
    }
    // not answered yet: the count we know, the buttons wait
    if (m_sig.empty()) {
        clearChildren(m_end);
        clearChildren(m_start);
        GtkWidget *close = iconButton("window-close-symbolic", "Stop selecting", {"flat", "circular"});
        gtk_widget_set_name(close, "selection-close");
        onClick(close, [this] { setOn(false); });
        gtk_box_append(GTK_BOX(m_start), close);
        m_count = label(text, {"heading"});
        gtk_widget_set_name(m_count, "sel-count");
        gtk_widget_set_margin_start(m_count, sp::s);
        gtk_box_append(GTK_BOX(m_start), m_count);
        return;
    }
    if (m_count && GTK_IS_MENU_BUTTON(m_count))
        gtk_menu_button_set_label(GTK_MENU_BUTTON(m_count), text.c_str());
    else if (m_count && GTK_IS_LABEL(m_count))
        gtk_label_set_text(GTK_LABEL(m_count), text.c_str());
    gtk_widget_set_sensitive(m_end, FALSE);
}

GtkWidget *Selection::bar()
{
    m_bar = gtk_action_bar_new();
    gtk_widget_add_css_class(m_bar, "selection-bar");
    gtk_widget_set_name(m_bar, "selection-bar");
    m_start = hbox(sp::toolbar);
    m_end = hbox(sp::s);
    gtk_action_bar_pack_start(GTK_ACTION_BAR(m_bar), m_start);
    gtk_action_bar_pack_end(GTK_ACTION_BAR(m_bar), m_end);
    S().watch(m_bar, "selectionBar", [this] { redraw(false); }, false);
    // Merge, Remove and Delete depend on the phone layout: ask again when it flips; and again when the page comes back on screen.
    onCollapsedChanged(m_bar, [this] {
        if (m_on) {
            sendBar();
            m_sig.clear();
            redraw(true);
        }
    });
    loom::gtk::on(m_bar, "map", [this] {
        if (m_on)
            sendBar();
    });
    // the page goes under another one: the bar prop isn't this selection's any more (it asks again when the page comes back)
    loom::gtk::on(m_bar, "unmap", [this] {
        if (m_on)
            sendClear();
    });
    onDestroy(m_bar, [this] {
        if (m_on)
            sendClear();
    });
    redraw(true);
    return m_bar;
}

GtkWidget *attachSelection(const Page &p, Selection &sel, const char *tip)
{
    GtkWidget *toggle = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(toggle), "selection-mode-symbolic");
    gtk_widget_set_name(toggle, "select-toggle");
    gtk_widget_set_tooltip_text(toggle, tip);
    gtk_accessible_update_property(GTK_ACCESSIBLE(toggle), GTK_ACCESSIBLE_PROPERTY_LABEL, tip, -1);
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), toggle);
    GtkWidget *bar = sel.bar();
    adw_toolbar_view_add_bottom_bar(p.toolbar, bar);
    adw_toolbar_view_set_reveal_bottom_bars(p.toolbar, FALSE);
    AdwToolbarView *toolbar = p.toolbar;
    Selection *self = &sel;
    auto inner = sel.modeChanged;
    sel.modeChanged = [toggle, toolbar, inner](bool on) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(toggle), on);
        adw_toolbar_view_set_reveal_bottom_bars(toolbar, on);
        if (inner)
            inner(on);
    };
    on(toggle, "toggled", [toggle, self] { self->setOn(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle))); });
    registerSelectKeys(toggle, [self] {
        self->setOn(true);
        self->selectAll();
    }, [self] { self->selectNone(); });
    onDestroy(p.widget(), [self] { self->modeChanged = nullptr; });
    return toggle;
}

GtkWidget *selectableWrap(Selection &sel, GtkWidget *w, const std::string &label)
{
    GtkWidget *ov = gtk_overlay_new();
    gtk_overlay_set_child(GTK_OVERLAY(ov), w);
    GtkWidget *check = gtk_check_button_new();
    addClasses(check, {"selection-mode"});
    gtk_widget_set_name(check, "row-check");
    gtk_widget_set_halign(check, GTK_ALIGN_START);
    gtk_widget_set_valign(check, GTK_ALIGN_START);
    setMargins(check, sp::s);
    gtk_widget_set_can_target(check, FALSE);
    gtk_widget_set_focusable(check, FALSE);
    gtk_widget_set_visible(check, sel.on());
    g_object_set_data(G_OBJECT(check), "sel-follows-mode", GINT_TO_POINTER(1));
    if (!label.empty())
        gtk_accessible_update_property(GTK_ACCESSIBLE(check), GTK_ACCESSIBLE_PROPERTY_LABEL, ("Select " + label).c_str(), -1);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), check);
    g_object_set_data(G_OBJECT(check), "selection-of", &sel);
    sel.attach(check, [ov] {
        const char *id = static_cast<const char *>(g_object_get_data(G_OBJECT(ov), "sel-id"));
        return std::string(id ? id : "");
    });
    GtkGesture *click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_PRIMARY);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click), GTK_PHASE_CAPTURE);
    Selection *self = &sel;
    g_signal_connect_data(click, "pressed", cb(+[](GtkGestureClick *g, int, double, double, gpointer ud) {
        auto *pair = static_cast<std::pair<Selection *, GtkWidget *> *>(ud);
        const char *idp = static_cast<const char *>(g_object_get_data(G_OBJECT(pair->second), "sel-id"));
        const std::string id = idp ? idp : "";
        if (id.empty())
            return;
        if (pair->first->ctrlClick(id) || (pair->first->on() && (pair->first->toggle(id), true)))
            gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
    }), new std::pair<Selection *, GtkWidget *>(self, ov),
        +[](gpointer p, GClosure *) { delete static_cast<std::pair<Selection *, GtkWidget *> *>(p); }, GConnectFlags(0));
    gtk_widget_add_controller(ov, GTK_EVENT_CONTROLLER(click));
    return ov;
}

void selectableSetId(GtkWidget *wrap, const std::string &id)
{
    g_object_set_data_full(G_OBJECT(wrap), "sel-id", g_strdup(id.c_str()), g_free);
    // the check follows the id it has now
    for (GtkWidget *c = gtk_widget_get_first_child(wrap); c; c = gtk_widget_get_next_sibling(c))
        if (GTK_IS_CHECK_BUTTON(c)) {
            if (auto *sel = static_cast<Selection *>(g_object_get_data(G_OBJECT(c), "selection-of")))
                sel->syncCheck(c);
        }
}

} // namespace loom::gtk
