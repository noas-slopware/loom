#include "BrowserFocus.h"

#include "Args.h"
#include "ObjectGraph.h"
#include "Wire.h"

#include <QHash>
#include <QMap>
#include <QSet>
#include <algorithm>
#include <climits>

namespace loom::intern {

namespace {

// IList<T> as a criteria member (propType 23): integer(bodyLen) + flexInt(n) + items.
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
    return listMember([&](BinaryWriter &w) { for (const QString &x : xs) w.string(x); }, int(xs.size()));
}
QByteArray intList(const QList<int> &xs)
{
    return listMember([&](BinaryWriter &w) { for (int x : xs) w.integer(x); }, int(xs.size()));
}
QByteArray refList(const QList<quint64> &xs)
{
    return listMember([&](BinaryWriter &w) { for (quint64 x : xs) w.flexLong(x); }, int(xs.size()));
}
// Sooloos.NullDate member: integer(len) + flexInt(year << 16 | month << 8 | day) (AlbumFocus.cpp's nullDate).
QByteArray nullDate(int y, int m, int d)
{
    BinaryWriter inner;
    inner.flexInt((qint64(y) << 16) | (m << 8) | d);
    BinaryWriter out;
    out.integer(inner.size()).raw(inner.data());
    return out.data();
}
QString pm(bool exclude, const char *member)
{
    return (exclude ? QStringLiteral("Exclude") : QStringLiteral("Require")) + QLatin1String(member);
}

// One column of the panel: how a value of it is read from the QueryInfo and what it becomes in the criteria.
enum class Vt { Genre, String, Object, Int };
struct ColSpec {
    const char *id;
    const char *title;
    const char *infoField;     // DataList<HistogramItem<T>> on the QueryInfo
    Vt valueType;
    const char *member;        // <Require|Exclude><member> on the criteria
    const char *modeMember;    // <...>Mode, or nullptr
    const char *modeId;        // key of the modes map
    const char *moreMethod;    // QueryInfo::<method>(string) -> IList<HistogramItem<T>>, or nullptr
    const char *moreType;
};

struct Hist { QVariant value; int count; bool priority; };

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
        out.append({hi.value(QStringLiteral("Value")), hi.value(QStringLiteral("Count")).toInt(), hi.value(QStringLiteral("IsPriority")).toBool()});
    }
    return out;
}

QVariantMap value(const QString &id, const QString &text, int count)
{
    return {{QStringLiteral("id"), id}, {QStringLiteral("text"), text}, {QStringLiteral("count"), count}};
}

QString objectText(const ObjectGraph &g, const QVariant &v, const std::function<QString(const RoonObject &)> &name, const QString &column,
                   bool *complete)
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
    if (column == QLatin1String("genres") || column == QLatin1String("tags"))
        return o->str(QStringLiteral("Name"));
    return name(*o);
}

QString typeName(int t)
{
    return t == 1 ? QStringLiteral("Individual") : t == 2 ? QStringLiteral("Group") : QStringLiteral("Unknown");
}

// ---- Artists / Composers ---------------------------------------------------------------------------------------
QList<ColSpec> performerSpecs(bool composer)
{
    return {
        {"genres", "Genres", "ToplevelGenres", Vt::Genre, "Genres", "GenresMode", "genres", "GetGenres", "GenreLite"},
        {"types", "Type", "Types", Vt::Int, "Types", nullptr, nullptr, nullptr, nullptr},
        {"countries", "Country", "Countries", Vt::String, "Countries", "CountriesMode", "countries", "GetCountries", "string"},
        {"periods", "Period", "Periods", Vt::String, "Periods", "PeriodsMode", "periods", nullptr, nullptr},
        {"birthplaces", "Birth place", "BirthPlaces", Vt::String, "BirthPlaces", "BirthPlacesMode", "birthplaces", "GetBirthPlaces", "string"},
        {"deathplaces", "Death place", "DeathPlaces", Vt::String, "DeathPlaces", "DeathPlacesMode", "deathplaces", "GetDeathPlaces", "string"},
        {"tags", "Tags", composer ? "ComposerTags" : "PerformerTags", Vt::Object, composer ? "ComposerTags" : "PerformerTags", nullptr, nullptr,
         composer ? "GetComposerTags" : "GetPerformerTags", "TagLite"},
        {"storage", "Storage locations", "Locations", Vt::Object, "Locations", nullptr, nullptr, nullptr, nullptr},
    };
}
QList<ColSpec> workSpecs()
{
    return {
        {"composers", "Composers", "Composers", Vt::Object, "Composers", "ComposersMode", "composers", "GetComposers", "PerformerLite"},
        {"periods", "Period", "Periods", Vt::String, "Periods", "PeriodsMode", "periods", nullptr, nullptr},
        {"forms", "Form", "Forms", Vt::String, "Forms", "FormsMode", "forms", "GetForms", "string"},
        {"instrumentations", "Instrumentation", "Instrumentations", Vt::String, "Instrumentations", "InstrumentationsMode", "instrumentations",
         "GetInstrumentations", "string"},
        {"tags", "Tags", "Tags", Vt::Object, "Tags", nullptr, nullptr, "GetTags", "TagLite"},
        {"storage", "Storage locations", "Locations", Vt::Object, "Locations", nullptr, nullptr, nullptr, nullptr},
    };
}

QList<std::pair<QString, QVariant>> specCriteria(const QList<ColSpec> &specs, const QVariantList &filters, const QVariantMap &modes,
                                                 QList<std::pair<QString, QVariant>> out)
{
    QMap<QString, QStringList> strings;
    QMap<QString, QList<int>> ints;
    QMap<QString, QList<quint64>> refs;
    QHash<QString, const ColSpec *> byId;
    for (const ColSpec &s : specs)
        byId.insert(QLatin1String(s.id), &s);
    for (const QVariant &v : filters) {
        const QVariantMap f = v.toMap();
        const ColSpec *s = byId.value(f.value(QStringLiteral("column")).toString());
        if (!s)
            continue;
        const QString id = f.value(QStringLiteral("id")).toString();
        const bool ex = f.value(QStringLiteral("exclude")).toBool();
        switch (s->valueType) {
        case Vt::Genre:
        case Vt::String:
            strings[pm(ex, s->member)] << id;
            break;
        case Vt::Int:
            ints[pm(ex, s->member)] << id.toInt();
            break;
        case Vt::Object:
            refs[pm(ex, s->member)] << id.toULongLong();
            break;
        }
    }
    for (auto it = strings.cbegin(); it != strings.cend(); ++it)
        out.append({it.key(), strList(it.value())});
    for (auto it = ints.cbegin(); it != ints.cend(); ++it)
        out.append({it.key(), intList(it.value())});
    for (auto it = refs.cbegin(); it != refs.cend(); ++it)
        out.append({it.key(), refList(it.value())});
    // CriteriaMode: And 0, Or 1. Every column with a Match all / Match any popup sends its mode, as the client does.
    for (const ColSpec &s : specs)
        if (s.modeMember)
            out.append({QLatin1String(s.modeMember), modes.value(QLatin1String(s.modeId), QStringLiteral("all")).toString() == QLatin1String("any") ? 1 : 0});
    return out;
}

// A range row ("Album count…", "Performance count…"): kind "range" with the limits the histogram shows.
QVariantMap rangeRow(const QString &id, const QString &text, int lo, int hi)
{
    QVariantMap m = value(id, text, -1);
    m.insert(QStringLiteral("kind"), QStringLiteral("range"));
    m.insert(QStringLiteral("rangeMin"), lo);
    m.insert(QStringLiteral("rangeMax"), hi);
    return m;
}
std::pair<int, int> rangeOf(const ObjectGraph &g, const RoonObject &info, const char *field, int defMin, int defMax, bool *complete)
{
    int lo = INT_MAX, hi = INT_MIN;
    for (const Hist &h : hist(g, info, field, complete)) {
        if (h.count <= 0 || h.value.toInt() <= 0)
            continue;
        lo = qMin(lo, h.value.toInt());
        hi = qMax(hi, h.value.toInt());
    }
    return {lo == INT_MAX ? defMin : lo, hi == INT_MIN ? defMax : qMax(hi, lo + 1)};
}

QVariantList specColumns(const QList<ColSpec> &specs, const ObjectGraph &g, const RoonObject &info, const QVariantList &filters,
                         const std::function<QString(const RoonObject &)> &name, bool *complete, QVariantList extra)
{
    QHash<QString, QVariantMap> applied;
    for (const QVariant &v : filters) {
        const QVariantMap f = v.toMap();
        applied.insert(f.value(QStringLiteral("column")).toString() + QLatin1Char('/') + f.value(QStringLiteral("id")).toString(), f);
    }
    QVariantList cols;
    auto add = [&](const QString &id, const QString &title, QVariantList values, int limit, bool multi, bool remote) {
        for (QVariant &v : values) {
            QVariantMap m = v.toMap();
            const QString key = id + QLatin1Char('/') + m.value(QStringLiteral("id")).toString();
            m.insert(QStringLiteral("selected"), applied.contains(key));
            m.insert(QStringLiteral("exclude"), applied.value(key).value(QStringLiteral("exclude")).toBool());
            v = m;
        }
        QVariantList shown = values.mid(0, limit);
        for (const QVariant &v : values.mid(limit))
            if (v.toMap().value(QStringLiteral("selected")).toBool())
                shown.append(v);
        cols.append(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("title"), title}, {QStringLiteral("multi"), multi},
                                {QStringLiteral("values"), shown}, {QStringLiteral("all"), values},
                                {QStringLiteral("more"), remote ? QStringLiteral("remote") : values.size() > limit ? QStringLiteral("local") : QString()}});
    };
    for (const ColSpec &s : specs) {
        QList<std::pair<QVariantMap, bool>> rows;
        for (const Hist &h : hist(g, info, s.infoField, complete)) {
            if (h.count < 1)
                continue;
            const QString column = QLatin1String(s.id);
            if (s.valueType == Vt::Int) {
                rows.append({value(QString::number(h.value.toInt()), typeName(h.value.toInt()), h.count), h.priority});
            } else if (h.value.metaType() == QMetaType::fromType<ObjRef>()) {
                const QString text = objectText(g, h.value, name, column, complete);
                if (text.isEmpty())
                    continue;
                // Genres filter by name (RequireGenres); people, tags and locations by the object.
                rows.append({value(s.valueType == Vt::Genre ? text : QString::number(h.value.value<ObjRef>().oid), text, h.count), h.priority});
            } else if (!h.value.toString().isEmpty()) {
                rows.append({value(h.value.toString(), h.value.toString(), h.count), h.priority});
            }
        }
        std::stable_sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
            const int ca = a.first.value(QStringLiteral("count")).toInt(), cb = b.first.value(QStringLiteral("count")).toInt();
            if (ca != cb) return ca > cb;
            if (a.second != b.second) return a.second;
            return a.first.value(QStringLiteral("text")).toString().localeAwareCompare(b.first.value(QStringLiteral("text")).toString()) < 0;
        });
        QVariantList values;
        for (const auto &r : rows)
            values.append(r.first);
        add(QLatin1String(s.id), QLatin1String(s.title), values, 6, s.modeMember != nullptr, s.moreMethod != nullptr);
    }
    for (const QVariant &c : extra)
        cols.append(c);
    return cols;
}

} // namespace

// ---- Artists / Composers criteria ---------------------------------------------------------------------------------

QList<std::pair<QString, QVariant>> performerFocusCriteria(bool composer, const QVariantList &filters, const QVariantMap &modes)
{
    QList<std::pair<QString, QVariant>> out;
    QVariantList plain;
    for (const QVariant &v : filters) {
        const QVariantMap f = v.toMap();
        const QString col = f.value(QStringLiteral("column")).toString();
        const bool ex = f.value(QStringLiteral("exclude")).toBool();
        if (col == QLatin1String("albumcount")) {
            const int lo = f.value(QStringLiteral("min")).toInt(), hi = f.value(QStringLiteral("max")).toInt();
            if (lo > 0)
                out.append({QStringLiteral("MinAlbumCount"), lo});
            if (hi > 0)
                out.append({QStringLiteral("MaxAlbumCount"), hi});
        } else if (col == QLatin1String("flags")) {
            // PerformerFocus: Exportable, Banned, Has genres (HasGenresFocusUnit).
            const QString id = f.value(QStringLiteral("id")).toString();
            if (id == QLatin1String("exportable"))
                out.append({pm(ex, composer ? "IsComposerExportSupported" : "IsExportSupported"), true});
            else if (id == QLatin1String("banned"))
                out.append({pm(ex, "IsBanned"), true});
            else if (id == QLatin1String("hasgenres"))
                out.append({pm(ex, "HasGenres"), true});
        } else {
            plain << v;
        }
    }
    return specCriteria(performerSpecs(composer), plain, modes, out);
}

QVariantList performerFocusColumns(bool composer, const ObjectGraph &g, const RoonObject &info, const QVariantList &filters,
                                   const std::function<QString(const RoonObject &)> &name, bool *complete)
{
    QVariantList extra;
    {
        const auto [lo, hi] = rangeOf(g, info, "AlbumCount", 1, 50, complete);
        QVariantMap col{{QStringLiteral("id"), QStringLiteral("albumcount")}, {QStringLiteral("title"), QStringLiteral("Album count")},
                        {QStringLiteral("multi"), false}, {QStringLiteral("more"), QString()}};
        const QVariantList values{rangeRow(QStringLiteral("albumcount"), QStringLiteral("Album count…"), lo, hi)};
        col.insert(QStringLiteral("values"), values);
        col.insert(QStringLiteral("all"), values);
        extra << col;
    }
    {
        const QVariantList values{value(QStringLiteral("exportable"), QStringLiteral("Exportable"), -1),
                                  value(QStringLiteral("banned"), QStringLiteral("Banned (in library)"), -1),
                                  value(QStringLiteral("hasgenres"), QStringLiteral("Has genres"), -1)};
        QVariantList marked;
        for (const QVariant &v : values) {
            QVariantMap m = v.toMap();
            bool on = false, ex = false;
            for (const QVariant &f : filters) {
                const QVariantMap fm = f.toMap();
                if (fm.value(QStringLiteral("column")).toString() == QLatin1String("flags") && fm.value(QStringLiteral("id")) == m.value(QStringLiteral("id"))) {
                    on = true;
                    ex = fm.value(QStringLiteral("exclude")).toBool();
                }
            }
            m.insert(QStringLiteral("selected"), on);
            m.insert(QStringLiteral("exclude"), ex);
            marked << m;
        }
        extra << QVariantMap{{QStringLiteral("id"), QStringLiteral("flags")}, {QStringLiteral("title"), QStringLiteral("Inspector")}, {QStringLiteral("multi"), false},
                             {QStringLiteral("values"), marked}, {QStringLiteral("all"), marked}, {QStringLiteral("more"), QString()}};
    }
    return specColumns(performerSpecs(composer), g, info, filters, name, complete, extra);
}

FocusMore performerFocusMoreMethod(bool composer, const QString &column)
{
    for (const ColSpec &s : performerSpecs(composer))
        if (QLatin1String(s.id) == column && s.moreMethod)
            return {QLatin1String(s.moreMethod), QLatin1String(s.moreType)};
    return {};
}

// ---- Compositions criteria ------------------------------------------------------------------------------------------

QList<std::pair<QString, QVariant>> workFocusCriteria(const QVariantList &filters, const QVariantMap &modes)
{
    QList<std::pair<QString, QVariant>> out;
    QVariantList plain;
    for (const QVariant &v : filters) {
        const QVariantMap f = v.toMap();
        const QString col = f.value(QStringLiteral("column")).toString();
        const bool ex = f.value(QStringLiteral("exclude")).toBool();
        const QString id = f.value(QStringLiteral("id")).toString();
        if (col == QLatin1String("compositiondate")) {
            // Decades of the composition date (WorkFocus.ToQueryCriteria: MinCompositionDate / MaxCompositionDate, inverted for exclude).
            const int y = id.toInt();
            out.append({QStringLiteral("MinCompositionDate"), nullDate(y, 0, 0)});
            out.append({QStringLiteral("MaxCompositionDate"), nullDate(y + 9, 12, 31)});
            if (ex)
                out.append({QStringLiteral("InvertCompositionDateRange"), true});
        } else if (col == QLatin1String("performancecount")) {
            const int lo = f.value(QStringLiteral("min")).toInt(), hi = f.value(QStringLiteral("max")).toInt();
            if (lo > 0)
                out.append({QStringLiteral("MinPerformanceCount"), lo});
            if (hi > 0)
                out.append({QStringLiteral("MaxPerformanceCount"), hi});
        } else {
            plain << v;
        }
    }
    return specCriteria(workSpecs(), plain, modes, out);
}

QVariantList workFocusColumns(const ObjectGraph &g, const RoonObject &info, const QVariantList &filters,
                              const std::function<QString(const RoonObject &)> &name, bool *complete)
{
    QVariantList extra;
    {
        // Composition date: decades between the oldest and newest year, oldest first, without counts (like RELEASE DATE).
        int lo = INT_MAX, hi = INT_MIN;
        for (const Hist &h : hist(g, info, "CompositionDate", complete)) {
            if (h.count <= 0)
                continue;
            BinaryReader r(h.value.toByteArray());
            const int y = int(r.flexInt() >> 16);
            if (!r.ok() || y <= 0)
                continue;
            lo = qMin(lo, y);
            hi = qMax(hi, y);
        }
        QVariantList values;
        if (lo != INT_MAX)
            for (int d = lo / 10 * 10; d <= hi; d += 10)
                values.append(value(QString::number(d), QStringLiteral("%1s").arg(d), -1));
        QVariantList marked;
        for (const QVariant &v : values) {
            QVariantMap m = v.toMap();
            bool on = false, ex = false;
            for (const QVariant &f : filters) {
                const QVariantMap fm = f.toMap();
                if (fm.value(QStringLiteral("column")).toString() == QLatin1String("compositiondate") && fm.value(QStringLiteral("id")) == m.value(QStringLiteral("id"))) {
                    on = true;
                    ex = fm.value(QStringLiteral("exclude")).toBool();
                }
            }
            m.insert(QStringLiteral("selected"), on);
            m.insert(QStringLiteral("exclude"), ex);
            marked << m;
        }
        extra << QVariantMap{{QStringLiteral("id"), QStringLiteral("compositiondate")}, {QStringLiteral("title"), QStringLiteral("Composition date")},
                             {QStringLiteral("multi"), false}, {QStringLiteral("values"), marked.mid(0, 6)}, {QStringLiteral("all"), marked},
                             {QStringLiteral("more"), marked.size() > 6 ? QStringLiteral("local") : QString()}};
    }
    {
        const auto [lo, hi] = rangeOf(g, info, "PerformanceCount", 1, 50, complete);
        const QVariantList values{rangeRow(QStringLiteral("performancecount"), QStringLiteral("Recording count…"), lo, hi)};
        extra << QVariantMap{{QStringLiteral("id"), QStringLiteral("performancecount")}, {QStringLiteral("title"), QStringLiteral("Recordings")},
                             {QStringLiteral("multi"), false}, {QStringLiteral("values"), values}, {QStringLiteral("all"), values}, {QStringLiteral("more"), QString()}};
    }
    return specColumns(workSpecs(), g, info, filters, name, complete, extra);
}

FocusMore workFocusMoreMethod(const QString &column)
{
    for (const ColSpec &s : workSpecs())
        if (QLatin1String(s.id) == column && s.moreMethod)
            return {QLatin1String(s.moreMethod), QLatin1String(s.moreType)};
    return {};
}

QList<quint64> browserFocusFilterOids(const QVariantList &filters)
{
    static const QSet<QString> refColumns = {QStringLiteral("performers"), QStringLiteral("composers"), QStringLiteral("production"),
                                             QStringLiteral("storage"), QStringLiteral("tags")};
    QList<quint64> out;
    for (const QVariant &v : filters) {
        const QVariantMap f = v.toMap();
        if (refColumns.contains(f.value(QStringLiteral("column")).toString()))
            out << f.value(QStringLiteral("id")).toULongLong();
    }
    return out;
}

} // namespace loom::intern
