// Row fields and texts the frontend round asked for (BACKEND-GAPS-FE, agent J), each read from Roon's own client:
// the album cell badges, MUSE's endpoint device line, the delete preview rows, Roon's small formatters.
#pragma once

#include "roon2/intern/ObjectGraph.h"

#include "base/Bytes.h"
#include "base/Json.h"

#include <cstdint>
#include <string>
#include <unordered_map>

namespace loom::daemon2::live {

// Library.SupportsListenLater / SupportsGlobalBans, as the album badges read them (set from the Core's Library object).
extern bool g_librarySupportsListenLater;
extern bool g_librarySupportsGlobalBans;
void refreshLibraryFlags(const loom::intern2::ObjectGraph &g, uint64_t libraryOid);

// The album cell's badges (componentlibrary.broo:24376-24441, brooexposure_BROKERAlbumLite): favorite, banned (only with
// SupportsGlobalBans), listenLater (only with SupportsListenLater), isTidal / isQobuz / isKkbox (ContentSource flags),
// isShow (the nugs badge: Type Show or a ShowPerformanceDate), isMqa (compact_format starts with "MQA"), isLive,
// isBootleg, explicit, inLibrary, version.
void addAlbumBadges(loom::base::Json &row, const loom::intern2::ObjectGraph &g, const loom::intern2::RoonObject &a,
                    const loom::base::Bytes &profileId);

// EndpointType as Roon's client names it ("Local", "Meridian", ...; the number as text for the values not in the enum).
std::string endpointTypeName(const loom::intern2::Value &v);
// brooexposure_BROKEREndpoint.property_get_audio_device: the transport's typed device object for an endpoint.
std::unordered_map<uint64_t, const loom::intern2::RoonObject *> audioDevicesOf(const loom::intern2::ObjectGraph &g);
// MUSE's endpoint picker line under the endpoint name (settings_dsp.broo:4264-4287).
std::string museEndpointDevice(const std::string &type, const loom::intern2::RoonObject *audioDevice);

// One row of win_delete_view_items (edit.broo:291-425) for a DeletePreview: kind "track" | "album", title, artist,
// source ("Local", "TIDAL", "Qobuz", "KKBOX" or ""), kindLabel ("(Track)" / "(Album)"), trackOid / albumOid.
loom::base::Json deleteViewItem(const loom::intern2::ObjectGraph &g, const loom::intern2::RoonObject *track,
                                const loom::intern2::RoonObject *album);

// Prop callResult {call, seq, ok, status, text}: the outcome of a call whose dialog shows Roon's error banner; seq grows
// with every result, so the same error twice still reaches the frontends.
void publishCallResult(loom::base::Json &prop, const std::string &call, bool ok, const std::string &status, const std::string &text);

// dialog_edit_location's banner (settings_storage.broo:704-709) and dialog_add_share's (filebrowser.broo:137-144).
std::string storageLocationErrorText(const std::string &status);
std::string addShareErrorText(const std::string &status);

// DateTime.ToString() of a .NET DateTime (ToBinary form) under en-US: "M/d/yyyy h:mm:ss AM"; a Local-kind value prints in
// local time, a Utc / Unspecified one as stored. "" for no value.
std::string dotnetDateTimeText(const loom::intern2::Value &binary);

// AppEnvironment.GetDesktopDirectory on Linux (LiveShare2.cpp): XDG_DESKTOP_DIR from user-dirs.dirs, else ~/Desktop.
std::string desktopDirectory();

// dialog_extension_authorizations' row (settings.broo:4230-4250): email, website, services, servicesText ("Services authorized:
// a, b"), lastConnectedMs, lastSeenText ("Last seen: <when> at <ip>", <when> as of this publish).
void addAuthorizationDetails(loom::base::Json &row, const loom::intern2::ObjectGraph &g, const loom::intern2::RoonObject &auth);

// format_file_size (init.broo): "N bytes", "N KB" (ceil), "N.N MB" / "N.N GB" (0.1 * floor(x * 10)).
std::string formatFileSize(int64_t size);
// format_background_work_time (settings_library.broo:275-282): "12 AM", "N AM", "12 PM", "N PM".
std::string formatBackgroundWorkHour(int hour);
// format_last_seen (settings.broo): "Just now", "N second(s) ago" ... "N day(s) ago", "Jan 5" up to 180 days, "" after.
std::string formatLastSeen(int64_t whenMs, int64_t nowMs);

// ---- agent K (the frontend round's later gaps) ----

// dialog_new_folder_or_rename's banner (desktopplaylistbrowser.broo:515-526): "Enter a valid name", "This folder cannot be
// renamed", "This folder does not support sub-folders", "Folder hierarchy is too deep.", else "There was an Unexpected error: <status>".
std::string playlistFolderErrorText(const std::string &status);
// dialog_export_to_folder's line (sync.broo:343-360) by objecttype: "1 artist will be exported" / "N playlists will be
// exported" (sic: Roon's plural for artists), album(s), track(s), composition(s), playlist(s), composer(s), else item(s).
// `kind` is loomd's (artist, album, track, work, playlist, composer, ...).
std::string exportItemsText(const std::string &kind, int count);

// A DataList<TagLite> as chips: [{key (TagId hex, what the tag page opens by), oid (the TagLite: tagItem), name}].
loom::base::Json tagChips(const loom::intern2::ObjectGraph &g, uint64_t list);
// NullDate.days_ago (brooexposure_NullDate): whole days from the date (missing month / day = 1) to today; -1 for no date.
int64_t nullDateDaysAgo(const loom::intern2::Value &nullDate);
// The artist page's age (artistdetails.broo:2864): only for an Individual with a birth date,
// floor((birth.days_ago - (death ? death.days_ago : 0)) / 365.25); -1 otherwise.
int performerAge(const loom::intern2::RoonObject &p);

} // namespace loom::daemon2::live
