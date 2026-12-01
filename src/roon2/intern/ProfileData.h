// Roon's per-profile values (client Roon.Broker.Api.ProfileData_*_CustomValue): a blob of
// integer(n), then per profile sooid + value. IsFavorite/IsBanned/IsListenLater are
// ProfileData<bool>; PlayInfo is ProfileData<PlayInfo> (long lastPlayed DateTime.ToBinary + int count).
#pragma once

#include "Value.h"

namespace loom::intern2 {

// A plain toBool() on the blob is wrong: "\0" (no profiles) is a non-empty byte array.
bool profileFlag(const Value &field, const Bytes &profileId);
int playCountFor(const Bytes &blob, const Bytes &profileId);
// AlbumLite.ProfileRating (ProfileData<int?>: integer(n), then per profile sooid + bool + integer when set):
// the profile's rating in half stars (0..10), -1 when it has none.
int profileRatingFor(const Bytes &blob, const Bytes &profileId);
// The same blob's lastPlayed (DateTime.ToBinary: ticks with the kind bits on top), 0 = never.
int64_t lastPlayedFor(const Bytes &blob, const Bytes &profileId);

} // namespace loom::intern2
