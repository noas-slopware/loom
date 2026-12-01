#include "selection.h"

#include "app.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>

namespace loom::gtk {

namespace {
Selection *g_active = nullptr;
using SelIdx = std::pair<Selection *, size_t>;
}

Selection::Selection() = default;

Selection::~Selection()
{
    if (g_active == this)
        g_active = nullptr;
}

// Only while its page is on screen: a selection left on under another page is not the one Ctrl+A or Escape mean.
Selection *Selection::active() { return g_active && g_active->m_bar && gtk_widget_get_mapped(g_active->m_bar) ? g_active : nullptr; }

void Selection::setOn(bool on)
{
    if (m_on == on)
        return;
    m_on = on;
    if (on)
        g_active = this;
    else if (g_active == this)
        g_active = nullptr;
    if (!on)
        ids.clear();
    for (const Check &c : m_checks)
        if (g_object_get_data(G_OBJECT(c.w), "sel-follows-mode"))
            gtk_widget_set_visible(c.w, on);
    if (modeChanged)
        modeChanged(on);
    changed();
}

void Selection::set(const std::string &id, bool selected)
{
    if (selected)
        ids.insert(id);
    else
        ids.erase(id);
    changed();
}

void Selection::selectAll()
{
    if (!allIds)
        return;
    for (const std::string &id : allIds())
        if (!id.empty())
            ids.insert(id);
    changed();
}

void Selection::selectNone()
{
    ids.clear();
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
            }
    });
    m_syncing = true;
    gtk_check_button_set_active(GTK_CHECK_BUTTON(check), ids.count(m_checks.back().id()) > 0);
    m_syncing = false;
}

std::vector<std::string> Selection::ordered() const
{
    if (!allIds)
        return list();
    std::vector<std::string> out;
    for (const std::string &id : allIds())
        if (ids.count(id))
            out.push_back(id);
    return out;
}

GtkWidget *Selection::button(const std::string &name) const
{
    for (GtkWidget *b : m_buttons)
        if (name == gtk_widget_get_name(b))
            return b;
    return nullptr;
}

void Selection::syncCheck(GtkWidget *check)
{
    for (const Check &c : m_checks)
        if (c.w == check) {
            m_syncing = true;
            gtk_check_button_set_active(GTK_CHECK_BUTTON(check), ids.count(c.id()) > 0);
            m_syncing = false;
        }
}

void Selection::changed()
{
    m_syncing = true;
    for (const Check &c : m_checks)
        gtk_check_button_set_active(GTK_CHECK_BUTTON(c.w), ids.count(c.id()) > 0);
    m_syncing = false;
    if (m_title) {
        const size_t n = ids.size();
        gtk_label_set_text(GTK_LABEL(m_title), (title ? title(n) : std::to_string(n) + " selected").c_str());
    }
    if (m_toggleAll)
        gtk_button_set_label(GTK_BUTTON(m_toggleAll), ids.empty() ? "Select all" : "Deselect all");
    for (size_t i = 0; i < m_buttons.size() && i < actions.size(); ++i)
        gtk_widget_set_sensitive(m_buttons[i], actions[i].enabled ? actions[i].enabled(ids.size()) : !ids.empty());
}

GtkWidget *Selection::bar()
{
    m_bar = adw_wrap_box_new();   // wraps on a phone: the count, Select all, the actions and the close button
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(m_bar), 8);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(m_bar), 4);
    adw_wrap_box_set_align(ADW_WRAP_BOX(m_bar), 0.0f);
    gtk_widget_add_css_class(m_bar, "selection-bar");
    gtk_widget_set_name(m_bar, "selection-bar");
    setMargins(m_bar, 6, 12, 6, 12);
    m_title = label("", {"heading"});
    gtk_widget_set_valign(m_title, GTK_ALIGN_CENTER);
    adw_wrap_box_append(ADW_WRAP_BOX(m_bar), m_title);
    m_toggleAll = gtk_button_new_with_label("Select all");
    addClasses(m_toggleAll, {"flat"});
    gtk_widget_set_name(m_toggleAll, "select-all");
    gtk_widget_set_tooltip_text(m_toggleAll, "Select all (Ctrl+A), deselect all (Ctrl+D)");
    onClick(m_toggleAll, [this] {
        if (ids.empty())
            selectAll();
        else
            selectNone();
    });
    adw_wrap_box_append(ADW_WRAP_BOX(m_bar), m_toggleAll);
    for (size_t i = 0; i < actions.size(); ++i) {
        const SelAction &a = actions[i];
        GtkWidget *b;
        if (a.choices) {
            b = gtk_menu_button_new();
            GtkWidget *content = adw_button_content_new();
            adw_button_content_set_label(ADW_BUTTON_CONTENT(content), a.label.c_str());
            if (!a.icon.empty())
                adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(content), a.icon.c_str());
            gtk_menu_button_set_child(GTK_MENU_BUTTON(b), content);
            GtkWidget *pop = gtk_popover_new();
            gtk_menu_button_set_popover(GTK_MENU_BUTTON(b), pop);
            gtk_widget_set_name(pop, ("sel-menu-" + a.name).c_str());
            if (!app().shot.out.empty())
                gtk_popover_set_autohide(GTK_POPOVER(pop), FALSE);   // headless screenshots have no seat to grab
            // the menu is built when it opens: what can be chosen may change
            g_signal_connect(pop, "show", cb(+[](GtkWidget *popover, gpointer ud) {
                auto *pair = static_cast<SelIdx *>(ud);
                Selection *sel = pair->first;
                const SelAction &act = sel->actions[pair->second];
                GtkWidget *box = vbox(2);
                setMargins(box, 4);
                const auto choices = act.choices();
                if (choices.empty())
                    gtk_box_append(GTK_BOX(box), label("Nothing to choose here.", {"dim-label"}));
                for (const auto &[text, value] : choices) {
                    GtkWidget *item = gtk_button_new();
                    gtk_button_set_child(GTK_BUTTON(item), label(text, {}, 0.0f));   // menu rows read from the start edge
                    addClasses(item, {"flat"});
                    gtk_widget_set_name(item, ("sel-choice-" + value).c_str());
                    const std::string v = value;
                    const size_t idx = pair->second;
                    onClick(item, [sel, popover, v, idx] {
                        gtk_popover_popdown(GTK_POPOVER(popover));
                        if (sel->actions[idx].run)
                            sel->actions[idx].run(sel->list(), v);
                    });
                    gtk_box_append(GTK_BOX(box), item);
                }
                gtk_popover_set_child(GTK_POPOVER(popover), box);
            }), new SelIdx(this, i));
            adaptivePopover(pop, a.label);   // a bottom sheet while the window is narrow
        } else {
            b = gtk_button_new();
            GtkWidget *content = adw_button_content_new();
            adw_button_content_set_label(ADW_BUTTON_CONTENT(content), a.label.c_str());
            if (!a.icon.empty())
                adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(content), a.icon.c_str());
            gtk_button_set_child(GTK_BUTTON(b), content);
            onClick(b, [this, i] {
                if (actions[i].run)
                    actions[i].run(list(), "");
            });
        }
        if (a.destructive)
            addClasses(b, {"destructive-action"});
        if (!a.name.empty())
            gtk_widget_set_name(b, a.name.c_str());
        if (!a.tip.empty())
            gtk_widget_set_tooltip_text(b, a.tip.c_str());
        m_buttons.push_back(b);
        adw_wrap_box_append(ADW_WRAP_BOX(m_bar), b);
    }
    GtkWidget *close = iconButton("window-close-symbolic", "Stop selecting", {"flat", "circular"});
    gtk_widget_set_name(close, "selection-close");
    onClick(close, [this] { setOn(false); });
    adw_wrap_box_append(ADW_WRAP_BOX(m_bar), close);
    changed();
    return m_bar;
}

} // namespace loom::gtk
