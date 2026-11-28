// Roon's Settings > General prefs as they reach the Core.
// Browsing and sort prefs live on the client and ride along with every library query
// (the official client's AlbumFocus / PerformerFocus copy them into each *QueryOrdering);
// the streaming-content prefs live on the Core (Library::SetPreferEditedVersions / SetMqaPreference).
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>
#include <optional>

namespace loom::intern {

using Fields = QList<std::pair<QString, QVariant>>;

struct BrowsePrefs {
    bool artistsByLastName = false;     // artists_sort_to=lastname
    bool composersByLastName = true;    // composers_sort_to (Roon's default: last name)
    bool compilationsByTitle = true;    // various_artists_sorts (Roon's default: use album title)
    bool releaseDate = false;           // album_dates_sort_to=releasedate
    bool includeHidden = false;         // showhidden
    // From RoonController::prefs(): artistSort first|last, composerSort last|first,
    // compilationSort title|various, albumDates original|release, showHidden.
    static BrowsePrefs fromMap(const QVariantMap &prefs);
};

// AlbumQueryOrdering / PerformerQueryOrdering / TrackQueryOrdering / WorkQueryOrdering members
// for the sort prefs, as AlbumFocus / PerformerFocus / TrackFocus / WorkFocus fill them.
// AlbumDatePreference: OriginalReleaseDate 0, ReleaseDate 1 (client enum; the catalog's 0 for
// ReleaseDate is wrong). Albums also get OrderVariousArtistsByAlbumTitle, plus the browser's
// VariousArtistsSortKey "Various Artists" only when compilations sort under it.
// None sets the Ordering member itself: each query keeps the Core's default order.
Fields albumOrderingFields(const BrowsePrefs &p);
Fields performerOrderingFields(const BrowsePrefs &p);
Fields trackOrderingFields(const BrowsePrefs &p);
Fields workOrderingFields(const BrowsePrefs &p);
// My Composers (a performer query with RequireIsComposer): the Core's VirtualPerformerLiteQuery
// never sets SortEnv.SortAsComposer, so only OrderByLastFirstName sorts the list. It carries
// the composer choice here (verified read-only: OrderComposersByLastFirstName alone moved 0 of 879).
Fields composerListOrderingFields(const BrowsePrefs &p);

// A Library call ready to send: method, short parameter types, encoded arguments.
struct LibraryCall {
    QString method;
    QStringList types;
    QByteArray args;
};

// Roon's MQA choices, the strings Core's StringToMqaPreference knows (case-insensitive;
// anything else means Default).
const QStringList &mqaPreferences();
// Normalise what Library.MqaPreference holds ("avoid", "", null) to one of mqaPreferences().
QString normalizeMqaPreference(const QString &core);

// "preferEdited" (bool) -> SetPreferEditedVersions(bool, ResultCallback);
// "mqa" (Prefer|Default|Avoid|ReallyAvoid) -> SetMqaPreference(string, ResultCallback).
// nullopt for an unknown key or value: the Core stores the raw MQA string, so nothing else goes out.
std::optional<LibraryCall> corePrefCall(const QString &key, const QVariant &value);

// Listen Later played thresholds (LibraryApi.cs):
//   duration: 0 (Never), 900 (15m), 1800 (30m), 3600 (1h), 7200 (2h)
//   percent:  0.0 (Never), 0.25, 0.50, 0.75, 1.0
std::optional<LibraryCall> listenLaterDurationCall(const QByteArray &profileId, int seconds);
std::optional<LibraryCall> listenLaterPercentCall(const QByteArray &profileId, double percent);

} // namespace loom::intern
