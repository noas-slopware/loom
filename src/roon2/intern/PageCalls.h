// The calls of Roon's library browsers, Home and detail pages that loomd2 added for parity (docs/roon-parity.md backend
// batches 4 to 6), as pure builders like Calls.h: service, method, parameter types and argument bytes. Signatures are the
// TypeDirectory.cs strings of the client (tests/data/catalog_page_signatures.json); the argument encodings follow the client's
// Roon.Broker.Api.Remote proxies (RemotingUtils: a list is BeginLengthPrefix + count + items, a char is an integer, a ByRef
// object is its oid). tst_intern2 checks each one.
#pragma once

#include "Calls.h"

#include <string>
#include <vector>

namespace loom::intern2::calls {

// ---- Virtual*Query (queryType: VirtualAlbumLiteQuery, VirtualPerformerLiteQuery, VirtualTrackLiteQuery, VirtualWorkLiteQuery,
// VirtualHistoryPlayQuery, VirtualFolderItemQuery) -------------------------------------------------------------------------
// The client's AlphaNavPrefix(string): the text lower-cased, one IList<char> of one UTF-16 unit per character.
Bytes alphaNavPrefix(const std::string &utf8);
// AlphaNavNextChars(IList<IList<char>>, ResultCallback<IList<HistogramItem<char>>>): the next letters after the prefix.
Call alphaNavNextChars(const std::string &queryType, const std::string &prefix);
// AlphaNavIndexOf(IList<IList<char>>, ResultCallback<int>): the first row of the letter path.
Call alphaNavIndexOf(const std::string &queryType, const std::string &prefix);
// AlphaIndexOf(string, AlphaIndexOfMode, ResultCallback<int>): mode 0 FirstGreaterThanOrEqual (dates "yyyy/MM"), 1 FirstPrefixMatch.
Call alphaIndexOf(const std::string &queryType, const std::string &value, int mode);
// NumericIndexOf(int, ResultCallback<int>): numeric and time-length sorts.
Call numericIndexOf(const std::string &queryType, int value);

// ---- Library: Home ----------------------------------------------------------------------------------------------------
// DismissRecommendations(string rectype, IList<object>, ResultCallback): the Core casts every object to AlbumLite.
Call dismissRecommendations(const std::string &list, const Oids &albums);
// GetRecentsv2(Profile, string type, IList<string> name languages, ResultCallback<DataList<RecentItem>>).
Call getRecentsV2(uint64_t profileObject, const std::string &type, const std::vector<std::string> &languages);
// GetNewReleasesForYouLocalized(Sooid, string textsources, ResultCallback<DataList<AlbumWithExtras>>).
Call getNewReleasesForYouLocalized(const Bytes &profile, const std::string &textSources);
// GetOneBoxGenresForYou(Sooid, ResultCallback<DataList<OneBox_GenreForYou>>).
Call getOneBoxGenresForYou(const Bytes &profile);
// GetOneBoxRecommendedPerformers(Sooid, ResultCallback<DataList<PerformerWithExtras>>, IList<string> languages).
Call getOneBoxRecommendedPerformers(const Bytes &profile, const std::vector<std::string> &languages);
// ProfileListening::GetDetails(int firstdayidx, int lastdayidx, ResultCallback<ProfileListeningDetails>).
Call profileListeningDetails(int firstDay, int lastDay);

// ---- Library: detail pages ----------------------------------------------------------------------------------------------
// GetMix(Sooid mixid, ResultCallback<Mix>, IList<string> languages) (Mix::GetItems is MoreCalls.h's mixGetItems).
Call getMix(const Bytes &mixId, const std::vector<std::string> &languages);
// GetPerformersByKeyNameMatchRequest(string, ResultCallback<IList<PerformerLite>>): the artist picker.
Call performersByKeyName(const std::string &name);
// Tidal::GetAlbum / Qobuz::GetAlbum(long, ResultCallback<Album>): "View complete album on TIDAL / Qobuz".
Call streamingAlbum(const std::string &service, uint64_t albumId);
// FavoriteOrBan(Sooid, Folder, FavoriteBanState, ResultCallback): the folder page's heart.
Call favoriteOrBanFolder(const Bytes &profile, uint64_t folder, FavBan state);
// FavoriteOrBan(Sooid, AlbumBase | TrackBase | PerformerBase | WorkBase, FavoriteBanState, ResultCallback): one object by ref.
Call favoriteOrBanOne(const Bytes &profile, const std::string &baseType, uint64_t item, FavBan state);

// ---- Playlists ---------------------------------------------------------------------------------------------------------
// Playlists::GetPlaylistFolder(Sooid, ResultCallback<PlaylistFolder>).
Call getPlaylistFolder(const Bytes &folderId);
// Playlists::MoveFolder(Sooid folder, Sooid destination, ResultCallback<PlaylistFolder>).
Call moveFolder(const Bytes &folderId, const Bytes &destinationId);
// Playlists::UpdatePlaylist(Playlist, PlaylistParameters, ResultCallback): parameters are PlaylistParameters members
// (AlbumCriteria / TrackCriteria for a smart playlist's focus, CoverImageId or ClearCoverImage for the cover).
Call updatePlaylist(Remoting &rem, uint64_t playlist, const Fields &parameters);
// Images::AddImage(byte[], ResultCallback<Image>): the picture the cover is set from.
Call addImage(const Bytes &data);
// PlaylistImprover::CommitImprovements(IList<ImprovedItem>, ResultCallback).
Call commitImprovements(const Oids &items);
// Playlists::CheckDuplicate(PlaylistDuplicateCheckParameters, ResultCallback<PlaylistDuplicateCheckResult>): what is being added,
// by kind: media (track ids), performers, composers, performances or playlists (the client's method_check_duplicate_*).
Call checkDuplicate(Remoting &rem, uint64_t playlist, const std::string &kind, const Oids &items);
// Playlists::InsertMediaUnified(Playlist, PlaylistInsertionParameters{ExcludeDuplicates, MediaIds | Performers | Composers |
// Performances | Playlists, Profile}, ResultCallback<PlaylistInsertionResult>): brooexposure_BROKERPlaylist.method_add_*
// with exclude_duplicates when the Core SupportsPlaylistInsertionParameters ("Skip duplicates" / "Add only new tracks").
// `kind` as checkDuplicate's.
Call playlistInsertUnified(Remoting &rem, uint64_t playlist, uint64_t profileObject, bool excludeDuplicates, const std::string &kind,
                           const Oids &items);

} // namespace loom::intern2::calls
