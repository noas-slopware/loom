// Roon's item menu (add_menu, addmenu.broo in the client's UI script) as data: the header heart, the quick-action tiles and the
// entry list, already filtered and in Roon's order. docs/ipc-protocol.md "Item menus (Roon's entries and order)" is the
// contract; this is the one place that evaluates it, so the three frontends only draw what comes out.
#pragma once

#include "base/Json.h"

#include <string>
#include <vector>

namespace loom::daemon2 {

struct MenuArtist {
    std::string oid;
    std::string name;
    std::string key;   // PerformerId: what openArtist takes ("" when unknown; openArtist also takes the oid)
};

// What Roon's visibility functions read about one item, plus the opener's flags (hint.context / smallscreen).
struct MenuFacts {
    std::string kind;      // track album artist composer work performance playlist tag genre station mix queue
    std::string oid;       // the menu's object (as the frontend sent it, or the resolved one)
    std::string trackOid;  // a queue row: its Track (the track calls take it; the row's own calls take `oid`)
    std::string context;   // hint.context: albumPage albumTrack tracks folder queue nowPlaying playlistItem tagItem listenLater
                           // history artistPage workPage workRecording credits home search grid stationPage ("" = a plain list)
    bool smallscreen = false;
    bool plainRows = false;         // hint.plainRows: the frontend has no heart and no links in its rows
    // hint.dismissList: the recommendation list the album was shown in (Roon's `dismiss_list` + `showdismiss`), one of the
    // Core's RecommendationList keys (NewReleasesForYou, GenreNewReleases, PerformerNewReleases, AlbumNewReleases,
    // PerformerRecommendedAlbums, PerformerLatestAlbums, PerformerAppearsOnAlbums); "" = no "Dismiss from this list".
    std::string dismissList;

    // the item
    bool libraryObject = false;   // Roon source == 'Local'
    bool localFiles = false;      // Roon is_local (ContentSource has Local)
    std::string contentService;   // tidal qobuz kkbox nugs, "" for files
    bool libraryCopy = false;     // a streaming object whose library copy exists
    bool isShow = false;
    bool identified = false;
    bool exportSupported = false;
    bool favorite = false, banned = false, listenLater = false;
    bool hasLyrics = false;
    bool hasCredits = false;      // album page track rows: the row carries credits (Roon passes showcredits)
    std::string albumKey;         // Go to album
    bool albumIsShow = false;
    std::string workKey;          // Go to composition
    std::vector<MenuArtist> artists;   // Go to <name>: track performers, album main performers, work composers
    bool artistsFromOpener = false;    // the opener's own credit list (no limit of 3)
    std::string roonPerformerId;
    // Go to composer / Go to performer (add_menu #9 / #10, addmenu.broo:1637-1638): one performer whose
    // IsComposerInteresting, opened with Roon's showcomposerlink; one composer whose IsPerformerInteresting or
    // IsProductionInteresting, opened with showperformerlink (hint.showComposerLink / hint.showPerformerLink).
    bool showComposerLink = false, showPerformerLink = false;
    bool composerInteresting = false, performerInteresting = false;
    std::string performerKey;     // the item's own PerformerId (artist / composer kinds)
    // playlists
    bool readOnly = false, deletable = false;
    std::string playlistType;     // Sooloos Smart Tidal Qobuz KKBox RoonEditorial ...
    bool playlistRowEditable = false;   // a playlist page row of an editable playlist
    // stations
    bool stationInLibrary = false, stationEditable = false;
    // artist page Essentials
    bool essentialsAvailable = false, essentialsPopulated = false, essentialsHidden = false;
    // tag page rows
    std::string tagOid;

    // the Core / account
    bool supportsGlobalBans = true;
    bool folderBrowserSupported = true;
    bool playlistParameters = true;
    bool hasStreamingService = false;
    bool listenLaterOn = true;        // Roon's enable_listen_later bit
    bool linkSharing = false;         // Roon's enable_link_sharing bit (off on her Core: the lab's order)
    bool playCountSupported = false;  // Library.SupportsSetProfilePlayCount
    int plays = 0;                    // this profile's
    bool reportJunkBit = false;       // Roon's can_report_junk_content (a staff bit)
};

// The Core's recommendation list key for a hint.dismissList, "" when it is not one of them.
std::string recommendationListKey(const std::string &name);

// {header:{heart}, quick:[{id,label,enabled,selected}], entries:[{id,label,call?,open?}]}
loom::base::Json buildItemMenu(const MenuFacts &f);

// The queue's own ⋮ (Roon's queue_add_menu, matter.broo / queue.broo:1291-1294): what its visibility functions read.
struct QueueMenuFacts {
    bool smallscreen = false;
    bool anyLibraryTrack = false;     // showaddtotag: an available track of the queue with source == 'Local'
    bool anyExportSupported = false;  // showcopytofolder: an available track with IsExportSupported (Export's file copy)
    // Roon Radio (zone.swim), the phone layout's entries
    bool supportsExplicitFilter = false, explicitFilter = false;
    bool supportsLibraryOnly = false, libraryOnly = false;
    bool streamingSignedIn = false;   // broker.tidal / qobuz / kkbox is_logged_in
    std::string debugId;
};

// {header:{title:"Queue", heart:""}, quick:[], entries:[{id,label,...}]}: Roon's queue ⋮ entries, filtered, in order.
loom::base::Json buildQueueMenu(const QueueMenuFacts &f);

// A selection of two or more objects of one kind (Roon's selection bar ⋯: the same add_menu, opened with lists or a browser
// selection). Roon's visibility functions read counts over the list (add_menu_show__*: "every item", "any item", "count == 1"),
// so the facts are counts. One item goes through buildItemMenu.
struct SelectionFacts {
    std::string kind;              // track album artist composer work playlist tag
    std::vector<std::string> oids; // in view order
    std::string context;           // hint.context of the surface (albumTrack tracks grid tagItem ...)
    bool smallscreen = false;
    std::string tagOid;            // rows of a tag's page: Remove from tag
    bool browserSelection = false; // My Tracks / My Albums / artist, composer, work browsers (Roon's *browserselection)

    int libraryObjects = 0;        // source == 'Local'
    int favorites = 0, banned = 0, listenLater = 0;
    int shows = 0;                 // albums: is_show
    bool firstIsShow = false;
    int localContent = 0;          // is_local (ContentSource has Local)
    int blockedForAdd = 0;         // source != 'Local' && (library copy || is_show): add_menu__can_add_to_library
    int deletable = 0;             // playlists: IsDeletable
    std::string commonService;     // tidal / qobuz / kkbox when every track's content is that service (file info wording)

    bool supportsGlobalBans = true;
    bool hasStreamingService = false;
    bool listenLaterOn = true;
    bool linkSharing = false;

    loom::base::Json playLists;    // Controller::playActionLists() (the play menu's lists)
};

// {header:{title:"N tracks", heart}, quick:[...], entries:[...], play:[{how,label,default}]} for a selection of count >= 2.
loom::base::Json buildSelectionMenu(const SelectionFacts &f);

// Roon's play button menu (pawmasher_menu) for a selection: the user's Settings > Play actions list of the kind's category
// (Gplaybuttons; `playLists` = Controller::playActionLists(), null = the defaults) with Roon's removals (play_button_logic:
// no Start radio for browser selections, shows or more than one item, ...). [{how, label, default: true}] in the user's order.
loom::base::Json selectionPlayActions(const std::string &kind, int count, bool browserSelection, const loom::base::Json &playLists,
                                      bool firstIsShow = false);

// "N tracks", "1 album", ...: the header Roon's add_menu draws for a count.
std::string selectionCountText(const std::string &kind, int count, bool shows);

} // namespace loom::daemon2
