// The library folder browser's selection bar (Roon's folderbrowser surface: "N tracks selected"): the track rows of a
// folder take a check box in selection mode; play, the ⋯ menu and the bar come from loomd's selectionBar {surface: folder}.
// The composer page's compositions get the same bar with Roon's "Merge compositions" (surface composer).
#include "pages.h"
#include "../spacing.h"

#include "../selection.h"
#include "table.h"

namespace loom::gtk {

namespace {
Store &S() { return app().store; }
}

void setupFolderSelection(const Page &p, Selection &sel)
{
    sel.surface = "folder";
    sel.kind = "track";
    sel.context = "folder";
    sel.allIds = [] {
        std::vector<std::string> ids;
        Model *m = S().model("library:folderItems");
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i); r && (jstr(r, "kind") == "track" || jstr(r, "kind") == "folder") && !jstr(r, "oid").empty())
                ids.push_back(jstr(r, "oid"));
        return ids;
    };
    attachSelection(p, sel, "Select tracks");
}

GtkWidget *folderRowCheck(Selection &sel, TableCell *tc)
{
    GtkWidget *check = gtk_check_button_new();
    addClasses(check, {"selection-mode"});
    gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
    gtk_widget_set_name(check, "row-check");
    gtk_widget_set_visible(check, sel.on());
    g_object_set_data(G_OBJECT(check), "sel-follows-mode", GINT_TO_POINTER(1));
    // ED-054: file rows and folder rows (loomd expands a folder to the tracks under it) go into the selection by oid
    sel.attach(check, [tc] { return tc->row ? jstr(tc->row, "oid") : std::string(); });
    return check;
}

void folderRowCheckSync(GtkWidget *check, JsonObject *row)
{
    const bool track = row && !jstr(row, "oid").empty();
    gtk_widget_set_opacity(check, track ? 1.0 : 0.0);
    gtk_widget_set_can_target(check, track);
    gtk_widget_set_focusable(check, track);
}

void setupComposerWorksSelection(const Page &p, Selection &sel, GtkWidget *tabs, std::function<std::vector<std::string>()> loadedWorkOids)
{
    sel.surface = "composer";
    sel.kind = "work";
    sel.context = "composer";
    sel.allIds = std::move(loadedWorkOids);
    GtkWidget *toggle = attachSelection(p, sel, "Select compositions");
    // the toggle belongs to the Compositions tab; leaving it ends the selection
    Selection *self = &sel;
    auto sync = [toggle, tabs, self] {
        const char *n = adw_view_stack_get_visible_child_name(ADW_VIEW_STACK(tabs));
        const bool here = n && std::string(n) == "compositions";
        gtk_widget_set_visible(toggle, here);
        if (!here && self->on())
            self->setOn(false);
    };
    on(tabs, "notify::visible-child-name", sync);
    sync();
}

GtkWidget *withSelectionCheck(Selection &sel, const std::string &id, GtkWidget *child)
{
    GtkWidget *box = hbox(sp::s);
    GtkWidget *check = gtk_check_button_new();
    addClasses(check, {"selection-mode"});
    gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
    gtk_widget_set_name(check, "row-check");
    gtk_widget_set_visible(check, sel.on());
    g_object_set_data(G_OBJECT(check), "sel-follows-mode", GINT_TO_POINTER(1));
    sel.attach(check, [id] { return id; });
    gtk_box_append(GTK_BOX(box), check);
    gtk_widget_set_hexpand(child, TRUE);
    gtk_box_append(GTK_BOX(box), child);
    return box;
}

} // namespace loom::gtk
