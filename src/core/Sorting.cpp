// Roon's SORT BY menus (survey [N5a]-[N5d], ui.broox strings): per page, the options in
// Roon's order, the direction each starts in, and the button label ("By date added").
// Picking the selected option again flips it; Random reshuffles instead.
#include "RoonController.h"

#include <QRandomGenerator>
#include <QSettings>

namespace loom {

namespace {

struct SortOption {
    const char *key;
    const char *text;     // menu row
    const char *button;   // the dropdown's label while selected
    bool asc;             // the direction it starts in
    bool dir = true;      // false: no direction (Random)
};

// The first option of each page is Roon's default unless kDefault says otherwise.
const QHash<QString, QList<SortOption>> &table()
{
    static const QHash<QString, QList<SortOption>> t = {
        {QStringLiteral("albums"), {{"artist", "Artist", "By artist", true},
                                    {"most_played", "Most played", "By most played", false},
                                    {"added", "Date added", "By date added", false},
                                    {"date", "Date", "By date", true},
                                    {"title", "Album title", "By album title", true},
                                    {"random", "Random", "By random", true, false}}},
        {QStringLiteral("artists"), {{"name", "Name", "By name", true},
                                     {"most_played", "Most played", "By most played", false},
                                     {"albums", "Album count", "By number of albums", false}}},
        {QStringLiteral("composers"), {{"name", "Name", "By name", true},
                                       {"works", "Number of compositions", "By number of compositions", false},
                                       {"most_played", "Most played", "By most played", false}}},
        {QStringLiteral("playlists"), {{"name", "Name", "By name", true},
                                       {"tracks", "Track count", "By track count", false},
                                       {"length", "Length", "By length", false},
                                       {"modified", "Date modified", "By date modified", false}}},
        {QStringLiteral("genres"), {{"albums", "Number of albums", "By number of albums", false},
                                    {"name", "Name", "By name", true}}},
        {QStringLiteral("tags"), {{"name", "Name", "By name", true},
                                  {"created", "Date created", "By date created", false},
                                  {"modified", "Date modified", "By date modified", false}}},
        // Table pages sort by their column headers: a header click starts ascending.
        {QStringLiteral("tracks"), {{"album_artist", "Album artist", "", true}, {"title", "Track", "", true},
                                    {"length", "Length", "", true}, {"album", "Album", "", true},
                                    {"date", "Release date", "", true},
                                    // The gear menu's extra columns (TrackOrdering: TrackMainPerformer, TrackComposer, ImportDate, LoudnessRange, PlayCount, LastPlayed, Path)
                                    {"artist", "Artist", "", true}, {"composer", "Composer", "", true}, {"added", "Date added", "", false},
                                    {"dynamic_range", "Dynamic range", "", true}, {"plays", "Plays", "", false},
                                    {"last_played", "Last played", "", false}, {"path", "Path", "", true}}},
        {QStringLiteral("works"), {{"title", "Composition", "", true}, {"composer", "Composer", "", true},
                                   {"date", "Date", "", true}, {"period", "Period", "", true},
                                   {"form", "Form", "", true}, {"instrumentation", "Instrumentation", "", true}}},
    };
    return t;
}

const QHash<QString, QString> kDefault = {{QStringLiteral("playlists"), QStringLiteral("modified")}};

const SortOption *find(const QString &page, const QString &key)
{
    const auto it = table().constFind(page);
    if (it == table().cend())
        return nullptr;
    for (const SortOption &o : *it)
        if (QLatin1String(o.key) == key)
            return &o;
    return nullptr;
}

QVariantMap entry(const SortOption &o, bool asc)
{
    QVariantMap m{{QStringLiteral("key"), QLatin1String(o.key)}, {QStringLiteral("asc"), asc}};
    if (!o.dir)
        m.insert(QStringLiteral("seed"), int(QRandomGenerator::global()->bounded(2147483647)));
    return m;
}

} // namespace

namespace {
QVariantList optionList(const QString &page)
{
    QVariantList out;
    for (const SortOption &o : table().value(page))
        out.append(QVariantMap{{QStringLiteral("key"), QLatin1String(o.key)}, {QStringLiteral("text"), QLatin1String(o.text)},
                               {QStringLiteral("button"), QLatin1String(o.button)}, {QStringLiteral("asc"), o.asc},
                               {QStringLiteral("dir"), o.dir}});
    return out;
}
} // namespace

QVariantList RoonController::sortOptions(const QString &page) const { return optionList(page); }

QVariantMap RoonController::sortOptionsAll()
{
    static const QVariantMap all = [] {
        QVariantMap m;
        for (auto it = table().cbegin(); it != table().cend(); ++it)
            m.insert(it.key(), optionList(it.key()));
        return m;
    }();
    return all;
}

void RoonController::loadSorts()
{
    QSettings s;
    for (auto it = table().cbegin(); it != table().cend(); ++it) {
        const QString page = it.key();
        const SortOption *def = find(page, kDefault.value(page, QLatin1String(it.value().first().key)));
        QString key = s.value(QStringLiteral("ui/sort/%1/key").arg(page)).toString();
        if (key.isEmpty() && page == QLatin1String("albums")) {
            // DuxRoon before Roon's own list: ui/albumsSort (added|released|most_played|title|artist|random|popular).
            const QString old = s.value(QStringLiteral("ui/albumsSort")).toString();
            key = old == QLatin1String("released") ? QStringLiteral("date") : old == QLatin1String("popular") ? QString() : old;
        }
        const SortOption *o = find(page, key);
        if (!o)
            o = def;
        const bool asc = s.value(QStringLiteral("ui/sort/%1/asc").arg(page), o->asc).toBool();
        m_sorts.insert(page, entry(*o, asc));
    }
}

void RoonController::chooseSort(const QString &page, const QString &key)
{
    const SortOption *o = find(page, key);
    if (!o)
        return;
    if (m_remoteMode && m_remoteLive) {
        // loomd owns the selection (and its flip / reshuffle); `sorts` comes back as a prop.
        emit commandRequested(QStringLiteral("chooseSort"), {{QStringLiteral("page"), page}, {QStringLiteral("key"), key}});
        return;
    }
    const QVariantMap cur = m_sorts.value(page).toMap();
    // Same option again: flip it (Roon, verified on My Albums); a new one starts in its own direction.
    const bool asc = cur.value(QStringLiteral("key")).toString() == key ? !cur.value(QStringLiteral("asc")).toBool() : o->asc;
    const QVariantMap e = entry(*o, o->dir ? asc : true);
    m_sorts.insert(page, e);
    QSettings s;
    s.setValue(QStringLiteral("ui/sort/%1/key").arg(page), key);
    s.setValue(QStringLiteral("ui/sort/%1/asc").arg(page), e.value(QStringLiteral("asc")));
    emit sortsChanged();
    emit commandRequested(QStringLiteral("sort"), {{QStringLiteral("page"), page}});
}

} // namespace loom
