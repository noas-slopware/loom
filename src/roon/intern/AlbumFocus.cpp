#include "AlbumFocus.h"

#include "Args.h"
#include "ObjectGraph.h"
#include "Wire.h"

#include <QDate>
#include <QHash>
#include <QSet>
#include <climits>
#include <algorithm>

namespace loom::intern {

namespace {

// IList<T> as an AlbumQueryCriteria member (propType 23): integer(bodyLen) + flexInt(n) + items.
QByteArray listMember(const std::function<void(BinaryWriter &)> &items, int n)
{
    BinaryWriter inner;
    inner.flexInt(n);
    items(inner);
    BinaryWriter out;
    out.integer(inner.size()).raw(inner.data());
    return out.data();
}
QByteArray strList(const QStringList &xs)
{
    // An empty id is the histogram's null value ("[no label]").
    return listMember([&](BinaryWriter &w) { for (const QString &x : xs) { if (x.isEmpty()) w.nullString(); else w.string(x); } }, int(xs.size()));
}
QByteArray intList(const QList<int> &xs)
{
    return listMember([&](BinaryWriter &w) { for (int x : xs) w.integer(x); }, int(xs.size()));
}
QByteArray refList(const QList<quint64> &xs)
{
    return listMember([&](BinaryWriter &w) { for (quint64 x : xs) w.flexLong(x); }, int(xs.size()));
}
// Sooloos.NullDate as a struct member: integer(len) + flexInt(year << 16 | month << 8 | day)
// (deep-roon dateValue; AlbumFocus.ToQueryCriteria uses NullDate(min, 0, 0) and (max, 12, 31)).
QByteArray nullDate(int y, int m, int d)
{
    BinaryWriter inner;
    inner.flexInt((qint64(y) << 16) | (m << 8) | d);
    BinaryWriter out;
    out.integer(inner.size()).raw(inner.data());
    return out.data();
}

// Inspector rows: id -> the bool member after Require/Exclude (AlbumFocus.ToQueryCriteria).
const QList<std::pair<const char *, const char *>> kInspectorFlags = {
    {"exportable", "IsExportSupported"}, {"banned", "IsBanned"}, {"identified", "IsIdentified"},
    {"corrupt", "HasCorruptTracks"}, {"multiformat", "MultipleFileFormats"}, {"contiguous", "ContiguousTracks"},
    {"hasgenres", "HasGenres"}, {"hascover", "HasMainImage"}, {"hasdate", "HasDate"},
    {"backcover", "HasBackCover"}, {"linernotes", "HasLinerNotes"}, {"pdf", "HasPdf"}, {"images", "HasAdditionalImages"},
};
const QHash<QString, int> kImageSizes = {{QStringLiteral("small"), 0}, {QStringLiteral("medium"), 1}, {QStringLiteral("large"), 2}};
const QHash<QString, const char *> kOtherFlags = {
    {QStringLiteral("mqa"), "IsMQA"}, {QStringLiteral("live"), "IsLive"},
    {QStringLiteral("compilation"), "IsCompilation"}, {QStringLiteral("bootleg"), "IsBootleg"},
};
// Columns with Roon's MODE popup, and their *Mode member.
const QHash<QString, const char *> kModes = {
    {QStringLiteral("genres"), "GenresMode"}, {QStringLiteral("performers"), "PerformersMode"},
    {QStringLiteral("composers"), "ComposersMode"}, {QStringLiteral("production"), "ProductionMode"},
    {QStringLiteral("labels"), "LabelsMode"},
};

QString pm(bool exclude, const char *member)
{
    return (exclude ? QStringLiteral("Exclude") : QStringLiteral("Require")) + QLatin1String(member);
}

} // namespace

namespace {
// Albums and tracks share most member names (TrackQueryCriteria.RequireGenres, RequireComposers, MinDate...); the
// album-only columns (type, cover sizes, track / disc counts, compilation, bootleg, the album inspector) are left out for tracks:
// TrackQueryCriteria has no such members, and buildStruct would drop them silently.
QList<std::pair<QString, QVariant>> focusCriteriaImpl(bool track, const QVariantList &filters, const QVariantMap &modes)
{
    // Lists are collected per member, then written once each.
    QMap<QString, QStringList> strings;
    QMap<QString, QList<int>> ints;
    QMap<QString, QList<quint64>> refs;
    QList<std::pair<QString, QVariant>> out;
    for (const QVariant &v : filters) {
        const QVariantMap f = v.toMap();
        const QString col = f.value(QStringLiteral("column")).toString();
        const QString id = f.value(QStringLiteral("id")).toString();
        const bool ex = f.value(QStringLiteral("exclude")).toBool();
        if (col == QLatin1String("genres"))
            strings[pm(ex, "Genres")] << id;
        else if (col == QLatin1String("labels"))
            strings[pm(ex, "Labels")] << id;
        else if (col == QLatin1String("channels"))
            strings[pm(ex, "ChannelLayout")] << id;
        else if (col == QLatin1String("performers"))
            refs[pm(ex, "Performers")] << id.toULongLong();
        else if (col == QLatin1String("composers"))
            refs[pm(ex, "Composers")] << id.toULongLong();
        else if (col == QLatin1String("production"))
            refs[pm(ex, "Production")] << id.toULongLong();
        else if (col == QLatin1String("storage"))
            refs[pm(ex, "Locations")] << id.toULongLong();
        else if (col == QLatin1String("types")) {
            if (!track)
                ints[pm(ex, "Types")] << id.toInt();
        }
        else if (col == QLatin1String("format"))
            ints[pm(ex, "FileFormats")] << id.toInt();
        else if (col == QLatin1String("samplerate"))
            ints[pm(ex, "SampleRates")] << id.toInt();
        else if (col == QLatin1String("bitdepth"))
            ints[pm(ex, "BitsPerSample")] << id.toInt();
        else if (col == QLatin1String("decade")) {
            const int y = id.toInt();
            out.append({QStringLiteral("MinDate"), nullDate(y, 0, 0)});
            out.append({QStringLiteral("MaxDate"), nullDate(y + 9, 12, 31)});
            if (ex)
                out.append({QStringLiteral("InvertDateRange"), true});
        } else if (col == QLatin1String("mostplayed"))
            out.append({pm(ex, "InTheMostPlayedN"), id.toInt()});
        else if (col == QLatin1String("played"))
            out.append({pm(ex, "PlayedInLastNDays"), id.toInt()});
        else if (col == QLatin1String("added")) {
            const int sep = id.indexOf(QLatin1String(".."));
            if (sep >= 0) {
                const QDate lo = QDate::fromString(id.left(sep), Qt::ISODate);
                const QDate hi = QDate::fromString(id.mid(sep + 2), Qt::ISODate);
                if (lo.isValid())
                    out.append({QStringLiteral("MinImportDate"), nullDate(lo.year(), lo.month(), lo.day())});
                if (hi.isValid())
                    out.append({QStringLiteral("MaxImportDate"), nullDate(hi.year(), hi.month(), hi.day())});
                if (ex && (lo.isValid() || hi.isValid()))
                    out.append({QStringLiteral("InvertImportDateRange"), true});
            } else {
                out.append({pm(ex, "ImportedInLastNDays"), id.toInt()});
            }
        } else if (track && (col == QLatin1String("trackcount") || col == QLatin1String("disccount"))) {
            continue;   // album-only
        } else if (col == QLatin1String("trackcount")) {
            const int lo = f.value(QStringLiteral("min")).toInt();
            const int hi = f.value(QStringLiteral("max")).toInt();
            if (lo > 0)
                out.append({QStringLiteral("MinTrackCount"), lo});
            if (hi > 0)
                out.append({QStringLiteral("MaxTrackCount"), hi});
        } else if (col == QLatin1String("disccount")) {
            const int lo = f.value(QStringLiteral("min")).toInt();
            const int hi = f.value(QStringLiteral("max")).toInt();
            if (lo > 0)
                out.append({QStringLiteral("MinMediaCount"), lo});
            if (hi > 0)
                out.append({QStringLiteral("MaxMediaCount"), hi});
        } else if (col == QLatin1String("rating")) {
            if (id == QLatin1String("picks")) {
                out.append({pm(ex, "IsPick"), true});
            } else {
                // RatingFocusUnit.Populate: the value and everything above it, up to 10 (half stars).
                QList<int> r;
                for (int x = id.toInt(); x <= 10; ++x)
                    r << x;
                ints[pm(ex, "Ratings")] << r;
            }
        } else if (col == QLatin1String("other")) {
            if (const char *m = kOtherFlags.value(id))
                if (!track || id == QLatin1String("mqa") || id == QLatin1String("live"))
                    out.append({pm(ex, m), true});
        } else if (track && (col == QLatin1String("inspector") || col == QLatin1String("inspector2"))) {
            // TrackFocus.ToQueryCriteria: Exportable, Banned, Identified, Corrupt, Has lyrics.
            if (id == QLatin1String("hidden")) {
                out.append({QStringLiteral("IncludeHidden"), true});
                out.append({QStringLiteral("RequireHidden"), true});
            } else if (id == QLatin1String("exportable"))
                out.append({pm(ex, "IsExportSupported"), true});
            else if (id == QLatin1String("banned"))
                out.append({pm(ex, "IsBanned"), true});
            else if (id == QLatin1String("identified"))
                out.append({pm(ex, "IsIdentified"), true});
            else if (id == QLatin1String("corrupt"))
                out.append({pm(ex, "IsCorrupt"), true});
            else if (id == QLatin1String("lyrics"))
                out.append({pm(ex, "HasLyrics"), true});
        } else if (col == QLatin1String("inspector") || col == QLatin1String("inspector2")) {
            if (id == QLatin1String("duplicates"))
                out.append({QStringLiteral("RequireDuplicates"), true});
            else if (id == QLatin1String("hidden")) {
                out.append({QStringLiteral("IncludeHidden"), true});
                out.append({QStringLiteral("RequireHidden"), true});
            } else if (kImageSizes.contains(id))
                ints[pm(ex, "MainImageSizes")] << kImageSizes.value(id);
            else
                for (const auto &[key, member] : kInspectorFlags)
                    if (id == QLatin1String(key))
                        out.append({pm(ex, member), true});
        }
    }
    for (auto it = strings.cbegin(); it != strings.cend(); ++it)
        out.append({it.key(), strList(it.value())});
    for (auto it = ints.cbegin(); it != ints.cend(); ++it)
        out.append({it.key(), intList(it.value())});
    for (auto it = refs.cbegin(); it != refs.cend(); ++it)
        out.append({it.key(), refList(it.value())});
    for (auto it = kModes.cbegin(); it != kModes.cend(); ++it) {
        const QString fallback = it.key() == QLatin1String("labels") ? QStringLiteral("any") : QStringLiteral("all");
        out.append({QLatin1String(it.value()), modes.value(it.key(), fallback).toString() == QLatin1String("any") ? 1 : 0});
    }
    return out;
}
} // namespace

QList<std::pair<QString, QVariant>> focusCriteria(const QVariantList &filters, const QVariantMap &modes)
{
    return focusCriteriaImpl(false, filters, modes);
}

QList<std::pair<QString, QVariant>> trackFocusCriteria(const QVariantList &filters, const QVariantMap &modes)
{
    return focusCriteriaImpl(true, filters, modes);
}

QStringList smartPlaylistParamTypes()
{
    return {QStringLiteral("PlaylistParameters"), QStringLiteral("ResultCallback<Playlist>")};
}

QByteArray smartPlaylistArgs(Remoting &rem, quint64 profileOid, const QString &name,
                             const QList<std::pair<QString, QVariant>> &albumCriteria)
{
    const QByteArray criteria = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.AlbumQueryCriteria"), albumCriteria);
    return buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.PlaylistParameters"),
                       {{QStringLiteral("Profile"), QVariant::fromValue(profileOid)}, {QStringLiteral("Name"), name},
                        {QStringLiteral("AlbumCriteria"), criteria}});
}

QByteArray trackSmartPlaylistArgs(Remoting &rem, quint64 profileOid, const QString &name,
                                  const QList<std::pair<QString, QVariant>> &trackCriteria)
{
    const QByteArray criteria = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.TrackQueryCriteria"), trackCriteria);
    return buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.PlaylistParameters"),
                       {{QStringLiteral("Profile"), QVariant::fromValue(profileOid)}, {QStringLiteral("Name"), name},
                        {QStringLiteral("TrackCriteria"), criteria}});
}

QList<quint64> focusFilterOids(const QVariantList &filters)
{
    static const QSet<QString> refColumns = {QStringLiteral("performers"), QStringLiteral("composers"),
                                             QStringLiteral("production"), QStringLiteral("storage")};
    QList<quint64> out;
    for (const QVariant &v : filters) {
        const QVariantMap f = v.toMap();
        if (refColumns.contains(f.value(QStringLiteral("column")).toString()))
            out << f.value(QStringLiteral("id")).toULongLong();
    }
    return out;
}

namespace {

struct Hist { QVariant value; int count; bool priority; };

// A DataList<HistogramItem<T>> field of the AlbumQueryInfo.
QList<Hist> hist(const ObjectGraph &g, const RoonObject &info, const char *field, bool *complete)
{
    QList<Hist> out;
    const RoonObject *l = g.object(info.ref(QLatin1String(field)));
    if (!l) {
        *complete = false;
        return out;
    }
    for (const QVariant &v : l->items) {
        const QVariantMap hi = v.toMap();
        out.append({hi.value(QStringLiteral("Value")), hi.value(QStringLiteral("Count")).toInt(),
                    hi.value(QStringLiteral("IsPriority")).toBool()});
    }
    return out;
}

QString fileFormatName(int f)
{
    static const QHash<int, QString> names = {
        {0, QStringLiteral("Unknown")}, {1, QStringLiteral("FLAC")}, {2, QStringLiteral("AAC")}, {3, QStringLiteral("ALAC")},
        {4, QStringLiteral("MP3")}, {5, QStringLiteral("WAV")}, {6, QStringLiteral("OGG")}, {7, QStringLiteral("AIFF")},
        {8, QStringLiteral("WMA")}, {12, QStringLiteral("TIDAL")}, {13, QStringLiteral("DSF")}, {14, QStringLiteral("DFF")},
        {15, QStringLiteral("Qobuz")}, {17, QStringLiteral("KKBox")}};
    return names.value(f, QStringLiteral("Unknown"));
}
// Roon's FORMAT column order: lossless, then lossy, then the services.
int fileFormatRank(int f)
{
    static const QList<int> order = {3, 1, 5, 7, 13, 14, 2, 4, 6, 8, 12, 15, 17, 0};
    const qsizetype i = order.indexOf(f);
    return i < 0 ? 99 : int(i);
}
// AlbumType as the client's Roon.Broker.Api has it (the catalog's older numbering is off by one
// past Single): Main 0, Single 1, Compilation 2, Other 3, Unknown 4, ExtendedPlay 5, Soundtrack 6, Show 7.
QString albumTypeName(int t)
{
    switch (t) {
    case 0: return QStringLiteral("Main release");
    case 1: return QStringLiteral("Single");
    case 2: return QStringLiteral("Compilation");
    case 3: return QStringLiteral("Other");
    case 5: return QStringLiteral("EP");
    case 6: return QStringLiteral("Soundtrack");
    case 7: return QStringLiteral("Show");
    default: return QStringLiteral("Unknown");
    }
}
QString sampleRateName(int hz)
{
    return QString::number(hz / 1000.0, 'g', 6) + QStringLiteral("kHz");
}

QVariantMap value(const QString &id, const QString &text, int count)
{
    return {{QStringLiteral("id"), id}, {QStringLiteral("text"), text}, {QStringLiteral("count"), count}};
}

// A label row. "[no label]" is shown with its count but can't be picked: the Core matches
// RequireLabels against the albums' label objects (LibraryAlbumMatcher), and those albums have
// none, so it would always come back empty (probed: [""] -> 0 albums, [null] -> ignored).
QVariantMap labelValue(const QString &s, int count)
{
    if (!s.isEmpty())
        return value(s, s, count);
    QVariantMap v = value(s, QStringLiteral("[no label]"), count);
    v.insert(QStringLiteral("disabled"), true);
    return v;
}

// Name of a histogram's object value (GenreLite, PerformerLite, Location), empty while it's missing.
QString objectName(const ObjectGraph &g, const QVariant &v, const std::function<QString(const RoonObject &)> &name,
                   const QString &column, bool *complete)
{
    const RoonObject *o = v.metaType() == QMetaType::fromType<ObjRef>() ? g.object(v.value<ObjRef>().oid) : nullptr;
    if (!o || (o->str(QStringLiteral("Name")).isEmpty() && o->str(QStringLiteral("DisplayName")).isEmpty())) {
        *complete = false;
        return {};
    }
    if (column == QLatin1String("storage")) {
        const QString shown = o->str(QStringLiteral("DisplayName")).trimmed();
        return shown.isEmpty() ? o->str(QStringLiteral("Name")) : shown;
    }
    if (column == QLatin1String("genres"))
        return o->str(QStringLiteral("Name"));
    return name(*o);
}

} // namespace

namespace {
QVariantList focusColumnsImpl(bool track, const ObjectGraph &g, const RoonObject &info, const QVariantList &filters,
                              const std::function<QString(const RoonObject &)> &name, bool *complete)
{
    QHash<QString, QVariantMap> applied;   // "column/id" -> filter
    for (const QVariant &v : filters) {
        const QVariantMap f = v.toMap();
        applied.insert(f.value(QStringLiteral("column")).toString() + QLatin1Char('/') + f.value(QStringLiteral("id")).toString(), f);
    }
    QVariantList cols;
    // limit: rows shown before View more; more: "remote" (the Core lists them all) or "local".
    auto add = [&](const QString &id, const QString &title, QVariantList values, int limit, bool multi, bool remote) {
        for (QVariant &v : values) {
            QVariantMap m = v.toMap();
            const QString key = id + QLatin1Char('/') + m.value(QStringLiteral("id")).toString();
            m.insert(QStringLiteral("selected"), applied.contains(key));
            m.insert(QStringLiteral("exclude"), applied.value(key).value(QStringLiteral("exclude")).toBool());
            v = m;
        }
        QVariantList shown = values.mid(0, limit);
        // An applied value stays in sight even when it's past the first rows.
        for (const QVariant &v : values.mid(limit))
            if (v.toMap().value(QStringLiteral("selected")).toBool())
                shown.append(v);
        cols.append(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("title"), title}, {QStringLiteral("multi"), multi},
                                {QStringLiteral("values"), shown}, {QStringLiteral("all"), values},
                                {QStringLiteral("more"), remote ? QStringLiteral("remote") : values.size() > limit ? QStringLiteral("local") : QString()}});
    };
    auto byCount = [](QList<std::pair<QVariantMap, bool>> &rows) {
        std::stable_sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
            const int ca = a.first.value(QStringLiteral("count")).toInt(), cb = b.first.value(QStringLiteral("count")).toInt();
            if (ca != cb) return ca > cb;
            if (a.second != b.second) return a.second;
            return a.first.value(QStringLiteral("text")).toString().localeAwareCompare(b.first.value(QStringLiteral("text")).toString()) < 0;
        });
        QVariantList out;
        for (const auto &r : rows)
            out.append(r.first);
        return out;
    };
    // Object- or string-valued histograms by count (genres, people, labels, storage).
    auto named = [&](const QString &column, const char *field) {
        QList<std::pair<QVariantMap, bool>> rows;
        for (const Hist &h : hist(g, info, field, complete)) {
            if (h.count < 1)
                continue;
            if (h.value.metaType() == QMetaType::fromType<ObjRef>()) {
                const QString text = objectName(g, h.value, name, column, complete);
                if (text.isEmpty())
                    continue;
                // Genres filter by name (RequireGenres); people and locations by the object.
                const QString id = column == QLatin1String("genres") ? text : QString::number(h.value.value<ObjRef>().oid);
                rows.append({value(id, text, h.count), h.priority});
            } else {
                const QString s = h.value.toString();
                rows.append({labelValue(s, h.count), h.priority});
            }
        }
        return byCount(rows);
    };

    add(QStringLiteral("genres"), QStringLiteral("Genres"), named(QStringLiteral("genres"), "ToplevelGenres"), 6, true, true);

    // RELEASE DATE: decades of Years, oldest first, without counts (like Roon).
    {
        // AlbumFocusStats: the years between the oldest and newest (1901 .. next year), at least 30 of them.
        int lo = INT_MAX, hi = INT_MIN;
        const int next = QDate::currentDate().year() + 1;
        for (const Hist &h : hist(g, info, "Years", complete))
            if (h.count > 0) {
                lo = qMax(1901, qMin(lo, h.value.toInt()));
                hi = qMin(next, qMax(hi, h.value.toInt()));
            }
        QVariantList rows;
        if (lo != INT_MAX && hi - lo > 1) {
            if (hi - lo < 30)
                lo = hi - 30;
            for (int d = lo / 10 * 10; d <= hi; d += 10)
                rows.append(value(QString::number(d), QStringLiteral("%1s").arg(d), -1));
        }
        add(QStringLiteral("decade"), QStringLiteral("Release date"), rows, 6, false, false);
    }
    add(QStringLiteral("performers"), QStringLiteral("Performers"), named(QStringLiteral("performers"), "Performers"), 6, true, true);
    add(QStringLiteral("composers"), QStringLiteral("Composers"), named(QStringLiteral("composers"), "Composers"), 6, true, true);
    add(QStringLiteral("production"), QStringLiteral("Production"), named(QStringLiteral("production"), "Production"), 6, true, true);
    {
        QVariantList rows;
        for (int n : {25, 50, 100, 250, 500, 1000})
            rows.append(value(QString::number(n), QStringLiteral("Top %1 played").arg(n), -1));
        add(QStringLiteral("mostplayed"), QStringLiteral("Most played"), rows, 6, false, false);
    }
    // Days from Roon's focus_added_last_* options.
    const QList<std::pair<int, const char *>> spans = {{1, "Day"}, {7, "Week"}, {31, "Month"}, {93, "3 Months"},
                                                       {182, "6 Months"}, {365, "Year"}};
    {
        QVariantList rows;
        for (const auto &[d, t] : spans)
            rows.append(value(QString::number(d), QLatin1String(t), -1));
        QVariantList played = rows;
        played.append(value(QStringLiteral("7300"), QStringLiteral("All time"), -1));
        add(QStringLiteral("played"), QStringLiteral("Played in the last"), played, 7, false, false);
        add(QStringLiteral("added"), QStringLiteral("Added in the last"), rows, 6, false, false);
        // Custom import date range bounds (from ImportDate histogram) for "Added in the last" View more.
        QDate minImp, maxImp;
        for (const Hist &h : hist(g, info, "ImportDate", complete)) {
            if (h.count <= 0)
                continue;
            const QByteArray raw = h.value.toByteArray();
            if (raw.isEmpty())
                continue;
            BinaryReader r(raw);
            const quint32 v = r.flexInt();
            if (!r.ok() || v == 0)
                continue;
            const QDate d(int(v >> 16), qMax(1, int((v >> 8) & 0xff)), qMax(1, int(v & 0xff)));
            if (!d.isValid())
                continue;
            if (!minImp.isValid() || d < minImp) minImp = d;
            if (!maxImp.isValid() || d > maxImp) maxImp = d;
        }
        QVariantMap addedCol = cols.last().toMap();
        addedCol.insert(QStringLiteral("more"), QStringLiteral("daterange"));
        addedCol.insert(QStringLiteral("minDate"), (minImp.isValid() ? minImp : QDate::currentDate().addYears(-1)).toString(Qt::ISODate));
        addedCol.insert(QStringLiteral("maxDate"), (maxImp.isValid() ? maxImp : QDate::currentDate()).toString(Qt::ISODate));
        cols.last() = addedCol;
    }
    // RATING: AlbumFocusStats buckets (rating r counts for every bucket up to (r < 4 ? 1 : r / 2) - 1).
    {
        int buckets[5] = {0, 0, 0, 0, 0};
        for (const Hist &h : hist(g, info, "Ratings", complete)) {
            const int r = h.value.toInt();
            if (r == 0)
                continue;
            for (int b = qMin(4, (r < 4 ? 1 : r / 2) - 1); b >= 0; --b)
                buckets[b] += h.count;
        }
        const QList<std::pair<int, const char *>> stars = {{1, "1+ stars"}, {4, "2+ stars"}, {6, "3+ stars"}, {8, "4+ stars"}, {10, "5 stars"}};
        QVariantList rows;
        for (int i = 0; i < stars.size(); ++i)
            rows.append(value(QString::number(stars[i].first), QLatin1String(stars[i].second), buckets[i]));
        rows.append(value(QStringLiteral("picks"), QStringLiteral("Picks"), info.field(QStringLiteral("IsPickCount")).toInt()));
        add(QStringLiteral("rating"), QStringLiteral("Rating"), rows, 6, false, false);
    }
    // ALBUM TYPE: a missing Value is the enum's default, Main.
    if (!track) {
        // AlbumFocusStats: by count, with Unknown always last.
        QList<std::pair<QVariantMap, bool>> rows;
        QVariantMap unknown;
        for (const Hist &h : hist(g, info, "Types", complete)) {
            if (h.count <= 0)
                continue;
            const QVariantMap v = value(QString::number(h.value.toInt()), albumTypeName(h.value.toInt()), h.count);
            if (h.value.toInt() == 4)
                unknown = v;
            else
                rows.append({v, h.priority});
        }
        QVariantList types = byCount(rows);
        if (!unknown.isEmpty())
            types.append(unknown);
        add(QStringLiteral("types"), QStringLiteral("Album type"), types, 6, false, false);
    }
    {
        QVariantList rows;
        for (const auto &[id, text, field] : QList<std::tuple<const char *, const char *, const char *>>{
                 {"mqa", "MQA", "IsMQACount"}, {"live", "Live", "IsLiveCount"},
                 {"compilation", "Compilation", "IsCompilationCount"}, {"bootleg", "Bootleg", "IsBootlegCount"}}) {
            if (track && (QLatin1String(id) == QLatin1String("compilation") || QLatin1String(id) == QLatin1String("bootleg")))
                continue;   // TrackQueryInfo has no such counts
            const int n = info.field(QLatin1String(field)).toInt();
            if (n > 0 || applied.contains(QStringLiteral("other/") + QLatin1String(id)))
                rows.append(value(QLatin1String(id), QLatin1String(text), n));
        }
        add(QStringLiteral("other"), QStringLiteral("Other"), rows, 6, false, false);
    }
    add(QStringLiteral("labels"), QStringLiteral("Labels"), named(QStringLiteral("labels"), "Labels"), 6, true, true);
    add(QStringLiteral("storage"), QStringLiteral("Storage locations"), named(QStringLiteral("storage"), "Locations"), 6, false, false);
    if (track) {
        // TrackFocusStats' inspector: the flags TrackFocus.ToQueryCriteria turns into Require/Exclude members.
        QVariantList a;
        for (const auto &[id, text, field] : QList<std::tuple<const char *, const char *, const char *>>{
                 {"exportable", "Exportable", nullptr}, {"banned", "Banned (in library)", nullptr}, {"identified", "Identified", nullptr},
                 {"corrupt", "Corrupt", nullptr}, {"hidden", "Hidden", nullptr}, {"lyrics", "Has lyrics", "HasLyricsCount"}})
            a.append(value(QLatin1String(id), QLatin1String(text), field ? info.field(QLatin1String(field)).toInt() : -1));
        add(QStringLiteral("inspector"), QStringLiteral("Inspector"), a, 6, false, false);
    } else {
        QVariantList a, b;
        for (const auto &[id, text] : QList<std::pair<const char *, const char *>>{
                 {"exportable", "Exportable"}, {"banned", "Banned (in library)"}, {"identified", "Identified"},
                 {"corrupt", "Corrupt"}, {"duplicates", "Duplicates"}, {"hidden", "Hidden"},
                 {"multiformat", "Multiple audio formats"}, {"contiguous", "Contiguous tracks"},
                 {"hasgenres", "Has genres"}, {"hascover", "Has cover"}, {"hasdate", "Has date"}})
            a.append(value(QLatin1String(id), QLatin1String(text), -1));
        for (const auto &[id, text, field] : QList<std::tuple<const char *, const char *, const char *>>{
                 {"large", "Large Cover", nullptr}, {"medium", "Medium Cover", nullptr}, {"small", "Small Cover", nullptr},
                 {"backcover", "Has back cover", "HasBackCoverCount"}, {"linernotes", "Has liner notes", "HasLinerNotesCount"},
                 {"pdf", "Has PDF", "HasPdfCount"}, {"images", "Has additional images", "HasAdditionalImagesCount"}})
            b.append(value(QLatin1String(id), QLatin1String(text), field ? info.field(QLatin1String(field)).toInt() : -1));
        // Cover sizes: MainImageSizes (Small 0, Medium 1, Large 2).
        for (const Hist &h : hist(g, info, "MainImageSizes", complete)) {
            const int i = 2 - h.value.toInt();
            if (i >= 0 && i < 3) {
                QVariantMap m = b[i].toMap();
                m.insert(QStringLiteral("count"), h.count);
                b[i] = m;
            }
        }
        for (int i = 0; i < 3; ++i)
            if (b[i].toMap().value(QStringLiteral("count")).toInt() < 0) {
                QVariantMap m = b[i].toMap();
                m.insert(QStringLiteral("count"), 0);
                b[i] = m;
            }
        auto rangeOf = [&](const char *field, int defMin, int defMax) {
            int lo = INT_MAX, hi = INT_MIN;
            for (const Hist &h : hist(g, info, field, complete)) {
                if (h.count <= 0) continue;
                const int n = h.value.toInt();
                if (n <= 0) continue;
                lo = qMin(lo, n);
                hi = qMax(hi, n);
            }
            return std::pair{lo == INT_MAX ? defMin : lo, hi == INT_MIN ? defMax : qMax(hi, lo + 1)};
        };
        const auto [tcMin, tcMax] = rangeOf("TrackCount", 1, 50);
        const auto [dcMin, dcMax] = rangeOf("MediaCount", 1, 10);
        auto rangeRow = [](const QString &id, const QString &text, int lo, int hi) {
            QVariantMap m = value(id, text, -1);
            m.insert(QStringLiteral("kind"), QStringLiteral("range"));
            m.insert(QStringLiteral("rangeMin"), lo);
            m.insert(QStringLiteral("rangeMax"), hi);
            return m;
        };
        b.append(rangeRow(QStringLiteral("trackcount"), QStringLiteral("Track count…"), tcMin, tcMax));
        b.append(rangeRow(QStringLiteral("disccount"), QStringLiteral("Disc count…"), dcMin, dcMax));
        add(QStringLiteral("inspector"), QStringLiteral("Inspector"), a, 6, false, false);
        add(QStringLiteral("inspector2"), QStringLiteral("Inspector"), b, 6, false, false);
    }
    {
        QList<Hist> f = hist(g, info, "FileFormat", complete);
        std::stable_sort(f.begin(), f.end(), [](const Hist &x, const Hist &y) { return fileFormatRank(x.value.toInt()) < fileFormatRank(y.value.toInt()); });
        QVariantList rows;
        for (const Hist &h : f)
            if (h.count > 0)
                rows.append(value(QString::number(h.value.toInt()), fileFormatName(h.value.toInt()), h.count));
        add(QStringLiteral("format"), QStringLiteral("Format"), rows, 6, false, false);
    }
    auto ascending = [&](const char *field, const std::function<QVariantMap(const Hist &)> &row) {
        QList<Hist> l = hist(g, info, field, complete);
        std::stable_sort(l.begin(), l.end(), [](const Hist &x, const Hist &y) { return x.value.toInt() < y.value.toInt(); });
        QVariantList rows;
        for (const Hist &h : l)
            if (h.count > 0)
                rows.append(row(h));
        return rows;
    };
    add(QStringLiteral("samplerate"), QStringLiteral("Sample rate"),
        ascending("SampleRate", [](const Hist &h) { return value(QString::number(h.value.toInt()), sampleRateName(h.value.toInt()), h.count); }),
        6, false, false);
    add(QStringLiteral("bitdepth"), QStringLiteral("Bit depth"),
        ascending("BitsPerSample", [](const Hist &h) { return value(QString::number(h.value.toInt()), QStringLiteral("%1bit").arg(h.value.toInt()), h.count); }),
        6, false, false);
    {
        QList<Hist> l = hist(g, info, "ChannelLayout", complete);
        // Roon lists "Other" first, then the layouts in order (survey [N4]).
        std::stable_sort(l.begin(), l.end(), [](const Hist &x, const Hist &y) {
            const QString a = x.value.toString(), b = y.value.toString();
            const bool ao = a.isEmpty() || a == QLatin1String("Other"), bo = b.isEmpty() || b == QLatin1String("Other");
            if (ao != bo) return ao;
            return a < b;
        });
        QVariantList rows;
        for (const Hist &h : l)
            if (h.count > 0)
                rows.append(value(h.value.toString(), h.value.toString().isEmpty() ? QStringLiteral("Other") : h.value.toString(), h.count));
        add(QStringLiteral("channels"), QStringLiteral("Channel layout"), rows, 6, false, false);
    }
    return cols;
}
} // namespace

QVariantList focusColumns(const ObjectGraph &g, const RoonObject &info, const QVariantList &filters,
                          const std::function<QString(const RoonObject &)> &name, bool *complete)
{
    return focusColumnsImpl(false, g, info, filters, name, complete);
}

QVariantList trackFocusColumns(const ObjectGraph &g, const RoonObject &info, const QVariantList &filters,
                               const std::function<QString(const RoonObject &)> &name, bool *complete)
{
    return focusColumnsImpl(true, g, info, filters, name, complete);
}

FocusMore focusMoreMethod(const QString &column)
{
    if (column == QLatin1String("genres")) return {QStringLiteral("GetGenres"), QStringLiteral("GenreLite")};
    if (column == QLatin1String("performers")) return {QStringLiteral("GetPerformers"), QStringLiteral("PerformerLite")};
    if (column == QLatin1String("composers")) return {QStringLiteral("GetComposers"), QStringLiteral("PerformerLite")};
    if (column == QLatin1String("production")) return {QStringLiteral("GetProduction"), QStringLiteral("PerformerLite")};
    if (column == QLatin1String("labels")) return {QStringLiteral("GetLabels"), QStringLiteral("string")};
    return {};
}

QVariantList focusMoreRows(const ObjectGraph &g, const QString &column, const QVariantList &items,
                           const std::function<QString(const RoonObject &)> &name, bool *complete)
{
    QList<std::pair<QVariantMap, bool>> rows;
    for (const QVariant &v : items) {
        const QVariantMap hi = v.toMap();
        const QVariant val = hi.value(QStringLiteral("Value"));
        const int n = hi.value(QStringLiteral("Count")).toInt();
        if (n < 1)
            continue;
        if (val.metaType() == QMetaType::fromType<ObjRef>()) {
            const QString text = objectName(g, val, name, column, complete);
            if (text.isEmpty())
                continue;
            const QString id = column == QLatin1String("genres") ? text : QString::number(val.value<ObjRef>().oid);
            rows.append({value(id, text, n), hi.value(QStringLiteral("IsPriority")).toBool()});
        } else {
            rows.append({labelValue(val.toString(), n), hi.value(QStringLiteral("IsPriority")).toBool()});
        }
    }
    std::stable_sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
        const int ca = a.first.value(QStringLiteral("count")).toInt(), cb = b.first.value(QStringLiteral("count")).toInt();
        if (ca != cb) return ca > cb;
        if (a.second != b.second) return a.second;
        return a.first.value(QStringLiteral("text")).toString().localeAwareCompare(b.first.value(QStringLiteral("text")).toString()) < 0;
    });
    QVariantList out;
    for (const auto &r : rows)
        out.append(r.first);
    return out;
}

} // namespace loom::intern
