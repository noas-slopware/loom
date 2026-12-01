// Roon's album page beyond the basics (albumdetails.broo): Unidentified / Duplicate, the Images and PDFs links,
// "Add to Library", the "View complete album on" banners, the sections under the tracks, Release information,
// the disc header's cover and "Other versions", a version's storage location and Add to library, the full-screen image.
#include "detail_more.h"

#include "../menus.h"
#include "../nowplaying.h"
#include "browse.h"

#include <adwaita.h>

namespace loom::gtk {

namespace {
Store &S() { return app().store; }

GtkWidget *linkButton(const std::string &text, const char *name, std::function<void()> fn, std::initializer_list<const char *> extra = {})
{
    GtkWidget *b = gtk_button_new_with_label(text.c_str());
    addClasses(b, {"flat"});
    addClasses(b, extra);
    gtk_widget_set_name(b, name);
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    onClick(b, std::move(fn));
    return b;
}

// dialog_disc_cover: the disc's image on black; a click shows it full screen
void openDiscCover(const std::string &image)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Disc");
    adw_dialog_set_content_width(d, 520);
    adw_dialog_set_content_height(d, 560);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    gtk_widget_add_css_class(tv, "image-viewer");
    GtkWidget *art = cover(image, 440, CoverShape::Square, "media-optical-symbolic", "large");
    gtk_widget_set_halign(art, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(art, GTK_ALIGN_CENTER);
    gtk_widget_set_cursor_from_name(art, "zoom-in");
    gtk_widget_set_name(art, "disc-cover-image");
    onActivate(art, [image] { openFullscreenImage(image); });
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), art);
    adw_dialog_set_child(d, tv);
    app().present(d);
}

// dialog_disc_versions: "Other versions" of one disc's own album (discVersions)
void openDiscVersions(int disc, const std::string &memberKey)
{
    S().call("discVersions", J{{"disc", disc}, {"key", memberKey}});
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Other versions");
    adw_dialog_set_content_width(d, 460);
    adw_dialog_set_content_height(d, 520);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = adw_preferences_group_new();
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    auto rows = std::make_shared<std::vector<GtkWidget *>>();
    S().watch(page, "album", [g, rows, d] {
        for (GtkWidget *r : *rows)
            adw_preferences_group_remove(ADW_PREFERENCES_GROUP(g), r);
        rows->clear();
        JsonObject *dv = jobj(S().propObj("album"), "discVersions");
        auto add = [&](GtkWidget *w) {
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), w);
            rows->push_back(w);
        };
        if (!dv || jbool(dv, "loading")) {
            add(spinnerPage());
            return;
        }
        if (jstr(dv, "status") == "notfound") {
            GtkWidget *r = adw_action_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), "This album was not found.");
            add(r);
            return;
        }
        JsonArray *vs = jarr(dv, "rows");
        for (guint i = 0; i < jlen(vs); ++i) {
            JsonObject *v = jat(vs, i);
            GtkWidget *r = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(r), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), (jstr(v, "version").empty() ? jstr(v, "title") : jstr(v, "version")).c_str());
            std::string sub = jstr(v, "tracksText");
            const std::string fmt = jstr(v, "formatText");
            if (!fmt.empty())
                sub += (sub.empty() ? "" : " · ") + fmt;
            std::string marks;
            if (jbool(v, "isLocal"))
                marks += "Library";
            for (auto [f, n] : {std::pair<const char *, const char *>{"onTidal", "TIDAL"}, {"onQobuz", "Qobuz"}, {"onKkbox", "KKBOX"}})
                if (jbool(v, f))
                    marks += (marks.empty() ? "" : ", ") + std::string(n);
            if (!marks.empty())
                sub += (sub.empty() ? "" : " · ") + marks;
            adw_action_row_set_subtitle(ADW_ACTION_ROW(r), sub.c_str());
            adw_action_row_add_prefix(ADW_ACTION_ROW(r), cover(jstr(v, "image"), 40));
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(r), TRUE);
            const std::string key = jstr(v, "key");
            on(r, "activated", [d, key] {
                adw_dialog_close(d);
                app().openAlbum(key);
            });
            add(r);
        }
    });
    on(d, "closed", [] { S().call("discVersionsClear"); });
    app().present(d);
}
} // namespace

void openFullscreenImage(const std::string &imageKey)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Image");
    adw_dialog_set_presentation_mode(d, ADW_DIALOG_BOTTOM_SHEET);
    adw_dialog_set_content_width(d, 4000);
    adw_dialog_set_content_height(d, 4000);
    GtkWidget *ov = gtk_overlay_new();
    gtk_widget_add_css_class(ov, "image-viewer");
    GtkWidget *pic = gtk_picture_new();
    gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_CONTAIN);
    gtk_widget_set_vexpand(pic, TRUE);
    gtk_widget_set_hexpand(pic, TRUE);
    app().art.loadInto(GTK_PICTURE(pic), imageKey, 1600);
    gtk_overlay_set_child(GTK_OVERLAY(ov), pic);
    GtkWidget *close = iconButton("window-close-symbolic", "Close", {"osd", "circular"});
    gtk_widget_set_halign(close, GTK_ALIGN_START);
    gtk_widget_set_valign(close, GTK_ALIGN_START);
    setMargins(close, 12);
    gtk_widget_set_name(close, "fullscreen-close");
    onClick(close, [d] { adw_dialog_close(d); });
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), close);
    adw_dialog_set_child(d, ov);
    app().present(d);
}

GtkWidget *albumHeaderExtras(JsonObject *a)
{
    GtkWidget *box = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(box), 6);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(box), 4);
    gtk_widget_set_name(box, "album-header-extras");
    const std::string oid = jstr(a, "oid");
    // "Unidentified" opens the album editor; "Duplicate"
    if (jhas(a, "identified") && !jbool(a, "identified", true))
        adw_wrap_box_append(ADW_WRAP_BOX(box), linkButton("Unidentified", "album-unidentified", [oid] { openMetadataEditor("album", oid); }, {"error"}));
    if (jbool(a, "isDuplicate"))
        adw_wrap_box_append(ADW_WRAP_BOX(box), label("Duplicate", {"dim-label", "caption-heading"}));
    if (jbool(a, "explicit"))
        adw_wrap_box_append(ADW_WRAP_BOX(box), label("Explicit", {"dim-label", "caption-heading"}));
    // "N Images" / "N PDFs"
    const gint64 images = jint(a, "imageCount", 0);
    if (jbool(a, "available", true) && images > 0)
        adw_wrap_box_append(ADW_WRAP_BOX(box), linkButton(images == 1 ? "1 Image" : std::to_string(images) + " Images", "album-images", [oid] { openAlbumImages(oid); }));
    JsonArray *docs = jarr(a, "documents");
    if (jbool(a, "available", true) && jlen(docs)) {
        GtkWidget *b = gtk_button_new_with_label(jlen(docs) == 1 ? "1 PDF" : (std::to_string(jlen(docs)) + " PDFs").c_str());
        addClasses(b, {"flat"});
        gtk_widget_set_name(b, "album-pdfs");
        J held(a);
        onClick(b, [b, held] { openDocumentPicker(b, jarr(held.obj(), "documents")); });
        adw_wrap_box_append(ADW_WRAP_BOX(box), b);
    }
    // "Add to Library" for a streaming album that isn't in the library (not for shows)
    if (!jbool(a, "inLibrary", true) && jstr(a, "source") != "local" && !jbool(a, "isShow") && !jbool(a, "banned")) {
        GtkWidget *b = gtk_button_new_with_label("Add to Library");
        addClasses(b, {"pill-small", "suggested-action"});
        gtk_widget_set_name(b, "album-add-library");
        onClick(b, [b] {
            gtk_widget_set_sensitive(b, FALSE);
            S().call("albumAction", J{{"action", "addLibrary"}});
        });
        adw_wrap_box_append(ADW_WRAP_BOX(box), b);
    }
    return gtk_widget_get_first_child(box) ? box : nullptr;
}

GtkWidget *albumCompleteBanners(JsonObject *a)
{
    JsonArray *ca = jarr(a, "completeAlbum");
    if (!jlen(ca))
        return nullptr;
    GtkWidget *list = boxedList();
    for (guint i = 0; i < jlen(ca); ++i) {
        JsonObject *c = jat(ca, i);
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(a, "title").c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(c, "text").c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(a, "image"), 40));
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        gtk_widget_set_name(row, ("album-complete-" + jstr(c, "service")).c_str());
        const std::string svc = jstr(c, "service"), id = jstr(c, "id");
        setRowActivate(row, [svc, id] { S().call("openStreamingAlbum", J{{"service", svc}, {"id", id}}); });
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    return list;
}

GtkWidget *albumMoreSections(JsonObject *a)
{
    GtkWidget *box = vbox(24);
    CellOptions co;
    co.playable = true;
    if (JsonObject *mc = jobj(a, "moreFromCollaborators")) {
        JsonArray *people = jarr(mc, "people");
        std::string with;
        for (guint i = 0; i < jlen(people); ++i)
            with += (with.empty() ? "" : ", ") + jstr(jat(people, i), "name");
        if (jlen(jarr(mc, "albums")))
            gtk_box_append(GTK_BOX(box), viewAllShelf("More from " + with, "album", "moreFromCollaborators.albums", "albums", jarr(mc, "albums")));
    }
    if (jlen(jarr(a, "similarPerformers")))
        gtk_box_append(GTK_BOX(box), viewAllShelf("Similar artists", "album", "similarPerformers", "people", jarr(a, "similarPerformers")));
    JsonArray *mg = jarr(a, "moreFromGenre");
    for (guint i = 0; i < jlen(mg); ++i) {
        JsonObject *g = jat(mg, i);
        if (!jlen(jarr(g, "albums")))
            continue;
        const std::string title = jstr(g, "header") + " " + jstr(g, "title");
        GtkWidget *s = rowsShelf(title + (jstr(g, "subheader").empty() ? "" : " · " + jstr(g, "subheader")), jarr(g, "albums"), co);
        gtk_box_append(GTK_BOX(box), s);
    }
    if (JsonObject *nl = jobj(a, "nugsLiveShows")) {
        JsonArray *latest = jarr(nl, "latest");
        if (jlen(latest))
            gtk_box_append(GTK_BOX(box), rowsShelf(jstr(nl, "title"), latest, co));
    }
    if (JsonObject *nf = jobj(a, "nugsFansAlsoListenedTo"); nf && jlen(jarr(nf, "albums")))
        gtk_box_append(GTK_BOX(box), rowsShelf("Fans also listened to", jarr(nf, "albums"), co));
    return gtk_widget_get_first_child(box) ? box : nullptr;
}

GtkWidget *albumReleaseInformation(JsonObject *a)
{
    std::vector<std::pair<std::string, std::string>> rows;
    JsonArray *labels = jarr(a, "labels");
    for (guint i = 0; i < jlen(labels); ++i)
        rows.emplace_back("Label", jstrAt(labels, i).empty() ? jstr(jat(labels, i), "name") : jstrAt(labels, i));
    if (!jstr(a, "country").empty())
        rows.emplace_back("Country", jstr(a, "country"));
    if (!jstr(a, "productCode").empty())
        rows.emplace_back("Product", jstr(a, "productCode"));
    if (!jstr(a, "catalogNumber").empty())
        rows.emplace_back("Catalog", jstr(a, "catalogNumber"));
    if (rows.empty())
        return nullptr;
    GtkWidget *g = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), "Release information");
    gtk_widget_set_name(g, "album-release-info");
    for (const auto &[k, v] : rows) {
        GtkWidget *r = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(r), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), v.c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(r), k.c_str());
        if (k == "Label") {   // DT-28: the label's album browser
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(r), TRUE);
            const std::string name = v;
            on(r, "activated", [name] { openLabelBrowser(name); });
        }
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), r);
    }
    return g;
}

GtkWidget *albumDiscExtras(JsonObject *a, int disc)
{
    JsonObject *dm = jobj(jobj(a, "discHeaders"), std::to_string(disc).c_str());
    GtkWidget *box = hbox(8);
    const std::string image = jstr(dm, "image");
    if (!image.empty()) {
        GtkWidget *art = cover(image, 40);
        gtk_widget_set_cursor_from_name(art, "pointer");
        gtk_widget_set_tooltip_text(art, "Disc cover");
        gtk_widget_set_name(art, ("disc-cover-" + std::to_string(disc)).c_str());
        onActivate(art, [image] { openDiscCover(image); });
        gtk_box_append(GTK_BOX(box), art);
    }
    const std::string member = jstr(dm, "memberAlbumKey");
    if (!member.empty())
        gtk_box_append(GTK_BOX(box), linkButton("Other versions", ("disc-versions-" + std::to_string(disc)).c_str(), [disc, member] { openDiscVersions(disc, member); }));
    return gtk_widget_get_first_child(box) ? box : nullptr;
}

GtkWidget *albumVersionExtras(JsonObject *v)
{
    GtkWidget *box = vbox(2);
    JsonArray *locs = jarr(v, "storageLocations");
    if (jlen(locs)) {
        std::string t = "Storage location: ";
        for (guint i = 0; i < jlen(locs); ++i)
            t += (i ? ", " : "") + jstrAt(locs, i);
        GtkWidget *l = label(t, {"dim-label", "caption"}, 1.0f);
        gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_max_width_chars(GTK_LABEL(l), 40);
        gtk_box_append(GTK_BOX(box), l);
    }
    if (!jstr(v, "dynamicRange").empty())
        gtk_box_append(GTK_BOX(box), label("Dynamic range " + jstr(v, "dynamicRange"), {"dim-label", "caption"}, 1.0f));
    if (jbool(v, "canAddToLibrary")) {
        const std::string oid = jstr(v, "oid");
        GtkWidget *b = gtk_button_new_with_label("Add to library");
        addClasses(b, {"pill-small"});
        gtk_widget_set_halign(b, GTK_ALIGN_END);
        gtk_widget_set_name(b, ("version-add-" + oid).c_str());
        onClick(b, [b, oid] {
            gtk_widget_set_sensitive(b, FALSE);
            S().call("itemAction", J{{"kind", "album"}, {"oid", oid}, {"action", "addLibrary"}, {"args", J()}});
        });
        gtk_box_append(GTK_BOX(box), b);
    }
    return gtk_widget_get_first_child(box) ? box : nullptr;
}

} // namespace loom::gtk
