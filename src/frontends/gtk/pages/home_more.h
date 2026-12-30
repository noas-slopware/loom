// Home's newer boxes and dialogs (home_more.cpp).
#pragma once

#include "pages.h"
#include "settings.h"

#include <string>

namespace loom::gtk {

std::string relativeTime(const std::string &iso);   // Roon's "Just now", "N minutes ago", ..., then a date
GtkWidget *homeDiscoverTile();
JsonObject *continueSession();   // what Continue Listening shows now, or nullptr (nothing left over, switched off, or a Core that does not have it)
GtkWidget *continueTile(JsonObject *session, std::function<bool()> asleep);   // asleep: clicks do nothing (while Home selects)
void openListeningDetails(int first, int last, const std::string &tab = "Genres");
GtkWidget *genresForYou(JsonArray *rows);
GtkWidget *recommendedArtists(JsonArray *rows);
GtkWidget *servicePlaylists(const char *service, const char *method, const char *title);
GtkWidget *radioCard(JsonObject *radio, JsonArray *fallback);
GtkWidget *homeEmptyState();
AdwNavigationPage *pageDailyPicksAll(const NavArgs &args);   // args: box (index in home.dailyPicksBoxes)

// A selection for a page whose cells mix kinds (Home, Discover): the cells tell their kind (noteKind), picking another kind starts
// over with it. surface: what selectionBar gets.
Selection *mixedSelection(const Page &p, const std::string &surface, const char *tip);
void noteKind(Selection *sel, const std::string &oid, const std::string &kind);
// Roon's dialog_add_music: "Add a folder" (the TIDAL promo block is a service sign-in prompt: left out)
void openAddMusicDialog();

} // namespace loom::gtk
