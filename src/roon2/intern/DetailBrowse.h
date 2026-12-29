// The detail pages' own browsers (parity round 2, agent F): the artist page's Discography (albums and recordings views)
// and Compositions tab, and the composition page's recordings / albums list, each with Roon's sort, filter and Focus.
// Roon builds these on the Core's grouped browsers (Library::BrowsePerformerAlbums / BrowsePerformerTracks /
// BrowsePerformerWorks / BrowseWorkTracks / BrowseWorkAlbums) whose FilterInfo (AlbumBrowserFilterInfo,
// TrackBrowserFilterInfo, WorkBrowserFilterInfo) carries the Focus histograms; the client's Filterable* browsers
// (Roon.Client.BrooModels FilterablePerformerAlbumsBrowser.BuildSpec, FilterablePerformerTracksBrowser.BuildSpec,
// FilterableWorkTracksBrowser, FilterableWorkAlbumsBrowser) turn the picked values into the *BrowserFilter members.
// Column sets, their order and And/Or defaults: artistdetails.broo:2892-3236 ($focus_artist_details_*_defaults) and
// workdetails.broo:754-921; the column -> histogram map: the focus builders at artistdetails.broo:2965-2995,
// 3100-3194, 3237-3313 and workdetails.broo:770-1000.
//
// Filters and modes are IPC data in the Albums panel's shape: filters [{column, id, exclude}], modes {column: "all" | "any"}.
#pragma once

#include "AlbumFocus.h"
#include "Calls.h"

#include "base/Json.h"

#include <unordered_map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace loom::intern2 {

enum class DetailFocus { Discography, Recordings, Compositions, WorkRecordings, WorkAlbums };
// "discography" | "recordings" | "compositions" | "workRecordings" | "workAlbums".
std::optional<DetailFocus> detailFocusOf(std::string_view name);

// One column of a panel's defaults: id (the filter rows' `column`), Roon's title, the And/Or default ("all" | "any", ""
// when the column has none) and the FilterInfo member it reads. classical: the classical performer / composer / work
// defaults (artistdetails.broo picks them by .is_classical_performer, .is_classical_composer_only, .is_classical_work).
struct DetailColumn {
    std::string id;
    std::string title;
    std::string mode;
    std::string member;
};
std::vector<DetailColumn> detailFocusDefaults(DetailFocus f, bool classical);

// The filter members (AlbumBrowserFilter, TrackBrowserFilter or WorkBrowserFilter) for the applied values, plus every
// *Mode member of the panel's columns (the client always sends them, set from the defaults by setandor).
Fields detailFilterFields(DetailFocus f, bool classical, const loom::base::Json &filters, const loom::base::Json &modes);

// The FilterInfo members that are histogram browsers (PerformerHistogramBrowser, WorkHistogramBrowser): Load them before
// reading. Pairs of (member, browser type).
std::vector<std::pair<std::string, std::string>> detailHistogramBrowsers(DetailFocus f, bool classical);

// The panel: [{id, title, mode, multi, values [{id, text, count, selected, exclude, icon?}], all, more}] in Roon's order
// (values: the first six plus every applied one, all: everything by count, more: "local" when there are more than six),
// and `counts` {inLibrary, notInLibrary, favorite, notFavorite, played, notPlayed, live, notLive, complete,
// notComplete} from the FilterInfo's Is*Count members.
// A composer's panel has thousands of values, so it is made in two steps: detailFocusNeeds() says which objects it is made
// from, detailFocusNeed() makes one of them (nothing while something of it is missing, null when it is here but no value
// row), and detailFocusColumns() puts together what there is, by object.
struct DetailNeed {
    enum class What { Person, Work, List, Named };   // Person, Work: a HistogramBrowserItem with one; List, Named: only has to be here
    What what;
    uint64_t oid;
};
std::vector<DetailNeed> detailFocusNeeds(DetailFocus f, bool classical, const ObjectGraph &g, const RoonObject &info);
std::optional<loom::base::Json> detailFocusNeed(const ObjectGraph &g, const DetailNeed &need, const NameFn &name);
loom::base::Json detailFocusColumns(DetailFocus f, bool classical, const ObjectGraph &g, const RoonObject &info,
                                    const loom::base::Json &filters, const loom::base::Json &modes,
                                    std::unordered_map<uint64_t, loom::base::Json> made);
loom::base::Json detailFocusCounts(const RoonObject &info);

// Roon's words for histogram values: label__quality_text (cd "CD Quality", lossy "Lossy", mqa "MQA", dsd "DSD", high
// "Hi-Res"), label__source_text (Tidal "TIDAL", Qobuz "Qobuz", Local "", KKBox "KKBOX") by MediaSource bit, and
// label__group_text (MainAlbums "Main albums", OtherAlbums "Singles and EPs", ComposerAlbums "Composed by",
// ProductionAlbums "Production", AppearanceAlbums "Appearances", Compilations, DeemphasizedMainAlbums "More from",
// Bootlegs; artistdetails.broo:204-221).
std::string qualityText(const std::string &quality);
std::string mediaSourceName(int source);   // "Local" | "Tidal" | "Qobuz" | "KKBox" | "Nugs" | ...
std::string mediaSourceText(int source);
std::string discographyGroupText(const std::string &type);
// discographyheader: the group's header on the page, "With Cream" and "More from The Beatles" (its artist).
std::string discographyGroupTitle(const std::string &type, const std::string &with, const std::string &artist);
// label__artist_all_albums (artistdetails.broo:2-12): "All Main albums", "All singles and EPs", "All production",
// otherwise "All appearances" ("All with " + names for an AppearsOn section with collaborators).
std::string discographyViewAllText(const std::string &type, const std::string &withArtists = {});

// The sort a page asks for -> the spec's Ordering (artistdetails.broo:899-907 reload_discography, 1056-1065
// reload_recordings): discography "Popularity" | "Title" | anything else "OriginalReleaseDate"; recordings "Popularity",
// "Title", "Date", "ReleaseDate" -> "OriginalReleaseDate", anything else "OriginalReleaseDate".
std::string discographyOrdering(const std::string &sort);
std::string recordingsOrdering(const std::string &sort);

// The folder page's counts line ($count_string, folderbrowser.broo:1136-1145): "1 folder" / "N folders" and "1 file" /
// "N files" joined by " · ", a part left out when zero.
std::string folderCountText(int folders, int files);

namespace calls {
// Library::BrowsePerformerTracks(Profile, PerformerLite, TrackBrowserSpec, cb<PerformerTracksBrowser>): the Recordings view.
Call browsePerformerTracks(uint64_t profileObject, uint64_t performer, const Bytes &spec);
// Library::BrowsePerformerAlbums(Profile, PerformerLite, AlbumBrowserSpec, cb<PerformerAlbumsBrowser>).
Call browsePerformerAlbums(uint64_t profileObject, uint64_t performer, const Bytes &spec);
// <type>::Load(int offset, int count, ResultCallback) of a Browser / browser group (PerformerHistogramBrowser,
// WorkHistogramBrowser, PerformerTracksGroup, PerformerAlbumsGroup, ...).
Call browserLoad(const std::string &type, int offset, int count);
// Nugs::GetArtistReleases / GetArtistRecentReleases / GetPopularArtistReleases(PerformerLite, int offset, int count,
// cb<PartialList<AlbumLite>>): the Shows tab's grid (VirtualNugsAlbumBrowserGeneric ArtistReleases, 30 a page) and the
// artist / album pages' "Latest" / "Popular" strips.
Call nugsArtistAlbums(const std::string &method, uint64_t performer, int offset, int count);
// Nugs::GetSimilarReleases(AlbumLite, int, int, cb<PartialList<AlbumLite>>): nugs_fans_also_listened_to.
Call nugsSimilarReleases(uint64_t album, int offset, int count);
// Library::GetOneBoxMoreFromGenre(AlbumLite, Sooid, cb<DataList<OneBox_MoreFromGenre>>): more_from_genre.
Call oneBoxMoreFromGenre(uint64_t album, const Bytes &profileId);
// Library::GetAlbum(long albumid, cb<Album>): a disc's own album for dialog_disc_versions.
Call getAlbumById(uint64_t albumId);
// Library::GetOpenableAlbumsForMetadataAlbums(IList<long>, IList<string>, cb<IList<OpenableAlbum>>): the albums that can be
// opened (from the library, or else streaming) for the metadata albums the discs of a box set are; the titles are the discs'.
Call openableAlbums(const std::vector<uint64_t> &metadataAlbums, const std::vector<std::string> &titles);
} // namespace calls

} // namespace loom::intern2
