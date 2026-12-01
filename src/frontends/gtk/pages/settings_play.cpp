// Settings > Play actions (settings_play_actions_pane, menu_customize_play_buttons): one row per category with its
// Customize popup (a switch per action, drag to reorder, the first one the one-click action, Reset to default). Every
// change is saved at once with setSetting playActions {id, items}.
#include "settings.h"

#include <adwaita.h>

#include <algorithm>
#include <memory>

namespace loom::gtk {
namespace sui {

namespace {

std::string actionLabel(const std::string &how)
{
    JsonObject *labels = jobj(st().propObj("playActions"), "labels");
    if (!jstr(labels, how.c_str()).empty())
        return jstr(labels, how.c_str());
    static const std::pair<const char *, const char *> names[] = {{"now", "Play now"},         {"next", "Add next"},        {"queue", "Queue"},
                                                                  {"shuffle", "Shuffle"},      {"radio", "Start radio"},     {"nowFromHere", "Play from here"},
                                                                  {"nextFromHere", "Add next from here"}, {"queueFromHere", "Queue from here"}};
    for (const auto &[k, v] : names)
        if (how == k)
            return v;
    return how;
}

JsonObject *category(const std::string &id)
{
    JsonArray *cats = jarr(st().propObj("playActions"), "categories");
    for (guint i = 0; i < jlen(cats); ++i)
        if (jstr(jat(cats, i), "id") == id)
            return jat(cats, i);
    return nullptr;
}

std::vector<std::string> strings(JsonArray *a)
{
    std::vector<std::string> v;
    for (guint i = 0; i < jlen(a); ++i)
        v.push_back(jstrAt(a, i));
    return v;
}

void save(const std::string &id, const std::vector<std::string> &items)
{
    st().setSetting("playActions", Jv(J{{"id", id}, {"items", Jv::strings(items)}}));
}

// menu_customize_play_buttons for one category.
void customize(const std::string &id)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, jstr(category(id), "name").c_str());
    adw_dialog_set_content_width(d, 420);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = group(page, nullptr);
    gtk_widget_set_name(g, "playactions-list");
    GtkWidget *rg = group(page, nullptr);
    GtkWidget *reset = adw_button_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(reset), "Reset to default");
    gtk_widget_set_name(reset, "playactions-reset");
    on(reset, "activated", [id] { st().setSetting("playActions", Jv(J{{"id", id}, {"items", Jv(json_node_new(JSON_NODE_NULL))}})); });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(rg), reset);
    // The rows: the chosen actions in the user's order, then the others the category allows (off).
    dynamicRows(g, {"playActions"}, [id](std::vector<GtkWidget *> &rows) {
        JsonObject *c = category(id);
        auto items = std::make_shared<std::vector<std::string>>(strings(jarr(c, "items")));
        std::vector<std::string> order = *items;
        for (const std::string &v : strings(jarr(c, "valid")))
            if (std::find(order.begin(), order.end(), v) == order.end())
                order.push_back(v);
        for (size_t i = 0; i < order.size(); ++i) {
            const std::string how = order[i];
            const bool on2 = std::find(items->begin(), items->end(), how) != items->end();
            GtkWidget *row = adw_switch_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), actionLabel(how).c_str());
            if (i == 0 && on2)
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), "One click action");
            adw_switch_row_set_active(ADW_SWITCH_ROW(row), on2);
            gtk_widget_set_name(row, ("playactions-" + how).c_str());
            on(row, "notify::active", [row, id, how, items] {
                std::vector<std::string> next = *items;
                const bool want = adw_switch_row_get_active(ADW_SWITCH_ROW(row));
                const auto it = std::find(next.begin(), next.end(), how);
                if (want && it == next.end())
                    next.push_back(how);
                else if (!want && it != next.end())
                    next.erase(it);
                else
                    return;
                save(id, next);
            });
            if (on2 && items->size() > 1) {
                GtkWidget *handle = dragHandle();
                gtk_widget_set_name(handle, "playactions-drag");
                adw_action_row_add_prefix(ADW_ACTION_ROW(row), handle);
                const int idx = int(std::find(items->begin(), items->end(), how) - items->begin());
                makeReorderable(row, handle, 300000 + idx, [id, items](int from, int to) {
                    from -= 300000;
                    to -= 300000;
                    if (from < 0 || to < 0 || size_t(from) >= items->size() || size_t(to) >= items->size())
                        return;
                    std::vector<std::string> next = *items;
                    const std::string moved = next[size_t(from)];
                    next.erase(next.begin() + from);
                    next.insert(next.begin() + to, moved);
                    save(id, next);
                });
            }
            rows.push_back(row);
        }
    });
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    presentOver(d);
}

} // namespace

GtkWidget *playActionsTab()
{
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = group(page, "Play actions", "Customize which options are displayed when playing different kinds of content.");
    dynamicRows(g, {"playActions"}, [](std::vector<GtkWidget *> &rows) {
        JsonArray *cats = jarr(st().propObj("playActions"), "categories");
        for (guint i = 0; i < jlen(cats); ++i) {
            JsonObject *c = jat(cats, i);
            const std::string id = jstr(c, "id");
            std::string summary;
            for (const std::string &how : strings(jarr(c, "items")))
                summary += (summary.empty() ? "" : ", ") + actionLabel(how);
            GtkWidget *row = actionRow(jstr(c, "name"), summary.empty() ? "No Play actions available" : summary);
            GtkWidget *b = rowButton("Customize", [id] { customize(id); }, {"flat"});
            gtk_widget_set_name(b, ("playactions-customize-" + id).c_str());
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), b);
            rows.push_back(row);
        }
    });
    return page;
}

} // namespace sui
} // namespace loom::gtk
