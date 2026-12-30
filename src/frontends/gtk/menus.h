// Roon's ⋯ menus (TrackMenu.qml), the pickers and dialogs they open, and the shell's global
// sheets/confirmations (track sheet, remove from library, playlist actions).
#pragma once

#include "json.h"

#include <gtk/gtk.h>

#include <functional>
#include <string>

namespace loom::gtk {

// Any ⋯ menu: kind track | album | artist | composer | work | performance | playlist | tag | genre | station | mix | queue | queueAll. oid "" = the open
// album/artist/playlist page. hint: what the row shows ({title, subtitle, image, context,
// playlistItem, artists, ...}) so the header is there before the Core answers.
void openItemMenu(GtkWidget *anchor, const std::string &kind, const std::string &oid, const J &hint = J());

// Runs fn (which opens an item menu over `anchor`, e.g. a row's own ⋯ callback) so that the menu
// points at (x, y) of `anchor`, where the right-click or long-press happened, with no arrow.
void atPointer(GtkWidget *anchor, double x, double y, const std::function<void()> &fn);
// openItemMenu at a point of the anchor.
void openItemMenuAt(GtkWidget *anchor, double x, double y, const std::string &kind, const std::string &oid, const J &hint = J());
// Roon's menu_queue_row, opened by clicking a queue row: Play this now / Play from here / Remove / View parts... (viewParts: the row's flag).
// id = the queue item's id.
void openQueueRowMenu(GtkWidget *anchor, double x, double y, const std::string &id, bool current, bool viewParts, const std::string &albumKey = {});
// Roon's win_queue_parts: the parts (movements) of a queue item; "Play this now" / "Play from here" per part.
void openQueueParts(const std::string &itemId);

// Export... on one item (kind track | album | artist | composer | work | performance | playlist | mix | queue): itemExport -> exportInfo.
void openItemExportDialog(const std::string &kind, const std::string &oid);
// Export... on several items: args = {kind, oids} (the entry's own call).
void openItemExportDialogArgs(const J &args);
// Roon's album image gallery (the album page's cover): the album's images and "Set as album cover".
void openAlbumImages(const std::string &albumOid);
// bigger_image_dialog: one image on a transparent dialog sized to the smaller side of the window; a click or Escape closes it.
void openBigImage(const std::string &imageKey);

// The right-click / long-press menu of a row that shows a cover or text for an item: kind is
// album, artist, playlist, work or track (anything else has no menu and returns false); `row` is the
// store row ({oid, key, title, subtitle, image}). Needs the row's oid so the menu acts on that item.
bool openRowMenuAt(GtkWidget *anchor, double x, double y, const std::string &kind, JsonObject *row);

// Roon's album / track metadata editor (Edit album… / Edit track…, Ctrl+I): loads editInfo, saves with editSave.
// kind "album" | "track". Without an oid it edits the open album (the page's album oid).
void openMetadataEditor(const std::string &kind, const std::string &oid);
// Roon's multi editor (2 or more tracks / albums): editLoad {kind, oids} -> editInfo {multi: true}. `target` = {kind, oids}.
void openMultiEditor(const std::string &kind, const J &target);

// "Set play count" of a track (playcount.cpp): starts at `plays`.
void openPlayCount(const std::string &oid, const std::string &title, gint64 plays);
// The open album's edits onto another of its `versions` in the library (copyedits.cpp).
void openCopyEdits(const std::string &from, JsonArray *versions);

// Pickers.
// `target` set: a list of items ({oids} or {page, all, except}) instead of one oid.
void openPlaylistPicker(const std::string &kind, const std::string &oid, const J &args, bool canCreate, const J *target = nullptr);
// kind "" = the open album (Roon's Manage Tags on the album page), "genre" = the open genre page.
void openTagPicker(GtkWidget *anchor, const std::string &kind, const std::string &oid, const J *target = nullptr);

// The queue's ⋮ menu: Add to tag (tri-state tag rows) and Export, for the previously queued / upcoming / all items.
void openQueueTagDialog(const std::string &scope);
void openQueueExportDialog(const std::string &scope);

// exportshare.cpp: Roon's Export dialog (Folder / Soundiiz / Excel cards) for itemExport args, the Share entry (a link with
// Copy link, Email, Mastodon and Bluesky, or the image card when the Core doesn't share links; linkEntry: the "shareLink" entry), and the
// app-wide watcher that shows dialog_share_error.
void openExportCards(const J &itemExportArgs);
// hint: what the menu it was opened from knows of the item (title, subtitle, image).
void openShareEntry(const std::string &kind, const std::string &oid, bool linkEntry, const J &hint = J());
void watchShareErrors();
void exportsList();   // dialog_exports
// pickers2.cpp: Roon's "Manage tags" form (after loadTagsFor / loadTags), the "Remove tag" popup on a track's tag links,
// and the Genres editor.
void tagPickerForm();
void openRemoveTagMenu(GtkWidget *anchor, double x, double y, const std::string &tagName, const std::string &kind, const std::string &oid,
                       const std::string &tagOid = {});
void tagLinksRemoveMenu(GtkWidget *label, JsonArray *tags, const std::string &trackOid);
void openGenreEditorRoon(const std::string &name, const std::string &oid);
void fileTagsDialog(const std::string &subtitle, JsonArray *tags);   // dialog_file_tags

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

// The shell's watchers: trackSheet prop -> sheet, deletePreview / deleteResult -> the delete flow.
void installGlobalDialogs();
void installDeleteFlow();
// The last ⋯ menu opened (screenshots).
GtkWidget *lastItemMenu();

} // namespace loom::gtk
