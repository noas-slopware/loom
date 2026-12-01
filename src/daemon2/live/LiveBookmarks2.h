// Roon's bookmark `data` maps (SH-45): what each page's GMS_save_bookmark writes and GMS_restore_bookmark reads
// (main.broo GMS_restore_bookmark, the pages' save / restore methods), decoded for Loom and built for Roon.
#pragma once

#include "base/Bytes.h"
#include "base/Json.h"

#include <optional>
#include <string>

namespace loom::intern2 {
class Remoting;
class Value;
} // namespace loom::intern2

namespace loom::daemon2 {

// The page a bookmark opens: {page, ...} with page one of "home", "search" {terms}, "album" / "artist" / "work"
// {persistentId: {type, brokerId, libraryId, externalIds}} (resolved with bookmarkOpen), "genre" {genre} / "genres",
// "playlist" / "mix" / "tag" {sooid}, "folder" {locationId, relativePath, textFilter}, "albums", "artists", "composers",
// "works", "tracks", "tags", "history", "playlists" {filter, sort, folder}, "queue", "nowPlaying", "settings",
// "radio" / "radioStation" {channelId} / "radioCategory" {categoryId} / "radioLibrary", the service pages "tidal",
// "qobuz", "kkbox", "nugs", "explore", and {page: "roon", type} for what Loom has no page for. `restorable` is false
// for Roon types its restore ignores (concerts has no restore method).
loom::base::Json bookmarkTarget(const std::string &type, const loom::base::Json &data);

// PersistentAlbumId / PersistentPerformerId / PersistentWorkId .ToBinary(): byte type (performer 1, album 2, work 4),
// byte version 1, optional Guid (bool + 16 bytes), optional Sooid (int32 LE length or -1 + bytes), Sooid list (int32 LE
// count + each int32 LE length + bytes). As JSON {type, brokerId (hex), libraryId (hex), externalIds [hex]}.
std::optional<loom::base::Json> parsePersistentId(const loom::base::Bytes &binary);
loom::base::Bytes persistentIdBinary(const loom::base::Json &id);

// Sooid.ToString / new Sooid(string): "<type>:<datatype>:<data>" (datatype 0 string, 1 guid, 2 base64 binary) <-> the
// Sooid's ToArray() bytes (type, datatype, payload).
std::optional<loom::base::Bytes> sooidFromText(const std::string &s);
std::string sooidText(const loom::base::Bytes &toArray);

// The persistent id as the remoting struct a call takes (Roon_Broker_Api_PersistentAlbumId_Adapter.Serialize: BrokerId,
// Library<X>Id, External<X>Ids length-prefixed) and back from the struct a call returns.
loom::base::Bytes persistentStructArg(loom::intern2::Remoting &rem, const loom::base::Json &id);
loom::base::Json persistentFromValue(int type, const loom::intern2::Value &v);

std::string bookmarkBase64Encode(std::string_view b);
std::optional<std::string> bookmarkBase64Decode(std::string_view s);

} // namespace loom::daemon2
