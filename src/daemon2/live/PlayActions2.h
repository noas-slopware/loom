// Roon's play buttons (pawmashers.broo in the client's UI script): the Settings > Play actions table
// (setup_play_button_logic: the categories, their default and valid actions, the user's saved lists in
// the client setting `play_actions`) and play_button_logic (which category a play button belongs to and
// which actions it may offer). docs/ipc-protocol.md "Play actions" is the contract; this is the one place
// that evaluates it, so the frontends only draw what comes out.
#pragma once

#include "base/Json.h"

#include <string>
#include <vector>

namespace loom::daemon2 {

// Roon's action ids (play_now, add_next, add_to_queue, shuffle_play, start_radio, play_now_from_here,
// add_next_from_here, add_to_queue_from_here) and loomd's `how` values for them (now, next, queue,
// shuffle, radio, nowFromHere, nextFromHere, queueFromHere). Empty for an unknown id / how.
std::string playHowOf(const std::string &roonId);
std::string playRoonIdOf(const std::string &how);
// Roon's button name: "Play now", "Add next", "Queue", "Shuffle", "Start radio", "Play from here", ...
std::string playLabelOf(const std::string &how);

// Roon's `settings.play_actions` as setup_play_button_logic loads it: [{id, items: [roon ids]}] for the named
// categories, unknown categories and actions dropped, a category whose list ends up empty dropped (it falls
// back to the defaults). `raw` is the JSON text Roon (or Loom.conf) holds.
loom::base::Json loadPlayActions(const std::string &raw);
// Gplaybuttons: every named category with the user's list or its default list, in Roon's order:
// [{id, items: [roon ids]}]. `saved` is loadPlayActions' output, or a session value that may hold empty lists.
loom::base::Json playButtonLists(const loom::base::Json &saved);
// A setSetting value ([{id, items: [how] | null}], one or more categories) applied to `current` (playButtonLists'
// shape): unknown ids are rejected (false), actions a category doesn't allow are dropped, duplicates dropped, order
// kept; items null (or missing) is Roon's "Reset to default". The result is what Roon would write.
bool applyPlayActions(const loom::base::Json &current, const loom::base::Json &value, loom::base::Json *out);
// The `playActions` prop: {categories: [{id, name, items: [how], valid: [how], defaults: [how], customized}], labels: {how: label}}.
loom::base::Json playActionsProp(const loom::base::Json &lists);

// What play_button_logic reads about the thing a play button plays (its `data` map).
struct PlayFacts {
    // track album artist composer work performance playlist mix tag genre station label disc browser
    std::string kind;
    int count = 1;
    bool browserSelection = false;   // a browser's selection (album, track, artist, composer, work, history, folder, tag browsers)
    bool fromHere = false;           // tracks_from_here (album page rows) / from_playlistitem (playlist rows) / from_mixitem
    std::string fromHereCategory;    // "tracks_in_album" or "tracks_in_playlist" when fromHere
    bool firstIsShow = false;        // data.album / data.track / data.albums[0] / data.tracks[0] is_show
    int playable = -1;               // tracks: how many are playable (-1: not known, treated as all)
    bool anyNonLocalPerformer = false;   // artists / composers: one has source != 'Local'
    int nonLibraryGenres = 0;        // genres with album_count == 0
    std::string override;            // data.override (a category id), "" = none
};

// The category id play_button_logic picks for the facts ("" when none applies).
std::string playCategoryOf(const PlayFacts &f);
// The buttons of the play menu: the category's list (the user's or the default) filtered by what play_button_logic
// allows, in that order: [{how, label, default: true}]. Empty: Roon's "No Play actions available".
loom::base::Json playButtons(const loom::base::Json &lists, const PlayFacts &f);

// Roon's play alerts (pawmashers.broo play_button_logic / play).
inline constexpr const char *kNoPlayActionText = "No Play actions available - Please visit Settings to customize Play actions";
inline constexpr const char *kNoZoneText = "No Audio device selected! Choose an output below, then try again.";

} // namespace loom::daemon2
