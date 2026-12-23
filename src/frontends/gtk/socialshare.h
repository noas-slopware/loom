// Sharing to Mastodon and Bluesky, for every share surface (link dialogs, Roon's image cards, the Year On Record card).
// Both open their compose page with a text filled in (base/ShareTargets.h) through App::openUri. Neither takes a picture by
// link, so a card goes to the clipboard first and the person pastes it into the post.
#pragma once

#include "json.h"

#include <adwaita.h>
#include <gtk/gtk.h>

#include <functional>
#include <initializer_list>
#include <string>

namespace loom::gtk {

// The two services in the order they are always shown.
struct SocialService {
    const char *id, *name, *icon, *accessible;
};
std::initializer_list<SocialService> socialServices();

// A button with the service's icon and name ("Share on Mastodon" to a screen reader), named "<prefix>-<service>".
GtkWidget *socialButton(const SocialService &s, const std::string &prefix, std::function<void()> fn);
// The same as a row of a boxed list.
GtkWidget *socialRow(const SocialService &s, const std::string &prefix, std::function<void()> fn);

void shareText(const std::string &service, const std::string &text);
// "Copy image": the picture on the clipboard. False when the clipboard refused it.
bool copyPicture(GdkTexture *picture);
// Copies the card, opens the compose page and says to paste it; opens nothing (and returns false) when copying failed.
bool sharePicture(const std::string &service, GdkTexture *picture, const std::string &text);

// Who and what a share is about: looked up by its object id in the pages' props, else what the menu it was opened from said
// (hint: title, artist or subtitle). Never the title of something else: empty when unknown.
struct ShareFacts {
    std::string title, artist, image;
    std::string line() const;   // "<title> by <artist>"
};
ShareFacts shareFacts(const std::string &kind, const std::string &oid, const J &hint = J());

// Toasts of an open dialog show in the dialog, not under it: wraps the dialog's content (App::toast finds it).
GtkWidget *withDialogToasts(AdwDialog *dialog, GtkWidget *content);

} // namespace loom::gtk
