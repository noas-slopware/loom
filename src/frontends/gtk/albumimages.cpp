// Roon's album image gallery (album page cover -> album_gallery): the album's images with their info, and "Set as album cover"
// after Roon's confirm. docs/ipc-protocol.md "New calls for item menus": albumImages, albumSetMainImage, albumImagesClear.
#include "menus.h"
#include "spacing.h"

#include "app.h"
#include "widgets.h"

#include <adwaita.h>

#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Gallery {
    AdwDialog *dlg = nullptr;
    GtkWidget *stack = nullptr, *main = nullptr, *info = nullptr, *count = nullptr, *set = nullptr, *strip = nullptr;
    std::string oid;
    int selected = 0;
    std::string sig;
};

std::string sizeText(JsonObject *im)
{
    const gint64 w = jint(im, "width", 0), h = jint(im, "height", 0);
    return w > 0 && h > 0 ? std::to_string(w) + " × " + std::to_string(h) : std::string();
}

void render(const std::shared_ptr<Gallery> &g)
{
    JsonObject *x = S().propObj("albumImages");
    if (!x || jstr(x, "oid") != g->oid || jbool(x, "loading")) {
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(g->stack), "loading");
        return;
    }
    JsonArray *images = jarr(x, "images");
    const guint n = jlen(images);
    if (n == 0) {
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(g->stack), "empty");
        return;
    }
    g->selected = std::min<int>(g->selected, int(n) - 1);
    JsonObject *im = jat(images, guint(g->selected));
    const std::string url = jstr(im, "url");
    app().art.loadInto(GTK_PICTURE(g->main), url, 0, "1by1");
    gtk_picture_set_content_fit(GTK_PICTURE(g->main), GTK_CONTENT_FIT_CONTAIN);
    const std::string sz = sizeText(im);
    std::string line = jstr(im, "title");
    if (!jstr(im, "subtitle").empty())
        line += line.empty() ? jstr(im, "subtitle") : " · " + jstr(im, "subtitle");
    if (!sz.empty())
        line += line.empty() ? sz : " · " + sz;
    gtk_label_set_text(GTK_LABEL(g->info), line.c_str());
    std::string cnt = std::to_string(g->selected + 1) + " of " + std::to_string(n) + (n == 1 ? " image" : " images");
    // DT-35 / DT-37: the file's format, depth and size, and Roon's notice for an image over 16 MB
    const gint64 fileSize = jint(im, "fileSize", -1);
    for (const std::string &part : {jstr(im, "format"), jint(im, "bpp", 0) > 0 ? std::to_string(jint(im, "bpp", 0)) + " bpp" : std::string(),
                                    fileSize >= 0 ? fmtThousands(fileSize / 1024) + " KB" : std::string()})
        if (!part.empty())
            cnt += " · " + part;
    const bool tooLarge = jbool(im, "tooLarge");
    if (tooLarge)
        cnt += "\nThis image is too large to use as a cover.";
    gtk_label_set_text(GTK_LABEL(g->count), cnt.c_str());
    const bool canSet = jbool(x, "supportsSetMain");
    gtk_widget_set_visible(g->set, canSet);
    gtk_widget_set_sensitive(g->set, !tooLarge);
    // thumbnails: rebuilt when the images or the selection change
    const std::string sig = jstr(x, "oid") + "|" + std::to_string(n) + "|" + std::to_string(g->selected) + "|" + url;
    if (sig != g->sig) {
        g->sig = sig;
        clearChildren(g->strip);
        for (guint i = 0; i < n; ++i) {
            JsonObject *t = jat(images, i);
            GtkWidget *b = gtk_button_new();
            addClasses(b, {"flat", "gallery-thumb"});
            gtk_widget_set_name(b, ("gallery-thumb-" + std::to_string(i)).c_str());
            gtk_widget_set_tooltip_text(b, jstr(t, "title").c_str());
            if (int(i) == g->selected)
                gtk_widget_add_css_class(b, "selected");
            gtk_button_set_child(GTK_BUTTON(b), cover(jstr(t, "url") + "?scale=160sq", 72, CoverShape::Square, "image-x-generic-symbolic", "small"));
            const int idx = int(i);
            std::weak_ptr<Gallery> weak = g;
            onClick(b, [weak, idx] {
                if (auto s = weak.lock()) {
                    s->selected = idx;
                    render(s);
                }
            });
            gtk_box_append(GTK_BOX(g->strip), b);
        }
        gtk_widget_set_visible(g->strip, n > 1);
    }
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(g->stack), "images");
}

} // namespace

void openBigImage(const std::string &imageKey)
{
    if (imageKey.empty())
        return;
    GtkWidget *win = GTK_WIDGET(app().win);
    const int side = std::max(200, std::min(gtk_widget_get_width(win), gtk_widget_get_height(win)) - 80);
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_content_width(d, side);
    adw_dialog_set_content_height(d, side);
    adw_dialog_set_presentation_mode(d, ADW_DIALOG_FLOATING);
    adw_dialog_set_title(d, "Image");
    GtkWidget *pic = gtk_picture_new();
    gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_CONTAIN);
    gtk_widget_set_name(pic, "big-image");
    gtk_widget_set_tooltip_text(pic, "Click to close");
    app().art.loadInto(GTK_PICTURE(pic), imageKey, 1200, "1by1");
    GtkGesture *click = gtk_gesture_click_new();
    g_signal_connect_data(click, "pressed", G_CALLBACK(+[](GtkGestureClick *, int, double, double, gpointer ud) { adw_dialog_close(ADW_DIALOG(ud)); }), d, nullptr, GConnectFlags(0));
    gtk_widget_add_controller(pic, GTK_EVENT_CONTROLLER(click));
    adw_dialog_set_child(d, pic);
    // "transparent dialog": no card behind the picture
    gtk_widget_add_css_class(GTK_WIDGET(d), "big-image-dialog");
    adw_dialog_present(d, win);
}

void openAlbumImages(const std::string &albumOid)
{
    if (albumOid.empty())
        return;
    S().call("albumImages", J{{"oid", albumOid}});
    auto g = std::make_shared<Gallery>();
    g->oid = albumOid;
    g->dlg = adw_dialog_new();
    adw_dialog_set_title(g->dlg, "Album cover");
    adw_dialog_set_content_width(g->dlg, 640);
    adw_dialog_set_content_height(g->dlg, 720);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    g->stack = adw_view_stack_new();
    adw_view_stack_add_named(ADW_VIEW_STACK(g->stack), spinnerPage(), "loading");
    adw_view_stack_add_named(ADW_VIEW_STACK(g->stack), statusPage("image-x-generic-symbolic", "No images", "This album has no other images."), "empty");
    GtkWidget *body = vbox(sp::m);
    setMargins(body, sp::s, sp::l, sp::l, sp::l);
    g->main = gtk_picture_new();
    gtk_widget_set_name(g->main, "gallery-image");
    gtk_picture_set_can_shrink(GTK_PICTURE(g->main), TRUE);
    gtk_widget_set_vexpand(g->main, TRUE);
    gtk_widget_set_hexpand(g->main, TRUE);
    gtk_widget_add_css_class(g->main, "cover");
    gtk_widget_set_overflow(g->main, GTK_OVERFLOW_HIDDEN);
    gtk_box_append(GTK_BOX(body), g->main);
    GtkWidget *meta = hbox(sp::m);
    GtkWidget *texts = vbox(sp::xs);
    gtk_widget_set_hexpand(texts, TRUE);
    g->info = label("", {"heading"});
    gtk_label_set_wrap(GTK_LABEL(g->info), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(g->info), 1);
    g->count = label("", {"dim-label", "caption"});
    gtk_box_append(GTK_BOX(texts), g->info);
    gtk_box_append(GTK_BOX(texts), g->count);
    gtk_box_append(GTK_BOX(meta), texts);
    g->set = gtk_button_new_with_label("Set as album cover");
    gtk_widget_set_name(g->set, "gallery-set-cover");
    addClasses(g->set, {"suggested-action", "pill"});
    gtk_widget_set_valign(g->set, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(meta), g->set);
    gtk_box_append(GTK_BOX(body), meta);
    GtkWidget *sc = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    g->strip = hbox(sp::s);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc), g->strip);
    gtk_box_append(GTK_BOX(body), sc);
    adw_view_stack_add_named(ADW_VIEW_STACK(g->stack), body, "images");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), g->stack);
    adw_dialog_set_child(g->dlg, tv);

    std::weak_ptr<Gallery> weak = g;
    onClick(g->set, [weak] {
        auto s = weak.lock();
        if (!s)
            return;
        JsonArray *images = jarr(S().propObj("albumImages"), "images");
        JsonObject *im = jat(images, guint(s->selected));
        if (!im)
            return;
        const std::string albumOid = s->oid, imageId = jstr(im, "id");
        AdwDialog *d = adw_alert_dialog_new("Set as album cover", "Are you sure you want to set this image as the album cover?");
        adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "ok", "Set as album cover", nullptr);
        adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", ADW_RESPONSE_SUGGESTED);
        adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "ok");
        adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
        g_signal_connect_data(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer ud) {
            if (g_strcmp0(resp, "ok") != 0)
                return;
            auto *p = static_cast<std::pair<std::string, std::string> *>(ud);
            S().call("albumSetMainImage", J{{"oid", p->first}, {"image", p->second}});
        }), new std::pair<std::string, std::string>(albumOid, imageId), +[](gpointer p, GClosure *) { delete static_cast<std::pair<std::string, std::string> *>(p); }, GConnectFlags(0));
        app().present(d);
    });
    S().watch(g->stack, "albumImages", [weak] {
        if (auto s = weak.lock())
            render(s);
    });
    // the dialog keeps the state alive
    g_object_set_data_full(G_OBJECT(g->dlg), "gallery", new std::shared_ptr<Gallery>(g), +[](gpointer p) { delete static_cast<std::shared_ptr<Gallery> *>(p); });
    on(g->dlg, "closed", [] { S().call("albumImagesClear"); });
    app().present(g->dlg);
}

} // namespace loom::gtk
