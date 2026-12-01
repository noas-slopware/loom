// Roon Radio's surfaces around the queue (queue.broo:1346-2303, 5343): the recommendation card, the thumbs-down
// feedback popup, "ADDED TO QUEUE", the "Coming up in N seconds" bar with its "Disable Roon Radio notifications?"
// prompt, "Be the DJ", and the play toast with "Undo". Plus Roon's track windows: lyrics, track credits, file info.
#pragma once

#include "json.h"

#include <gtk/gtk.h>

#include <string>

namespace loom::gtk {

// The recommendation card at the end of the queue (shown while the radio runs; hidden while loading).
GtkWidget *radioRecommendationCard();
// component_radio_alert: "Skipped <title>. Tell us why:" over `anchor`, for the queue row / swim item `id`.
void openRadioFeedbackPopup(GtkWidget *anchor, const std::string &id, const std::string &title);
// dialog_mortal_combat
void openBeTheDj();
// The window-wide pieces: the "Coming up" bar over the mini player and the play toast (call once, at startup).
void installRadioAlerts(GtkWidget *miniPlayer);
// win_lyrics / win_queue_lyrics, win_track_credits, dialog_extended_track_info from prop trackSheet; false when the
// sheet is of another kind.
bool showTrackWindow(JsonObject *sheet);

} // namespace loom::gtk
