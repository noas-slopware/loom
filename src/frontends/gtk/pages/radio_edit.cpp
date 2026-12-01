// Roon's station editor (dialog_edit_channel, radiobrowser.broo:1713): "Edit station", or "Add station" in create mode (after
// "Enter station URL"). Every field Roon has: Name, Description, Website, Broadcast location, Frequency, Band, Languages, Stream
// URL (with a copy button), Image (a picked file, "Remove image"); each field has a check mark that puts back the received value.
// liveRadioStationEdit loads liveRadio.stationEdit, liveRadioStationSave writes it (Roon's error texts come back in
// stationEdit.error and keep the dialog open; `saved` closes it), liveRadioStationClose goes out when it closes.
#include "lists.h"

#include <algorithm>
#include <map>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Editor {
    AdwDialog *dlg = nullptr;
    GtkWidget *save = nullptr, *stack = nullptr, *body = nullptr, *banner = nullptr, *imageRow = nullptr, *imageArt = nullptr;
    std::string key, builtFor, image, pickedImage;
    bool removeImage = false, saving = false;
    std::map<std::string, GtkWidget *> rows;          // field -> entry row
    std::map<std::string, std::string> received;     // field -> the value loomd sent
};

std::string joined(JsonArray *a)
{
    std::string out;
    for (guint i = 0; i < jlen(a); ++i)
        out += (out.empty() ? "" : ", ") + jstrAt(a, i);
    return out;
}

std::vector<std::string> split(const std::string &s)
{
    std::vector<std::string> out;
    size_t at = 0;
    while (at <= s.size()) {
        size_t c = s.find(',', at);
        if (c == std::string::npos)
            c = s.size();
        std::string part = s.substr(at, c - at);
        const size_t a = part.find_first_not_of(' '), b = part.find_last_not_of(' ');
        if (a != std::string::npos)
            out.push_back(part.substr(a, b - a + 1));
        at = c + 1;
    }
    return out;
}

// An entry row with Roon's reset check mark (reset_<field>): shown while the text differs from what came in.
GtkWidget *field(Editor *e, GtkWidget *group, const char *field, const char *title, const std::string &value, bool copy = false)
{
    GtkWidget *row = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    gtk_editable_set_text(GTK_EDITABLE(row), value.c_str());
    gtk_widget_set_name(row, (std::string("station-") + field).c_str());
    e->rows[field] = row;
    e->received[field] = value;
    GtkWidget *reset = iconButton("object-select-symbolic", "Reset", {"flat", "circular"});
    gtk_widget_set_valign(reset, GTK_ALIGN_CENTER);
    gtk_widget_set_name(reset, (std::string("station-reset-") + field).c_str());
    gtk_widget_set_visible(reset, FALSE);
    adw_entry_row_add_suffix(ADW_ENTRY_ROW(row), reset);
    const std::string f = field;
    onClick(reset, [e, row, f] { gtk_editable_set_text(GTK_EDITABLE(row), e->received[f].c_str()); });
    on(row, "changed", [e, row, reset, f] { gtk_widget_set_visible(reset, gtk_editable_get_text(GTK_EDITABLE(row)) != e->received[f]); });
    if (copy) {
        GtkWidget *cp = iconButton("edit-copy-symbolic", "Copy", {"flat", "circular"});
        gtk_widget_set_valign(cp, GTK_ALIGN_CENTER);
        gtk_widget_set_name(cp, (std::string("station-copy-") + field).c_str());
        onClick(cp, [row] {
            const char *t = gtk_editable_get_text(GTK_EDITABLE(row));
            if (GdkClipboard *c = gtk_widget_get_clipboard(row)) {
                gdk_clipboard_set_text(c, t);
                app().toast("Copied to clipboard");
            } else {
                app().toast("Failed to copy to clipboard");
            }
        });
        adw_entry_row_add_suffix(ADW_ENTRY_ROW(row), cp);
    }
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), row);
    return row;
}

void setImage(Editor *e)
{
    const std::string shown = !e->pickedImage.empty() ? std::string() : e->removeImage ? std::string() : e->image;
    coverSetKey(e->imageArt, shown);
    adw_action_row_set_subtitle(ADW_ACTION_ROW(e->imageRow), !e->pickedImage.empty() ? e->pickedImage.c_str() : e->removeImage || e->image.empty() ? "Default image" : "");
}

void build(Editor *e, JsonObject *st)
{
    clearChildren(e->body);
    e->rows.clear();
    e->received.clear();
    e->image = jstr(st, "image");
    e->pickedImage.clear();
    e->removeImage = false;
    const bool create = jstr(st, "mode") == "create";
    adw_dialog_set_title(e->dlg, jstr(st, "title").empty() ? (create ? "Add station" : "Edit station") : jstr(st, "title").c_str());
    gtk_button_set_label(GTK_BUTTON(e->save), jstr(st, "saveLabel").empty() ? (create ? "Add station" : "Save") : jstr(st, "saveLabel").c_str());
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g1 = adw_preferences_group_new();
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g1));
    field(e, g1, "name", "Name", jstr(st, "name"));
    field(e, g1, "description", "Description", jstr(st, "description"));
    field(e, g1, "website", "Website", jstr(st, "website"));
    field(e, g1, "location", "Broadcast location", jstr(st, "location"));
    field(e, g1, "frequency", "Frequency", jstr(st, "frequency"));
    field(e, g1, "band", "Band", jstr(st, "band"));
    field(e, g1, "languages", "Languages", joined(jarr(st, "languages")));
    JsonArray *urls = jarr(st, "urls");
    std::string url = jlen(urls) ? jstrAt(urls, 0) : jstr(st, "url");
    field(e, g1, "url", "Stream URL", url, true);
    // the image: picked file, the current picture, "Remove image"
    GtkWidget *g2 = adw_preferences_group_new();
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g2));
    e->imageRow = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(e->imageRow), "Image");
    e->imageArt = cover("", 56, CoverShape::Square, "loom-radio-symbolic");
    adw_action_row_add_prefix(ADW_ACTION_ROW(e->imageRow), e->imageArt);
    GtkWidget *pick = gtk_button_new_with_label("Add image");
    gtk_widget_set_valign(pick, GTK_ALIGN_CENTER);
    gtk_widget_set_name(pick, "station-image-pick");
    GtkWidget *remove = gtk_button_new_with_label("Remove image");
    addClasses(remove, {"flat"});
    gtk_widget_set_valign(remove, GTK_ALIGN_CENTER);
    gtk_widget_set_name(remove, "station-image-remove");
    adw_action_row_add_suffix(ADW_ACTION_ROW(e->imageRow), pick);
    adw_action_row_add_suffix(ADW_ACTION_ROW(e->imageRow), remove);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), e->imageRow);
    onClick(remove, [e] {
        e->removeImage = true;
        e->pickedImage.clear();
        setImage(e);
    });
    onClick(pick, [e] {
        GtkFileDialog *fd = gtk_file_dialog_new();
        gtk_file_dialog_set_title(fd, "Image");
        GtkFileFilter *ff = gtk_file_filter_new();
        gtk_file_filter_add_mime_type(ff, "image/*");
        GListStore *filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
        g_list_store_append(filters, ff);
        gtk_file_dialog_set_filters(fd, G_LIST_MODEL(filters));
        g_object_unref(filters);
        g_object_unref(ff);
        gtk_file_dialog_open(fd, GTK_WINDOW(app().win), nullptr, +[](GObject *src, GAsyncResult *res, gpointer ud) {
            auto *ed = static_cast<Editor *>(ud);
            if (GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, nullptr)) {
                if (gchar *path = g_file_get_path(f)) {
                    ed->pickedImage = path;
                    ed->removeImage = false;
                    g_free(path);
                    setImage(ed);
                }
                g_object_unref(f);
            }
        }, e);
        g_object_unref(fd);
    });
    setImage(e);
    gtk_widget_set_vexpand(page, TRUE);
    gtk_box_append(GTK_BOX(e->body), page);
}

void render(Editor *e)
{
    JsonObject *st = jobj(S().propObj("liveRadio"), "stationEdit");
    if (!st || (!e->key.empty() && jstr(st, "key") != e->key && jstr(st, "mode") != "create")) {
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(e->stack), "loading");
        return;
    }
    // Roon's errors (NameMissing, NoMediaUrls, InvalidUrl, NetworkError, NotFound, other) keep the dialog open
    JsonObject *err = jobj(st, "error");
    adw_banner_set_title(ADW_BANNER(e->banner), jstr(err, "text").c_str());
    adw_banner_set_revealed(ADW_BANNER(e->banner), !jstr(err, "text").empty());
    gtk_widget_set_sensitive(e->save, !jbool(st, "saving"));
    if (jbool(st, "saved")) {
        adw_dialog_close(e->dlg);
        return;
    }
    // build once per station (a save's answer must not wipe what is typed)
    const std::string sig = jstr(st, "key") + "|" + jstr(st, "mode");
    if (sig != e->builtFor) {
        e->builtFor = sig;
        if (e->key.empty())
            e->key = jstr(st, "key");
        build(e, st);
    }
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(e->stack), "form");
}

} // namespace

void openStationEditor(const std::string &key)
{
    if (!key.empty())
        S().call("liveRadioStationEdit", J{{"key", key}});
    auto *e = new Editor;
    e->key = key;
    e->dlg = adw_dialog_new();
    adw_dialog_set_title(e->dlg, key.empty() ? "Add station" : "Edit station");
    adw_dialog_set_content_width(e->dlg, 480);
    adw_dialog_set_content_height(e->dlg, 700);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), cancel);
    e->save = gtk_button_new_with_label(key.empty() ? "Add station" : "Save");
    gtk_widget_set_name(e->save, "station-save");
    addClasses(e->save, {"suggested-action"});
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), e->save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    e->banner = adw_banner_new("");
    gtk_widget_set_name(e->banner, "station-error");
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), e->banner);
    e->stack = adw_view_stack_new();
    e->body = vbox(0);
    adw_view_stack_add_named(ADW_VIEW_STACK(e->stack), spinnerPage(), "loading");
    adw_view_stack_add_named(ADW_VIEW_STACK(e->stack), e->body, "form");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), e->stack);
    adw_dialog_set_child(e->dlg, tv);
    onClick(cancel, [e] { adw_dialog_close(e->dlg); });
    onClick(e->save, [e] {
        auto text = [e](const char *f) { return e->rows.count(f) ? std::string(gtk_editable_get_text(GTK_EDITABLE(e->rows[f]))) : std::string(); };
        J args{{"key", e->key}, {"name", text("name")}, {"description", text("description")}, {"website", text("website")}, {"location", text("location")},
               {"frequency", text("frequency")}, {"band", text("band")}, {"languages", Jv::strings(split(text("languages")))},
               {"urls", Jv::strings(text("url").empty() ? std::vector<std::string>{} : std::vector<std::string>{text("url")})}};
        if (!e->pickedImage.empty())
            args.set("image", e->pickedImage);
        else if (e->removeImage)
            args.set("removeImage", true);
        S().call("liveRadioStationSave", args);
    });
    S().watch(e->stack, "liveRadio", [e] { render(e); });
    g_object_set_data_full(G_OBJECT(e->dlg), "editor", e, +[](gpointer p) { delete static_cast<Editor *>(p); });
    on(e->dlg, "closed", [] { S().call("liveRadioStationClose"); });
    app().present(e->dlg);
}

} // namespace loom::gtk
