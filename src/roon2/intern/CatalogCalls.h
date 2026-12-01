// Calls for the backend batches 7 (streaming catalogs, Live Radio, Search), 11 (Core services of the shell) and 13
// (export and share) of docs/roon-parity.md, as pure builders like Calls.h / GapCalls.h: service, method, parameter
// types and argument bytes. Every signature is the TypeDirectory.cs string of the 2.75 client
// (Roon.Broker.Api.Remote); tst_intern2 checks each one byte for byte.
#pragma once

#include "Calls.h"

#include <optional>
#include <string>
#include <vector>

namespace loom::intern2::calls {

// ---- nugs pages (nugs.broo, nugssongreleases.broo, nugsvenuereleases.broo) ------------------------------------------
// Nugs::GetAllPerformanceYears(ResultCallback<IList<NugsDecade>>): the Browse tab's years grid.
Call nugsAllPerformanceYears();
// Nugs::GetArtistsByYear(int year, ResultCallback<PartialList<NugsArtist>>): one year, not paged.
Call nugsArtistsByYear(int year);
// Nugs::GetSongReleases(string songTitle, int offset, int count, cb<PartialList<AlbumLite>>).
Call nugsSongReleases(const std::string &song, int offset, int count);
// Nugs::GetReleasesByVenues(IList<int> venueIds, int offset, int count, cb<PartialList<AlbumLite>>).
Call nugsReleasesByVenues(const std::vector<int> &venueIds, int offset, int count);

// ---- Live Radio pages ---------------------------------------------------------------------------------------------
// Radio::GetCategory(Sooid, ResultCallback<RadioCategory>) / Radio::GetChannel(Sooid, ResultCallback<Channel>).
Call radioGetCategory(const Bytes &categoryId);
Call radioGetChannel(const Bytes &channelId);
// Radio::BrowseCategories(Sooid, RadioBrowseCriteria{Category}, cb<DataList<RadioCategory>>): a category's children.
Call radioBrowseCategories(Remoting &rem, const Bytes &profile, uint64_t parentCategoryOid = 0);
// Radio::MakeStreamDefault(Channel, ChannelStream, ResultCallback).
Call radioMakeStreamDefault(uint64_t channel, uint64_t stream);
// Transport::PlayChannel(Zone, Sooid, Channel, ChannelStream, ResultCallback<PlayFeedback>): a station page's stream row.
Call playChannelStream(uint64_t zone, const Bytes &profile, uint64_t channel, uint64_t stream);
// Images::AddImage(byte[], ResultCallback<Image>): an image the user picked, for a station's ChannelData.Image.
// imagesAddImage: see EditCalls.h (shared with the editors).

// ---- Core services of the shell ---------------------------------------------------------------------------------------
// ClientData::Put(string, string) / Delete(string): no callback (Roon's bookmarks, keys bookmark_<id>).
Call clientDataPut(const std::string &key, const std::string &value);
Call clientDataDelete(const std::string &key);
// Message::NotifySeen() / NotifyEngaged() / Dismiss(): no callback. Messaging::GetMessages(ResultCallback).
Call messageNotifySeen();
Call messageNotifyEngaged();
Call messageDismiss();
Call messagingGetMessages();
// Sharing::TranslateShareLink(Sooid profile, string path, string query, cb<TranslateShareLinkResponse>).
Call translateShareLink(const Bytes &profile, const std::string &path, const std::string &query);
// Locations::SetImportLocation(Location): no callback.
Call setImportLocation(uint64_t location);

// ---- Export and share ---------------------------------------------------------------------------------------------------
// Sharing::NewImageShare(ImageShareParameters (no members), cb<ImageShare>).
Call newImageShare(Remoting &rem);
struct ShareCredit {
    uint64_t performer = 0;   // a PerformerBase object
    std::string role;         // SharingCredit.Role / SharingRelatedArtist.Relationship
};
struct ShareContent {
    std::string header, content;
};
struct ShareQuote {
    std::string quote, author;   // the client trims the quote; none when blank
};
// ImageShare::GenerateAlbumImage(GenerateAlbumImageParameters{Album, ArtistName, AlbumTitle, Rating, Date, Quote, Credits,
// Genres, ReviewText, Location, LanguagePreferences}, ResultCallback): brooexposure_BROKERImageShare.method_generate_album_image.
struct AlbumShare {
    uint64_t album = 0;
    std::string artistName, albumTitle, date, location, reviewText;
    std::optional<int> rating;
    ShareQuote quote;
    std::vector<ShareCredit> credits;
    std::vector<std::string> genres, languages;
};
Call generateAlbumImage(Remoting &rem, const AlbumShare &p);
// ImageShare::GenerateTrackImage(GenerateTrackImageParameters{Track, ArtistName, AlbumTitle, TrackTitle, Date, Location, Quote,
// Credits, Lyrics, LanguagePreferences}, ResultCallback).
struct TrackShare {
    uint64_t track = 0;
    std::string artistName, albumTitle, trackTitle, date, location;
    ShareQuote quote;
    std::vector<ShareCredit> credits;
    std::vector<std::string> lyrics, languages;
};
Call generateTrackImage(Remoting &rem, const TrackShare &p);
// ImageShare::GenerateArtistImage(GenerateArtistImageParameters{Artist, ArtistName, Quote, Albums, Similar, Genres, Contents,
// LanguagePreferences}, ResultCallback).
struct ArtistShare {
    uint64_t artist = 0;
    std::string artistName;
    ShareQuote quote;
    std::vector<uint64_t> albums;
    std::vector<ShareCredit> similar;
    std::vector<std::string> genres, languages;
    std::vector<ShareContent> contents;
};
Call generateArtistImage(Remoting &rem, const ArtistShare &p);
// ImageShare::NotifyShared(Profile) / Destroy(): no callback.
Call imageShareNotifyShared(uint64_t profileObject);
Call imageShareDestroy();

// Library::DumpToExcel2(DumpToExcelSpec, cb<DumpToExcelResult>) the way RootDesktop.method_dump_xls_* fill it: one list
// (member "Tracks" | "Albums" | "Performers" | "Works"), OrderByLastFirstName and OrderComposersByLastFirstName both
// `byLastName`, PreserveOrder (playlists: true), the language preferences.
Call dumpToExcel(Remoting &rem, const std::string &member, const std::vector<uint64_t> &items, bool byLastName, bool preserveOrder,
                 const std::vector<std::string> &languages);
// Library::DumpTracksSoundiiz(IList<TrackBase>) / DumpAlbumsSoundiiz(IList<AlbumBase>) /
// DumpPerformersSoundiiz(IList<PerformerBase>), each cb<DumpToExcelResult>; baseType "TrackBase" | "AlbumBase" | "PerformerBase".
Call dumpSoundiiz(const std::string &baseType, const std::vector<uint64_t> &items);
// Library::DumpPlaylistSoundiiz(Playlist, cb<DumpToExcelResult>).
Call dumpPlaylistSoundiiz(uint64_t playlist);
// Playlist::GetItemsForPlayback(PlaylistItem null, cb<IList<PlaylistItem>>): every item, for a playlist's spreadsheet.
Call playlistItemsForPlayback();

} // namespace loom::intern2::calls
