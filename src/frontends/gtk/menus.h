// Roon's ⋯ menus (TrackMenu.qml), the pickers and dialogs they open, and the shell's global
// sheets/confirmations (track sheet, remove from library, playlist actions).
#pragma once

#include "json.h"

#include <gtk/gtk.h>

#include <string>

namespace loom::gtk {

// Any ⋯ menu: kind track | album | artist | playlist | work | queue | queueAll. oid "" = the open
// album/artist/playlist page. hint: what the row shows ({title, subtitle, image, context,
// playlistItem, artists, ...}) so the header is there before the Core answers.
void openItemMenu(GtkWidget *anchor, const std::string &kind, const std::string &oid, const J &hint = J());

// Pickers.
void openPlaylistPicker(const std::string &kind, const std::string &oid, const J &args, bool canCreate);
// kind "" = the open album (Roon's Manage Tags on the album page), "genre" = the open genre page.
void openTagPicker(GtkWidget *anchor, const std::string &kind, const std::string &oid);

// Playlist actions (rail +, My Playlists, ⋯ menus).
void newPlaylist();
void newSmartPlaylist();
void newPlaylistFolder(const std::string &parentId);
void renamePlaylistFolder(const std::string &folderId, const std::string &name);
void confirmDeletePlaylistFolder(const std::string &folderId, const std::string &name);
void editPlaylist(const std::string &oid);
void movePlaylist(const std::string &oid);
void confirmDeletePlaylist(const std::string &oid);
JsonObject *playlistRow(const std::string &oid);   // from playlistRows

// The shell's watchers: trackSheet prop -> sheet, deletePreview prop -> confirmation.
void installGlobalDialogs();
// The last ⋯ menu opened (screenshots).
GtkWidget *lastItemMenu();

} // namespace loom::gtk
