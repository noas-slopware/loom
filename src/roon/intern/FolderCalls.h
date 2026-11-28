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

#include <QStringList>

namespace loom::intern::folders {

inline const QStringList kToplevelTypes{QStringLiteral("Sooid"), QStringLiteral("ResultCallback<FolderBrowserToplevel>")};
inline const QStringList kGetFolderTypes{QStringLiteral("Guid"), QStringLiteral("string"), QStringLiteral("ResultCallback<Folder>")};
inline const QStringList kQueryTypes{QStringLiteral("Sooid"), QStringLiteral("Folder"), QStringLiteral("FolderItemQueryCriteria"),
                                     QStringLiteral("VirtualQueryParameters"), QStringLiteral("ResultCallback<VirtualFolderItemQuery>")};
// After Transport::<method>(Zone, Sooid, PlayParameters, ...): see LiveSource::play.
inline const QStringList kPlayExtraTypes{QStringLiteral("Folder"), QStringLiteral("FolderItemQueryCriteria")};
inline const QStringList kFavoriteTypes{QStringLiteral("Sooid"), QStringLiteral("Folder"), QStringLiteral("FavoriteBanState"), QStringLiteral("ResultCallback")};

// What the folder page asks for: FolderItemQueryCriteria as FolderItemFocus.ToQueryCriteria
// builds it. The Core's folder queries (Roon.Broker.Music LibraryFolderItemFocusQuery ctor and
// VirtualFolderItemQuery.GetComparer) build their SortEnv from ProfileId, UiLanguage and
// LanguagePreferences only, and sort by Ordering.Ordering/Direction; the other ordering members
// (name order, compilations, album dates, VariousArtistsSortKey) never reach a folder comparer.
// They are still sent from her prefs, as the official client sends them.
struct FolderQuery {
    QString textFilter;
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
    QStringList languages{QStringLiteral("en"), QStringLiteral(">en")};
    QString uiLanguage = QStringLiteral("en");
};

// IList<string> as a struct member (propType 23): int(bodyLen) + flexInt(n) + strings.
inline QByteArray stringListMember(const QStringList &xs)
{
    BinaryWriter inner;
    inner.flexInt(xs.size());
    for (const QString &x : xs)
        inner.string(x);
    BinaryWriter out;
    out.integer(inner.size()).raw(inner.data());
    return out.data();
}

// VariousArtistsSortKey is left null: the official client fills it from the UI script's
// sort_various_artists_by, and the Core's folder queries don't read it (see above).
inline QList<std::pair<QString, QVariant>> criteriaFields(Remoting &rem, const FolderQuery &q)
{
    const QByteArray ordering = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.FolderItemQueryOrdering"),
                                            {{QStringLiteral("Ordering"), q.ordering},
                                             {QStringLiteral("Direction"), q.direction},
                                             {QStringLiteral("OrderByLastFirstName"), q.artistsByLastName},
                                             {QStringLiteral("OrderComposersByLastFirstName"), q.composersByLastName},
                                             {QStringLiteral("OrderVariousArtistsByAlbumTitle"), q.compilationsByTitle},
                                             {QStringLiteral("AlbumDatePreference"), q.albumDate}});
    QList<std::pair<QString, QVariant>> c{{QStringLiteral("Ordering"), ordering},
                                          {QStringLiteral("UiLanguage"), q.uiLanguage},
                                          {QStringLiteral("LanguagePreferences"), stringListMember(q.languages)}};
    if (!q.textFilter.trimmed().isEmpty())
        c.append({QStringLiteral("TextFilter"), q.textFilter.trimmed()});
    return c;
}
inline QByteArray criteria(Remoting &rem, const FolderQuery &q)
{
    return buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.FolderItemQueryCriteria"), criteriaFields(rem, q));
}

inline QByteArray getFolderArgs(const QByteArray &locationId, const QString &relativePath)
{
    return Args().guid(locationId).str(relativePath).data();
}
inline QByteArray playExtraArgs(quint64 folder, const QByteArray &criteria)
{
    return Args().ref(folder).raw(criteria).data();
}
inline QByteArray favoriteArgs(const QByteArray &profileId, quint64 folder, bool favorite)
{
    return Args().sooid(profileId).ref(folder).enumValue(favorite ? 1 : 0).data();
}

} // namespace loom::intern::folders
