// Roon's folder browser (My Library > Folders): the Library and Transport calls the
// official client's VirtualFolderItemBrowser / FolderItemFocus make, with parameter
// types exactly as Roon.Broker.Api declares them (checked against the catalog in
// tst_intern). Read calls verified on her Core 2026-11-26 (callprobe):
//   GetFolderBrowserToplevel(Sooid) -> FolderBrowserToplevel {RootFolders, FavoriteFolders}
//   GetFolder(Guid locationid, string relativepath) -> Folder ("" = the storage root;
//     NotFound for a path that isn't there)
//   VirtualFolderItemQuery(Sooid, Folder, FolderItemQueryCriteria, VirtualQueryParameters)
//     -> pages of VirtualQueryElement<FolderItem>, Data = Folder | TrackLite | AuxFile | SkippedFileFolderItem
// Mutating calls (encoded and tested, never sent to her Core by a test):
//   Transport::PlayFolderItemQuery(Zone, Sooid, PlayParameters, Folder, FolderItemQueryCriteria)
//     plays the folder's tracks recursively, subfolders expanded in the criteria's order
//     (Roon.Broker.Music Module.GetFolderItemFocusTracksForPlayback); criteria must not be null.
//   Library::FavoriteOrBan(Sooid, Folder, FavoriteBanState None 0 | Favorite 1 | Ban 2)
#pragma once

#include "Args.h"

#include "base/Strings.h"

#include <string>
#include <vector>

namespace loom::intern2::folders {

inline const std::vector<std::string> kToplevelTypes{"Sooid", "ResultCallback<FolderBrowserToplevel>"};
inline const std::vector<std::string> kGetFolderTypes{"Guid", "string", "ResultCallback<Folder>"};
inline const std::vector<std::string> kQueryTypes{"Sooid", "Folder", "FolderItemQueryCriteria", "VirtualQueryParameters",
                                                  "ResultCallback<VirtualFolderItemQuery>"};
// After Transport::<method>(Zone, Sooid, PlayParameters, ...): see LiveSource::play.
inline const std::vector<std::string> kPlayExtraTypes{"Folder", "FolderItemQueryCriteria"};
inline const std::vector<std::string> kFavoriteTypes{"Sooid", "Folder", "FavoriteBanState", "ResultCallback"};

// What the folder page asks for: FolderItemQueryCriteria as FolderItemFocus.ToQueryCriteria
// builds it. The Core's folder queries (Roon.Broker.Music LibraryFolderItemFocusQuery ctor and
// VirtualFolderItemQuery.GetComparer) build their SortEnv from ProfileId, UiLanguage and
// LanguagePreferences only, and sort by Ordering.Ordering/Direction; the other ordering members
// (name order, compilations, album dates, VariousArtistsSortKey) never reach a folder comparer.
// They are still sent from her prefs, as the official client sends them.
struct FolderQuery {
    std::string textFilter;
    // FolderItemOrdering: TrackNumber 0, Name 1 (PathName), TrackLength 2, AlbumPerformedBy 3,
    // TrackMainPerformer 4, TrackComposer 5, AlbumTitle 6, Format 7, Date 8, DateAdded 9,
    // DateModified 10, Size 11, PlayCount 12, LastPlayed 13.
    int ordering = 1;
    // OrderingDirection: Default 0 (the column's own way: newest/most first for DateAdded,
    // DateModified, LastPlayed and PlayCount, A-Z for the rest), Ascending 1, Descending 2.
    int direction = 1;
    bool artistsByLastName = false;     // Settings > Browsing: artist sorting Last name
    bool composersByLastName = true;    // composer sorting Last name (Roon's default)
    bool compilationsByTitle = true;    // compilation sorting "Use album title"
    int albumDate = 0;                  // AlbumDatePreference: OriginalReleaseDate 0, ReleaseDate 1
    // MetadataLocalization.LanguagePreferences: the enabled name languages, then ">" + UI language.
    std::vector<std::string> languages{"en", ">en"};
    std::string uiLanguage = "en";
};

// IList<string> as a struct member (propType 23): int(bodyLen) + flexInt(n) + strings.
inline Bytes stringListMember(const std::vector<std::string> &xs)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(xs.size()));
    for (const std::string &x : xs)
        inner.string(x);
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}

// VariousArtistsSortKey is left null: the official client fills it from the UI script's
// sort_various_artists_by, and the Core's folder queries don't read it (see above).
inline Fields criteriaFields(Remoting &rem, const FolderQuery &q)
{
    const Bytes ordering = buildStruct(rem, "Sooloos.Broker.Api.FolderItemQueryOrdering",
                                       {{"Ordering", q.ordering},
                                        {"Direction", q.direction},
                                        {"OrderByLastFirstName", q.artistsByLastName},
                                        {"OrderComposersByLastFirstName", q.composersByLastName},
                                        {"OrderVariousArtistsByAlbumTitle", q.compilationsByTitle},
                                        {"AlbumDatePreference", q.albumDate}});
    Fields c{{"Ordering", ordering}, {"UiLanguage", q.uiLanguage}, {"LanguagePreferences", stringListMember(q.languages)}};
    if (!loom::base::trimmed(q.textFilter).empty())
        c.push_back({"TextFilter", loom::base::trimmed(q.textFilter)});
    return c;
}
inline Bytes criteria(Remoting &rem, const FolderQuery &q)
{
    return buildStruct(rem, "Sooloos.Broker.Api.FolderItemQueryCriteria", criteriaFields(rem, q));
}

inline Bytes getFolderArgs(const Bytes &locationId, const std::string &relativePath)
{
    return Args().guid(locationId).str(relativePath).data();
}
inline Bytes playExtraArgs(uint64_t folder, const Bytes &criteria)
{
    return Args().ref(folder).raw(criteria).data();
}
inline Bytes favoriteArgs(const Bytes &profileId, uint64_t folder, bool favorite)
{
    return Args().sooid(profileId).ref(folder).enumValue(favorite ? 1 : 0).data();
}

} // namespace loom::intern2::folders
