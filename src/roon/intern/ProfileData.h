// Roon's per-profile values (client Roon.Broker.Api.ProfileData_*_CustomValue): a blob of
// integer(n), then per profile sooid + value. IsFavorite/IsBanned/IsListenLater are
// ProfileData<bool>; PlayInfo is ProfileData<PlayInfo> (long lastPlayed DateTime.ToBinary + int count).
#pragma once

#include <QByteArray>
#include <QVariant>

namespace loom::intern {

// A plain QVariant::toBool() on the blob is wrong: "\0" (no profiles) is a non-empty byte array.
bool profileFlag(const QVariant &field, const QByteArray &profileId);
int playCountFor(const QByteArray &blob, const QByteArray &profileId);
// AlbumLite.ProfileRating (ProfileData<int?>: integer(n), then per profile sooid + bool + integer when set):
// the profile's rating in half stars (0..10), -1 when it has none.
int profileRatingFor(const QByteArray &blob, const QByteArray &profileId);
// The same blob's lastPlayed (DateTime.ToBinary: ticks with the kind bits on top), 0 = never.
qint64 lastPlayedFor(const QByteArray &blob, const QByteArray &profileId);

} // namespace loom::intern
