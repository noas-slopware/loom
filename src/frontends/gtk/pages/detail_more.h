// Group B's additions to the detail pages (Roon's albumdetails, artistdetails, workdetails, tagdetails, playlistdetails):
// builders the page files call, kept apart so the page files change by a few lines.
#pragma once

#include "pages.h"

#include <functional>
#include <string>

namespace loom::gtk {

// --- shared ---
// Roon's load states: a status page for NotFound / NetworkError / NotLoggedIn / Deleted / Error (statusText), else nullptr.
GtkWidget *detailStatusPage(JsonObject *obj);
// A long press or right-click on a title copies it ("Copied to clipboard").
void copyOnHold(GtkWidget *titleLabel, const std::string &text);
// Tag chips ([{key, oid, name}], as album.tags / artist.tags / work.tags): a click opens the tag's page, a right-click or long
// press offers "Remove tag" (loadTagsFor {kind, oid} then tagItem {on: false}). nullptr without tags.
GtkWidget *tagChips(JsonArray *tags, const std::string &kind, const std::string &targetOid, const std::string &prefix);
// "Mentioned in this review / biography / description" for a text list (the first entry with mentions).
GtkWidget *mentionsOf(JsonArray *texts, const std::string &heading);
// A shelf whose "View all" opens the view-all page over prop.field.
// DT-64: a composer's top performers, conductors and ensembles open that person's Discography, Recordings filtered to the composer.
// Empty unless the open artist's prop.field is one of those lists of a composer.
std::function<void(JsonObject *)> composerPersonOpener(const std::string &prop, const std::string &field);
// The artist page asks once it has built: applies the filter a composer person's tile left behind.
void applyPendingComposerRecordings(GtkWidget *stack, const std::string &artistKey);
void applyPendingComposerWorks(GtkWidget *stack, const std::string &artistKey);
// DT-95: "View all" of a work's "Popular <forms>": the composer's Compositions tab with that form selected.
void openComposerCompositions(const std::string &composerKey, const std::string &form);
GtkWidget *viewAllShelf(const std::string &title, const std::string &prop, const std::string &field, const std::string &kind, JsonArray *rows,
                        const std::string &subtitle = {}, bool yearLabels = false);

// The Focus panel of a detail page: columns [{id, title, mode, multi, values, all, more}], the stored view's focus and
// modes; apply(focus, modes) sends the new ones.
GtkWidget *detailFocusPanel(JsonArray *columns, JsonObject *view, std::function<void(const Jv &focus, const Jv &modes)> apply);
// The "Focus" toggle beside a page's sort (applied = how many values are picked).
GtkWidget *focusToggle(bool open, int applied, std::function<void(bool)> toggled);
// Whether a detail page's Focus panel is open (by page: "disco", "recordings", "works", "work").
bool &focusOpen(const std::string &page);

// --- album ---
GtkWidget *albumHeaderExtras(JsonObject *album);         // Unidentified / Duplicate, Images / PDFs, Add to Library
// The album Focus columns from its tracks (caller owns the node) and whether a track has a value.
JsonNode *albumFocusColumns(JsonObject *album);
bool albumTrackHas(JsonObject *track, const std::string &column, const std::string &id);
GtkWidget *albumCompleteBanners(JsonObject *album);      // "View complete album on ..."
void albumDiscRuler(GtkWidget *overlay, GtkScrolledWindow *scroller, GtkWidget *content, GtkWidget *stack, bool narrow, JsonObject *album);
GtkWidget *albumMoreSections(JsonObject *album);         // collaborators, similar performers, Explore <genre>, nugs shows
GtkWidget *albumReleaseInformation(JsonObject *album);   // the Credits tab's Release information
// The disc header's cover and its "Other versions"; nullptr for a disc without.
GtkWidget *albumDiscCover(JsonObject *album, int disc);
GtkWidget *albumDiscVersions(JsonObject *album, int disc);
GtkWidget *albumVersionExtras(JsonObject *version);      // Storage location, Add to library
void openFullscreenImage(const std::string &imageKey);   // dialog_album_fullscreen

// --- artist ---
GtkWidget *artistRelatives(JsonObject *artist);
GtkWidget *artistViewAllMenu(JsonObject *artist);
GtkWidget *artistReleaseTabs(JsonObject *artist, std::function<void()> toDiscography);
GtkWidget *artistMoreStrips(JsonObject *artist);          // featured collaboration, performing the music of, in their prime, also from, related
GtkWidget *artistDiscographyBar(JsonObject *artist);      // View, Sort by, Library, Filter
GtkWidget *artistRecordings(JsonObject *artist);          // the Recordings view
GtkWidget *artistShows(JsonObject *artist);               // the Shows tab (nugs)
std::string &artistDiscoMode();                           // "albums" | "recordings" (Roon's View menu)
std::function<void()> &artistDiscoRefresh();              // set by the artist page: redraws the Discography tab
void openEssentialsDeck(int index);
// The deck's view of the one Essentials clip player (artist_extras.cpp): the clips play on this device, not through the zone.
struct DeckClipState {
    bool loading = false, playing = false, failed = false;
};
void deckClipPlay(const std::string &url);   // from the start; stops what was playing
void deckClipStop();
void deckClipSet(double volume, bool muted);
DeckClipState deckClipState();
void deckClipListen(std::function<void()> fn);   // called on every change of the clip, from the main loop                       // the Essentials deck

// --- composition, tag, playlist ---
GtkWidget *workExtras(JsonObject *work);                  // recordings count link, tags, parts, mentions, conductors, ensembles
GtkWidget *tagHeaderExtras(JsonObject *tagInfo, const std::string &tagOid);   // mosaic, counts, "View all"
GtkWidget *playlistHeaderExtras(const std::string &oid);  // cover with edit, counts, folder link, smart Focus, editorial texts
void installPlaylistDuplicateWarning();                   // dialog_playlist_duplicate_warning (prop playlistDuplicates)
// Roon's add-to-playlist duplicate check for the playlist picker: checkPlaylistDuplicates, then no duplicates calls
// addAll, else dialog_playlist_duplicate_warning with Roon's buttons (do_add_all / do_add_non_duplicates / do_cancel).
void checkPlaylistDuplicateAdd(const std::string &playlist, const std::string &kind, const std::vector<std::string> &oids, bool isNewPlaylist,
                               const std::string &newPlaylistName, std::function<void()> addAll, std::function<void()> addNonDuplicates,
                               std::function<void()> cancel = {});
void showPlaylistDuplicateWarning(JsonObject *playlistDuplicates, bool isNewPlaylist, const std::string &newPlaylistName,
                                  std::function<void()> addAll, std::function<void()> addNonDuplicates, std::function<void()> cancel = {});
void openImproverOverlay(const std::string &oid, const std::string &onlyLabel = {});   // onlyLabel: one improver's items (its row in the Improve popup)         // the improver overlay

} // namespace loom::gtk
