#include "socialshare.h"

#include "app.h"
#include "widgets.h"

#include "base/ShareTargets.h"

namespace loom::gtk {

namespace {
Store &S() { return app().store; }

std::string peopleNames(JsonArray *people)
{
    std::string s;
    for (guint i = 0; i < jlen(people); ++i)
        if (const std::string n = jstr(jat(people, i), "name"); !n.empty())
            s += (s.empty() ? "" : ", ") + n;
    return s;
}
} // namespace

std::initializer_list<SocialService> socialServices()
{
    static const std::initializer_list<SocialService> all = {
        {"mastodon", "Mastodon", "loom-mastodon-symbolic", "Share on Mastodon"},
        {"bluesky", "Bluesky", "loom-bluesky-symbolic", "Share on Bluesky"},
    };
    return all;
}

GtkWidget *socialButton(const SocialService &s, const std::string &prefix, std::function<void()> fn)
{
    GtkWidget *b = gtk_button_new();
    GtkWidget *c = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), s.icon);
    adw_button_content_set_label(ADW_BUTTON_CONTENT(c), s.name);
    gtk_button_set_child(GTK_BUTTON(b), c);
    gtk_widget_set_tooltip_text(b, s.accessible);
    gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, s.accessible, -1);
    gtk_widget_set_name(b, (prefix + "-" + s.id).c_str());
    onClick(b, std::move(fn));
    return b;
}

GtkWidget *socialRow(const SocialService &s, const std::string &prefix, std::function<void()> fn)
{
    GtkWidget *r = adw_button_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), s.name);
    adw_button_row_set_start_icon_name(ADW_BUTTON_ROW(r), s.icon);
    gtk_accessible_update_property(GTK_ACCESSIBLE(r), GTK_ACCESSIBLE_PROPERTY_LABEL, s.accessible, -1);
    gtk_widget_set_name(r, (prefix + "-" + s.id).c_str());
    on(r, "activated", std::move(fn));
    return r;
}

void shareText(const std::string &service, const std::string &text)
{
    if (const std::string url = share::composeUrl(service, text); !url.empty())
        app().openUri(url);
}

bool copyPicture(GdkTexture *picture)
{
    if (!picture || !app().win)
        return false;
    GdkContentProvider *p = gdk_content_provider_new_typed(GDK_TYPE_TEXTURE, picture);
    const bool ok = gdk_clipboard_set_content(gtk_widget_get_clipboard(GTK_WIDGET(app().win)), p);
    g_object_unref(p);
    return ok;
}

bool sharePicture(const std::string &service, GdkTexture *picture, const std::string &text)
{
    if (!copyPicture(picture)) {
        app().toast("The card couldn’t be copied.");
        return false;
    }
    shareText(service, text);
    app().toast("Card copied. Paste it into your post.");
    return true;
}

std::string ShareFacts::line() const { return title.empty() || artist.empty() ? title : title + " by " + artist; }

ShareFacts shareFacts(const std::string &kind, const std::string &oid, const J &hint)
{
    ShareFacts f;
    JsonObject *h = hint.obj();
    f.title = jstr(h, "title");
    f.image = jstr(h, "image");
    if (kind != "artist")
        f.artist = !jstr(h, "artist").empty() || jbool(h, "subtitleIsNotArtist") ? jstr(h, "artist") : jstr(h, "subtitle");
    if (oid.empty())
        return f;
    JsonObject *al = S().propObj("album"), *ar = S().propObj("artist"), *info = S().propObj("nowPlayingInfo");
    if (kind == "artist") {
        if (jstr(ar, "oid") == oid)
            f = {jstr(ar, "name"), "", jstr(ar, "image")};
        return f;
    }
    if (kind == "album") {
        if (jstr(al, "oid") == oid)
            f = {jstr(al, "title"), jstr(al, "artist"), jstr(al, "image")};
        return f;
    }
    auto take = [&f](JsonObject *t, const std::string &artist, const std::string &image) {
        f.title = jstr(t, "title").empty() ? jstr(t, "partName") : jstr(t, "title");
        const std::string by = peopleNames(jarr(t, "performedBy"));
        f.artist = by.empty() ? artist : by;
        f.image = jstr(t, "image").empty() ? image : jstr(t, "image");
    };
    JsonArray *tracks = jarr(al, "tracks");
    for (guint i = 0; i < jlen(tracks); ++i)
        if (jstr(jat(tracks, i), "oid") == oid) {
            take(jat(tracks, i), jstr(al, "artist"), jstr(al, "image"));
            return f;
        }
    if (jstr(info, "oid") == oid)
        take(info, f.artist.empty() ? jstr(info, "artist") : f.artist, f.image);
    return f;
}

GtkWidget *withDialogToasts(AdwDialog *dialog, GtkWidget *content)
{
    GtkWidget *o = adw_toast_overlay_new();
    adw_toast_overlay_set_child(ADW_TOAST_OVERLAY(o), content);
    g_object_set_data(G_OBJECT(dialog), "toasts", o);
    return o;
}

} // namespace loom::gtk
