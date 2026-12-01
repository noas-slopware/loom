// Now Playing's bio performers (menu_performer_bio_selector, queue.broo) and the Essentials deck's card data (essentials_hero /
// essentials_sheet, Roon.Client.BrooModels DropsDeck / DropsDeckCard, Roon.Essentials DropsDeckRules / DropsCardLinks).
// NpEssentialsImpl is a friend of LiveSource2; its state lives in LiveSource2::m_npEssentials. docs/ipc-protocol.md
// "Now Playing: bio performers" and "Essentials deck".
#pragma once

#include "LiveSource2.h"

#include "base/Json.h"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace loom::daemon2 {

struct NpEssentialsState {
    // nowPlayingBio: np.performers (the interesting track_performers_summary) and those with a biography (np.bioperformers)
    uint64_t bioTrack = 0;
    int bioSeq = 0;
    bool bioComplete = false;                         // every person of the track had arrived when the list was built
    std::vector<loom::base::Json> bioCandidates;      // {key, oid, name} in Roon's order
    std::set<std::string> bioAsked;                   // PerformerLite oids whose biography was asked for
    std::set<std::string> bioWithText;                // ... and answered with one
    std::vector<uint64_t> bioHeld;
    std::string bioKey;                               // the performer picked with nowPlayingBioIndex ("" = the first)
    // essentialsDeck
    struct Card {
        loom::base::Json item;                        // artistExtras.essentials.items[i]
        bool resolving = false, settled = false, trackRefused = false, writing = false;
        uint64_t track = 0;                           // the TrackLite of Library::GetDropsTrack
        std::string failure;                          // "no_track" | "lookup_failed"
    };
    std::string deckKey;
    int deckSeq = 0;
    int deckFocus = 0;
    bool deckResolving = false;
    std::vector<Card> cards;
    std::vector<uint64_t> deckHeld;
    loom::base::Json outcome;
    loom::base::ScopedConnection deckWatch;           // objectChanged on the cards' tracks and albums
    bool deckWatching = false;
};

struct NpEssentialsImpl {
    using Json = loom::base::Json;

    static NpEssentialsState &state(LiveSource2 &s);
    static bool handle(LiveSource2 &s, const std::string &command, const Json &args);

    // followZone's hook: the performer the Bio page shows (np.bioperformers[np.bioindex]); `fallback` until one is known.
    static std::string bioArtistKey(LiveSource2 &s, uint64_t track, const std::string &fallback);

    // Roon's brooexposure_BROKERTrackLite.property_get_track_performers_summary (Album.MainPerformers, the MainPerformer
    // credits, Conductor credits on a Classical album, Ensemble credits when the work is interesting; Various Artists
    // dropped when anyone else is there; distinct, in order), as PerformerLite oids.
    // `complete` turns false while a list or object it needs hasn't arrived.
    static std::vector<uint64_t> trackPerformersSummary(const intern2::ObjectGraph &g, const intern2::RoonObject &t,
                                                        bool *complete = nullptr);

    // DropsDeckRules.Subtitle(album, year): "Album · 1999", the album alone, the year alone or "".
    static std::string deckSubtitle(const std::string &album, std::optional<int> year);
    // DropsCardLinks.NextToResolve(focus, settled, radius = all): the nearest unsettled card, the later one first.
    static int nextToResolve(int focus, const std::vector<bool> &settled);

private:
    static void startBio(LiveSource2 &s, uint64_t track);
    static std::vector<loom::base::Json> bioPeople(const NpEssentialsState &st);
    static void publishBio(LiveSource2 &s);
    static void loadDeck(LiveSource2 &s, int focus);
    static void resolveNext(LiveSource2 &s);
    static void publishDeck(LiveSource2 &s);
    static void toggleListenLater(LiveSource2 &s, int index);
};

} // namespace loom::daemon2
