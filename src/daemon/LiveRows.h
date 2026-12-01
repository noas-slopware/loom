// The row builders LiveSource.cpp keeps in its anonymous namespace, for the LiveEdit / LiveCoreSettings /
// LiveDiscover translation units (search suggestions, live radio lists).
#pragma once

#include <QByteArray>
#include <QString>
#include <QVariantMap>

namespace loom {
namespace intern { class ObjectGraph; struct RoonObject; }

QVariantMap liveAlbumRow(const intern::ObjectGraph &g, const intern::RoonObject &a);
QVariantMap liveArtistRow(const intern::ObjectGraph &g, const intern::RoonObject &p);
QVariantMap liveTrackRow(const intern::ObjectGraph &g, const intern::RoonObject &t);
QVariantMap liveWorkRow(const intern::ObjectGraph &g, const intern::RoonObject &w);
QVariantMap liveStationRow(const intern::ObjectGraph &g, const intern::RoonObject &c);
QString liveImageKey(const intern::ObjectGraph &g, const intern::RoonObject &o, const QString &field = QStringLiteral("Image"));
bool liveHasName(const intern::RoonObject &o);
// The extra My Tracks columns (Roon's gear menu) for a TrackLite row, same mapping as the client's table: composer / composers
// (Performance.Work.Composers, then Composer credits: property_get_track_browser_track_composers), dateAdded (ImportDate),
// dynamicRange (LoudnessRange), plays and lastPlayed (PlayInfoAggregated, or PlayInfo while Show hidden is on), path (PathName).
QVariantMap liveTrackColumns(const intern::ObjectGraph &g, const intern::RoonObject &t, const QByteArray &profileId, bool showHidden);

} // namespace loom
