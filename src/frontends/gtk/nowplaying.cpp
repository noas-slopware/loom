#include "nowplaying.h"
#include "spacing.h"

#include "app.h"
#include "menus.h"
#include "queue.h"
#include "widgets.h"
#include "pages/pages.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }
JsonObject *file() { return S().propObj("nowPlayingFile"); }

std::string fmtNum(double v, int digits = 1)
{
    char b[32];
    g_snprintf(b, sizeof b, "%.*f", digits, v);
    return b;
}

GtkWidget *smallLink(const std::string &text, const char *name, std::function<void()> fn)
{
    GtkWidget *b = gtk_button_new_with_label(text.c_str());
    addClasses(b, {"flat", "caption"});
    gtk_widget_set_name(b, name);
    gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
    onClick(b, std::move(fn));
    return b;
}

} // namespace

JsonObject *npCurrentQueueRow()
{
    Model *m = S().model("queue");
    for (int i = 0; i < m->count(); ++i)
        if (JsonObject *o = m->row(i); o && (jstr(o, "kind") == "now" || jbool(o, "current")))
            return o;
    return nullptr;
}

GtkWidget *npStatusLine()
{
    GtkWidget *l = label("", {"error", "caption-heading"}, 0.5f);
    gtk_widget_set_name(l, "np-status");
    auto update = [l] {
        JsonObject *row = npCurrentQueueRow();
        const bool corrupt = jbool(row, "corrupt") || jbool(jobj(file(), "file"), "corrupt");
        const bool unavailable = row && !jbool(row, "available", true);
        std::string t = unavailable ? "Unavailable" : "";
        if (corrupt)
            t += (t.empty() ? "" : " · ") + std::string("Corrupt");
        gtk_label_set_text(GTK_LABEL(l), t.c_str());
        gtk_widget_set_visible(l, !t.empty());
    };
    S().watchMany(l, {"nowPlayingFile", "nowPlaying"}, update);
    S().watchModel(l, "queue", [update](const ModelChange &) { update(); });
    return l;
}

void openLoudnessInfo(GtkWidget *anchor)
{
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(sp::s);
    setMargins(box, sp::m);
    gtk_box_append(GTK_BOX(box), label("Dynamic range", {"title-4"}));
    GtkWidget *t = label("Dynamic range measures the difference in volume between the softest and the loudest portions of a track or album. It is most useful "
                         "when comparing different releases of the same material.");
    gtk_label_set_wrap(GTK_LABEL(t), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(t), 40);
    gtk_box_append(GTK_BOX(box), t);
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    attachOnce(pop, anchor);
    gtk_widget_set_name(pop, "loudness-info");
    gtk_popover_popup(GTK_POPOVER(pop));
}

void openDocument(const std::string &url, const std::string &id)
{
    app().openUri(url);
    if (!id.empty() && jbool(S().propObj("coreFeatures"), "auxFilePreview"))
        S().call("documentOpened", J{{"id", id}});
}

namespace {
// The first page, whole, where the document's icon is until it has come (and stays when there is none).
GtkWidget *documentPage(const std::string &preview)
{
    constexpr int kWidth = 52, kHeight = 68;
    GtkWidget *holder = gtk_center_box_new();
    gtk_widget_set_size_request(holder, kWidth, -1);
    GtkWidget *icon = gtk_image_new_from_icon_name("text-x-generic-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(icon), 24);
    gtk_widget_add_css_class(icon, "accent");
    gtk_center_box_set_center_widget(GTK_CENTER_BOX(holder), icon);
    if (!preview.empty())
        app().art.load(preview, 0, "", G_OBJECT(holder), [holder](GdkTexture *tex) {
            const double w = gdk_texture_get_width(tex), h = gdk_texture_get_height(tex), scale = std::min(kWidth / w, kHeight / h);
            // drawn to its small size with mipmaps: a page of text scaled this far down is a grey mess without them
            graphene_rect_t box = GRAPHENE_RECT_INIT(0, 0, float(std::max(1.0, std::round(w * scale))), float(std::max(1.0, std::round(h * scale))));
            GtkSnapshot *snap = gtk_snapshot_new();
            gtk_snapshot_append_scaled_texture(snap, tex, GSK_SCALING_FILTER_TRILINEAR, &box);
            GdkPaintable *small = gtk_snapshot_free_to_paintable(snap, &box.size);
            GtkWidget *page = gtk_picture_new_for_paintable(small);
            g_object_unref(small);
            gtk_widget_add_css_class(page, "document-page");
            gtk_widget_set_halign(page, GTK_ALIGN_CENTER);
            gtk_widget_set_valign(page, GTK_ALIGN_CENTER);
            gtk_center_box_set_center_widget(GTK_CENTER_BOX(holder), page);
        });
    return holder;
}
} // namespace

void openDocumentPicker(GtkWidget *anchor, JsonArray *documents)
{
    GtkWidget *pop = gtk_popover_new();
    adaptivePopover(pop, jlen(documents) == 1 ? "1 PDF" : std::to_string(jlen(documents)) + " PDFs");
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 420);
    GtkWidget *box = vbox(sp::s);
    setMargins(box, sp::s);
    for (guint i = 0; i < jlen(documents); ++i) {
        JsonObject *d = jat(documents, i);
        GtkWidget *row = hbox(sp::m);
        gtk_widget_set_size_request(row, -1, 44);
        gtk_box_append(GTK_BOX(row), documentPage(jstr(d, "preview")));
        GtkWidget *t = vbox(0);
        gtk_widget_set_hexpand(t, TRUE);
        gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
        const std::string name = jstr(d, "fileName").empty() ? jstr(d, "title") : jstr(d, "fileName");
        const std::string sub = jstr(d, "relativePath").empty() ? jstr(d, "subtitle") : jstr(d, "relativePath");
        GtkWidget *title = label(name, {"heading"});
        gtk_box_append(GTK_BOX(t), title);
        GtkWidget *path = sub.empty() ? nullptr : label(sub, {"dim-label", "caption"});
        if (path)
            gtk_box_append(GTK_BOX(t), path);
        for (GtkWidget *l : {title, path})
            if (l) {
                gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_MIDDLE);
                gtk_label_set_max_width_chars(GTK_LABEL(l), 40);
                gtk_widget_set_tooltip_text(l, gtk_label_get_text(GTK_LABEL(l)));
            }
        gtk_box_append(GTK_BOX(row), t);
        GtkWidget *open = gtk_button_new_with_label("Open file");
        gtk_widget_set_valign(open, GTK_ALIGN_CENTER);
        gtk_widget_set_name(open, ("document-open-" + std::to_string(i)).c_str());
        const std::string url = jstr(d, "url"), id = jstr(d, "id");
        gtk_widget_set_sensitive(open, !url.empty());
        onClick(open, [pop, url, id] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            openDocument(url, id);
        });
        gtk_box_append(GTK_BOX(row), open);
        gtk_box_append(GTK_BOX(box), row);
    }
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    gtk_popover_set_child(GTK_POPOVER(pop), sw);
    gtk_widget_set_size_request(pop, 360, -1);
    attachOnce(pop, anchor);
    gtk_widget_set_name(pop, "document-picker");
    gtk_popover_popup(GTK_POPOVER(pop));
}

void openLabelBrowser(const std::string &name)
{
    if (name.empty())
        return;
    S().setProp("albumsView", J{{"focus", Jv::array({J{{"column", "labels"}, {"id", name}, {"text", name}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}});
    app().closeNowPlaying();
    app().go("albums");
}

void npPerformersMenu(GtkWidget *anchor)
{
    JsonObject *info = S().propObj("nowPlayingInfo");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(sw), TRUE);   // else as narrow as the names wrap
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 420);
    GtkWidget *box = vbox(sp::xs);
    setMargins(box, sp::s);
    std::set<std::string> seen;
    for (const char *f : {"mainPerformers", "performedBy", "composedBy", "arrangedBy", "lyricsBy"}) {
        JsonArray *people = jarr(info, f);
        for (guint i = 0; i < jlen(people); ++i) {
            JsonObject *p = jat(people, i);
            const std::string id = jstr(p, "key").empty() ? jstr(p, "name") : jstr(p, "key");
            if (!seen.insert(id).second)
                continue;
            // a name with an id is a link; a name-only one is plain
            GtkWidget *l = jstr(p, "key").empty() ? label(jstr(p, "name"))
                                                  : linkLabel("<a href=\"" + esc(href("artist", jstr(p, "key"))) + "\">" + esc(jstr(p, "name")) + "</a>");
            gtk_label_set_wrap(GTK_LABEL(l), TRUE);
            gtk_label_set_max_width_chars(GTK_LABEL(l), 40);
            gtk_box_append(GTK_BOX(box), l);
        }
    }
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    gtk_popover_set_child(GTK_POPOVER(pop), sw);
    attachOnce(pop, anchor);
    gtk_widget_set_name(pop, "np-performers");
    gtk_popover_popup(GTK_POPOVER(pop));
}

// ============================================================================================
// under the title
// ============================================================================================
GtkWidget *npInfoExtras()
{
    GtkWidget *box = vbox(sp::xs);
    gtk_widget_set_name(box, "np-extras");
    auto *thumbUntil = new gint64(0);
    g_object_set_data_full(G_OBJECT(box), "thumb", thumbUntil, +[](gpointer p) { delete static_cast<gint64 *>(p); });
    auto build = std::make_shared<std::function<void()>>();
    *build = [box, thumbUntil, build] {
        clearChildren(box);
        JsonObject *f = file();
        JsonObject *z = S().currentZone();
        if (!S().nowPlaying() || jstr(z, "mode") == "Channel" || hasPrefix(jstr(z, "mode"), "AudioInput"))
            return;
        // NP-29: a show's date and place
        if (jbool(f, "isShow") && !jstr(f, "showLine").empty())
            gtk_box_append(GTK_BOX(box), label(jstr(f, "showLine"), {"dim-label"}, 0.5f));
        // NP-31: "Add album to library" for streaming albums that aren't shows
        const std::string src = jstr(f, "source");
        if (f && !src.empty() && src != "local" && !jbool(f, "isShow")) {
            const bool in = jbool(f, "albumInLibrary");
            GtkWidget *b = gtk_button_new();
            GtkWidget *c = adw_button_content_new();
            adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), in ? "object-select-symbolic" : "list-add-symbolic");
            adw_button_content_set_label(ADW_BUTTON_CONTENT(c), in ? "In my library" : "Add album to library");
            gtk_button_set_child(GTK_BUTTON(b), c);
            addClasses(b, {"flat", "caption"});
            gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
            gtk_widget_set_sensitive(b, !in);
            gtk_widget_set_name(b, "np-add-album");
            const std::string oid = jstr(jobj(f, "album"), "oid");
            onClick(b, [b, oid] {
                gtk_widget_set_sensitive(b, FALSE);
                S().call("itemAction", J{{"kind", "album"}, {"oid", oid}, {"action", "addLibrary"}, {"args", J()}});
            });
            gtk_box_append(GTK_BOX(box), b);
        }
        JsonObject *row = npCurrentQueueRow();
        // NP-32: "Picked by Roon Radio" with the thumbs
        if (row && jbool(row, "fromRadio") && jbool(S().propObj("radioInfo"), "supportsFeedback")) {
            GtkWidget *h = hbox(sp::s);
            gtk_widget_set_halign(h, GTK_ALIGN_CENTER);
            if (g_get_monotonic_time() < *thumbUntil) {
                gtk_box_append(GTK_BOX(h), gtk_image_new_from_icon_name("loom-thumbs-up-symbolic"));
                gtk_box_append(GTK_BOX(h), label("Got it! your feedback helps improve Roon Radio", {"caption"}));
            } else {
                gtk_box_append(GTK_BOX(h), label("Picked by Roon Radio", {"caption", "dim-label"}));
                const std::string id = jstr(row, "id");
                const bool up = jbool(row, "thumbsUp");
                GtkWidget *tu = iconButton("loom-thumbs-up-symbolic", "I like this", {"flat", "circular", "thumb"});
                gtk_widget_set_name(tu, "np-thumbs-up");
                if (up)
                    gtk_widget_add_css_class(tu, "accent");
                onClick(tu, [id, up, thumbUntil, build] {
                    S().call("radioThumb", J{{"id", id}, {"up", !up}});
                    if (!up) {
                        *thumbUntil = g_get_monotonic_time() + 4 * G_USEC_PER_SEC;
                        auto *b = new std::shared_ptr<std::function<void()>>(build);
                        g_timeout_add_once(4100, +[](gpointer p) {
                            auto *b = static_cast<std::shared_ptr<std::function<void()>> *>(p);
                            (**b)();
                            delete b;
                        }, b);
                        (*build)();
                    }
                });
                gtk_box_append(GTK_BOX(h), tu);
                gtk_box_append(GTK_BOX(h), radioFeedbackButton([id] { return id; }, false));
            }
            gtk_box_append(GTK_BOX(box), h);
        }
        // NP-33: "Part x of y", numbered chips (current one highlighted), "<n> more..."
        if (row && jint(row, "partCount", 1) > 1 && S().feature("queueParts")) {
            const std::string id = jstr(row, "id");
            const int n = int(jint(row, "partCount", 1)), cur = int(jint(row, "currentPart", 1));
            gtk_box_append(GTK_BOX(box), smallLink("Part " + std::to_string(cur) + " of " + std::to_string(n), "np-parts", [id] { openQueueParts(id); }));
            // a flow box: the chips wrap on a phone instead of widening the player
            GtkWidget *chips = gtk_flow_box_new();
            gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(chips), GTK_SELECTION_NONE);
            gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(chips), 8);
            gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(chips), 1);
            gtk_widget_set_halign(chips, GTK_ALIGN_CENTER);
            const int maxParts = windowCollapsed() ? 5 : 8;
            for (int i = 1; i <= std::min(n, maxParts); ++i) {
                GtkWidget *c = gtk_button_new_with_label(std::to_string(i).c_str());
                addClasses(c, {"circular", "caption"});
                if (i == cur)
                    gtk_widget_add_css_class(c, "suggested-action");
                onClick(c, [id] { openQueueParts(id); });
                gtk_widget_set_size_request(c, 34, 34);
                flowAppend(chips, c);
            }
            gtk_box_append(GTK_BOX(box), chips);
            if (n > maxParts)
                gtk_box_append(GTK_BOX(box), smallLink(std::to_string(n - maxParts) + " more...", "np-parts-more", [id] { openQueueParts(id); }));
        }
        // NP-34 / NP-35: the format line (file facts) and Dynamic range
        JsonObject *fl = jobj(f, "file");
        if (fl && S().propBool("nowPlayingFormat", true)) {
            std::vector<std::string> parts;
            if (src == "tidal")
                parts.push_back("TIDAL");
            else if (src == "qobuz")
                parts.push_back("QOBUZ");
            else if (src == "kkbox")
                parts.push_back("KKBOX");
            if (!jstr(fl, "format").empty())
                parts.push_back(jstr(fl, "format"));
            if (jnum(fl, "sampleRate") > 0) {
                const double sr = jnum(fl, "sampleRate");
                parts.push_back((sr >= 1000 ? fmtNum(sr / 1000.0, std::fmod(sr, 1000) == 0 ? 0 : 1) : fmtNum(sr, 0)) + "kHz");
            }
            if (jbool(fl, "lossless", true) && jint(fl, "bitsPerSample", 0) > 0)
                parts.push_back(std::to_string(jint(fl, "bitsPerSample", 0)) + "bit");
            if (jint(fl, "channels", 0) > 0)
                parts.push_back(std::to_string(jint(fl, "channels", 0)) + "ch");
            if (jnum(fl, "mqaSampleRate") > 0)
                parts.push_back("MQA " + fmtNum(jnum(fl, "mqaSampleRate") / 1000.0, 0) + "kHz");
            if (!jbool(fl, "lossless", true) && jint(fl, "bitrate", 0) > 0)
                parts.push_back(std::to_string(jint(fl, "bitrate", 0)) + "kbps");
            std::string t;
            for (const auto &p : parts)
                t += (t.empty() ? "" : "  ") + p;
            if (jbool(fl, "corrupt"))
                t += "  <span foreground=\"#e01b24\">CORRUPT</span>";
            if (!t.empty()) {
                GtkWidget *l = markupLabel(t.find("<span") == std::string::npos ? esc(t) : t, {"format-chip", "caption-heading"}, 0.5f);
                gtk_widget_set_halign(l, GTK_ALIGN_CENTER);
                gtk_widget_set_name(l, "np-format-line");
                gtk_box_append(GTK_BOX(box), l);
            }
        }
        if (fl && jmember(fl, "loudnessRange")) {
            GtkWidget *dr = gtk_button_new_with_label(("Dynamic range " + fmtNum(jnum(fl, "loudnessRange")) + " LU").c_str());
            addClasses(dr, {"flat", "caption"});
            gtk_widget_set_halign(dr, GTK_ALIGN_CENTER);
            gtk_widget_set_name(dr, "np-dynamic-range");
            onClick(dr, [dr] { openLoudnessInfo(dr); });
            gtk_box_append(GTK_BOX(box), dr);
        }
    };
    S().watchMany(box, {"nowPlayingFile", "nowPlaying", "radioInfo", "nowPlayingFormat", "currentZone"}, [build] { (*build)(); });
    S().watchModel(box, "queue", [build](const ModelChange &) { (*build)(); });
    return box;
}

// ============================================================================================
// Channel / audio input
// ============================================================================================
GtkWidget *npModeHeader()
{
    GtkWidget *box = vbox(sp::xs);
    gtk_widget_set_name(box, "np-mode-header");
    auto update = [box] {
        clearChildren(box);
        JsonObject *z = S().currentZone();
        const std::string mode = jstr(z, "mode");
        if (mode == "Channel") {
            JsonObject *ch = jobj(z, "channel");
            // the station card: name and location, opens the station page
            GtkWidget *card = gtk_button_new();
            GtkWidget *cb = vbox(0);
            gtk_box_append(GTK_BOX(cb), label(jstr(ch, "name"), {"title-2"}, 0.5f));
            if (!jstr(ch, "location").empty())
                gtk_box_append(GTK_BOX(cb), label(jstr(ch, "location"), {"dim-label"}, 0.5f));
            gtk_button_set_child(GTK_BUTTON(card), cb);
            addClasses(card, {"flat"});
            gtk_widget_set_name(card, "np-station");
            const std::string key = jstr(ch, "key"), oid = jstr(ch, "oid");
            onClick(card, [card, key, oid] {
                // the station page when this build has one, else the station's menu
                if (findPage("station")) {
                    app().closeNowPlaying();
                    app().go("station", {{"key", key}, {"oid", oid}});
                } else
                    openItemMenu(card, "station", oid);
            });
            gtk_box_append(GTK_BOX(box), card);
            const std::string t = jstr(ch, "trackTitle").empty() ? jstr(ch, "title") : jstr(ch, "trackTitle");
            if (!t.empty())
                gtk_box_append(GTK_BOX(box), label(t, {"title-4"}, 0.5f));
            if (!jstr(ch, "albumTitle").empty())
                gtk_box_append(GTK_BOX(box), label("on " + jstr(ch, "albumTitle"), {"dim-label"}, 0.5f));
            if (!jstr(ch, "mainPerformer").empty())
                gtk_box_append(GTK_BOX(box), label("by " + jstr(ch, "mainPerformer"), {"dim-label"}, 0.5f));
            else if (!jstr(ch, "subtitle").empty())
                gtk_box_append(GTK_BOX(box), label(jstr(ch, "subtitle"), {"dim-label"}, 0.5f));
        } else if (hasPrefix(mode, "AudioInput")) {
            JsonObject *in = jobj(z, "audioInput");
            GtkWidget *h = hbox(sp::s);
            gtk_widget_set_halign(h, GTK_ALIGN_CENTER);
            gtk_box_append(GTK_BOX(h), gtk_image_new_from_icon_name("audio-input-microphone-symbolic"));
            gtk_box_append(GTK_BOX(h), label(jstr(in, "displayName"), {"heading"}));
            GtkWidget *x = iconButton("window-close-symbolic", "Stop", {"flat", "circular"});
            gtk_widget_set_name(x, "np-input-stop");
            onClick(x, [] { S().call("stop"); });
            gtk_box_append(GTK_BOX(h), x);
            gtk_box_append(GTK_BOX(box), h);
            for (auto [k, cls] : {std::pair<const char *, const char *>{"threeLine1", "title-2"}, {"threeLine2", "title-4"}, {"threeLine3", "dim-label"}})
                if (!jstr(in, k).empty())
                    gtk_box_append(GTK_BOX(box), label(jstr(in, k), {cls}, 0.5f));
        }
        gtk_widget_set_visible(box, mode == "Channel" || hasPrefix(mode, "AudioInput"));
    };
    S().watch(box, "currentZone", update);
    return box;
}

// ============================================================================================
// Disc art, Artist photo, Credits
// ============================================================================================
GtkWidget *npDiscPage()
{
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::l);
    GtkWidget *frame = gtk_aspect_frame_new(0.5f, 0.5f, 1.0f, FALSE);
    GtkWidget *pic = cover("", -1, CoverShape::Round, "media-optical-symbolic", "large");
    gtk_aspect_frame_set_child(GTK_ASPECT_FRAME(frame), pic);
    gtk_widget_set_vexpand(frame, TRUE);
    gtk_box_append(GTK_BOX(box), frame);
    GtkWidget *cap = label("", {"dim-label"}, 0.5f);
    gtk_box_append(GTK_BOX(box), cap);
    S().watch(box, "nowPlayingFile", [pic, cap] {
        JsonObject *f = file();
        coverSetKey(pic, jstr(f, "discImage"));
        const gint64 n = jint(f, "discNumber", 0);
        gtk_label_set_text(GTK_LABEL(cap), n > 0 ? ("Disc " + std::to_string(n)).c_str() : "");
    });
    return box;
}

GtkWidget *npArtistPhotoPage()
{
    GtkWidget *ov = gtk_overlay_new();
    GtkWidget *pic = gtk_picture_new();
    gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_COVER);
    gtk_widget_set_vexpand(pic, TRUE);
    gtk_overlay_set_child(GTK_OVERLAY(ov), pic);
    GtkWidget *av = avatar("", "", 240);
    gtk_widget_set_halign(av, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(av, GTK_ALIGN_CENTER);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), av);
    GtkWidget *name = label("", {"title-1", "np-photo-name"}, 0.0f);
    gtk_widget_set_valign(name, GTK_ALIGN_END);
    setMargins(name, sp::l);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), name);
    // the performers' photos take turns (Roon's restart_artistimage_timer)
    auto *idx = new guint(0);
    g_object_set_data_full(G_OBJECT(ov), "idx", idx, +[](gpointer p) { delete static_cast<guint *>(p); });
    auto show = [pic, av, name, idx] {
        JsonArray *ps = jarr(file(), "performers");
        std::vector<JsonObject *> withPhoto;
        for (guint i = 0; i < jlen(ps); ++i)
            withPhoto.push_back(jat(ps, i));
        if (withPhoto.empty()) {
            gtk_picture_set_paintable(GTK_PICTURE(pic), nullptr);
            gtk_widget_set_visible(av, FALSE);
            gtk_label_set_text(GTK_LABEL(name), "");
            return;
        }
        JsonObject *p = withPhoto[*idx % withPhoto.size()];
        const std::string photo = jstr(p, "photo");
        gtk_label_set_text(GTK_LABEL(name), jstr(p, "name").c_str());
        if (!photo.empty()) {
            app().art.loadInto(GTK_PICTURE(pic), photo, 1200, "16by7");
            gtk_widget_set_visible(av, FALSE);
        } else {
            gtk_picture_set_paintable(GTK_PICTURE(pic), nullptr);
            avatarSet(av, jstr(p, "name"), jstr(p, "avatar"));
            gtk_widget_set_visible(av, TRUE);
        }
    };
    S().watch(ov, "nowPlayingFile", show);
    // only while the page is on screen (no timer runs for a hidden page)
    struct Rot {
        std::function<void()> next;
        guint timer = 0;
    };
    auto *rot = new Rot{[show, idx] {
        ++*idx;
        show();
    }};
    on(ov, "map", [rot] {
        if (!rot->timer)
            rot->timer = g_timeout_add_seconds(12, +[](gpointer p) -> gboolean {
                static_cast<Rot *>(p)->next();
                return G_SOURCE_CONTINUE;
            }, rot);
    });
    on(ov, "unmap", [rot] {
        if (rot->timer)
            g_source_remove(rot->timer), rot->timer = 0;
    });
    onDestroy(ov, [rot] {
        if (rot->timer)
            g_source_remove(rot->timer);
        delete rot;
    });
    return ov;
}

GtkWidget *npCreditsPage()
{
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::l);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    S().watchMany(box, {"nowPlayingFile", "nowPlayingInfo"}, [box] {
        clearChildren(box);
        gtk_box_append(GTK_BOX(box), label("Track credits", {"title-2"}));
        JsonObject *f = file();
        auto section = [&](const std::string &title) {
            GtkWidget *g = adw_preferences_group_new();
            adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), esc(title).c_str());
            gtk_box_append(GTK_BOX(box), g);
            return g;
        };
        JsonArray *rel = jarr(f, "releaseInformation");
        if (jlen(rel)) {
            GtkWidget *g = section("Release information");
            for (guint i = 0; i < jlen(rel); ++i) {
                JsonObject *r = jat(rel, i);
                GtkWidget *row = adw_action_row_new();
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "value").c_str());
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(r, "label").c_str());
                if (jstr(r, "label") == "Label") {   // the role Label opens the label's album browser
                    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
                    const std::string v = jstr(r, "value");
                    on(row, "activated", [v] { openLabelBrowser(v); });
                    gtk_widget_set_name(row, "np-credit-label");
                }
                adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
            }
        }
        JsonArray *credits = jarr(f, "credits");
        std::vector<std::string> order;
        std::map<std::string, std::vector<JsonObject *>> bySection;
        for (guint i = 0; i < jlen(credits); ++i) {
            JsonObject *c = jat(credits, i);
            std::string s = jstr(c, "section").empty() ? "Credits" : jstr(c, "section");
            if (!bySection.count(s))
                order.push_back(s);
            bySection[s].push_back(c);
        }
        for (const std::string &s : order) {
            GtkWidget *g = section(s);
            for (JsonObject *c : bySection[s]) {
                GtkWidget *row = adw_action_row_new();
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(c, "name").c_str());
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(c, "role").c_str());
                const std::string key = jstr(c, "key"), name = jstr(c, "name"), role = jstr(c, "role");
                if (role == "Label") {
                    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
                    on(row, "activated", [name] { openLabelBrowser(name); });
                } else if (!key.empty()) {
                    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
                    on(row, "activated", [key] {
                        app().closeNowPlaying();
                        app().openArtist(key);
                    });
                }
                adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
            }
        }
        if (!jlen(credits)) {
            // before the file facts arrive: the track's credit lines
            JsonObject *info = S().propObj("nowPlayingInfo");
            bool any = false;
            for (auto [lbl, f] : {std::pair<const char *, const char *>{"Performed by", "performedBy"}, {"Composed by", "composedBy"}, {"Arranged by", "arrangedBy"}, {"Lyrics by", "lyricsBy"}})
                if (GtkWidget *cl = creditLine(jarr(info, f), lbl)) {
                    gtk_label_set_wrap(GTK_LABEL(cl), TRUE);
                    gtk_box_append(GTK_BOX(box), cl);
                    any = true;
                }
            if (!any && !jlen(rel))
                gtk_box_append(GTK_BOX(box), label("No credits for this track.", {"dim-label"}));
        }
    });
    return sw;
}

// ============================================================================================
// the gallery strip and rotating art
// ============================================================================================
GtkWidget *npGalleryStrip(GtkWidget *coverWidget)
{
    GtkWidget *col = vbox(sp::xs);
    gtk_widget_set_name(col, "np-gallery");
    gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
    struct G {
        GtkWidget *col, *cover;
        std::string albumOid;
        int index = -1;
        guint timer = 0;
        bool user = false;
    };
    auto *g = new G;
    g->col = col;
    g->cover = coverWidget;
    g_object_set_data_full(G_OBJECT(col), "g", g, +[](gpointer p) {
        auto *g = static_cast<G *>(p);
        if (g->timer)
            g_source_remove(g->timer);
        delete g;
    });
    auto showImage = [](G *g, int i) {
        JsonArray *imgs = jarr(S().propObj("albumImages"), "images");
        if (!jlen(imgs))
            return;
        g->index = int(guint(i) % jlen(imgs));
        GtkWidget *pic = gtk_widget_get_first_child(g->cover);
        while (pic && !GTK_IS_PICTURE(pic))
            pic = gtk_widget_get_first_child(pic);
        if (pic)
            app().art.loadInto(GTK_PICTURE(pic), jstr(jat(imgs, guint(g->index)), "url"), 600);
    };
    auto rebuild = [g, showImage] {
        clearChildren(g->col);
        JsonObject *f = file();
        JsonObject *album = jobj(f, "album");
        const std::string oid = jstr(album, "oid");
        if (oid != g->albumOid) {
            g->albumOid = oid;
            g->index = -1;
            g->user = false;
            if (!oid.empty() && jint(album, "imageCount", 0) > 1 && S().feature("metadataEdit"))
                S().call("albumImages", J{{"oid", oid}});
        }
        JsonObject *ai = S().propObj("albumImages");
        JsonArray *imgs = jstr(ai, "oid") == oid ? jarr(ai, "images") : nullptr;
        if (jlen(imgs) > 1) {
            GtkWidget *up = iconButton("go-up-symbolic", "Previous image", {"flat", "circular"});
            gtk_widget_set_name(up, "np-gallery-prev");
            onClick(up, [g, showImage] {
                g->user = true;
                showImage(g, g->index <= 0 ? int(jlen(jarr(S().propObj("albumImages"), "images"))) - 1 : g->index - 1);
            });
            gtk_box_append(GTK_BOX(g->col), up);
            for (guint i = 0; i < std::min<guint>(jlen(imgs), 5); ++i) {
                GtkWidget *b = gtk_button_new();
                GtkWidget *p = gtk_picture_new();
                gtk_picture_set_content_fit(GTK_PICTURE(p), GTK_CONTENT_FIT_COVER);
                gtk_widget_set_size_request(p, 44, 44);
                app().art.loadInto(GTK_PICTURE(p), jstr(jat(imgs, i), "url"), 88);
                gtk_button_set_child(GTK_BUTTON(b), p);
                addClasses(b, {"flat", "np-thumb"});
                onClick(b, [g, showImage, i] {
                    g->user = true;   // a picked image stops the rotation
                    showImage(g, int(i));
                });
                gtk_box_append(GTK_BOX(g->col), b);
            }
            GtkWidget *down = iconButton("go-down-symbolic", "Next image", {"flat", "circular"});
            gtk_widget_set_name(down, "np-gallery-next");
            onClick(down, [g, showImage] {
                g->user = true;
                showImage(g, g->index + 1);
            });
            gtk_box_append(GTK_BOX(g->col), down);
        }
        JsonArray *docs = jarr(album, "documents");
        if (jlen(docs)) {
            GtkWidget *pdf = gtk_button_new_with_label(jlen(docs) == 1 ? "1 PDF" : (std::to_string(jlen(docs)) + " PDFs").c_str());
            addClasses(pdf, {"flat", "caption"});
            gtk_widget_set_name(pdf, "np-pdfs");
            onClick(pdf, [pdf] { openDocumentPicker(pdf, jarr(jobj(file(), "album"), "documents")); });
            gtk_box_append(GTK_BOX(g->col), pdf);
        }
        gtk_widget_set_visible(g->col, gtk_widget_get_first_child(g->col) != nullptr);
        // NP-50: "Album art: Cycle through gallery"
        if (g->timer) {
            g_source_remove(g->timer);
            g->timer = 0;
        }
        if (jlen(imgs) > 1 && S().pref("nowPlayingRotateArt", false) && !g->user && gtk_widget_get_mapped(g->col)) {
            const int ms = std::max(2000, atoi(S().prefStr("nowPlayingRotateArtSpeed", "22000").c_str()));
            static std::function<void(G *, int)> step;
            step = showImage;
            g->timer = g_timeout_add(guint(ms), +[](gpointer p) -> gboolean {
                auto *g = static_cast<G *>(p);
                if (g->user) {
                    g->timer = 0;
                    return G_SOURCE_REMOVE;
                }
                step(g, g->index + 1);
                return G_SOURCE_CONTINUE;
            }, g);
        }
    };
    S().watchMany(col, {"nowPlayingFile", "albumImages", "prefs"}, rebuild);
    // the rotation runs only while Now Playing is on screen
    on(col, "map", rebuild);
    on(col, "unmap", [g] {
        if (g->timer)
            g_source_remove(g->timer), g->timer = 0;
    });
    return col;
}

// ============================================================================================
// Review facts, Bio
// ============================================================================================
GtkWidget *npReviewFacts()
{
    GtkWidget *box = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(box), sp::xl);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(box), sp::m);
    gtk_widget_set_name(box, "np-review-facts");
    S().watch(box, "nowPlayingFile", [box] {
        clearChildren(box);
        JsonObject *a = jobj(file(), "album");
        auto fact = [&](const char *name, GtkWidget *value) {
            GtkWidget *v = vbox(sp::xs);
            gtk_box_append(GTK_BOX(v), label(name, {"dim-label", "caption-heading"}));
            gtk_box_append(GTK_BOX(v), value);
            adw_wrap_box_append(ADW_WRAP_BOX(box), v);
        };
        auto text = [&](const char *name, const std::string &value) {
            if (!value.empty())
                fact(name, label(value));
        };
        if (jint(a, "lengthSeconds", 0) > 0)
            text("Length", fmtAlbumLength(double(jint(a, "lengthSeconds", 0)), false));
        if (a && jstr(a, "source") == "local" && !jbool(a, "isShow")) {
            const int mine = int(jint(a, "profileRating", -1)), ed = int(jint(a, "rating", -1));
            const std::string oid = jstr(a, "oid");
            GtkWidget *h = hbox(sp::s);
            gtk_box_append(GTK_BOX(h), starRating(mine > 0 ? mine : std::max(0, ed), [oid](int n) {
                S().call("albumRating", n > 0 ? J{{"oid", oid}, {"stars", n}} : J{{"oid", oid}, {"stars", 0}, {"clear", true}});
            }, 16));
            if (jbool(a, "isPick"))
                gtk_box_append(GTK_BOX(h), label("Pick", {"accent", "caption-heading"}));
            fact("Rating", h);
        }
        text("Format", jstr(a, "formatLong").empty() ? jstr(a, "formatName") : jstr(a, "formatLong"));
        text("Type", jstr(a, "typeLine"));
        if (jbool(a, "isDuplicate"))
            text("Duplicate", "Yes");
        if (jmember(a, "loudnessRange"))
            text("Dynamic range", std::to_string(int(std::lround(jnum(a, "loudnessRange")))));
        text("Version", jstr(a, "version"));
        text("Released", jstr(a, "releaseDate"));
        if (jstr(a, "originalReleaseDate") != jstr(a, "releaseDate"))
            text("Originally released", jstr(a, "originalReleaseDate"));
        if (!jstr(a, "recordingEndDate").empty())
            text("Recorded", jstr(a, "recordingStartDate").empty() || jstr(a, "recordingStartDate") == jstr(a, "recordingEndDate")
                                 ? jstr(a, "recordingEndDate") : jstr(a, "recordingStartDate") + " - " + jstr(a, "recordingEndDate"));
        text("Added", jstr(a, "added"));
        gtk_widget_set_visible(box, gtk_widget_get_first_child(box) != nullptr);
    });
    return box;
}

GtkWidget *npMentions(const std::string &heading, JsonArray *mentions)
{
    if (!jlen(mentions))
        return nullptr;
    GtkWidget *box = vbox(sp::s);
    gtk_box_append(GTK_BOX(box), label(heading, {"heading"}));
    GtkWidget *wrap = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(wrap), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(wrap), sp::s);
    for (guint i = 0; i < jlen(mentions); ++i) {
        JsonObject *m = jat(mentions, i);
        GtkWidget *b = gtk_button_new();
        GtkWidget *c = adw_button_content_new();
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), jstr(m, "kind") == "album" ? "media-optical-cd-audio-symbolic" : "avatar-default-symbolic");
        adw_button_content_set_label(ADW_BUTTON_CONTENT(c), jstr(m, "name").c_str());
        gtk_button_set_child(GTK_BUTTON(b), c);
        addClasses(b, {"chip-genre"});
        const std::string kind = jstr(m, "kind"), key = jstr(m, "key");
        onClick(b, [kind, key] {
            app().closeNowPlaying();
            if (kind == "album")
                app().openAlbum(key);
            else
                app().openArtist(key);
        });
        adw_wrap_box_append(ADW_WRAP_BOX(wrap), b);
    }
    gtk_box_append(GTK_BOX(box), wrap);
    gtk_widget_set_name(box, "mentions");
    return box;
}

GtkWidget *npBioHeader()
{
    // menu_performer_bio_selector: the performers with a biography, the current one marked
    GtkWidget *mb = gtk_menu_button_new();
    addClasses(mb, {"flat"});
    gtk_widget_set_halign(mb, GTK_ALIGN_START);
    gtk_widget_set_name(mb, "np-bio-selector");
    gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), "Artist bio");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(sp::xs);
    setMargins(box, sp::xs);
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    S().watch(mb, "nowPlayingBio", [mb, box, pop] {
        clearChildren(box);
        JsonObject *b = S().propObj("nowPlayingBio");
        JsonArray *ps = jarr(b, "performers");
        const gint64 cur = jint(b, "index", 0);
        for (guint i = 0; i < jlen(ps); ++i) {
            GtkWidget *it = gtk_button_new_with_label(jstr(jat(ps, i), "name").c_str());
            addClasses(it, {"flat"});
            if (gint64(i) == cur)
                gtk_widget_add_css_class(it, "accent");
            gtk_widget_set_name(it, ("np-bio-performer-" + std::to_string(i)).c_str());
            onClick(it, [pop, i] {
                gtk_popover_popdown(GTK_POPOVER(pop));
                S().call("nowPlayingBioIndex", J{{"index", int(i)}});
            });
            gtk_box_append(GTK_BOX(box), it);
        }
        gtk_widget_set_visible(mb, jlen(ps) > 1);
    });
    return mb;
}

GtkWidget *npBioFacts()
{
    GtkWidget *box = vbox(sp::m);
    gtk_widget_set_name(box, "np-bio-facts");
    S().watch(box, "nowPlayingArtist", [box] {
        clearChildren(box);
        JsonObject *ar = S().propObj("nowPlayingArtist");
        auto fact = [&](const std::string &name, GtkWidget *value) {
            GtkWidget *v = vbox(sp::xs);
            gtk_box_append(GTK_BOX(v), label(name, {"dim-label", "caption-heading"}));
            gtk_box_append(GTK_BOX(v), value);
            gtk_box_append(GTK_BOX(box), v);
        };
        auto text = [&](const std::string &name, std::string v, const std::string &extra) {
            if (!extra.empty())
                v += (v.empty() ? "" : " · ") + extra;
            if (v.empty())
                return;
            GtkWidget *l = label(v);
            gtk_label_set_wrap(GTK_LABEL(l), TRUE);
            fact(name, l);
        };
        const bool group = jbool(ar, "isGroup");
        text(group ? "Formed" : "Born", jstr(ar, "born"), jstr(ar, "from"));
        text(group ? "Disbanded" : "Died", jstr(ar, "died"), jstr(ar, "diedPlace"));
        text("Also known as", jstr(ar, "aka"), "");
        JsonArray *links = jarr(ar, "links");
        if (jlen(links)) {
            std::string m;
            for (guint i = 0; i < jlen(links); ++i) {
                const std::string u = jstrAt(links, i);
                GUri *uri = g_uri_parse(u.c_str(), G_URI_FLAGS_NONE, nullptr);
                std::string host = uri && g_uri_get_host(uri) ? g_uri_get_host(uri) : u;
                if (uri)
                    g_uri_unref(uri);
                if (hasPrefix(host, "www."))
                    host = host.substr(4);
                m += (m.empty() ? "" : "  ") + std::string("<a href=\"") + esc(u) + "\">" + esc(host) + "</a>";
            }
            GtkWidget *l = linkLabel(m);
            gtk_label_set_wrap(GTK_LABEL(l), TRUE);
            fact("Around the web", l);
        }
        JsonArray *rel = jarr(ar, "relatives");
        for (guint i = 0; i < jlen(rel); ++i) {
            JsonObject *r = jat(rel, i);
            if (GtkWidget *l = creditLine(jarr(r, "people"), "")) {
                gtk_label_set_wrap(GTK_LABEL(l), TRUE);
                fact(jstr(r, "heading"), l);
            }
        }
        gtk_widget_set_visible(box, gtk_widget_get_first_child(box) != nullptr);
    });
    return box;
}

} // namespace loom::gtk
