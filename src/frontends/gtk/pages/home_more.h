// Home's newer boxes and dialogs (home_more.cpp).
#pragma once

#include "pages.h"
#include "settings.h"

#include <string>

namespace loom::gtk {

std::string relativeTime(const std::string &iso);   // Roon's "Just now", "N minutes ago", ..., then a date
GtkWidget *homeDiscoverTile();
void openListeningDetails(int first, int last, const std::string &tab = "Genres");
GtkWidget *genresForYou(JsonArray *rows);
GtkWidget *recommendedArtists(JsonArray *rows);
GtkWidget *servicePlaylists(const char *service, const char *method, const char *title);
GtkWidget *radioCard(JsonObject *radio, JsonArray *fallback);
GtkWidget *homeEmptyState();
AdwNavigationPage *pageDailyPicksAll(const NavArgs &args);   // args: box (index in home.dailyPicksBoxes)

} // namespace loom::gtk
