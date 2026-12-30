// Now Playing's Roon pieces beyond the basic player (queue.broo component_fullscreen_nowplaying): the status and show
// lines, "Add album to library", "Picked by Roon Radio", the parts of a multi-track item, the format line with Dynamic
// range, the performers list, the Channel and audio-input views, the Disc / Artist photo / Credits pages, the gallery
// strip with PDFs, the Review page's album facts and the Bio page's facts and performer selector.
#pragma once

#include "json.h"

#include <gtk/gtk.h>

#include <string>

namespace loom::gtk {

// The playing queue row (kind "now") or nullptr.
JsonObject *npCurrentQueueRow();
// Red "Unavailable" / "Corrupt" above the title.
GtkWidget *npStatusLine();
// Under the title: the show line, "Add album to library" / "In my library", "Picked by Roon Radio" with the thumbs,
// "Part x of y" with the part chips, the format line and "Dynamic range".
GtkWidget *npInfoExtras();
// queue_performers_menu at `anchor`: every person of the track, names with a key are links.
void npPerformersMenu(GtkWidget *anchor);
// Mode Channel / AudioInput: the header Roon draws instead of the track's (station card, input with its X).
GtkWidget *npModeHeader();
// Pages of the details stack.
GtkWidget *npDiscPage();
GtkWidget *npArtistPhotoPage();
GtkWidget *npCreditsPage();
// The album's other images beside the cover (and "1 PDF" / "N PDFs"); rotates the cover when the setting is on.
GtkWidget *npGalleryStrip(GtkWidget *cover);
// The Review page's album facts (Length, Rating, Format, ..., Added).
GtkWidget *npReviewFacts();
// The Bio page's performer selector and facts column.
GtkWidget *npBioHeader();
GtkWidget *npBioFacts();
// "Mentioned in this review" / "Mentioned in this biography": tiles of the mentions of a text entry.
GtkWidget *npMentions(const std::string &heading, JsonArray *mentions);
// popup_document_picker: the album's PDFs, each with its first page where the Core has one, and "Open file".
void openDocumentPicker(GtkWidget *anchor, JsonArray *documents);
// Opens a PDF of the Core, and tells loomd (id: a document's `id`, a folder row's `oid`), which draws its first page for the next time.
void openDocument(const std::string &url, const std::string &id);
// menu_loudness_info at `anchor`.
void openLoudnessInfo(GtkWidget *anchor);
// A label's album browser (Roon's credit role "Label": the album browser with the Label Focus).
void openLabelBrowser(const std::string &name);

} // namespace loom::gtk
