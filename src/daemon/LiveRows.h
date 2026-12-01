// The row builders LiveSource.cpp keeps in its anonymous namespace, for the LiveEdit / LiveCoreSettings /
// LiveDiscover translation units (search suggestions, live radio lists).
#pragma once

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

} // namespace loom
