#include "LiveSource.h"
#include "LiveRows.h"
#include "RoonController.h"

#include "intern/AlbumFocus.h"
#include "intern/LibraryPrefs.h"
#include "intern/Localization.h"
#include "intern/PlaylistCalls.h"
#include "intern/ProfileData.h"
#include "intern/Session.h"
#include "intern/FolderCalls.h"
#include "intern/GapCalls.h"
#include "intern/TagCalls.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QLocale>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QStandardPaths>

namespace loom {

using namespace intern;

namespace {
// ⋯ menu helpers (defined with the menus at the end of this file).
const RoonObject *queueTrack(const ObjectGraph &g, quint64 item);
QString serviceOf(int source);

const QStringList kAlbumRoles = {QStringLiteral("key"), QStringLiteral("oid"), QStringLiteral("title"),
                                 QStringLiteral("artist"), QStringLiteral("format"), QStringLiteral("image"),
                                 QStringLiteral("subtitle"), QStringLiteral("badge"), QStringLiteral("compilation")};
const QStringList kArtistRoles = {QStringLiteral("key"), QStringLiteral("oid"), QStringLiteral("name"),
                                  QStringLiteral("image"), QStringLiteral("subtitle")};

// Retry spacing after the link drops; the timer only runs while disconnected.
constexpr int kRetryMs[] = {1000, 2000, 5000, 15000, 60000};

// The user's name languages, in order (Settings > Languages for artist and album names);
// Roon picks each performer's name from LocalizedName with them, client-side.
QStringList g_nameLanguages{QStringLiteral("en")};
// Settings > General > Customize album display: what the line under a cover shows.
bool g_albumShowFormat = true;     // "Show album format" (album_format)
bool g_albumShowLoudness = true;   // "Show album dynamic range" (album_loudness_range)
QString performerName(const RoonObject &p)
{
    return localizedName(p.field(QStringLiteral("LocalizedName")), g_nameLanguages, p.str(QStringLiteral("Name")));
}
// ProfileData<PlayInfo> blob (client ProfileData_PlayInfo_CustomValue): integer(n), then per profile
// sooid + long(lastPlayed DateTime.ToBinary) + integer(playCount). Returns this profile's count.
// The album artist exactly as Roon writes it: LocalizedPerformedBy picked for the user's languages
// (fallback PerformedBy), keeping the release's own joiners ("picco & ど〜ぱみん", "429, yume.").
// Roon's client: MetadataLocalization.GetLocalizedAlbumArtist + ServiceLinkHelper.RemoveLinks.
QString albumArtistRaw(const RoonObject &a)
{
    return localizedName(a.field(QStringLiteral("LocalizedPerformedBy")), g_nameLanguages, a.str(QStringLiteral("PerformedBy")));
}
QString albumArtistText(const RoonObject &a);
QString plainCredits(const QString &s);
// The same string split into links: [{key, name, oid?} | {name} for the text between links]. `oid` is the
// PerformerLite object of the album's MainPerformers with that PerformerId, when it has arrived (item menus
// need an object; the PerformerId alone is no oid).
QVariantList albumArtistParts(const ObjectGraph *g, const RoonObject &a)
{
    static const QRegularExpression link(QStringLiteral("\\[\\[(\\d+)\\|([^\\]]*)\\]\\]"));
    const QString raw = albumArtistRaw(a);
    QHash<QString, quint64> oids;
    if (g)
        for (const RoonObject *p : g->resolveItems(g->object(a.ref(QStringLiteral("MainPerformers")))))
            oids.insert(QString::number(p->field(QStringLiteral("PerformerId")).toULongLong()), p->oid);
    QVariantList parts;
    qsizetype at = 0;
    for (auto it = link.globalMatch(raw); it.hasNext();) {
        const auto m = it.next();
        if (m.capturedStart() > at)
            parts << QVariantMap{{QStringLiteral("name"), raw.mid(at, m.capturedStart() - at)}};
        QVariantMap part{{QStringLiteral("key"), m.captured(1)}, {QStringLiteral("name"), m.captured(2)}};
        if (const quint64 oid = oids.value(m.captured(1)))
            part.insert(QStringLiteral("oid"), QString::number(oid));
        parts << part;
        at = m.capturedEnd();
    }
    if (at < raw.size())
        parts << QVariantMap{{QStringLiteral("name"), raw.mid(at)}};
    return parts;
}

QString albumArtistText(const RoonObject &a)
{
    return plainCredits(albumArtistRaw(a));
}

QString albumTitle(const RoonObject &a)
{
    return localizedName(a.field(QStringLiteral("LocalizedTitle")), g_nameLanguages, a.str(QStringLiteral("Title")));
}

QString imageKeyOf(const ObjectGraph &g, const RoonObject &o, const QString &field = QStringLiteral("Image"))
{
    static const QRegularExpression keyRe(QStringLiteral("^broker:///image/([^.]+)\\."));
    // A performer's Avatar/Photo is real only when AvatarCount/PhotoCount > 0 or it has a legacy
    // (single main) image: Roon client HasImagesFalseNegativesOk / has_*_false_negatives_ok; without
    // one Roon draws the initials. The Core still hands out the best AvatarImageIds/PhotoImageIds
    // entry as an Image (LibraryPerformer), and /image/ 404s it in every spec (CY8ER's yuigot,
    // Spacelectro). Checked 2026-11-26: all 124 keys this hides (artists, home, album credits) 404;
    // the ones it keeps answer 200 except a rare miss (Various Artists), the false negative Roon accepts.
    if (field == QLatin1String("Avatar") || field == QLatin1String("Photo")) {
        const QVariant count = o.field(field + QStringLiteral("Count"));
        if (count.isValid() && count.toInt() <= 0 && !o.field(QStringLiteral("HasLegacyImage")).toBool())
            return {};
    }
    const RoonObject *im = g.object(o.ref(field));
    if (!im)
        return {};
    const QString url = im->str(QStringLiteral("Url"));
    const auto m = keyRe.match(url);
    if (m.hasMatch())
        return m.captured(1);
    // Station logos and some streaming art are plain web pictures.
    return url.startsWith(QLatin1String("http://")) || url.startsWith(QLatin1String("https://")) ? url : QString();
}

// Roon credit strings carry links as [[performerId|Name]]; show just the names.
QString plainCredits(const QString &s)
{
    static const QRegularExpression link(QStringLiteral("\\[\\[\\d+\\|([^\\]]*)\\]\\]"));
    QString out = s;
    out.replace(link, QStringLiteral("\\1"));
    return out;
}

QString markdownCredits(const QString &s)
{
    static const QRegularExpression link(QStringLiteral("\\[\\[(\\d+)\\|([^\\]]*)\\]\\]"));
    QString out = s;
    out.replace(link, QStringLiteral("[\\2](\\1)"));
    return out;
}

// An object counts as loaded once its display name has arrived.
bool hasName(const RoonObject &o)
{
    return !o.str(QStringLiteral("Title")).isEmpty() || !o.str(QStringLiteral("Name")).isEmpty();
}

QVariantMap albumRow(const ObjectGraph &g, const RoonObject &a)
{
    const RoonObject *fmt = g.object(a.ref(QStringLiteral("AlbumFormat")));
    return {
        {QStringLiteral("key"), QString::number(a.field(QStringLiteral("AlbumId")).toULongLong())},
        {QStringLiteral("oid"), QString::number(a.oid)},
        {QStringLiteral("title"), albumTitle(a)},
        {QStringLiteral("artist"), [&] {
             const QString line = albumArtistText(a);
             if (!line.isEmpty())
                 return line;
             QStringList names;   // only while the album's own line hasn't arrived
             for (const RoonObject *p : g.resolveItems(g.object(a.ref(QStringLiteral("MainPerformers")))))
                 if (!p->str(QStringLiteral("Name")).isEmpty())
                     names << performerName(*p);
             return names.join(QStringLiteral(" / "));
         }()},
        // Roon's album-display line, per Customize album display: "FLAC 44/16 | ∫4".
        {QStringLiteral("format"), [&] {
             QStringList parts;
             if (g_albumShowFormat && fmt && !fmt->str(QStringLiteral("FormatString")).isEmpty()) {
                 // Streaming albums come as "FLAC 48kHz 24bit"; Roon shows them like library
                 // ones, "FLAC 48/24" (44.1 kHz as 44).
                 static const QRegularExpression longForm(QStringLiteral("^(\\S+) (\\d+)(?:\\.\\d+)?kHz (\\d+)bit$"));
                 const QString f = fmt->str(QStringLiteral("FormatString"));
                 const auto m = longForm.match(f);
                 parts << (m.hasMatch() ? QStringLiteral("%1 %2/%3").arg(m.captured(1), m.captured(2), m.captured(3)) : f);
             }
             const QVariant lr = a.field(QStringLiteral("LoudnessRange"));
             if (g_albumShowLoudness && lr.isValid() && lr.toDouble() > 0)
                 parts << QStringLiteral("∫\u2009%1").arg(qRound(lr.toDouble()));   // thin space: ∫ sat on the digit
             return parts.join(QStringLiteral(" | "));
         }()},
        // The album page's own Format fact and chip: always the format alone.
        {QStringLiteral("formatName"), fmt ? fmt->str(QStringLiteral("FormatString")) : QString()},
        {QStringLiteral("formatString"), fmt ? fmt->str(QStringLiteral("FormatString")) : QString()},
        {QStringLiteral("compilation"), a.field(QStringLiteral("IsCompilation")).toBool()},
        {QStringLiteral("image"), imageKeyOf(g, a)},
    };
}

// Genres/moods: inline structs; show their name.
QVariantList decodeNamedList(const ObjectGraph &g, const QByteArray &payload)
{
    QVariantList rows;
    for (const QVariant &v : g.decodeListReturn(payload)) {
        const QVariantMap m = v.toMap();
        QString name = m.value(QStringLiteral("Name")).toString();
        if (name.isEmpty())
            name = m.value(QStringLiteral("Title")).toString();
        for (auto it = m.cbegin(); name.isEmpty() && it != m.cend(); ++it)
            if (it.key() != QLatin1String("$type") && it.value().metaType() == QMetaType::fromType<QString>())
                name = it.value().toString();
        // TIDAL's genres/moods: Name is in the account's locale, Path is the id the
        // Get<Genre|Mood><X>(TidalGenre|TidalMood, ...) calls need back.
        QString path = m.value(QStringLiteral("Path")).toString();
        if (path.isEmpty())
            path = m.value(QStringLiteral("GenreId")).toString();   // Qobuz genres (the filter ids of its shelves)
        if (!name.isEmpty())
            rows.append(QVariantMap{{QStringLiteral("kind"), QStringLiteral("genre")}, {QStringLiteral("key"), path.isEmpty() ? name : path},
                                    {QStringLiteral("title"), name}, {QStringLiteral("name"), name}, {QStringLiteral("path"), path}});
    }
    return rows;
}

QVariantMap artistRow(const ObjectGraph &g, const RoonObject &p)
{
    return {
        {QStringLiteral("key"), QString::number(p.field(QStringLiteral("PerformerId")).toULongLong())},
        {QStringLiteral("oid"), QString::number(p.oid)},
        {QStringLiteral("name"), performerName(p)},
        // Performers carry Avatar (square, what Roon's circles show) and Photo.
        {QStringLiteral("image"), [&] {
             const QString avatar = imageKeyOf(g, p, QStringLiteral("Avatar"));
             return avatar.isEmpty() ? imageKeyOf(g, p, QStringLiteral("Photo")) : avatar;
         }()},
    };
}

const QStringList kListRoles = {QStringLiteral("key"), QStringLiteral("oid"), QStringLiteral("kind"), QStringLiteral("title"),
                                QStringLiteral("subtitle"), QStringLiteral("detail"), QStringLiteral("image"), QStringLiteral("trailing"),
                                QStringLiteral("albumKey"), QStringLiteral("trackKey"), QStringLiteral("section"),
                                // My Tracks / Compositions table columns
                                QStringLiteral("number"), QStringLiteral("length"), QStringLiteral("date"), QStringLiteral("albumTitle"),
                                QStringLiteral("period"), QStringLiteral("form"), QStringLiteral("instrumentation"),
                                // History: the HistoryPlay object of the row (what historyDelete / historyMove take)
                                QStringLiteral("playOid"),
                                // Tracks table "Artist" column: the track's own performers (Track.PerformedBy)
                                QStringLiteral("artist"),
                                // My Tracks table, extra columns (Roon's gear menu): composer, date added, dynamic range, plays, last played, path
                                QStringLiteral("composer"), QStringLiteral("dateAdded"), QStringLiteral("dynamicRange"), QStringLiteral("plays"),
                                QStringLiteral("lastPlayed"), QStringLiteral("path")};

// The year of a NullDate blob (flexInt(y << 16 | m << 8 | d)); 0 when there is none.
int yearOfBlob(const QVariant &v)
{
    const QByteArray b = v.toByteArray();
    if (b.isEmpty())
        return 0;
    BinaryReader r(b);
    const int y = int(r.flexInt() >> 16);
    return r.ok() && y > 0 ? y : 0;
}

QString clock(int seconds)
{
    if (seconds <= 0)
        return {};
    return seconds >= 3600 ? QStringLiteral("%1:%2:%3").arg(seconds / 3600).arg(seconds / 60 % 60, 2, 10, QLatin1Char('0')).arg(seconds % 60, 2, 10, QLatin1Char('0'))
                           : QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

// Names of the performer objects a list field points at (Composers, ...).
QStringList namesIn(const ObjectGraph &g, const RoonObject &o, const QString &field)
{
    QStringList out;
    if (const RoonObject *list = g.object(o.ref(field)))
        for (const QVariant &v : list->items)
            if (const RoonObject *p = g.object(v.value<ObjRef>().oid))
                if (!p->str(QStringLiteral("Name")).isEmpty())
                    out.append(performerName(*p));
    return out;
}

// Tracks (library browser, Listen Later, history): title, album artist, album, length.
QVariantMap trackRow(const ObjectGraph &g, const RoonObject &t)
{
    const RoonObject *album = g.object(t.ref(QStringLiteral("Album")));
    // The album artist as Roon writes it (see albumArtistText).
    QString artist = album ? albumArtistText(*album) : QString();
    if (artist.isEmpty())
        artist = t.str(QStringLiteral("PerformedBy"));
    QString image = album ? imageKeyOf(g, *album) : QString();
    if (image.isEmpty())
        image = imageKeyOf(g, t);
    QVariantMap row{
        {QStringLiteral("key"), QString::number(t.field(QStringLiteral("TrackId")).toULongLong())},
        {QStringLiteral("trackKey"), QString::number(t.field(QStringLiteral("TrackId")).toULongLong())},
        {QStringLiteral("oid"), QString::number(t.oid)},
        {QStringLiteral("kind"), QStringLiteral("track")},
        {QStringLiteral("title"), t.str(QStringLiteral("Title"))},
        {QStringLiteral("subtitle"), plainCredits(artist)},
        {QStringLiteral("artist"), plainCredits(t.str(QStringLiteral("PerformedBy")).isEmpty() ? artist : t.str(QStringLiteral("PerformedBy")))},
        {QStringLiteral("detail"), album ? albumTitle(*album) : QString()},
        {QStringLiteral("length"), t.field(QStringLiteral("LengthSeconds")).toInt()},
        {QStringLiteral("image"), image},
        {QStringLiteral("trailing"), clock(t.field(QStringLiteral("LengthSeconds")).toInt())},
        {QStringLiteral("albumKey"), album ? QString::number(album->field(QStringLiteral("AlbumId")).toULongLong()) : QString()},
        {QStringLiteral("number"), t.field(QStringLiteral("TrackNumber")).toInt() > 0 ? t.field(QStringLiteral("TrackNumber")).toString() : QString()},
        {QStringLiteral("albumTitle"), album ? albumTitle(*album) : QString()},
        {QStringLiteral("date"), [&] {
             const int y = album ? (yearOfBlob(album->field(QStringLiteral("OriginalReleaseDate"))) ?: yearOfBlob(album->field(QStringLiteral("ReleaseDate")))) : 0;
             return y ? QString::number(y) : QString();
         }()},
    };
    if (album) {
        // The album artist line split into links, so lists can open each artist.
        const QVariantList parts = albumArtistParts(&g, *album);
        row.insert(QStringLiteral("artists"), parts);
        for (const QVariant &p : parts)
            if (const QString k = p.toMap().value(QStringLiteral("key")).toString(); !k.isEmpty()) {
                row.insert(QStringLiteral("artistKey"), k);
                break;
            }
    }
    if (t.ref(QStringLiteral("Album")) && !(album && album->loaded))
        row.insert(QStringLiteral("_incomplete"), true);
    return row;
}

// A work's first picture (Work/WorkLite.Images: DataList<Image>).
QString workImage(const ObjectGraph &g, const RoonObject &w)
{
    if (const RoonObject *images = g.object(w.ref(QStringLiteral("Images"))))
        for (const QVariant &v : images->items)
            if (const RoonObject *im = g.object(v.value<ObjRef>().oid)) {
                static const QRegularExpression keyRe(QStringLiteral("^broker:///image/([^.]+)\\."));
                const auto m = keyRe.match(im->str(QStringLiteral("Url")));
                if (m.hasMatch())
                    return m.captured(1);
            }
    return {};
}

// Roon's NullDateValue blob: flexInt(year << 16 | month << 8 | day), 0 = unknown part
// (verified: Je te veux CompositionStartDate 0xbba48000 = 1897, a PerformanceStartDate 0xbdfc8a00 = May 1983).
struct Ymd {
    int y = 0, m = 0, d = 0;
};
Ymd ymdOf(const QVariant &v)
{
    const QByteArray b = v.toByteArray();
    if (b.isEmpty())
        return {};
    BinaryReader r(b);
    const quint32 n = r.flexInt();
    return {int(n >> 16), int((n >> 8) & 255), int(n & 255)};
}

// "1897", or "1910 – 1917" when Roon has a span (Roon: "Composed 1710 – 1717").
QString compositionYears(const RoonObject &w)
{
    const Ymd a = ymdOf(w.field(QStringLiteral("CompositionStartDate")));
    const Ymd b = ymdOf(w.field(QStringLiteral("CompositionEndDate")));
    if (a.y <= 0 && b.y <= 0)
        return {};
    if (a.y <= 0 || b.y <= 0 || a.y == b.y)
        return QString::number(qMax(a.y, b.y));
    return QStringLiteral("%1 \u2013 %2").arg(a.y).arg(b.y);
}

// "May 1983" / "1983" / "12 May 1983" from a NullDateValue.
QString monthYear(const Ymd &d)
{
    if (d.y <= 0)
        return {};
    const QLocale en(QLocale::English);
    if (d.m <= 0 || d.m > 12)
        return QString::number(d.y);
    return d.d > 0 ? QStringLiteral("%1 %2 %3").arg(d.d).arg(en.monthName(d.m)).arg(d.y)
                   : QStringLiteral("%1 %2").arg(en.monthName(d.m)).arg(d.y);
}

// A work as a card (Roon's work cards and the COMPOSITIONS list): title, form, "Composed 1897",
// Roon's blurb (WorkLite.Description inline {Text}), composers as links.
QVariantMap workCard(const ObjectGraph &g, const RoonObject &w)
{
    QVariantList composers;
    for (const RoonObject *p : g.resolveItems(g.object(w.ref(QStringLiteral("Composers")))))
        if (!p->str(QStringLiteral("Name")).isEmpty())
            composers << QVariantMap{{QStringLiteral("key"), QString::number(p->field(QStringLiteral("PerformerId")).toULongLong())},
                                     {QStringLiteral("name"), performerName(*p)}};
    const QString years = compositionYears(w);
    // WorkLite.Description is Roon's excerpt, cut mid-word: mark the cut.
    QString blurb = plainCredits(w.field(QStringLiteral("Description")).toMap().value(QStringLiteral("Text")).toString()).trimmed();
    if (!blurb.isEmpty() && !QStringLiteral(".!?\"')\u201d\u2026").contains(blurb.back()))
        blurb += QStringLiteral("\u2026");
    return {
        {QStringLiteral("key"), QString::number(w.field(QStringLiteral("WorkId")).toLongLong())},
        {QStringLiteral("oid"), QString::number(w.oid)},   // item menus act on this work
        {QStringLiteral("kind"), QStringLiteral("work")},
        {QStringLiteral("title"), w.str(QStringLiteral("Title"))},
        {QStringLiteral("form"), w.str(QStringLiteral("Form"))},
        {QStringLiteral("period"), w.str(QStringLiteral("Period"))},
        {QStringLiteral("years"), years},
        {QStringLiteral("composed"), years.isEmpty() ? QString() : QStringLiteral("Composed ") + years},
        {QStringLiteral("description"), blurb},
        {QStringLiteral("image"), workImage(g, w)},
        {QStringLiteral("composers"), composers},
    };
}

// A people OneBox (DataList<PerformerWithExtras> or DataList<PerformerLite>) as round-portrait cards.
QVariantList peopleIn(const ObjectGraph &g, quint64 list, bool *complete)
{
    QVariantList rows;
    const RoonObject *l = g.object(list);
    for (const QVariant &item : l ? l->items : QVariantList{}) {
        const quint64 oid = item.metaType() == QMetaType::fromType<ObjRef>() ? item.value<ObjRef>().oid
                                                                             : item.toMap().value(QStringLiteral("Performer")).value<ObjRef>().oid;
        const RoonObject *p = g.object(oid);
        if (p && p->typeName.endsWith(QLatin1String("PerformerWithExtras")))
            p = g.object(p->ref(QStringLiteral("Performer")));
        if (!p || p->str(QStringLiteral("Name")).isEmpty()) {
            *complete = false;
            continue;
        }
        QVariantMap row = artistRow(g, *p);
        row.insert(QStringLiteral("title"), row.value(QStringLiteral("name")));
        rows << row;
    }
    return rows;
}

// One recording of a work (WorkTracksGroup: its TrackBrowserItems, each with a Track once
// WorkTracksGroup::Load has run). Roon's Recordings view row: cover, "Released 1984", title,
// PERFORMED BY, APPEARS ON, PERFORMED (date + venue), length.
QVariantMap recordingRow(const ObjectGraph &g, const RoonObject &group, const QString &workTitle, bool *complete)
{
    QList<const RoonObject *> tracks;
    for (const RoonObject *item : g.resolveItems(g.object(group.ref(QStringLiteral("Items"))))) {
        const RoonObject *t = g.object(item->ref(QStringLiteral("Track")));
        if (!t || t->str(QStringLiteral("Title")).isEmpty()) {
            *complete = false;
            return {};
        }
        tracks << t;
    }
    if (tracks.isEmpty()) {
        *complete = false;
        return {};
    }
    const RoonObject *t0 = tracks.first();
    const RoonObject *album = g.object(t0->ref(QStringLiteral("Album")));
    if (t0->ref(QStringLiteral("Album")) && !(album && hasName(*album))) {
        *complete = false;
        return {};
    }
    // Performers: every credit that isn't the composition's own (CreditType: Composer 1,
    // Conductor 2, MainPerformer 3, Performer 4, Ensemble 5, Production 6).
    QStringList performers;
    QVariantList performerLinks;
    if (const RoonObject *list = g.object(t0->ref(QStringLiteral("Credits"))))
        for (const QVariant &c : list->items) {
            const QVariantMap m = c.toMap();
            const int type = m.value(QStringLiteral("Type")).toInt();
            if (type < 2 || type > 5)
                continue;
            const RoonObject *p = g.object(m.value(QStringLiteral("Performer")).value<ObjRef>().oid);
            if (!p || p->str(QStringLiteral("Name")).isEmpty())
                continue;
            const QString name = performerName(*p);
            if (performers.contains(name))
                continue;
            performers << name;
            performerLinks << QVariantMap{{QStringLiteral("key"), QString::number(p->field(QStringLiteral("PerformerId")).toULongLong())},
                                          {QStringLiteral("name"), name}};
        }
    if (performers.isEmpty() && album)
        performers << albumArtistText(*album);
    Ymd released = album ? ymdOf(album->field(QStringLiteral("OriginalReleaseDate"))) : Ymd{};
    if (released.y <= 0 && album)
        released = ymdOf(album->field(QStringLiteral("ReleaseDate")));
    const QString start = monthYear(ymdOf(t0->field(QStringLiteral("PerformanceStartDate"))));
    const QString end = monthYear(ymdOf(t0->field(QStringLiteral("PerformanceEndDate"))));
    QStringList performed;
    if (!start.isEmpty())
        performed << (end.isEmpty() || end == start ? start : start + QStringLiteral(" – ") + end);
    if (!t0->str(QStringLiteral("PerformanceLocation")).isEmpty())
        performed << t0->str(QStringLiteral("PerformanceLocation"));
    int length = 0;
    QStringList oids;
    for (const RoonObject *t : tracks) {
        length += t->field(QStringLiteral("LengthSeconds")).toInt();
        oids << QString::number(t->oid);
    }
    return {
        {QStringLiteral("oid"), QString::number(t0->oid)},
        {QStringLiteral("oids"), oids},
        {QStringLiteral("trackKey"), QString::number(t0->field(QStringLiteral("TrackId")).toULongLong())},
        {QStringLiteral("title"), tracks.size() == 1 ? t0->str(QStringLiteral("Title")) : workTitle},
        {QStringLiteral("tracks"), tracks.size()},
        {QStringLiteral("released"), released.y > 0 ? QStringLiteral("Released %1").arg(released.y) : QString()},
        {QStringLiteral("performers"), performers.join(QStringLiteral(", "))},
        {QStringLiteral("performerLinks"), performerLinks},
        {QStringLiteral("album"), album ? albumTitle(*album) : QString()},
        {QStringLiteral("albumKey"), album ? QString::number(album->field(QStringLiteral("AlbumId")).toULongLong()) : QString()},
        {QStringLiteral("image"), album ? imageKeyOf(g, *album) : imageKeyOf(g, *t0)},
        {QStringLiteral("performed"), performed.join(QStringLiteral(", "))},
        {QStringLiteral("length"), length},
        {QStringLiteral("complete"), group.field(QStringLiteral("IsCompletePerformance")).toBool()},
    };
}

// Compositions: title, composers, period/form, performances.
QVariantMap workRow(const ObjectGraph &g, const RoonObject &w)
{
    const QString image = workImage(g, w);
    const int performances = w.field(QStringLiteral("PerformanceCount")).toInt();
    QStringList detail;
    for (const char *f : {"Period", "Form"})
        if (!w.str(QLatin1String(f)).isEmpty())
            detail.append(w.str(QLatin1String(f)));
    return {
        {QStringLiteral("key"), QString::number(w.field(QStringLiteral("WorkId")).toULongLong())},
        {QStringLiteral("oid"), QString::number(w.oid)},
        {QStringLiteral("kind"), QStringLiteral("work")},
        {QStringLiteral("title"), w.str(QStringLiteral("Title"))},
        {QStringLiteral("subtitle"), namesIn(g, w, QStringLiteral("Composers")).join(QStringLiteral(", "))},
        {QStringLiteral("detail"), detail.join(QStringLiteral(" · "))},
        {QStringLiteral("image"), image},
        {QStringLiteral("trailing"), performances == 1 ? QStringLiteral("1 performance")
                                    : performances > 1 ? QStringLiteral("%1 performances").arg(performances) : QString()},
        {QStringLiteral("period"), w.str(QStringLiteral("Period"))},
        {QStringLiteral("form"), w.str(QStringLiteral("Form"))},
        {QStringLiteral("instrumentation"), w.str(QStringLiteral("Instrumentation"))},
        // Roon's Date column: "1889 - 1897" when the composition took years.
        {QStringLiteral("date"), [&] {
             const int a = yearOfBlob(w.field(QStringLiteral("CompositionStartDate"))), b = yearOfBlob(w.field(QStringLiteral("CompositionEndDate")));
             return a && b && a != b ? QStringLiteral("%1 - %2").arg(a).arg(b) : a ? QString::number(a) : b ? QString::number(b) : QString();
         }()},
    };
}

// A track's credits as clickable people: Credit{Role, Type, Performer}. CreditType order in
// Roon.Broker (Context._Convert): Unknown 0, Composer 1, Conductor 2, MainPerformer 3,
// Performer 4, Ensemble 5, Production 6 (deep-roon reads 3 as the main performer).
QVariantMap creditsOf(const ObjectGraph &g, const RoonObject &t, bool *complete)
{
    QVariantList composed, performed, lyrics, arranged, main;
    const RoonObject *list = g.object(t.ref(QStringLiteral("Credits")));
    if (!list)
        return {};
    for (const QVariant &item : list->items) {
        const QVariantMap c = item.toMap();
        const RoonObject *p = g.object(c.value(QStringLiteral("Performer")).value<ObjRef>().oid);
        if (!p || p->str(QStringLiteral("Name")).isEmpty()) {
            *complete = false;
            continue;
        }
        const QVariantMap person{{QStringLiteral("key"), QString::number(p->field(QStringLiteral("PerformerId")).toULongLong())},
                                 {QStringLiteral("oid"), QString::number(p->oid)},
                                 {QStringLiteral("name"), performerName(*p)}};
        const QString role = c.value(QStringLiteral("Role")).toString();
        const int type = c.value(QStringLiteral("Type")).toInt();
        // One person can hold several credits of a kind (Composer + Arranger...): list them once.
        auto add = [&person](QVariantList &to) {
            if (!to.contains(person))
                to.append(person);
        };
        if (role.contains(QLatin1String("Lyric"), Qt::CaseInsensitive))
            add(lyrics);
        else if (role.contains(QLatin1String("Arrang"), Qt::CaseInsensitive))
            add(arranged);
        else if (type == 1)
            add(composed);
        else if (type == 3 || type == 5)
            add(performed);
        if (type == 3)
            add(main);
    }
    return {{QStringLiteral("composedBy"), composed}, {QStringLiteral("performedBy"), performed}, {QStringLiteral("lyricsBy"), lyrics},
            {QStringLiteral("arrangedBy"), arranged}, {QStringLiteral("mainPerformers"), main}};
}

// History: a play is a track at a time.
QVariantMap historyRow(const ObjectGraph &g, const RoonObject &play)
{
    const RoonObject *track = g.object(play.ref(QStringLiteral("Track")));
    if (!track || !track->loaded)
        return {{QStringLiteral("_incomplete"), true}};
    QVariantMap row = trackRow(g, *track);
    row.insert(QStringLiteral("playOid"), QString::number(play.oid));   // historyDelete / historyMove take these
    // .NET ticks with the DateTimeKind bits on top.
    const qint64 ticks = play.field(QStringLiteral("Time")).toLongLong() & ((qint64(1) << 62) - 1);
    const QDateTime at = QDateTime::fromMSecsSinceEpoch((ticks - 621355968000000000LL) / 10000);
    const QDateTime now = QDateTime::currentDateTime();
    // Rows are grouped under a day heading (the list's sections), so the row itself shows
    // only the time. ICU's short time format puts U+202F before AM/PM, which the UI font
    // lacks (it drew "2:10AM"): use a plain space.
    const QDate day = at.date(), today = now.date();
    row.insert(QStringLiteral("section"), day == today ? QStringLiteral("Today")
                                          : day == today.addDays(-1) ? QStringLiteral("Yesterday")
                                          : day.year() == today.year() ? QLocale().toString(day, QStringLiteral("dddd d MMMM"))
                                                                       : QLocale().toString(day, QStringLiteral("dddd d MMMM yyyy")));
    row.insert(QStringLiteral("trailing"), QLocale().toString(at.time(), QLocale::ShortFormat).replace(QChar(0x202F), QLatin1Char(' ')));
    return row;
}

} // namespace

void LiveSource::refreshArtistFlags()
{
    const RoonObject *p = m_artistOid ? m_session->graph().object(m_artistOid) : nullptr;
    if (!p || !p->loaded)
        return;
    QVariantMap a = m_roon->artist();
    if (a.isEmpty())
        return;
    a.insert(QStringLiteral("favorite"), profileFlag(p->field(QStringLiteral("IsFavorite")), m_session->profileId()));
    a.insert(QStringLiteral("listenLater"), profileFlag(p->field(QStringLiteral("IsListenLater")), m_session->profileId()));
    a.insert(QStringLiteral("banned"), profileFlag(p->field(QStringLiteral("IsBanned")), m_session->profileId()));
    // "Hide Essentials for this artist" / "Show Essentials for this artist": Performer.IsDiscoveryStripHidden (ProfileData<bool>),
    // the flag the client's menu reads (brooexposure_BROKERPerformerLite.cs:337).
    const bool essentialsHidden = profileFlag(p->field(QStringLiteral("IsDiscoveryStripHidden")), m_session->profileId());
    a.insert(QStringLiteral("essentialsHidden"), essentialsHidden);
    if (a != m_roon->artist())
        m_roon->setArtist(a);
    if (m_extras.value(QStringLiteral("key")).toString() == a.value(QStringLiteral("key")).toString()
        && m_extras.value(QStringLiteral("essentialsHidden")).toBool() != essentialsHidden) {
        m_extras.insert(QStringLiteral("essentialsHidden"), essentialsHidden);
        m_roon->setArtistExtras(m_extras);
    }
}

void LiveSource::refreshAlbumFlags()
{
    const RoonObject *al = m_albumOid ? m_session->graph().object(m_albumOid) : nullptr;
    if (!al || !al->loaded)
        return;
    QVariantMap a = m_roon->album();
    if (a.isEmpty())
        return;
    a.insert(QStringLiteral("favorite"), profileFlag(al->field(QStringLiteral("IsFavorite")), m_session->profileId()));
    a.insert(QStringLiteral("hidden"), al->field(QStringLiteral("IsHidden")).toBool());
    a.insert(QStringLiteral("isDuplicate"), al->field(QStringLiteral("IsDuplicate")).toBool());
    a.insert(QStringLiteral("isPick"), al->field(QStringLiteral("IsPick")).toBool());
    a.insert(QStringLiteral("rating"), al->field(QStringLiteral("Rating")).isValid() ? al->field(QStringLiteral("Rating")).toInt() : -1);
    a.insert(QStringLiteral("profileRating"), profileRatingFor(al->field(QStringLiteral("ProfileRating")).toByteArray(), m_session->profileId()));
    if (a != m_roon->album())
        m_roon->setAlbum(a);
}

namespace {
// Roon's win_delete lines, verbatim ("deleted" in red is the frontend's job).
QString deleteSummary(int local, int tidal, int qobuz, int kkbox)
{
    QStringList l;
    if (local)
        l << (local == 1 ? QStringLiteral("1 file will be deleted from your hard drive") : QStringLiteral("%1 files will be deleted from your hard drive").arg(local));
    auto svc = [&](int n, const char *name) {
        if (n)
            l << (n == 1 ? QStringLiteral("1 track will be removed from your %1 Favorites").arg(QLatin1String(name))
                         : QStringLiteral("%1 tracks will be removed from your %2 Favorites").arg(n).arg(QLatin1String(name)));
    };
    svc(tidal, "TIDAL");
    svc(qobuz, "Qobuz");
    svc(kkbox, "KKBOX");
    return l.isEmpty() ? QStringLiteral("No items selected. View items to view unselected items.") : l.join(QLatin1Char('\n'));
}
} // namespace

LiveSource::LiveSource(RoonController *roon, QObject *parent)
    : QObject(parent)
    , m_roon(roon)
    , m_albums(new PagedQuery(QStringLiteral("Album"), kAlbumRoles, albumRow, this))
    , m_artists(new PagedQuery(QStringLiteral("Performer"), kArtistRoles, artistRow, this))
    , m_composers(new PagedQuery(QStringLiteral("Performer"), kArtistRoles, artistRow, this))
    , m_tracks(new PagedQuery(QStringLiteral("Track"), kListRoles, [this](const ObjectGraph &g, const RoonObject &t) {
          // My Tracks: the table's extra columns on top of the usual track row.
          QVariantMap row = trackRow(g, t);
          const QVariantMap more = liveTrackColumns(g, t, m_session ? m_session->profileId() : QByteArray(), showHidden());
          for (auto it = more.cbegin(); it != more.cend(); ++it)
              row.insert(it.key(), it.value());
          return row;
      }, this))
    , m_works(new PagedQuery(QStringLiteral("Work"), kListRoles, workRow, this))
    , m_history(new PagedQuery(QStringLiteral("History"), kListRoles, historyRow, this))
    , m_public(roon)
{
    for (const QString &id : QSettings().value(QStringLiteral("extensions/userDisabled")).toStringList())
        m_userDisabledExtensions.insert(id);
    m_roon->setSelfExtensionId(PublicLink::extensionId());
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, [this] {
        if (m_haveCore)
            connectTo(m_core);
        else
            discover();
    });
    // Connect on the first reply from our Core (or any Core the first time);
    // the rest of the reply window only matters when nothing answered.
    connect(&m_sood, &Sood::coreFound, this, [this](const CoreInfo &c) {
        publishCores();
        if (m_session)
            return;
        const QString wanted = QSettings().value(QStringLiteral("core/uniqueId")).toString();
        if (!wanted.isEmpty() && c.uniqueId != wanted)
            return;
        m_core = c;
        m_haveCore = true;
        QSettings().setValue(QStringLiteral("core/uniqueId"), c.uniqueId);
        connectTo(c);
    });
    connect(&m_sood, &Sood::finished, this, [this] {
        if (m_session)
            return;
        m_roon->setConnection(QString(), QStringLiteral("searching"), QStringLiteral("searching"));
        scheduleRetry();
    });
    connect(roon, &RoonController::commandRequested, this, &LiveSource::handleCommand);
    // A new selection refreshes everything that follows the zone (zone settings, displays, radio,
    // waveform), not only on the zone's next object update: an idle zone sends none, and zone
    // settings kept the previous zone's endpoints.
    connect(roon, &RoonController::currentZoneChanged, this, [this] {
        followZone();
        if (!m_followZoneTimer.isActive())
            m_followZoneTimer.start();
    });
    connect(roon, &RoonController::currentZoneChanged, this, [this] {
        if (m_session && m_session->state() == Session::State::Ready) {
            loadQueue();
            museFollowZone();
        }
    });
    m_followZoneTimer.setSingleShot(true);
    m_followZoneTimer.setInterval(0);
    connect(&m_followZoneTimer, &QTimer::timeout, this, [this] {
        followZone();
        publishDisplays();
        museFollowZone();   // MUSE reloads only when the zone or its endpoints change
        publishRadio();
        publishWaveform();
        publishZoneSetup();
    });
    m_storageTimer.setSingleShot(true);
    m_storageTimer.setInterval(150);
    connect(&m_storageTimer, &QTimer::timeout, this, &LiveSource::publishStorage);
    // Settings tabs, service logins, backups, zone settings: one coalesced republish on any of their objects' updates.
    m_coreSettingsTimer.setSingleShot(true);
    m_coreSettingsTimer.setInterval(150);
    connect(&m_coreSettingsTimer, &QTimer::timeout, this, [this] {
        if (!m_session || m_session->state() != Session::State::Ready)
            return;
        publishServerSettings();
        publishServiceLogins();
        publishBackups();
        publishLibraryMaintenance();
        publishZoneSetup();
        publishAlerts();
    });
    // A device setup transaction belongs to the zone it was opened for: closing it unsaved when another is picked.
    connect(roon, &RoonController::currentZoneChanged, this, [this] {
        if (m_session && (m_setupOid || m_setupEndpoint))
            endZoneSetup(false);   // also a BeginSetup still in flight
    });
    m_museTimer.setSingleShot(true);
    m_museTimer.setInterval(60);
    connect(&m_museTimer, &QTimer::timeout, this, [this] {
        m_signalPathTimer.stop();   // publishZoneDsp publishes the signal path too
        publishZoneDsp();
    });
    m_signalPathTimer.setSingleShot(true);
    m_signalPathTimer.setInterval(60);
    connect(&m_signalPathTimer, &QTimer::timeout, this, &LiveSource::publishSignalPath);
    m_audioDevicesTimer.setSingleShot(true);
    m_audioDevicesTimer.setInterval(100);
    connect(&m_audioDevicesTimer, &QTimer::timeout, this, &LiveSource::publishAudioDevices);
    m_queueRefresh.setSingleShot(true);
    m_queueRefresh.setInterval(250);
    connect(&m_queueRefresh, &QTimer::timeout, this, [this] {
        if (m_session && m_session->state() == Session::State::Ready)
            loadQueue();
    });
    m_queueFill.setSingleShot(true);
    connect(&m_queueFill, &QTimer::timeout, this, [this] {
        if (m_session && m_session->state() == Session::State::Ready)
            fillQueue();
    });
}

void LiveSource::shutdown()
{
    if (m_shuttingDown)
        return;
    m_shuttingDown = true;
    m_retry.stop();
    disconnect(m_searchConn);
    disconnect(m_albumConn);
    disconnect(m_serviceConn);
    disconnect(m_libraryConn);
    m_public.shutdown();
    // ReleasePage / Dispose go out while the session still runs.
    m_albums->clear();
    m_artists->clear();
    m_composers->clear();
    m_tracks->clear();
    m_works->clear();
    m_history->clear();
    if (m_genreAlbums)
        m_genreAlbums->clear();
    if (m_genreArtists)
        m_genreArtists->clear();
    if (m_folderItems)
        m_folderItems->clear();
    if (m_session) {
        m_session->disconnect(this);
        m_session->graph().disconnect(this);
        m_session->close();
        delete m_session.data();
    }
}

void LiveSource::publishCores()
{
    QVariantList cores;
    for (const CoreInfo &c : m_sood.cores())
        cores.append(QVariantMap{{QStringLiteral("id"), c.uniqueId}, {QStringLiteral("name"), c.name},
                                 {QStringLiteral("version"), c.version}, {QStringLiteral("host"), c.host.toString()}});
    if (m_haveCore && std::ranges::none_of(cores, [&](const QVariant &v) { return v.toMap().value(QStringLiteral("id")) == m_core.uniqueId; }))
        cores.prepend(QVariantMap{{QStringLiteral("id"), m_core.uniqueId}, {QStringLiteral("name"), m_core.name},
                                  {QStringLiteral("version"), m_core.version}, {QStringLiteral("host"), m_core.host.toString()}});
    m_roon->setCores(cores, m_haveCore ? m_core.uniqueId : QString(), m_haveCore ? m_core.version : QString());
}

void LiveSource::publishProfiles()
{
    if (!m_session)
        return;
    QVariantList profiles;
    for (const RoonObject *p : m_session->graph().byType(QStringLiteral("Profile")))
        profiles.append(QVariantMap{{QStringLiteral("id"), QString::fromLatin1(p->field(QStringLiteral("ProfileId")).toByteArray().toHex())},
                                    {QStringLiteral("oid"), QString::number(p->oid)},
                                    {QStringLiteral("name"), p->str(QStringLiteral("Name"))},
                                    {QStringLiteral("image"), imageKeyOf(m_session->graph(), *p)}});
    m_roon->setProfiles(profiles, QString::fromLatin1(m_session->profileId().toHex()));
}

// A different profile sees a different library, history and picks: run the views again.
namespace {
QByteArray stringListMember(const QStringList &xs);
}
// AlbumQueryCriteria for My Albums: the sort (sorts.albums + Settings sort prefs), Filter,
// the heart, Show hidden, and the Focus values (AlbumFocus.cpp).
QList<std::pair<QString, QVariant>> LiveSource::albumsCriteria() const
{
    const QVariantMap v = m_roon->albumsView();
    QList<std::pair<QString, QVariant>> c{{QStringLiteral("Ordering"), ordering(QStringLiteral("albums"))}};
    if (m_browse.includeHidden)
        c.append({QStringLiteral("IncludeHidden"), true});
    if (const QString f = v.value(QStringLiteral("filter")).toString().trimmed(); !f.isEmpty())
        c.append({QStringLiteral("TextFilter"), f});
    if (v.value(QStringLiteral("favorites")).toBool())
        c.append({QStringLiteral("RequireIsFavorite"), true});
    c.append(focusCriteria(v.value(QStringLiteral("focus")).toList(), v.value(QStringLiteral("modes")).toMap()));
    return c;
}

QString LiveSource::displayName(const RoonObject &performer)
{
    return performerName(performer);
}

// Browsing and sort prefs (Settings > General) + per-page sort on a library query.
QList<std::pair<QString, QVariant>> LiveSource::withPrefs(const QString &kind, QList<std::pair<QString, QVariant>> c) const
{
    if (kind == QLatin1String("Album"))
        c.append({QStringLiteral("Ordering"), buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.AlbumQueryOrdering"), albumOrderingFields(m_browse))});
    else if (kind == QLatin1String("Performer"))
        c.append({QStringLiteral("Ordering"), ordering(QStringLiteral("artists"))});
    else if (kind == QLatin1String("Composer"))
        c.append({QStringLiteral("Ordering"), ordering(QStringLiteral("composers"))});
    else if (kind == QLatin1String("Track"))
        c.append({QStringLiteral("Ordering"), ordering(QStringLiteral("tracks"))});
    else if (kind == QLatin1String("Work"))
        c.append({QStringLiteral("Ordering"), ordering(QStringLiteral("works"))});
    if (m_browse.includeHidden)
        c.append({QStringLiteral("IncludeHidden"), true});
    return c;
}

void LiveSource::applyPrefs()
{
    const QVariantMap p = m_roon->prefs();
    m_browse = BrowsePrefs::fromMap(p);
    g_albumShowFormat = p.value(QStringLiteral("albumFormat"), true).toBool();
    g_albumShowLoudness = p.value(QStringLiteral("albumLoudness"), true).toBool();
}

// Roon's composer browser: RequireIsComposer always, RequireIsClassicalComposer while
// "Show only classical composers" is on (PerformerFocus.property_classical; on by default).
QList<std::pair<QString, QVariant>> LiveSource::composersCriteria() const
{
    QList<std::pair<QString, QVariant>> c{{QStringLiteral("RequireIsComposer"), true}};
    if (m_roon->composersClassicalOnly())
        c.append({QStringLiteral("RequireIsClassicalComposer"), true});
    return c;
}

void LiveSource::updateComposerCounts()
{
    if (const RoonObject *lib = m_session ? m_session->graph().first(QStringLiteral("Library")) : nullptr)
        m_roon->setComposerCounts({{QStringLiteral("classical"), lib->field(QStringLiteral("ClassicalComposerCount"))},
                                   {QStringLiteral("all"), lib->field(QStringLiteral("ComposerCount"))}});
}

bool LiveSource::showHidden() const
{
    return m_roon->prefs().value(QStringLiteral("showHidden")).toBool();
}

void LiveSource::restartLibrary()
{
    m_albums->start(m_session, albumsCriteria());
    // Roon's My Artists: main performers only. Without it the query returns every
    // credit on every track (2448 here vs 386), test tags in file metadata included.
    startBrowser(QStringLiteral("artists"));
    startBrowser(QStringLiteral("composers"));
    updateComposerCounts();
    // The counts change with the library (imports, edits): follow the Library object's pushes.
    disconnect(m_libraryConn);
    if (const RoonObject *lib = m_session->graph().first(QStringLiteral("Library")))
        m_libraryConn = connect(&m_session->graph(), &ObjectGraph::objectChanged, this,
                                [this, libOid = lib->oid](quint64 oid) { if (oid == libOid) updateComposerCounts(); });
    startBrowser(QStringLiteral("tracks"));
    startBrowser(QStringLiteral("works"));
    if (m_focusWatched)
        queryFocus();
    startBrowser(QStringLiteral("history"));
}

// Settings > General > Streaming content preferences, as the Core's Library object holds them.
// Without a ready session (connecting, dropped, another Core picked) they read as not loaded,
// so Settings disables the rows instead of showing the last Core's values.
void LiveSource::publishCorePrefs()
{
    const RoonObject *lib = m_session && m_session->state() == Session::State::Ready
        ? m_session->graph().object(m_session->serviceOid(QStringLiteral("Library"))) : nullptr;
    if (!lib || !lib->loaded) {
        m_roon->setCorePrefs({{QStringLiteral("loaded"), false}});
        return;
    }
    const QVariant edited = lib->field(QStringLiteral("PreferEditedVersions"));   // bool?: null = never set = off
    m_roon->setCorePrefs({{QStringLiteral("loaded"), true},
                          {QStringLiteral("preferEdited"), edited.isValid() && edited.toBool()},
                          {QStringLiteral("mqa"), normalizeMqaPreference(lib->str(QStringLiteral("MqaPreference")))},
                          {QStringLiteral("supported"), lib->field(QStringLiteral("IsStreamingContentPreferencesSupportedV2")).toBool()}});
}

void LiveSource::loadListenLaterPrefs()
{
    if (!m_session || m_session->state() != Session::State::Ready || m_session->profileId().isEmpty()) {
        m_roon->setListenLaterPrefs({{QStringLiteral("loaded"), false}, {QStringLiteral("duration"), 1800}, {QStringLiteral("percent"), 0.25}});
        return;
    }
    const quint64 lib = m_session->serviceOid(QStringLiteral("Library"));
    const QByteArray pid = m_session->profileId();
    QPointer<LiveSource> self(this);
    m_session->call(lib, QStringLiteral("Library"), QStringLiteral("GetListenLaterDurationPreference"),
                    {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<int>")}, Args().sooid(pid).data(),
                    [self](const CallResult &r) {
        if (!self || !r.success)
            return;
        BinaryReader br(r.payload);
        const int secs = br.integer();
        if (!br.ok())
            return;
        QVariantMap m = self->m_roon->listenLaterPrefs();
        m.insert(QStringLiteral("loaded"), true);
        m.insert(QStringLiteral("duration"), secs);
        self->m_roon->setListenLaterPrefs(m);
    }, 10000);
    m_session->call(lib, QStringLiteral("Library"), QStringLiteral("GetListenLaterPercentPreference"),
                    {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<double>")}, Args().sooid(pid).data(),
                    [self](const CallResult &r) {
        if (!self || !r.success)
            return;
        BinaryReader br(r.payload);
        const double pct = br.f64();
        if (!br.ok())
            return;
        QVariantMap m = self->m_roon->listenLaterPrefs();
        m.insert(QStringLiteral("loaded"), true);
        m.insert(QStringLiteral("percent"), pct);
        self->m_roon->setListenLaterPrefs(m);
    }, 10000);
}

void LiveSource::publishDisplays()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon->setDisplays({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *tr = g.first(QStringLiteral("Transport"));
    const RoonObject *curZone = internalZone();
    const quint64 curZoneOid = curZone ? curZone->oid : 0;
    QVariantList rows;
    for (const RoonObject *d : g.resolveItems(tr ? g.object(tr->ref(QStringLiteral("ZoneDisplays"))) : nullptr)) {
        const QString name = d->str(QStringLiteral("Name"));
        if (name.isEmpty())
            continue;
        const quint64 activeZoneOid = d->ref(QStringLiteral("ActiveZone"));
        const RoonObject *az = activeZoneOid ? g.object(activeZoneOid) : nullptr;
        const int t = d->field(QStringLiteral("Type")).toInt();
        const QString typeStr = t == 1 ? QStringLiteral("Chromecast") : t == 2 ? QStringLiteral("Web display") : QStringLiteral("Display");
        rows.append(QVariantMap{
            {QStringLiteral("oid"), QString::number(d->oid)},
            {QStringLiteral("name"), name},
            {QStringLiteral("type"), typeStr},
            {QStringLiteral("enabled"), !d->field(QStringLiteral("SupportsIsEnabled")).toBool() || d->field(QStringLiteral("IsEnabled")).toBool()},
            {QStringLiteral("activeOnCurrent"), curZoneOid != 0 && activeZoneOid == curZoneOid},
            {QStringLiteral("activeZoneName"), az ? az->str(QStringLiteral("Name")) : QString()},
            // Roon's Displays dialog (zone_displays_item): the toggle (Display now / Stop display) is `active`, the dropdown is
            // `automatic`: the selected zone is in ZoneDisplay.AutomaticZones ("Start on playback") or not ("Don't start on playback").
            {QStringLiteral("active"), activeZoneOid != 0},
            {QStringLiteral("automatic"), curZoneOid != 0 && [&] {
                 for (const RoonObject *z : g.resolveItems(g.object(d->ref(QStringLiteral("AutomaticZones")))))
                     if (z->oid == curZoneOid)
                         return true;
                 return false;
             }()},
            {QStringLiteral("supportsEnabled"), d->field(QStringLiteral("SupportsIsEnabled")).toBool()},
            {QStringLiteral("supportsLyrics"), d->field(QStringLiteral("SupportsEnableLyrics")).toBool()},
            {QStringLiteral("lyrics"), d->field(QStringLiteral("EnableLyrics")).toBool()},
            // ZoneDisplay::Type is a string in TypeDirectory.cs but is read as an int above (always 0 for text): the raw value, to settle it live.
            {QStringLiteral("typeRaw"), d->field(QStringLiteral("Type"))},
        });
    }
    m_roon->setDisplays(rows);
}

void LiveSource::publishAudioDevices()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon->setAudioDevices({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *tr = g.first(QStringLiteral("Transport"));
    if (!tr) {
        m_roon->setAudioDevices({});
        return;
    }

    auto deviceRow = [&](const RoonObject *d, const QString &deviceType, const QString &fallbackKind) -> QVariantMap {
        const QString name = d->str(QStringLiteral("Name"));
        const RoonObject *ep = g.object(d->ref(QStringLiteral("Endpoint")));
        const RoonObject *z = ep ? g.object(ep->ref(QStringLiteral("Zone"))) : nullptr;
        const bool enabled = d->field(QStringLiteral("IsEnabled")).toBool()
                          || d->str(QStringLiteral("Status")) == QLatin1String("Enabled");
        QString status = d->str(QStringLiteral("Status"));
        if (status.isEmpty())
            status = enabled ? (z ? QStringLiteral("Enabled") : QStringLiteral("Enabling…")) : QStringLiteral("Disabled");
        QString kind = d->str(QStringLiteral("Type"));
        if (kind.isEmpty())
            kind = d->str(QStringLiteral("Model"));
        if (kind.isEmpty())
            kind = fallbackKind;
        return QVariantMap{
            {QStringLiteral("oid"), QString::number(d->oid)},
            {QStringLiteral("deviceType"), deviceType},
            {QStringLiteral("name"), name},
            {QStringLiteral("kind"), kind},
            {QStringLiteral("ip"), d->str(QStringLiteral("IPAddress"))},
            {QStringLiteral("status"), status},
            {QStringLiteral("enabled"), enabled},
            {QStringLiteral("hasZone"), z != nullptr},
            {QStringLiteral("zoneName"), z ? z->str(QStringLiteral("Name")) : QString()},
            {QStringLiteral("zoneId"), z ? QString::fromLatin1(z->field(QStringLiteral("ZoneId")).toByteArray().toHex()) : QString()},
            {QStringLiteral("zoneOid"), z ? QString::number(z->oid) : QString()},
        };
    };

    QVariantList groups;
    // 1. RAAT Servers (desktops, bridges, embedded Loom RAAT endpoints, streamers).
    for (const RoonObject *srv : g.resolveItems(g.object(tr->ref(QStringLiteral("RaatServers"))))) {
        QVariantList devs;
        for (const RoonObject *d : g.resolveItems(g.object(srv->ref(QStringLiteral("Devices"))))) {
            if (d->str(QStringLiteral("Name")).isEmpty())
                continue;
            devs.append(deviceRow(d, QStringLiteral("RaatServerAudioDevice"), QStringLiteral("raat")));
        }
        if (devs.isEmpty())
            continue;
        groups.append(QVariantMap{
            {QStringLiteral("host"), srv->str(QStringLiteral("MachineName"))},
            {QStringLiteral("ip"), srv->str(QStringLiteral("IPAddress"))},
            {QStringLiteral("os"), srv->str(QStringLiteral("OSVersion"))},
            {QStringLiteral("version"), srv->str(QStringLiteral("RaatVersion"))},
            {QStringLiteral("devices"), devs},
        });
    }

    // 2. Networked / other audio devices (Roon Ready, Squeezebox, AirPlay, Cast, Sonos, KEF, HQPlayer).
    struct DevListSpec { const char *field; const char *type; const char *kind; };
    static constexpr DevListSpec kOtherLists[] = {
        {"RaatAudioDevices", "RaatAudioDevice", "Roon Ready"},
        {"SqueezeboxAudioDevices", "SqueezeboxAudioDevice", "Squeezebox"},
        {"AirPlayAudioDevices", "AirPlayAudioDevice", "AirPlay"},
        {"CastAudioDevices", "CastAudioDevice", "Chromecast"},
        {"SonosAudioDevices", "SonosAudioDevice", "Sonos"},
        {"KefAudioDevices", "KefAudioDevice", "KEF"},
        {"HQPlayerAudioDevices", "HQPlayerAudioDevice", "HQPlayer"},
    };
    QVariantList otherDevs;
    for (const auto &spec : kOtherLists) {
        for (const RoonObject *d : g.resolveItems(g.object(tr->ref(QString::fromLatin1(spec.field))))) {
            if (d->str(QStringLiteral("Name")).isEmpty())
                continue;
            otherDevs.append(deviceRow(d, QString::fromLatin1(spec.type), QString::fromLatin1(spec.kind)));
        }
    }
    if (!otherDevs.isEmpty()) {
        groups.append(QVariantMap{
            {QStringLiteral("host"), QStringLiteral("Networked & Other")},
            {QStringLiteral("ip"), QString()},
            {QStringLiteral("os"), QString()},
            {QStringLiteral("version"), QString()},
            {QStringLiteral("devices"), otherDevs},
        });
    }
    m_roon->setAudioDevices(groups);
}

namespace {
bool isAutoApprovedExtension(const QString &extensionId)
{
    return extensionId == QLatin1String("codes.noa.loom")
        || extensionId.startsWith(QLatin1String("codes.noa.loom."))
        || extensionId == QLatin1String("codes.noa.duxroon")
        || extensionId.startsWith(QLatin1String("codes.noa.duxroon."))
        || extensionId == QLatin1String("codes.noa.dms-roon")
        || extensionId.startsWith(QLatin1String("codes.noa.dms-roon."));
}
} // namespace

void LiveSource::publishExtensions()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon->setExtensions({});
        m_roon->setExtensionAuthorizations({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *api = g.first(QStringLiteral("RoonApi"));
    const bool allowAuto = m_roon->autoApproveExtensions()
                        && !qEnvironmentVariableIsSet("LOOM_NO_PUBLIC")
                        && !qEnvironmentVariableIsSet("DUXROON_NO_PUBLIC")
                        && qEnvironmentVariableIntValue("LOOM_DRY_RUN") != 1
                        && qEnvironmentVariableIntValue("DUXROON_DRY_RUN") != 1;
    QVariantList exts;
    for (const RoonObject *e : g.resolveItems(api ? g.object(api->ref(QStringLiteral("Extensions"))) : nullptr)) {
        const QString extId = e->str(QStringLiteral("ExtensionId"));
        const QString name = e->str(QStringLiteral("DisplayName"));
        if (extId.isEmpty() && name.isEmpty())
            continue;
        const bool isEnabled = e->field(QStringLiteral("IsEnabled")).toBool();
        const bool needsPairing = e->field(QStringLiteral("NeedsPairing")).toBool();
        const bool needsAuth = e->field(QStringLiteral("NeedsAuthorization")).toBool();
        exts.append(QVariantMap{
            {QStringLiteral("oid"), QString::number(e->oid)},
            {QStringLiteral("extensionId"), extId},
            {QStringLiteral("name"), name.isEmpty() ? extId : name},
            {QStringLiteral("version"), e->str(QStringLiteral("DisplayVersion"))},
            {QStringLiteral("publisher"), e->str(QStringLiteral("Publisher"))},
            {QStringLiteral("status"), e->str(QStringLiteral("StatusMessage"))},
            {QStringLiteral("statusIsError"), e->field(QStringLiteral("StatusIsError")).toBool()},
            {QStringLiteral("isEnabled"), isEnabled},
            {QStringLiteral("isIncompatible"), e->field(QStringLiteral("IsIncompatible")).toBool()},
            {QStringLiteral("needsPairing"), needsPairing},
            {QStringLiteral("needsAuthorization"), needsAuth},
            {QStringLiteral("ipAddress"), e->str(QStringLiteral("IPAddress"))},
            {QStringLiteral("userDisabled"), m_userDisabledExtensions.contains(extId)},
        });
        // Auto-approve Loom and DMS Roon extensions when detected on this Core, Enable first (what
        // Roon's own button does for a new extension), then Pair. Never one the user disabled:
        // a disabled extension reconnects as a new object and would otherwise be approved again.
        // One attempt per extension object (id + oid), so a failing call doesn't loop.
        const QString attemptKey = extId + QLatin1Char('#') + QString::number(e->oid);
        if (allowAuto && isAutoApprovedExtension(extId) && !m_userDisabledExtensions.contains(extId)) {
            if (needsAuth && !m_autoAuthAttempted.contains(attemptKey)) {
                m_autoAuthAttempted.insert(attemptKey);
                const Call c = calls::extensionAuthorize();
                QPointer<LiveSource> self(this);
                const QString label = name.isEmpty() ? extId : name;
                m_session->call(e->oid, c.service, c.method, c.types, c.args, [self, label](const CallResult &r) {
                    if (!self)
                        return;
                    if (r.success)
                        self->m_roon->notify(QStringLiteral("Auto-approved %1.").arg(label));
                    else
                        qWarning("loomd: auto-approve %s failed: %s", qPrintable(label), qPrintable(r.status));
                    self->publishExtensions();
                }, 10000);
            } else if (!needsAuth && needsPairing && !m_autoPairAttempted.contains(attemptKey)) {
                m_autoPairAttempted.insert(attemptKey);
                const Call c = calls::extensionPair();
                QPointer<LiveSource> self(this);
                const QString label = name.isEmpty() ? extId : name;
                m_session->call(e->oid, c.service, c.method, c.types, c.args, [self, label](const CallResult &r) {
                    if (!self)
                        return;
                    if (!r.success)
                        qWarning("duxroon: auto-pair %s failed: %s", qPrintable(label), qPrintable(r.status));
                    self->publishExtensions();
                }, 10000);
            }
        }
    }
    QVariantList auths;
    for (const RoonObject *a : g.resolveItems(api ? g.object(api->ref(QStringLiteral("Authorizations"))) : nullptr)) {
        const QString extId = a->str(QStringLiteral("ExtensionId"));
        const QString name = a->str(QStringLiteral("DisplayName"));
        if (extId.isEmpty() && name.isEmpty())
            continue;
        auths.append(QVariantMap{
            {QStringLiteral("oid"), QString::number(a->oid)},
            {QStringLiteral("extensionId"), extId},
            {QStringLiteral("name"), name.isEmpty() ? extId : name},
            {QStringLiteral("version"), a->str(QStringLiteral("DisplayVersion"))},
            {QStringLiteral("publisher"), a->str(QStringLiteral("Publisher"))},
            {QStringLiteral("lastIp"), a->str(QStringLiteral("LastIPAddress"))},
            {QStringLiteral("connected"), a->ref(QStringLiteral("Extension")) != 0},
        });
    }
    m_roon->setExtensions(exts);
    m_roon->setExtensionAuthorizations(auths);
}

void LiveSource::start()
{
    if (!QSettings().contains(QStringLiteral("names/languages")))   // first run: keep what we imported
        QSettings().setValue(QStringLiteral("names/languages"),
                             QJsonDocument(QJsonArray::fromVariantList(m_roon->nameLanguages())).toJson(QJsonDocument::Compact));
    g_nameLanguages = m_roon->enabledNameLanguages();
    applyPrefs();
    m_roon->setAlbumsModel(m_albums);
    m_roon->setArtistsModel(m_artists);
    m_roon->setLibraryModel(QStringLiteral("composers"), m_composers);
    m_roon->setLibraryModel(QStringLiteral("tracks"), m_tracks);
    m_roon->setLibraryModel(QStringLiteral("works"), m_works);
    m_roon->setLibraryModel(QStringLiteral("history"), m_history);
    // The genre page's library rows and its MORE grids (pages bind to these before any genre opens).
    m_genreAlbums = new PagedQuery(QStringLiteral("Album"), kAlbumRoles, albumRow, this);
    m_genreArtists = new PagedQuery(QStringLiteral("Performer"), kArtistRoles, artistRow, this);
    m_roon->setLibraryModel(QStringLiteral("genreAlbums"), m_genreAlbums);
    m_roon->setLibraryModel(QStringLiteral("genreArtists"), m_genreArtists);
    m_history->setNames(QStringLiteral("VirtualHistoryQuery"), QStringLiteral("VirtualHistoryPlayQuery"),
                        QStringLiteral("HistoryQueryCriteria"), false);
    setupFolders();
    discover();
}

void LiveSource::discover()
{
    m_roon->setConnection(QString(), QStringLiteral("searching"), QStringLiteral("searching"));
    QStringList hosts;
    const QString manual = m_roon->manualCoreHost();
    if (!manual.isEmpty())
        hosts << manual;
    m_sood.query(2500, hosts);
}

void LiveSource::connectTo(const CoreInfo &core)
{
    if (m_session) {
        m_session->deleteLater();
        // A replaced session takes its objects along (see onClosed).
        m_folderOid = 0;
        m_listRoots.clear();
        resetGapState();
    }
    m_roon->setArtBase(QStringLiteral("http://%1:%2").arg(core.host.toString()).arg(core.httpPort));
    m_roon->setCoreName(core.name);
    m_roon->setInternalLink(QStringLiteral("connecting"));
    // Test hook: a second, read-only instance must not take the extension session
    // (Roon allows one per extension id) from the one in use.
    if (!qEnvironmentVariableIsSet("LOOM_NO_PUBLIC") && !qEnvironmentVariableIsSet("DUXROON_NO_PUBLIC"))
        m_public.connectTo(core);
    auto *s = new Session(this);
    m_session = s;
    m_dspConfigOid = 0;
    m_dspSubtree.clear();
    m_dspLoading = false;
    m_dspZoneKey.clear();
    m_autoPairAttempted.clear();
    m_autoAuthAttempted.clear();
    publishCorePrefs();   // the old Core's values go; the new one's arrive with onReady
    loadListenLaterPrefs();
    publishDisplays();
    publishAudioDevices();
    publishExtensions();
    publishZoneDsp();
    connect(s, &Session::ready, this, &LiveSource::onReady);
    connect(s, &Session::closed, this, &LiveSource::onClosed);
    s->open(core.host.toString(), core.uniqueId);
}

void LiveSource::onReady()
{
    m_attempt = 0;
    m_roon->setInternalLink(QStringLiteral("connected"));
    const QByteArray savedProfile = QByteArray::fromHex(QSettings().value(QStringLiteral("core/profile")).toByteArray());
    if (!savedProfile.isEmpty())
        m_session->setProfileOverride(savedProfile);
    publishCores();
    publishProfiles();
    publishCorePrefs();
    loadListenLaterPrefs();
    publishDisplays();
    publishAudioDevices();
    publishExtensions();
    museFollowZone();
    publishStorage();
    publishUpdates();
    m_coreSettingsTimer.start();
    m_alertToasts.clear();
    watchAlertEvents();
    publishWaveform();
    // Settings can change while DuxRoon is still connecting, when prefsChanged / languagesChanged
    // can't rerun any query, so every (re)connect starts the library with what is set now.
    g_nameLanguages = m_roon->enabledNameLanguages();
    applyPrefs();
    restartLibrary();
    updateServices();
    // LoginStatus changes (sign in/out in Roon's settings) arrive as UPDATEOBJ;
    // zone updates move the track and position that lyrics follow.
    m_serviceConn = connect(&m_session->graph(), &ObjectGraph::objectChanged, this, [this](quint64 oid, const QString &type) {
        // The playing track itself changed (its heart, its credits).
        if (oid && oid == m_lyricsTrack) {
            if (!m_followZoneTimer.isActive())
                m_followZoneTimer.start();
        }
        if (type.endsWith(QLatin1String(".Tidal")) || type.endsWith(QLatin1String(".Qobuz"))
            || type.endsWith(QLatin1String(".KKBox")) || type.endsWith(QLatin1String(".Nugs")))
            updateServices();
        // Settings tabs, service logins, backups, device setup (LiveCoreSettings.cpp).
        if (type.endsWith(QLatin1String(".Settings")) || type.endsWith(QLatin1String(".Mobile")) || type.endsWith(QLatin1String(".Accounts"))
            || type.endsWith(QLatin1String(".Account")) || type.endsWith(QLatin1String(".Transport")) || type.endsWith(QLatin1String(".Backups"))
            || type.endsWith(QLatin1String(".AutomaticBackupDestination")) || type.endsWith(QLatin1String(".BackupStatus"))
            || type.endsWith(QLatin1String(".ImmediateBackupDestination")) || type.endsWith(QLatin1String(".RestoreStatus"))
            || type.endsWith(QLatin1String(".Tidal")) || type.endsWith(QLatin1String(".Qobuz")) || type.endsWith(QLatin1String(".KKBox"))
            || type.endsWith(QLatin1String(".Nugs")) || type.endsWith(QLatin1String(".Profile")) || type.endsWith(QLatin1String(".Endpoint"))
            || type.endsWith(QLatin1String(".AudioDeviceSetup")) || (oid && oid == m_setupOid)
            || type.endsWith(QLatin1String(".BackgroundWork")) || type.endsWith(QLatin1String("Status")) || type.endsWith(QLatin1String(".Location")))
            m_coreSettingsTimer.start();
        // The waveform list itself changed (a new track's data): the zone's own once-a-second updates don't touch it.
        if (oid && oid == m_waveList) {
            m_waveCount = -1;
            publishWaveform();
        }
        if (type.endsWith(QLatin1String(".Library")))
            publishCorePrefs();
        if (type.endsWith(QLatin1String(".Zone")) || type.endsWith(QLatin1String(".TransportItem"))
            || type.endsWith(QLatin1String(".TransportTrack"))) {
            if (!m_followZoneTimer.isActive())
                m_followZoneTimer.start();
        }
        if (type.endsWith(QLatin1String(".ZoneDisplay")) || type.endsWith(QLatin1String(".Transport")))
            publishDisplays();
        if (type.contains(QLatin1String("AudioDevice")) || type.endsWith(QLatin1String(".RaatServer"))
            || type.endsWith(QLatin1String(".Endpoint")) || type.endsWith(QLatin1String(".Zone"))
            || type.endsWith(QLatin1String(".Transport"))) {
            if (!m_audioDevicesTimer.isActive())
                m_audioDevicesTimer.start();
        }
        if (type.endsWith(QLatin1String(".RoonApi")) || type.endsWith(QLatin1String(".RoonApiExtension"))
            || type.endsWith(QLatin1String(".RoonApiAuthorization"))
            || type.contains(QLatin1String("RoonApiExtension>"))
            || type.contains(QLatin1String("RoonApiAuthorization>")))
            publishExtensions();
        museObjectChanged(oid, type);
        if (oid && oid == m_albumOid)
            refreshAlbumFlags();
        if (oid && oid == m_artistOid)
            refreshArtistFlags();   // hide / pick / rating / heart edits arrive as updates of the open Album
        if (type.endsWith(QLatin1String(".Updates")))
            publishUpdates();
        if (type.endsWith(QLatin1String(".Location")) || type.endsWith(QLatin1String(".StorageConfig"))
            || type.contains(QLatin1String("DataList<Sooloos.Broker.Api.Location>")))
            m_storageTimer.start();
        // Only the Queue: the playing Zone updates every second (position), and refetching the
        // queue on each of those kept the queue view moving on its own.
        if (type.endsWith(QLatin1String(".Queue")))
            m_queueRefresh.start();   // a burst of updates -> one GetItems
        // The list itself, or one playlist's fields (a rename, tracks added, ModificationTime).
        if (type.endsWith(QLatin1String(".Playlists")) || type.endsWith(QLatin1String(".Playlist"))
            || type.contains(QLatin1String("DataList<Sooloos.Broker.Api.Playlist>")))
            publishPlaylists();
    });
    // A folder's heart and counts change by UPDATEOBJ on the Folder itself.
    connect(&m_session->graph(), &ObjectGraph::objectChanged, this, [this](quint64 oid, const QString &) {
        if (oid && oid == m_folderOid)
            publishFolder();
    });
    publishPlaylists();
    loadQueue();
    loadHome();   // Home asks on open too, but at startup it opens before the Core answers
    if (!m_artistOid && !m_roon->artist().value(QStringLiteral("key")).toString().isEmpty())
        openArtist(m_roon->artist().value(QStringLiteral("key")).toString());   // an artist page opened before the link was up
    if (!m_roon->work().value(QStringLiteral("key")).toString().isEmpty())
        openWork(m_roon->work().value(QStringLiteral("key")).toString());   // a work page opened before the link was up
    // Pages opened while connecting asked for their lists (and a tag) too early: ask now.
    for (auto it = m_pendingLists.cbegin(); it != m_pendingLists.cend(); ++it)
        loadList(it.key(), it.value());
    m_pendingLists.clear();
    if (!m_pendingTag.isEmpty())
        openTag(std::exchange(m_pendingTag, {}));
    // The search page may have opened before the link was up (or across a reconnect).
    if (m_recentsWanted)
        loadRecentSearches();
    if (!m_pendingSearch.isEmpty())
        search(std::exchange(m_pendingSearch, QString()));
    connect(&m_session->graph(), &ObjectGraph::flushed, this, [this] {
        if (m_npIncomplete)
            followZone();
    });
    followZone();
}

// The zone DuxRoon controls, in the internal graph: public zone_id is the hex of
// the internal ZoneId sooid. Its current TransportTrack is what lyrics belong to
// (the same pick Roon's own zone display makes, TransportService.UpdateLyrics).
// The zone the player bar shows, as an internal Zone object: the public zone_id is
// the hex of the internal ZoneId; the display name is the fallback.
QList<const RoonObject *> LiveSource::liveZones() const
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return {};
    const ObjectGraph &g = m_session->graph();
    const RoonObject *transport = g.object(m_session->serviceOid(QStringLiteral("Transport")));
    QList<const RoonObject *> zones = g.resolveItems(transport ? g.object(transport->ref(QStringLiteral("Zones"))) : nullptr);
    if (zones.isEmpty()) {
        // No list (yet): every Zone object, newest first, so a replaced zone loses to its successor.
        zones = g.byType(QStringLiteral("Zone"));
        std::sort(zones.begin(), zones.end(), [](const RoonObject *a, const RoonObject *b) { return a->oid > b->oid; });
    }
    return zones;
}

const RoonObject *LiveSource::internalZone() const
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return nullptr;
    const QString wanted = m_roon->currentZoneId();
    const QString name = m_roon->currentZone().value(QStringLiteral("name")).toString();
    const RoonObject *byName = nullptr;
    for (const RoonObject *z : liveZones()) {
        if (QString::fromLatin1(z->field(QStringLiteral("ZoneId")).toByteArray().toHex()) == wanted)
            return z;
        if (!byName && !name.isEmpty() && z->str(QStringLiteral("DisplayName")) == name)
            byName = z;
    }
    return byName;
}

namespace {
// Transport PlayParameters: Priority 0 now, 3 next, 4 queue (deep-roon control.ts); Shuffle.
QByteArray playParameters(Remoting &rem, const QString &how)
{
    QList<std::pair<QString, QVariant>> m;
    if (how == QLatin1String("next"))
        m.append({QStringLiteral("Priority"), 3});
    else if (how == QLatin1String("queue"))
        m.append({QStringLiteral("Priority"), 4});
    if (how == QLatin1String("shuffle"))
        m.append({QStringLiteral("Shuffle"), true});
    return buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.PlayParameters"), m);
}
} // namespace

// IList<T> of refs as a struct member (propType 23): int(bodyLen) + flexInt(n) + flexLong(oid)...
QByteArray LiveSource::refListMember(const QList<quint64> &oids)
{
    BinaryWriter inner;
    inner.flexInt(oids.size());
    for (quint64 o : oids)
        inner.flexLong(o);
    BinaryWriter out;
    out.integer(inner.size()).raw(inner.data());
    return out.data();
}

// Transport::<method>(Zone zone, Sooid profileid, PlayParameters parameters, <extra...>, ResultCallback<PlayFeedback>).
void LiveSource::play(const QString &method, const QStringList &extraTypes, const QByteArray &extraArgs, const QString &how, const QString &what)
{
    const RoonObject *zone = internalZone();
    if (!zone) {
        m_roon->notify(QStringLiteral("Couldn't play %1: pick a zone first.").arg(what));
        return;
    }
    Remoting &rem = m_session->remoting();
    QByteArray args = Args().ref(zone->oid).sooid(m_session->profileId()).data();
    QStringList types{QStringLiteral("Zone"), QStringLiteral("Sooid"), QStringLiteral("PlayParameters")};
    args += playParameters(rem, how);
    types += extraTypes;
    types.append(QStringLiteral("ResultCallback<PlayFeedback>"));
    args += extraArgs;
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Transport")), QStringLiteral("Transport"), method, types, args,
                    [self, what](const CallResult &r) {
        if (self && !r.success)
            self->m_roon->notify(QStringLiteral("Roon couldn't play %1 (%2).").arg(what, r.status));
    }, 15000);
}

QList<quint64> LiveSource::albumTrackOids() const
{
    QList<quint64> out;
    if (!m_session || !m_albumOid)
        return out;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *al = g.object(m_albumOid);
    for (const RoonObject *t : g.resolveItems(al ? g.object(al->ref(QStringLiteral("Tracks"))) : nullptr))
        out.append(t->oid);
    return out;
}

// Library::BrowsePerformerAlbums(Profile, PerformerLite, AlbumBrowserSpec) -> PerformerAlbumsBrowser;
// fills artist[field] with [{type, title, albums}] once every group's items carry an Album.
// Spec = the official client's FilterablePerformerAlbumsBrowser.BuildSpec (DiscographyVersion 2,
// UiLanguage, LanguagePreferences, Ordering Popularity, OrderingIsAscending false, IncludeHidden false).
void LiveSource::performerAlbums(quint64 lite, const QString &key, const QString &field, bool requireInLibrary, bool disableEquivalence)
{
    QPointer<LiveSource> self(this);
    const quint64 library = m_session->serviceOid(QStringLiteral("Library"));
    QList<std::pair<QString, QVariant>> filter;
    if (requireInLibrary)
        filter.append({QStringLiteral("RequireInLibrary"), true});
    const QByteArray spec = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.AlbumBrowserSpec"),
        {{QStringLiteral("UiLanguage"), QStringLiteral("en")}, {QStringLiteral("DiscographyVersion"), 2},
         {QStringLiteral("LanguagePreferences"), stringListMember(g_nameLanguages)},
         {QStringLiteral("Grouping"), QStringLiteral("Auto")}, {QStringLiteral("Ordering"), QStringLiteral("Popularity")},
         {QStringLiteral("OrderingIsAscending"), false}, {QStringLiteral("IncludeHidden"), false},
         {QStringLiteral("DisableEquivalenceBasedDuplicateHandling"), disableEquivalence},
         {QStringLiteral("Filter"), buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.AlbumBrowserFilter"), filter)}});
    m_session->call(library, QStringLiteral("Library"), QStringLiteral("BrowsePerformerAlbums"),
                    {QStringLiteral("Profile"), QStringLiteral("PerformerLite"), QStringLiteral("AlbumBrowserSpec"),
                     QStringLiteral("ResultCallback<PerformerAlbumsBrowser>")},
                    Args().ref(profileObjectOid()).ref(lite).raw(spec).data(), [self, key, field](const CallResult &r) {
        if (!self || !r.success)
            return;
        const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
        if (v.metaType() != QMetaType::fromType<ObjRef>())
            return;
        const quint64 browser = v.value<ObjRef>().oid;
        self->m_session->retain(browser);
        // Groups hand over only their first items; the rest come with
        // PerformerAlbumsGroup::Load(int offset, int count, ResultCallback) (catalog name, verified live).
        auto loaded = std::make_shared<QSet<quint64>>();
        auto fill = [self, key, field, browser, loaded] {
            if (self->m_roon->artist().value(QStringLiteral("key")) != key)
                return true;
            const ObjectGraph &g = self->m_session->graph();
            const RoonObject *b = g.object(browser);
            if (!b)
                return false;
            static const QHash<QString, QString> names{{QStringLiteral("MainAlbums"), QStringLiteral("Main albums")},
                                                       {QStringLiteral("OtherAlbums"), QStringLiteral("Singles & EPs")},
                                                       {QStringLiteral("AppearanceAlbums"), QStringLiteral("Appearances")},
                                                       {QStringLiteral("Compilations"), QStringLiteral("Compilations")}};
            bool complete = true;
            QVariantList groups;
            for (const RoonObject *grp : g.resolveItems(g.object(b->ref(QStringLiteral("Groups"))))) {
                if (!loaded->contains(grp->oid)) {
                    loaded->insert(grp->oid);
                    const RoonObject *il = g.object(grp->ref(QStringLiteral("Items")));
                    self->m_session->call(grp->oid, QStringLiteral("PerformerAlbumsGroup"), QStringLiteral("Load"),
                                          {QStringLiteral("int"), QStringLiteral("int"), QStringLiteral("ResultCallback")},
                                          Args().integer(0).integer(il ? qMax<qsizetype>(il->items.size(), 1) : 100).data(),
                                          [](const CallResult &) {}, 20000);
                }
                QVariantList albums;
                for (const RoonObject *item : g.resolveItems(g.object(grp->ref(QStringLiteral("Items"))))) {
                    const RoonObject *al = g.object(item->ref(QStringLiteral("Album")));
                    if (!al || al->str(QStringLiteral("Title")).isEmpty()) { complete = false; continue; }
                    albums << albumRow(g, *al);
                }
                const QString type = grp->str(QStringLiteral("Type"));
                QString title = names.value(type);
                if (title.isEmpty())   // unknown group types: split the CamelCase name
                    title = QString(type).replace(QRegularExpression(QStringLiteral("(?<=[a-z])(?=[A-Z])")), QStringLiteral(" "));
                if (!grp->str(QStringLiteral("CollaboratorName")).isEmpty())
                    title += QStringLiteral(" with ") + grp->str(QStringLiteral("CollaboratorName"));
                if (!albums.isEmpty())
                    groups << QVariantMap{{QStringLiteral("type"), type}, {QStringLiteral("title"), title}, {QStringLiteral("albums"), albums}};
            }
            QVariantMap a = self->m_roon->artist();
            a.insert(field, groups);
            self->m_roon->setArtist(a);
            return complete;
        };
        if (!fill()) {
            auto *conn = new QMetaObject::Connection;
            auto *tries = new int(0);
            *conn = connect(&self->m_session->graph(), &ObjectGraph::flushed, self.data(), [fill, conn, tries] {
                if (fill() || ++*tries > 20) {
                    QObject::disconnect(*conn);
                    delete conn;
                    delete tries;
                }
            });
        }
    }, 20000);
}

namespace {
QVariantMap albumCard(const ObjectGraph &g, const RoonObject &a);
} // namespace

// Artist page: Library::GetPerformerLite(long) -> GetPerformer(PerformerBase) for the
// header, the Overview sections and the DISCOGRAPHY / library groups (performerAlbums).
void LiveSource::openArtist(const QString &key)
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        // Opened before the Core answered (a bookmark or a composer link at startup): onReady asks again.
        m_roon->setArtist({{QStringLiteral("key"), key}});
        return;
    }
    if (m_artistOid)
        m_session->release(m_artistOid);
    m_artistOid = 0;
    for (quint64 *o : {&m_artistWorksBrowser, &m_artistLibraryWorks})
        if (*o) {
            m_session->release(*o);
            *o = 0;
        }
    ++m_artistWorksSeq;
    m_roon->setArtist({{QStringLiteral("key"), key}});
    QPointer<LiveSource> self(this);
    auto wanted = [self, key] { return self && self->m_roon->artist().value(QStringLiteral("key")) == key; };
    auto merge = [self, wanted](const QVariantMap &add) {
        if (!wanted())
            return;
        QVariantMap a = self->m_roon->artist();
        for (auto it = add.cbegin(); it != add.cend(); ++it)
            a.insert(it.key(), it.value());
        self->m_roon->setArtist(a);
    };
    fetchArtistHead(key, wanted, [self, key](quint64 lite) {
        self->m_artistOid = lite;   // retained by fetchArtistHead, released on the next openArtist
        // COMPOSITIONS tab, and the composer overview for classical composers (the Core's own test
        // for composer facets: IsClassicalComposer || Classicalness > 0.8, WorkTracksBrowser.Compute).
        self->loadArtistWorks();
        self->untilComplete([self, key, lite] {
            if (!self || self->m_roon->artist().value(QStringLiteral("key")) != key)
                return true;
            const RoonObject *p = self->m_session->graph().object(lite);
            if (!p || p->str(QStringLiteral("Name")).isEmpty())
                return false;
            self->refreshArtistFlags();   // hero heart / Listen Later know their state at open
            if (p->field(QStringLiteral("IsClassicalComposer")).toBool() || p->field(QStringLiteral("Classicalness")).toDouble() > 0.8)
                self->loadComposerSections(key, lite);
            return true;
        }, 10);
        // Overview sections (verified live with tools/callprobe): recommended / latest albums,
        // similar artists, band members. Each fills artist[<section>] when its objects land.
        auto section = [self, key, lite](const QString &method, const QString &ret, OneBoxRead read) {
            self->oneBox(method, QStringLiteral("PerformerLite"), lite, ret, read, [self, key](const QVariantMap &add) {
                if (self->m_roon->artist().value(QStringLiteral("key")) != key)
                    return;
                QVariantMap a = self->m_roon->artist();
                for (auto it = add.cbegin(); it != add.cend(); ++it)
                    a.insert(it.key(), it.value());
                self->m_roon->setArtist(a);
            });
        };
        auto albumsIn = [](const ObjectGraph &g, quint64 list, bool *complete) {
            QVariantList rows;
            for (const RoonObject *al : g.resolveItems(g.object(list))) {
                if (al->str(QStringLiteral("Title")).isEmpty()) { *complete = false; continue; }
                QVariantMap row = albumRow(g, *al);
                row.insert(QStringLiteral("kind"), QStringLiteral("album"));
                rows << row;
            }
            return rows;
        };
        // DISCOGRAPHY tab: Library::BrowsePerformerAlbums(Profile, PerformerLite, AlbumBrowserSpec) ->
        // PerformerAlbumsBrowser {Groups: [PerformerAlbumsGroup {Type, Items: [AlbumBrowserItem {Album}]}]}
        // with the official client's spec (FilterablePerformerAlbumsBrowser.BuildSpec): equivalence-based
        // duplicate handling on, so a streaming copy can stand in for the library one (Neko Hacker:
        // "Neko Hacker III: Atarashi"). Verified: this spec reproduces the lab's DISCOGRAPHY group counts
        // (wotoha 6/27/14/2, Mitsukiyo 2/11/9/2, choko Main 24); DisableEquivalence... does not.
        self->performerAlbums(lite, key, QStringLiteral("discography"), false, false);
        // Overview "Albums in my library" + "More from my library": the same call with
        // Filter.RequireInLibrary and DisableEquivalenceBasedDuplicateHandling (the client's
        // artistdetails sets disable_equivalence_based_duplicate_handling; Roon.Broker.Mobile ArtistPage
        // "library_albums" sends the same pair). Library copies only: "Neko Hacker Ⅲ: あたらしい".
        // Verified: MainAlbums = the lab's Overview rows in order (wotoha: jelly girl, WotoHacker
        // The Best, 再現星, にもーさく; Neko Hacker: Neko Hacker, II: Stray, WotoHacker, Ⅲ: あたらしい, ...).
        self->performerAlbums(lite, key, QStringLiteral("libraryGroups"), true, true);
        // Overview "Tracks": POPULAR | MY LIBRARY (client artist_detail.toptracks_tab_*).
        section(QStringLiteral("GetOneBoxPerformerTopTracksV2"), QStringLiteral("ResultCallback<PerformerTopTracks>"),
                [](const ObjectGraph &g, const QVariant &v, bool *complete) {
            auto tracksIn = [&](const QString &field) {
                QVariantList rows;
                for (const RoonObject *t : g.resolveItems(g.object(v.toMap().value(field).value<ObjRef>().oid))) {
                    if (t->str(QStringLiteral("Title")).isEmpty()) { *complete = false; continue; }
                    rows << trackRow(g, *t);
                }
                return rows;
            };
            return QVariantMap{{QStringLiteral("popularTracks"), tracksIn(QStringLiteral("Popular"))},
                               {QStringLiteral("libraryTracks"), tracksIn(QStringLiteral("InLibrary"))}};
        });
        section(QStringLiteral("GetOneBoxPerformerNewReleases"), QStringLiteral("ResultCallback<DataList<AlbumWithExtras>>"),
                [](const ObjectGraph &g, const QVariant &v, bool *complete) {
            QVariantList rows;
            const RoonObject *list = g.object(v.value<ObjRef>().oid);
            for (const QVariant &item : list ? list->items : QVariantList{}) {
                const QVariantMap x = item.toMap();
                const RoonObject *a = g.object(x.value(QStringLiteral("Album")).value<ObjRef>().oid);
                if (!a || a->str(QStringLiteral("Title")).isEmpty()) { *complete = false; continue; }
                QVariantMap row = albumCard(g, *a);
                row.insert(QStringLiteral("review"), plainCredits(x.value(QStringLiteral("Review")).toMap().value(QStringLiteral("Text")).toString()).simplified());
                rows << row;
                if (rows.size() >= 30)
                    break;
            }
            return QVariantMap{{QStringLiteral("newReleases"), rows}};
        });
        section(QStringLiteral("GetOneBoxPerformerRecommendedAlbums"), QStringLiteral("ResultCallback<PerformerRecommendedAlbums>"),
                [albumsIn](const ObjectGraph &g, const QVariant &v, bool *complete) {
            const QVariantMap m = v.toMap();
            return QVariantMap{{QStringLiteral("recommended"), albumsIn(g, m.value(QStringLiteral("RecommendedAlbums")).value<ObjRef>().oid, complete)},
                               {QStringLiteral("latest"), albumsIn(g, m.value(QStringLiteral("LatestAlbums")).value<ObjRef>().oid, complete)},
                               {QStringLiteral("appearsOn"), albumsIn(g, m.value(QStringLiteral("AppearsOnAlbums")).value<ObjRef>().oid, complete)}};
        });
        section(QStringLiteral("GetOneBoxSimilarPerformers"), QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>"),
                [](const ObjectGraph &g, const QVariant &v, bool *complete) {
            QVariantList rows;
            const RoonObject *list = g.object(v.value<ObjRef>().oid);
            for (const QVariant &item : list ? list->items : QVariantList{}) {
                const QVariantMap w = item.toMap();   // PerformerWithExtras {Performer, Touchstones, ...}
                const RoonObject *p = g.object(w.value(QStringLiteral("Performer")).value<ObjRef>().oid);
                if (!p || p->str(QStringLiteral("Name")).isEmpty()) { *complete = false; continue; }
                QVariantMap row = artistRow(g, *p);
                row.insert(QStringLiteral("title"), row.value(QStringLiteral("name")));
                QStringList like;
                const RoonObject *touch = g.object(w.value(QStringLiteral("Touchstones")).value<ObjRef>().oid);
                if (!touch && w.value(QStringLiteral("Touchstones")).value<ObjRef>().oid)
                    *complete = false;
                for (const QVariant &t : touch ? touch->items : QVariantList{})
                    if (!t.toString().isEmpty() && like.size() < 3)
                        like << t.toString();
                if (!like.isEmpty())
                    row.insert(QStringLiteral("subtitle"), QStringLiteral("If you like ")
                               + (like.size() == 1 ? like.first()
                                  : like.size() == 2 ? like.first() + QStringLiteral(" and ") + like.last()
                                  : like.mid(0, like.size() - 1).join(QStringLiteral(", ")) + QStringLiteral(", and ") + like.last()));
                rows << row;
            }
            return QVariantMap{{QStringLiteral("similar"), rows}};
        });
        section(QStringLiteral("GetOneBoxPerformerNotableBandMembers"), QStringLiteral("ResultCallback<DataList<PerformerLite>>"),
                [](const ObjectGraph &g, const QVariant &v, bool *complete) {
            QVariantList rows;
            for (const RoonObject *p : g.resolveItems(g.object(v.value<ObjRef>().oid))) {
                if (p->str(QStringLiteral("Name")).isEmpty()) { *complete = false; continue; }
                QVariantMap row = artistRow(g, *p);
                row.insert(QStringLiteral("title"), row.value(QStringLiteral("name")));
                rows << row;
            }
            return QVariantMap{{QStringLiteral("members"), rows}};
        });
    }, merge, [](quint64) {});
}

// Library::GetPerformerLite(long) -> GetPerformer(PerformerBase): the artist header (name, native
// name, photo/banner/avatar, facts) and the bio in the user's editorial-source order. Shared by the
// artist page and Now Playing. Every piece goes to sink() while wanted() still holds; onLite() gets
// the PerformerLite for callers that load more (the artist page's sections). Both objects are
// retained and handed to retained() so the caller can give them back.
void LiveSource::fetchArtistHead(const QString &key, std::function<bool()> wanted, std::function<void(quint64)> onLite,
                                 std::function<void(const QVariantMap &)> sink, std::function<void(quint64)> retained)
{
    QPointer<LiveSource> self(this);
    const quint64 library = m_session->serviceOid(QStringLiteral("Library"));
    m_session->call(library, QStringLiteral("Library"), QStringLiteral("GetPerformerLite"),
                    {QStringLiteral("long"), QStringLiteral("ResultCallback<PerformerLite>")}, Args().int64(key.toULongLong()).data(),
                    [self, key, library, wanted, onLite, sink, retained](const CallResult &r) {
        if (!self || !r.success || !wanted())
            return;
        const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
        if (v.metaType() != QMetaType::fromType<ObjRef>())
            return;
        const quint64 lite = v.value<ObjRef>().oid;
        self->m_session->retain(lite);
        retained(lite);
        onLite(lite);
        self->m_session->call(library, QStringLiteral("Library"), QStringLiteral("GetPerformer"),
                              {QStringLiteral("PerformerBase"), QStringLiteral("ResultCallback<Performer>")}, Args().ref(lite).data(),
                              [self, key, wanted, sink, retained](const CallResult &r2) {
            if (!self || !r2.success || !wanted())
                return;
            const QVariant pv = self->m_session->graph().decodeReturnValue(r2.payload);
            if (pv.metaType() != QMetaType::fromType<ObjRef>())
                return;
            const quint64 oid = pv.value<ObjRef>().oid;
            self->m_session->retain(oid);
            retained(oid);
            // Bio: Library::GetLocalizedEntityText(Sooid? external, long id, "biography", sources) with the
            // user's editorial sources in order (artist kinds only); the first text Roon has wins.
            QStringList sources;
            for (const QString &s : self->m_roon->editorialSources())
                if (s.startsWith(QLatin1String("Wikipedia:")) || s.startsWith(QLatin1String("Rovi-artists:")))
                    sources << s;
            auto askBio = [self, key, oid, sources, wanted, sink] {
                if (!wanted())
                    return true;
                const RoonObject *p = self->m_session->graph().object(oid);
                const QByteArray external = p ? p->field(QStringLiteral("ExternalPerformerId")).toByteArray() : QByteArray();
                if (external.isEmpty())
                    return false;
                self->entityText(external, key.toULongLong(), QStringLiteral("biography"), sources, [wanted, sink](const QVariantList &texts) {
                    if (wanted())
                        sink({{QStringLiteral("bio"), texts.value(0).toMap()}, {QStringLiteral("bioSources"), texts}});
                });
                return true;
            };
            if (!askBio()) {
                auto *conn = new QMetaObject::Connection;
                auto *tries = new int(0);
                *conn = connect(&self->m_session->graph(), &ObjectGraph::flushed, self.data(), [askBio, conn, tries] {
                    if (askBio() || ++*tries > 10) {
                        QObject::disconnect(*conn);
                        delete conn;
                        delete tries;
                    }
                });
            }
            auto fill = [self, key, oid, wanted, sink] {
                if (!wanted())
                    return true;
                const ObjectGraph &g = self->m_session->graph();
                const RoonObject *p = g.object(oid);
                if (!p || p->str(QStringLiteral("Name")).isEmpty())
                    return false;
                QString image = imageKeyOf(g, *p, QStringLiteral("Photo"));
                if (image.isEmpty())
                    image = imageKeyOf(g, *p, QStringLiteral("Avatar"));
                QVariantMap head{{QStringLiteral("key"), key},
                                         {QStringLiteral("name"), performerName(*p)},
                                         {QStringLiteral("nativeName"), [&] {
                                              const QString native = nativeName(p->field(QStringLiteral("LocalizedName")));
                                              return native == performerName(*p) ? QString() : native;
                                          }()},
                                         {QStringLiteral("image"), image},
                                         // Roon's artist header: the 16:7 Photo as a banner, the Avatar as the circle.
                                         {QStringLiteral("banner"), imageKeyOf(g, *p, QStringLiteral("Photo"))},
                                         {QStringLiteral("avatar"), imageKeyOf(g, *p, QStringLiteral("Avatar"))},
                                         {QStringLiteral("country"), p->str(QStringLiteral("Country"))},
                                         {QStringLiteral("from"), p->str(QStringLiteral("BirthPlace"))},
                                         // Roon's facts row: Born/Formed, Also known as, Member of, Around the web.
                                         {QStringLiteral("born"), [&] {
                                              const QByteArray b = p->field(QStringLiteral("BirthDate")).toByteArray();
                                              if (b.isEmpty())
                                                  return QString();
                                              BinaryReader dr(b);
                                              const quint32 n = dr.flexInt();
                                              const QDate d(int(n >> 16), int((n >> 8) & 255), int(n & 255));
                                              return d.isValid() ? QLocale().toString(d, QStringLiteral("d MMMM yyyy"))
                                                                 : (n >> 16) > 1000 ? QString::number(n >> 16) : QString();
                                          }()},
                                         // Roon's composer facts: "Died 14 April 1759 (aged 74)" + place.
                                         {QStringLiteral("died"), [&] {
                                              const Ymd d = ymdOf(p->field(QStringLiteral("DeathDate")));
                                              if (d.y <= 0)
                                                  return QString();
                                              const Ymd b = ymdOf(p->field(QStringLiteral("BirthDate")));
                                              QString out = monthYear(d);
                                              if (b.y > 0) {
                                                  int age = d.y - b.y;
                                                  if (b.m > 0 && d.m > 0 && (d.m < b.m || (d.m == b.m && d.d > 0 && b.d > 0 && d.d < b.d)))
                                                      --age;
                                                  out += QStringLiteral(" (aged %1)").arg(age);
                                              }
                                              return out;
                                          }()},
                                         {QStringLiteral("diedPlace"), p->str(QStringLiteral("DeathPlace"))},
                                         {QStringLiteral("isGroup"), p->field(QStringLiteral("Ensembleness")).toDouble() > 0.5
                                                                     || (g.object(p->ref(QStringLiteral("Members"))) && !g.object(p->ref(QStringLiteral("Members")))->items.isEmpty())},
                                         {QStringLiteral("aka"), [&] {
                                              QStringList names;
                                              for (const RoonObject *o : g.resolveItems(g.object(p->ref(QStringLiteral("AlsoPerformedAs")))))
                                                  if (!o->str(QStringLiteral("Name")).isEmpty())
                                                      names << performerName(*o);
                                              return names.join(QStringLiteral(", "));
                                          }()},
                                         {QStringLiteral("memberOf"), [&] {
                                              QVariantList rows;
                                              for (const RoonObject *o : g.resolveItems(g.object(p->ref(QStringLiteral("MemberOf")))))
                                                  if (!o->str(QStringLiteral("Name")).isEmpty())
                                                      rows << QVariantMap{{QStringLiteral("key"), QString::number(o->field(QStringLiteral("PerformerId")).toULongLong())},
                                                                          {QStringLiteral("name"), performerName(*o)}};
                                              return rows;
                                          }()},
                                         {QStringLiteral("links"), [&] {
                                              QVariantList rows;
                                              const RoonObject *l = g.object(p->ref(QStringLiteral("RelatedUrls")));
                                              for (const QVariant &u : l ? l->items : QVariantList{}) {
                                                  const QString url = u.toMap().isEmpty() ? u.toString() : u.toMap().value(QStringLiteral("Url")).toString();
                                                  if (url.startsWith(QLatin1String("http")))
                                                      rows << url;
                                              }
                                              return rows;
                                          }()},
                                         {QStringLiteral("genres"), [&] {
                                              QStringList rows;
                                              const RoonObject *gl = g.object(p->ref(QStringLiteral("Genres")));
                                              for (const QVariant &gv : gl ? gl->items : QVariantList{}) {
                                                  const QString s = gv.toString().trimmed();
                                                  if (!s.isEmpty() && !rows.contains(s))
                                                      rows << s;
                                              }
                                              return rows;
                                          }()}};
                sink(head);
                // Done once the Photo's Image object has landed (or there is none), picture or not.
                const RoonObject *photo = g.object(p->ref(QStringLiteral("Photo")));
                return !image.isEmpty() || !p->ref(QStringLiteral("Photo")) || (photo && !photo->str(QStringLiteral("Url")).isEmpty());
            };
            if (!fill()) {
                auto *conn = new QMetaObject::Connection;
                *conn = connect(&self->m_session->graph(), &ObjectGraph::flushed, self.data(), [fill, conn] {
                    if (fill()) {
                        QObject::disconnect(*conn);
                        delete conn;
                    }
                });
            }
        }, 15000);
    }, 15000);
}

// An Album's review: GetLocalizedEntityText(ExternalAlbumId, AlbumId, "review") with the album-kind
// editorial sources in her order. false = no external id (yet), nothing was asked.
bool LiveSource::albumReview(const RoonObject &album, std::function<void(const QVariantList &)> done)
{
    const QByteArray external = album.field(QStringLiteral("ExternalAlbumId")).toByteArray();
    if (external.isEmpty())
        return false;
    QStringList sources;
    for (const QString &src : m_roon->editorialSources())
        if (src.startsWith(QLatin1String("Wikipedia:")) || src.startsWith(QLatin1String("Rovi-albums:")))
            sources << src;
    entityText(external, album.field(QStringLiteral("AlbumId")).toULongLong(), QStringLiteral("review"), sources, std::move(done));
    return true;
}

// Run ask() now and after each FLUSH until it reports done (at most `tries` times).
void LiveSource::untilDone(std::function<bool()> ask, int tries)
{
    if (ask())
        return;
    auto *conn = new QMetaObject::Connection;
    auto *left = new int(tries);
    *conn = connect(&m_session->graph(), &ObjectGraph::flushed, this, [ask, conn, left] {
        if (ask() || --*left <= 0) {
            QObject::disconnect(*conn);
            delete conn;
            delete left;
        }
    });
}

void LiveSource::setNowPlayingDetails(bool on)
{
    m_npDetails = on;
    if (on)
        followZone();
}

// Now Playing's Artist photo / Bio (the artist head), Review (the album's) and Composition
// (the work's description) for what plays. Read-only calls only.
void LiveSource::loadNowPlayingDetails(quint64 track, const QString &artistKey)
{
    QPointer<LiveSource> self(this);
    const quint64 library = m_session->serviceOid(QStringLiteral("Library"));
    if (artistKey != m_roon->nowPlayingArtist().value(QStringLiteral("key")).toString()) {
        for (quint64 o : std::as_const(m_npArtistRetained))
            m_session->release(o);
        m_npArtistRetained.clear();
        m_roon->setNowPlayingArtist(artistKey.isEmpty() ? QVariantMap() : QVariantMap{{QStringLiteral("key"), artistKey}});
        if (!artistKey.isEmpty()) {
            auto wanted = [self, artistKey] { return self && self->m_roon->nowPlayingArtist().value(QStringLiteral("key")) == artistKey; };
            fetchArtistHead(artistKey, wanted, [](quint64) {}, [self, wanted](const QVariantMap &add) {
                if (!wanted())
                    return;
                QVariantMap a = self->m_roon->nowPlayingArtist();
                for (auto it = add.cbegin(); it != add.cend(); ++it)
                    a.insert(it.key(), it.value());
                self->m_roon->setNowPlayingArtist(a);
            }, [self](quint64 oid) {
                if (self)
                    self->m_npArtistRetained << oid;
            });
        }
    }
    if (track == m_npDetailsTrack)
        return;
    for (quint64 o : std::as_const(m_npTrackRetained))
        m_session->release(o);
    m_npTrackRetained.clear();
    m_npExtra.clear();
    m_npDetailsTrack = track;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *t = g.object(track);
    if (!t)
        return;
    auto put = [self, track](const QString &k, const QVariant &v) {
        if (!self || self->m_npDetailsTrack != track)
            return;
        self->m_npExtra.insert(k, v);
        QVariantMap info = self->m_roon->nowPlayingInfo();
        info.insert(k, v);
        self->m_roon->setNowPlayingInfo(info);
    };
    // Library::<method>(<arg> lite, cb<full>) -> retain the full object, then ask(oid) on FLUSHes.
    auto full = [self, track, library](const QString &method, const QString &argType, const QString &ret, quint64 lite,
                                       std::function<bool(quint64)> ask) {
        self->m_session->call(library, QStringLiteral("Library"), method, {argType, ret}, Args().ref(lite).data(),
                              [self, track, ask](const CallResult &r) {
            if (!self || !r.success || self->m_npDetailsTrack != track)
                return;
            const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
            if (v.metaType() != QMetaType::fromType<ObjRef>())
                return;
            const quint64 oid = v.value<ObjRef>().oid;
            self->m_session->retain(oid);
            self->m_npTrackRetained << oid;
            self->untilDone([self, track, ask, oid] { return !self || self->m_npDetailsTrack != track || ask(oid); }, 10);
        }, 15000);
    };
    // Review: the album page's path (GetAlbum -> Album.ExternalAlbumId -> "review").
    if (const RoonObject *album = g.object(t->ref(QStringLiteral("Album"))))
        full(QStringLiteral("GetAlbum"), QStringLiteral("AlbumBase"), QStringLiteral("ResultCallback<Album>"), album->oid, [self, put](quint64 oid) {
            const RoonObject *al = self->m_session->graph().object(oid);
            return al && self->albumReview(*al, [put](const QVariantList &texts) { put(QStringLiteral("review"), texts); });
        });
    // Composition: TrackLite.Performance -> PerformanceLite.Work -> GetWork(WorkBase) -> Work
    // {ExternalWorkId, WorkId} -> GetLocalizedEntityText(..., "description", sources), as Roon's
    // client asks (brooexposure_BROKERWork.method_get_localized_description, with every enabled
    // editorial source). From the decompiled client; not yet seen answered on the wire.
    const RoonObject *perf = g.object(t->ref(QStringLiteral("Performance")));
    if (const RoonObject *work = perf ? g.object(perf->ref(QStringLiteral("Work"))) : nullptr) {
        const QString title = work->str(QStringLiteral("Title"));
        full(QStringLiteral("GetWork"), QStringLiteral("WorkBase"), QStringLiteral("ResultCallback<Work>"), work->oid, [self, put, title](quint64 oid) {
            const RoonObject *w = self->m_session->graph().object(oid);
            const QByteArray external = w ? w->field(QStringLiteral("ExternalWorkId")).toByteArray() : QByteArray();
            if (external.isEmpty())
                return false;
            self->entityText(external, w->field(QStringLiteral("WorkId")).toULongLong(), QStringLiteral("description"), self->m_roon->editorialSources(),
                             [put, title](const QVariantList &texts) {
                if (!texts.isEmpty())
                    put(QStringLiteral("composition"), QVariantMap{{QStringLiteral("title"), title}, {QStringLiteral("texts"), texts}});
            });
            return true;
        });
    }
}

void LiveSource::trackAction(quint64 oid, const QString &action)
{
    const ObjectGraph &g = m_session->graph();
    const RoonObject *t = g.object(oid);
    if (!t) {
        m_roon->notify(QStringLiteral("That track isn't loaded any more; open it again."));
        return;
    }
    const QString title = t->str(QStringLiteral("Title"));
    const quint64 library = m_session->serviceOid(QStringLiteral("Library"));
    QPointer<LiveSource> self(this);
    auto done = [self](const QString &ok, const QString &failed) {
        return [self, ok, failed](const CallResult &r) {
            if (self)
                self->m_roon->notify(r.success ? ok : failed.arg(r.status));
        };
    };

    if (action == QLatin1String("menu")) {
        itemMenu(QStringLiteral("track"), oid, {});
        return;
    }
    if (action == QLatin1String("now") || action == QLatin1String("next") || action == QLatin1String("queue")) {
        play(QStringLiteral("PlayTrack"), {QStringLiteral("TrackBase")}, Args().ref(oid).data(), action, title);
        return;
    }
    if (action == QLatin1String("radio")) {
        const RoonObject *zone = internalZone();
        if (!zone) {
            m_roon->notify(QStringLiteral("Couldn't start radio: pick a zone first."));
            return;
        }
        const QByteArray swim = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.SwimParameters"),
                                            {{QStringLiteral("Tracks"), refListMember({oid})}});
        m_session->call(m_session->serviceOid(QStringLiteral("Transport")), QStringLiteral("Transport"), QStringLiteral("PlaySwim"),
                        {QStringLiteral("Zone"), QStringLiteral("Sooid"), QStringLiteral("SwimParameters"), QStringLiteral("ResultCallback<PlayFeedback>")},
                        Args().ref(zone->oid).sooid(m_session->profileId()).data() + swim,
                        [self, title](const CallResult &r) {
            if (self && !r.success)
                self->m_roon->notify(QStringLiteral("Roon couldn't start radio from %1 (%2).").arg(title, r.status));
        }, 15000);
        return;
    }
    if (action == QLatin1String("favorite") || action == QLatin1String("unfavorite")) {
        // FavoriteOrBan(Sooid, IEnumerable<TrackBase>, FavoriteBanState) with a TrackLink
        // {TrackId, Broker, Source} per item, as deep-roon's working roon_favorite sends it.
        QList<std::pair<QString, QVariant>> link{{QStringLiteral("TrackId"), t->field(QStringLiteral("TrackId"))},
                                                 {QStringLiteral("Broker"), m_session->serviceOid(QStringLiteral("Broker"))}};
        if (t->fields.contains(QStringLiteral("Source")))
            link.append({QStringLiteral("Source"), t->field(QStringLiteral("Source"))});
        const QByteArray item = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.TrackLink"), link);
        const bool on = action == QLatin1String("favorite");
        m_session->call(library, QStringLiteral("Library"), QStringLiteral("FavoriteOrBan"),
                        {QStringLiteral("Sooid"), QStringLiteral("IEnumerable<TrackBase>"), QStringLiteral("FavoriteBanState"), QStringLiteral("ResultCallback")},
                        Args().sooid(m_session->profileId()).collection({item}).enumValue(on ? 1 : 0).data(),
                        [self, oid, on, title](const CallResult &r) {
            if (!self)
                return;
            if (!r.success) {
                self->m_roon->notify(QStringLiteral("Roon didn't change the heart (%1).").arg(r.status));
                return;
            }
            const QString oidStr = QString::number(oid);
            // Update the heart in the open album's track list (flat rows and work-grouped rows).
            QVariantMap al = self->m_roon->album();
            QVariantList tracks = al.value(QStringLiteral("tracks")).toList();
            bool alChanged = false;
            for (QVariant &tv : tracks) {
                QVariantMap tm = tv.toMap();
                if (tm.value(QStringLiteral("oid")).toString() == oidStr) {
                    tm.insert(QStringLiteral("favorite"), on);
                    tv = tm;
                    alChanged = true;
                } else if (tm.contains(QStringLiteral("rows"))) {
                    QVariantList rows = tm.value(QStringLiteral("rows")).toList();
                    bool groupChanged = false;
                    for (QVariant &rv : rows) {
                        QVariantMap rm = rv.toMap();
                        if (rm.value(QStringLiteral("oid")).toString() == oidStr) {
                            rm.insert(QStringLiteral("favorite"), on);
                            rv = rm;
                            groupChanged = true;
                        }
                    }
                    if (groupChanged) {
                        tm.insert(QStringLiteral("rows"), rows);
                        tv = tm;
                        alChanged = true;
                    }
                }
            }
            if (alChanged) {
                al.insert(QStringLiteral("tracks"), tracks);
                self->m_roon->setAlbum(al);
            }
            // Update the heart on Now Playing if this is the playing track.
            QVariantMap np = self->m_roon->nowPlayingInfo();
            if (np.value(QStringLiteral("oid")).toString() == oidStr || (self->m_lyricsTrack && self->m_lyricsTrack == oid)) {
                np.insert(QStringLiteral("favorite"), on);
                self->m_roon->setNowPlayingInfo(np);
            }
            self->m_roon->notify(on ? QStringLiteral("Added %1 to favourites.").arg(title)
                                    : QStringLiteral("Removed %1 from favourites.").arg(title));
        }, 15000);
        return;
    }
    if (action == QLatin1String("listenLater")) {
        // SetListenLaterState(Sooid, TrackBase, ListenLaterState Pending = 1)
        m_session->call(library, QStringLiteral("Library"), QStringLiteral("SetListenLaterState"),
                        {QStringLiteral("Sooid"), QStringLiteral("TrackBase"), QStringLiteral("ListenLaterState"), QStringLiteral("ResultCallback")},
                        Args().sooid(m_session->profileId()).ref(oid).enumValue(1).data(),
                        done(QStringLiteral("Added %1 to Listen Later.").arg(title), QStringLiteral("Roon didn't add it to Listen Later (%1).")), 15000);
        return;
    }
    if (action == QLatin1String("lyrics")) {
        m_session->call(library, QStringLiteral("Library"), QStringLiteral("GetLyrics"),
                        {QStringLiteral("TrackBase"), QStringLiteral("ResultCallback<Lyrics>")}, Args().ref(oid).data(),
                        [self, title](const CallResult &r) {
            if (!self)
                return;
            if (!r.success) {
                self->m_roon->notify(QStringLiteral("Roon has no lyrics for %1.").arg(title));
                return;
            }
            const QVariantMap m = self->m_session->graph().decodeReturnValue(r.payload).toMap();
            QString text = m.value(QStringLiteral("Text")).toString();
            if (text.isEmpty()) {   // only timed lyrics: drop the [mm:ss.xx] stamps
                static const QRegularExpression stamp(QStringLiteral("\\[[0-9:.]+\\]"));
                text = m.value(QStringLiteral("LRC")).toString().remove(stamp).trimmed();
            }
            self->m_roon->setTrackSheet({{QStringLiteral("kind"), QStringLiteral("lyrics")}, {QStringLiteral("title"), title}, {QStringLiteral("text"), text},
                                         {QStringLiteral("footer"), m.value(QStringLiteral("Author")).toString()}});
        }, 15000);
        return;
    }
    if (action == QLatin1String("credits")) {
        QVariantList credits;
        if (const RoonObject *list = g.object(t->ref(QStringLiteral("Credits"))))
            for (const QVariant &item : list->items) {
                const QVariantMap c = item.toMap();
                const RoonObject *p = g.object(c.value(QStringLiteral("Performer")).value<ObjRef>().oid);
                if (!p)
                    continue;
                credits.append(QVariantMap{{QStringLiteral("key"), QString::number(p->field(QStringLiteral("PerformerId")).toULongLong())},
                                           {QStringLiteral("name"), performerName(*p)},
                                           {QStringLiteral("role"), c.value(QStringLiteral("Role")).toString()}});
            }
        m_roon->setTrackSheet({{QStringLiteral("kind"), QStringLiteral("credits")}, {QStringLiteral("title"), title}, {QStringLiteral("credits"), credits}});
        return;
    }
}

// Queue::GetItems(ResultCallback<IList<TransportItem>>) on the zone's Queue object
// (deep-roon zones.ts): int + flexInt(n) + n flexLong oids; CurrentItemIndex on the Queue.
void LiveSource::oneBox(const QString &method, const QString &argType, quint64 target, const QString &ret, OneBoxRead read,
                        std::function<void(const QVariantMap &)> apply)
{
    oneBoxCall(method, {argType, QStringLiteral("Sooid"), ret}, Args().ref(target).sooid(m_session->profileId()).data(), read, apply);
}

void LiveSource::oneBoxCall(const QString &method, const QStringList &types, const QByteArray &args, OneBoxRead read,
                            std::function<void(const QVariantMap &)> apply)
{
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), method, types,
                    args, [self, read, apply](const CallResult &r) {
        if (!self || !r.success)
            return;
        const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
        if (v.metaType() == QMetaType::fromType<ObjRef>())
            self->m_session->retain(v.value<ObjRef>().oid);
        else
            for (const QVariant &f : v.toMap())
                if (f.metaType() == QMetaType::fromType<ObjRef>())
                    self->m_session->retain(f.value<ObjRef>().oid);
        auto fill = [self, read, apply, v] {
            bool complete = true;
            apply(read(self->m_session->graph(), v, &complete));
            return complete;
        };
        if (!fill()) {
            auto *conn = new QMetaObject::Connection;
            auto *tries = new int(0);
            *conn = connect(&self->m_session->graph(), &ObjectGraph::flushed, self.data(), [fill, conn, tries] {
                if (fill() || ++*tries > 20) {
                    QObject::disconnect(*conn);
                    delete conn;
                    delete tries;
                }
            });
        }
    }, 20000);
}

void LiveSource::entityText(const QByteArray &external, quint64 id, const QString &kind, const QStringList &sources,
                            std::function<void(const QVariantList &)> done)
{
    QList<QByteArray> list;
    for (const QString &src : sources)
        list << Args().str(src).data();
    const QHash<QString, QString> names = m_roon->editorialSourceNames();
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetLocalizedEntityText"),
                    {QStringLiteral("Sooid?"), QStringLiteral("long"), QStringLiteral("string"), QStringLiteral("IList<string>"),
                     QStringLiteral("ResultCallback<LocalizedDescriptionContainer>")},
                    Args().sooid(external).int64(qint64(id)).str(kind).collection(list).data(),
                    [self, sources, names, done](const CallResult &r) {
        if (!self || !r.success)
            return;
        const ObjectGraph &g = self->m_session->graph();
        // LocalizedDescriptionContainer comes inline: {Blobs: @list, Images}; the blobs are inline
        // LocalizedDescriptionText {Language, Source, SourceUrl, Text (markdown)}.
        const QVariant v = g.decodeReturnValue(r.payload);
        quint64 blobs = 0;
        if (v.metaType() == QMetaType::fromType<ObjRef>()) {
            if (const RoonObject *c = g.object(v.value<ObjRef>().oid))
                blobs = c->ref(QStringLiteral("Blobs"));
        } else {
            blobs = v.toMap().value(QStringLiteral("Blobs")).value<ObjRef>().oid;
        }
        QList<std::pair<int, QVariantMap>> ranked;
        const RoonObject *listObj = g.object(blobs);
        for (const QVariant &item : listObj ? listObj->items : QVariantList{}) {
            const QVariantMap b = item.toMap();
            const QString text = b.value(QStringLiteral("Text")).toString().trimmed();
            if (text.isEmpty())
                continue;
            const QString src = b.value(QStringLiteral("Source")).toString();
            const QString lang = b.value(QStringLiteral("Language")).toString();
            const QString id = src + QLatin1Char(':') + lang;
            int rank = sources.indexOf(id);
            for (int i = 0; rank < 0 && i < sources.size(); ++i)   // Rovi-* sources answer as e.g. "Rovi"
                if (sources[i].startsWith(src) && sources[i].endsWith(QLatin1Char(':') + lang))
                    rank = i;
            QString name = names.value(rank >= 0 ? sources[rank] : id);
            if (name.isEmpty())
                name = src.startsWith(QLatin1String("Rovi")) ? QStringLiteral("TiVo") : id;
            ranked.append({rank < 0 ? 1000 : rank,
                           {{QStringLiteral("text"), markdownCredits(text)}, {QStringLiteral("source"), name},
                            {QStringLiteral("url"), b.value(QStringLiteral("SourceUrl"))}, {QStringLiteral("author"), b.value(QStringLiteral("Author"))}}});
        }
        std::stable_sort(ranked.begin(), ranked.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        QVariantList out;
        for (const auto &e : ranked)
            out << e.second;
        done(out);
    }, 15000);
}

void LiveSource::untilComplete(std::function<bool()> fill, int maxTries)
{
    if (fill())
        return;
    auto *conn = new QMetaObject::Connection;
    auto *tries = new int(0);
    *conn = connect(&m_session->graph(), &ObjectGraph::flushed, this, [fill, conn, tries, maxTries] {
        if (fill() || ++*tries > maxTries) {
            QObject::disconnect(*conn);
            delete conn;
            delete tries;
        }
    });
}

void LiveSource::mergeWork(int seq, const QVariantMap &add)
{
    if (seq != m_workSeq)
        return;
    QVariantMap w = m_roon->work();
    for (auto it = add.cbegin(); it != add.cend(); ++it)
        w.insert(it.key(), it.value());
    m_roon->setWork(w);
}

void LiveSource::openWork(const QString &key)
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        // Opened before the Core answered (a bookmark at startup): onReady asks again.
        m_roon->setWork({{QStringLiteral("key"), key}, {QStringLiteral("loading"), true}});
        return;
    }
    for (quint64 o : {m_workOid, m_workFull, m_workBrowser})
        if (o)
            m_session->release(o);
    m_workOid = m_workFull = m_workBrowser = 0;
    m_workCounted = false;
    const int seq = ++m_workSeq;
    // Roon's defaults: Recordings view, by popularity, only complete recordings.
    m_roon->setWork({{QStringLiteral("key"), key},
                     {QStringLiteral("view"), QVariantMap{{QStringLiteral("view"), QStringLiteral("recordings")},
                                                          {QStringLiteral("ordering"), QStringLiteral("Popularity")},
                                                          {QStringLiteral("complete"), true}}},
                     {QStringLiteral("loading"), true}});
    QPointer<LiveSource> self(this);
    const quint64 library = m_session->serviceOid(QStringLiteral("Library"));
    // Library::GetWorkLite(long, ResultCallback<WorkLite>): library and streaming WorkIds both answer
    // (probed: 1724334 library, 789116 streaming-only).
    m_session->call(library, QStringLiteral("Library"), QStringLiteral("GetWorkLite"),
                    {QStringLiteral("long"), QStringLiteral("ResultCallback<WorkLite>")}, Args().int64(key.toLongLong()).data(),
                    [self, seq, key, library](const CallResult &r) {
        if (!self || seq != self->m_workSeq)
            return;
        const QVariant v = r.success ? self->m_session->graph().decodeReturnValue(r.payload) : QVariant();
        if (v.metaType() != QMetaType::fromType<ObjRef>()) {
            self->mergeWork(seq, {{QStringLiteral("loading"), false}, {QStringLiteral("error"), QStringLiteral("Roon doesn't know this composition.")}});
            return;
        }
        const quint64 lite = v.value<ObjRef>().oid;
        self->m_workOid = lite;
        self->m_session->retain(lite);
        // Header: year, title, composers, meta (period, form, length), heart.
        self->untilComplete([self, seq, lite] {
            if (!self || seq != self->m_workSeq)
                return true;
            const ObjectGraph &g = self->m_session->graph();
            const RoonObject *w = g.object(lite);
            if (!w || w->str(QStringLiteral("Title")).isEmpty())
                return false;
            QVariantMap card = workCard(g, *w);
            bool complete = true;
            if (const RoonObject *cl = g.object(w->ref(QStringLiteral("Composers"))))
                complete = card.value(QStringLiteral("composers")).toList().size() >= cl->items.size();
            const int length = w->field(QStringLiteral("LengthSeconds")).toInt();
            self->mergeWork(seq, {{QStringLiteral("title"), card.value(QStringLiteral("title"))},
                                  {QStringLiteral("year"), card.value(QStringLiteral("years"))},
                                  {QStringLiteral("composers"), card.value(QStringLiteral("composers"))},
                                  {QStringLiteral("period"), card.value(QStringLiteral("period"))},
                                  {QStringLiteral("form"), card.value(QStringLiteral("form"))},
                                  {QStringLiteral("minutes"), length > 0 ? qMax(1, qRound(length / 60.0)) : 0},
                                  {QStringLiteral("image"), card.value(QStringLiteral("image"))},
                                  {QStringLiteral("blurb"), card.value(QStringLiteral("description"))},
                                  {QStringLiteral("favorite"), profileFlag(w->field(QStringLiteral("IsFavorite")), self->m_session->profileId())}});
            return complete;
        });
        // Description: GetWork(WorkBase) carries ExternalWorkId for GetLocalizedEntityText(..., "description", ...)
        // with the composition sources in her order (Wikipedia:*, Rovi-compositions:*; deep-roon's work recipe).
        self->m_session->call(library, QStringLiteral("Library"), QStringLiteral("GetWork"),
                              {QStringLiteral("WorkBase"), QStringLiteral("ResultCallback<Work>")}, Args().ref(lite).data(),
                              [self, seq, key](const CallResult &r2) {
            if (!self || seq != self->m_workSeq || !r2.success)
                return;
            const QVariant fv = self->m_session->graph().decodeReturnValue(r2.payload);
            if (fv.metaType() != QMetaType::fromType<ObjRef>())
                return;
            const quint64 full = fv.value<ObjRef>().oid;
            self->m_workFull = full;
            self->m_session->retain(full);
            QStringList sources;
            for (const QString &src : self->m_roon->editorialSources())
                if (src.startsWith(QLatin1String("Wikipedia:")) || src.startsWith(QLatin1String("Rovi-compositions:")))
                    sources << src;
            self->untilComplete([self, seq, key, full, sources] {
                if (!self || seq != self->m_workSeq)
                    return true;
                const RoonObject *w = self->m_session->graph().object(full);
                const QByteArray external = w ? w->field(QStringLiteral("ExternalWorkId")).toByteArray() : QByteArray();
                if (external.isEmpty())
                    return false;
                self->entityText(external, key.toULongLong(), QStringLiteral("description"), sources, [self, seq](const QVariantList &texts) {
                    if (self)
                        self->mergeWork(seq, {{QStringLiteral("texts"), texts}});
                });
                return true;
            }, 10);
        }, 15000);
        // Work OneBoxes (Library::GetOneBoxWork*(WorkLite, Sooid, ...), probed on Je te veux):
        // Top performers, and "Popular <form>s by <composer>" (GetOneBoxWorkMoreForm -> OneBox_WorksByForm).
        auto apply = [self, seq](const QVariantMap &add) {
            if (self)
                self->mergeWork(seq, add);
        };
        self->oneBox(QStringLiteral("GetOneBoxWorkTopPerformers"), QStringLiteral("WorkLite"), lite,
                     QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>"),
                     [](const ObjectGraph &g, const QVariant &v, bool *complete) {
            return QVariantMap{{QStringLiteral("topPerformers"), peopleIn(g, v.value<ObjRef>().oid, complete)}};
        }, apply);
        self->oneBox(QStringLiteral("GetOneBoxWorkMoreForm"), QStringLiteral("WorkLite"), lite, QStringLiteral("ResultCallback<OneBox_WorksByForm>"),
                     [key](const ObjectGraph &g, const QVariant &v, bool *complete) {
            const QVariantMap m = v.toMap();
            QVariantList works;
            for (const RoonObject *w : g.resolveItems(g.object(m.value(QStringLiteral("Works")).value<ObjRef>().oid))) {
                if (w->str(QStringLiteral("Title")).isEmpty()) {
                    *complete = false;
                    continue;
                }
                QVariantMap card = workCard(g, *w);
                if (card.value(QStringLiteral("key")).toString() != key)
                    works << card;
            }
            return QVariantMap{{QStringLiteral("moreForm"), QVariantMap{{QStringLiteral("form"), m.value(QStringLiteral("Form"))}, {QStringLiteral("works"), works}}}};
        }, apply);
        self->loadWorkBrowser();
    }, 15000);
}

// All recordings. Recordings view: BrowseWorkTracks(Profile, WorkLite, TrackBrowserSpec) -> WorkTracksBrowser
// {Groups: [WorkTracksGroup {IsCompletePerformance, Items: [TrackBrowserItem {Track}]}], FilterInfo};
// Albums view: BrowseWorkAlbums(Profile, WorkLite, AlbumBrowserSpec) -> WorkAlbumsBrowser {Items: [AlbumBrowserItem {Album}]}.
// Orderings from the Core's TrackOrderingFactory (Popularity, Date, ReleaseDate, AlbumTitle) and
// AlbumOrderingFactory (Popularity, ReleaseDate, Title); null ascending = the Core's default direction.
void LiveSource::loadWorkBrowser()
{
    if (!m_session || !m_workOid)
        return;
    if (m_workBrowser)
        m_session->release(m_workBrowser);
    m_workBrowser = 0;
    m_workLoaded = 0;
    const int seq = m_workSeq;
    const int bseq = ++m_workBrowserSeq;
    const QVariantMap view = m_roon->work().value(QStringLiteral("view")).toMap();
    const bool albums = view.value(QStringLiteral("view")).toString() == QLatin1String("albums");
    mergeWork(seq, {{QStringLiteral("rows"), QVariantList{}}, {QStringLiteral("albums"), QVariantList{}},
                    {QStringLiteral("total"), -1}, {QStringLiteral("loading"), true}});
    Remoting &rem = m_session->remoting();
    QList<std::pair<QString, QVariant>> filter;
    if (!view.value(QStringLiteral("text")).toString().isEmpty())
        filter.append({QStringLiteral("TextFilter"), view.value(QStringLiteral("text")).toString()});
    if (view.value(QStringLiteral("library")).toBool())
        filter.append({QStringLiteral("RequireInLibrary"), true});
    if (view.value(QStringLiteral("favorites")).toBool())
        filter.append({QStringLiteral("RequireIsFavorite"), true});
    QList<std::pair<QString, QVariant>> spec{{QStringLiteral("UiLanguage"), QStringLiteral("en")},
                                             {QStringLiteral("Ordering"), view.value(QStringLiteral("ordering"), QStringLiteral("Popularity"))}};
    if (view.contains(QStringLiteral("ascending")) && !view.value(QStringLiteral("ascending")).isNull())
        spec.append({QStringLiteral("OrderingIsAscending"), view.value(QStringLiteral("ascending")).toBool()});
    QString method, specType, ret;
    if (albums) {
        spec.append({QStringLiteral("DiscographyVersion"), 1});
        spec.append({QStringLiteral("Filter"), buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.AlbumBrowserFilter"), filter)});
        method = QStringLiteral("BrowseWorkAlbums");
        specType = QStringLiteral("AlbumBrowserSpec");
        ret = QStringLiteral("ResultCallback<WorkAlbumsBrowser>");
    } else {
        if (view.value(QStringLiteral("complete"), true).toBool())
            filter.append({QStringLiteral("RequireIsCompletePerformance"), true});
        spec.append({QStringLiteral("Filter"), buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.TrackBrowserFilter"), filter)});
        method = QStringLiteral("BrowseWorkTracks");
        specType = QStringLiteral("TrackBrowserSpec");
        ret = QStringLiteral("ResultCallback<WorkTracksBrowser>");
    }
    const QByteArray specBytes = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.") + specType, spec);
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), method,
                    {QStringLiteral("Profile"), QStringLiteral("WorkLite"), specType, ret},
                    Args().ref(profileObjectOid()).ref(m_workOid).raw(specBytes).data(), [self, seq, bseq, albums](const CallResult &r) {
        if (!self || seq != self->m_workSeq || bseq != self->m_workBrowserSeq)
            return;
        const QVariant v = r.success ? self->m_session->graph().decodeReturnValue(r.payload) : QVariant();
        if (v.metaType() != QMetaType::fromType<ObjRef>()) {
            self->mergeWork(seq, {{QStringLiteral("loading"), false}, {QStringLiteral("total"), 0}});
            return;
        }
        const quint64 browser = v.value<ObjRef>().oid;
        self->m_workBrowser = browser;
        self->m_session->retain(browser);
        self->untilComplete([self, seq, bseq, browser, albums] {
            if (!self || seq != self->m_workSeq || bseq != self->m_workBrowserSeq)
                return true;
            const ObjectGraph &g = self->m_session->graph();
            const RoonObject *b = g.object(browser);
            const RoonObject *list = b ? g.object(b->ref(albums ? QStringLiteral("Items") : QStringLiteral("Groups"))) : nullptr;
            if (!list)
                return false;
            QVariantMap add{{QStringLiteral("total"), int(list->items.size())}};
            if (!albums && !self->m_workCounted) {
                // Roon's header "66 recordings" = this default browser's groups (probed: 66 on Je te veux),
                // and its one instrumentation ("Mixed Duet") is the TrackBrowserFilterInfo histogram's.
                self->m_workCounted = true;
                add.insert(QStringLiteral("recordings"), int(list->items.size()));
                if (const RoonObject *fi = g.object(b->ref(QStringLiteral("FilterInfo"))))
                    if (const RoonObject *ins = g.object(fi->ref(QStringLiteral("Instrumentations"))))
                        if (ins->items.size() == 1)
                            add.insert(QStringLiteral("instrumentation"), ins->items.first().toMap().value(QStringLiteral("Value")));
            }
            self->mergeWork(seq, add);
            self->moreWork();
            return true;
        });
    }, 20000);
}

// The next window of All recordings: WorkTracksGroup::Load(int, int, ResultCallback) per group
// (the client loads each group's tracks the same way), WorkAlbumsBrowser::Load(int, int, ResultCallback).
void LiveSource::moreWork()
{
    if (!m_session || !m_workBrowser)
        return;
    const int seq = m_workSeq, bseq = m_workBrowserSeq;
    const quint64 browser = m_workBrowser;
    const bool albums = m_roon->work().value(QStringLiteral("view")).toMap().value(QStringLiteral("view")).toString() == QLatin1String("albums");
    const ObjectGraph &g = m_session->graph();
    const RoonObject *b = g.object(browser);
    const RoonObject *list = b ? g.object(b->ref(albums ? QStringLiteral("Items") : QStringLiteral("Groups"))) : nullptr;
    if (!list)
        return;
    const int total = int(list->items.size());
    const int from = m_workLoaded;
    const int to = qMin(total, from + (albums ? 40 : 24));
    if (from >= to) {
        mergeWork(seq, {{QStringLiteral("loading"), false}});
        return;
    }
    m_workLoaded = to;
    if (albums) {
        m_session->call(browser, QStringLiteral("WorkAlbumsBrowser"), QStringLiteral("Load"),
                        {QStringLiteral("int"), QStringLiteral("int"), QStringLiteral("ResultCallback")},
                        Args().integer(from).integer(to - from).data(), [](const CallResult &) {}, 20000);
    } else {
        const QList<const RoonObject *> groups = g.resolveItems(list);
        for (int i = from; i < to && i < groups.size(); ++i) {
            const RoonObject *il = g.object(groups[i]->ref(QStringLiteral("Items")));
            m_session->call(groups[i]->oid, QStringLiteral("WorkTracksGroup"), QStringLiteral("Load"),
                            {QStringLiteral("int"), QStringLiteral("int"), QStringLiteral("ResultCallback")},
                            Args().integer(0).integer(il ? qMax<int>(int(il->items.size()), 1) : 50).data(), [](const CallResult &) {}, 20000);
        }
    }
    QPointer<LiveSource> self(this);
    untilComplete([self, seq, bseq, browser, albums] {
        if (!self || seq != self->m_workSeq || bseq != self->m_workBrowserSeq)
            return true;
        const ObjectGraph &g = self->m_session->graph();
        const RoonObject *b = g.object(browser);
        const RoonObject *list = b ? g.object(b->ref(albums ? QStringLiteral("Items") : QStringLiteral("Groups"))) : nullptr;
        if (!list)
            return false;
        const QList<const RoonObject *> items = g.resolveItems(list);
        const QString workTitle = self->m_roon->work().value(QStringLiteral("title")).toString();
        bool complete = true;
        QVariantList rows;
        for (int i = 0; i < self->m_workLoaded && i < items.size(); ++i) {
            if (albums) {
                const RoonObject *al = g.object(items[i]->ref(QStringLiteral("Album")));
                if (!al || al->str(QStringLiteral("Title")).isEmpty()) {
                    complete = false;
                    break;   // keep Roon's order: show rows up to the first one still loading
                }
                QVariantMap row = albumRow(g, *al);
                const Ymd rd = ymdOf(al->field(QStringLiteral("OriginalReleaseDate")));
                const Ymd rr = rd.y > 0 ? rd : ymdOf(al->field(QStringLiteral("ReleaseDate")));
                row.insert(QStringLiteral("year"), rr.y > 0 ? QString::number(rr.y) : QString());
                rows << row;
            } else {
                QVariantMap row = recordingRow(g, *items[i], workTitle, &complete);
                // Only where the Core knows of complete ones; a pop song's recordings aren't partial.
                const RoonObject *info = g.object(b->ref(QStringLiteral("FilterInfo")));
                if (!info || info->field(QStringLiteral("IsCompletePerformanceCount")).toInt() <= 0)
                    row.insert(QStringLiteral("complete"), true);
                if (!complete)
                    break;
                row.insert(QStringLiteral("index"), i);
                rows << row;
            }
        }
        self->mergeWork(seq, {{albums ? QStringLiteral("albums") : QStringLiteral("rows"), rows},
                              {QStringLiteral("loading"), !complete},
                              {QStringLiteral("more"), self->m_workLoaded < int(items.size())}});
        return complete;
    }, 40);
}

// COMPOSITIONS tab: BrowsePerformerWorks(Profile, PerformerLite, WorkBrowserSpec) -> PerformerWorksBrowser
// {Items: [WorkBrowserItem {Work}], FilterInfo {CatalogNumberingSystems, IsInLibraryCount, ...}}
// (probed on Satie: 160 works, 3 in the library). Orderings from the Core's WorkOrderingFactory:
// Popularity, CompositionDate, Title, CatalogNumber (+ CatalogNumberingSystem).
void LiveSource::loadArtistWorks()
{
    if (!m_session || !m_artistOid)
        return;
    if (m_artistWorksBrowser)
        m_session->release(m_artistWorksBrowser);
    m_artistWorksBrowser = 0;
    m_artistWorksLoaded = 0;
    const int seq = ++m_artistWorksSeq;
    const QString key = m_roon->artist().value(QStringLiteral("key")).toString();
    const QVariantMap view = m_roon->artist().value(QStringLiteral("worksView")).toMap();
    Remoting &rem = m_session->remoting();
    QList<std::pair<QString, QVariant>> filter;
    if (!view.value(QStringLiteral("text")).toString().isEmpty())
        filter.append({QStringLiteral("TextFilter"), view.value(QStringLiteral("text")).toString()});
    if (view.value(QStringLiteral("library")).toBool())
        filter.append({QStringLiteral("RequireInLibrary"), true});
    if (view.value(QStringLiteral("favorites")).toBool())
        filter.append({QStringLiteral("RequireIsFavorite"), true});
    QList<std::pair<QString, QVariant>> spec{{QStringLiteral("Ordering"), view.value(QStringLiteral("ordering"), QStringLiteral("Popularity"))},
                                             {QStringLiteral("Filter"), buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.WorkBrowserFilter"), filter)}};
    if (!view.value(QStringLiteral("catalog")).toString().isEmpty())
        spec.append({QStringLiteral("CatalogNumberingSystem"), view.value(QStringLiteral("catalog")).toString()});
    if (view.contains(QStringLiteral("ascending")) && !view.value(QStringLiteral("ascending")).isNull())
        spec.append({QStringLiteral("OrderingIsAscending"), view.value(QStringLiteral("ascending")).toBool()});
    QPointer<LiveSource> self(this);
    auto merge = [self, key](const QVariantMap &add) {
        if (!self || self->m_roon->artist().value(QStringLiteral("key")) != key)
            return;
        QVariantMap a = self->m_roon->artist();
        for (auto it = add.cbegin(); it != add.cend(); ++it)
            a.insert(it.key(), it.value());
        self->m_roon->setArtist(a);
    };
    merge({{QStringLiteral("worksLoading"), true}});
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("BrowsePerformerWorks"),
                    {QStringLiteral("Profile"), QStringLiteral("PerformerLite"), QStringLiteral("WorkBrowserSpec"), QStringLiteral("ResultCallback<PerformerWorksBrowser>")},
                    Args().ref(profileObjectOid()).ref(m_artistOid).raw(buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.WorkBrowserSpec"), spec)).data(),
                    [self, seq, merge](const CallResult &r) {
        if (!self || seq != self->m_artistWorksSeq)
            return;
        const QVariant v = r.success ? self->m_session->graph().decodeReturnValue(r.payload) : QVariant();
        if (v.metaType() != QMetaType::fromType<ObjRef>()) {
            merge({{QStringLiteral("worksLoading"), false}, {QStringLiteral("works"), QVariantList{}}, {QStringLiteral("worksTotal"), 0}});
            return;
        }
        const quint64 browser = v.value<ObjRef>().oid;
        self->m_artistWorksBrowser = browser;
        self->m_session->retain(browser);
        self->untilComplete([self, seq, browser, merge] {
            if (!self || seq != self->m_artistWorksSeq)
                return true;
            const ObjectGraph &g = self->m_session->graph();
            const RoonObject *b = g.object(browser);
            const RoonObject *items = b ? g.object(b->ref(QStringLiteral("Items"))) : nullptr;
            if (!items)
                return false;
            QVariantMap add{{QStringLiteral("worksTotal"), int(items->items.size())}, {QStringLiteral("works"), QVariantList{}}};
            // The tab exists once the performer has works at all (Roon: COMPOSITIONS next to DISCOGRAPHY).
            if (!items->items.isEmpty())
                add.insert(QStringLiteral("hasWorks"), true);
            if (const RoonObject *fi = g.object(b->ref(QStringLiteral("FilterInfo")))) {
                QStringList systems;
                if (const RoonObject *cs = g.object(fi->ref(QStringLiteral("CatalogNumberingSystems"))))
                    for (const QVariant &h : cs->items)
                        if (!h.toMap().value(QStringLiteral("Value")).toString().isEmpty())
                            systems << h.toMap().value(QStringLiteral("Value")).toString();
                add.insert(QStringLiteral("catalogSystems"), systems);
            }
            merge(add);
            self->moreArtistWorks();
            return true;
        });
    }, 20000);
}

// PerformerWorksBrowser::Load(int, int, ResultCallback), 40 works at a time.
void LiveSource::moreArtistWorks()
{
    if (!m_session || !m_artistWorksBrowser)
        return;
    const quint64 browser = m_artistWorksBrowser;
    const int seq = m_artistWorksSeq;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *b = g.object(browser);
    const RoonObject *items = b ? g.object(b->ref(QStringLiteral("Items"))) : nullptr;
    if (!items)
        return;
    const int from = m_artistWorksLoaded, to = qMin(int(items->items.size()), from + 40);
    const QString key = m_roon->artist().value(QStringLiteral("key")).toString();
    QPointer<LiveSource> self(this);
    auto merge = [self, key](const QVariantMap &add) {
        if (!self || self->m_roon->artist().value(QStringLiteral("key")) != key)
            return;
        QVariantMap a = self->m_roon->artist();
        for (auto it = add.cbegin(); it != add.cend(); ++it)
            a.insert(it.key(), it.value());
        self->m_roon->setArtist(a);
    };
    if (from >= to) {
        merge({{QStringLiteral("worksLoading"), false}, {QStringLiteral("worksMore"), false}});
        return;
    }
    m_artistWorksLoaded = to;
    m_session->call(browser, QStringLiteral("PerformerWorksBrowser"), QStringLiteral("Load"),
                    {QStringLiteral("int"), QStringLiteral("int"), QStringLiteral("ResultCallback")},
                    Args().integer(from).integer(to - from).data(), [](const CallResult &) {}, 20000);
    untilComplete([self, seq, browser, merge] {
        if (!self || seq != self->m_artistWorksSeq)
            return true;
        const ObjectGraph &g = self->m_session->graph();
        const RoonObject *b = g.object(browser);
        const QList<const RoonObject *> items = b ? g.resolveItems(g.object(b->ref(QStringLiteral("Items")))) : QList<const RoonObject *>{};
        bool complete = true;
        QVariantList rows;
        for (int i = 0; i < self->m_artistWorksLoaded && i < items.size(); ++i) {
            const RoonObject *w = g.object(items[i]->ref(QStringLiteral("Work")));
            if (!w || w->str(QStringLiteral("Title")).isEmpty()) {
                complete = false;
                break;
            }
            rows << workCard(g, *w);
        }
        merge({{QStringLiteral("works"), rows}, {QStringLiteral("worksLoading"), !complete},
               {QStringLiteral("worksMore"), self->m_artistWorksLoaded < int(items.size())}});
        return complete;
    }, 40);
}

// Composer overview (Roon's composer page, survey [N1]): Compositions in my library
// (BrowsePerformerWorks RequireInLibrary), Notable compositions (GetOneBoxComposerWorksByForm),
// Similar composers, Top conductors, Top performers (GetOneBox*(PerformerLite, Sooid), probed on Satie).
void LiveSource::loadComposerSections(const QString &key, quint64 lite)
{
    QPointer<LiveSource> self(this);
    auto merge = [self, key](const QVariantMap &add) {
        if (!self || self->m_roon->artist().value(QStringLiteral("key")) != key)
            return;
        QVariantMap a = self->m_roon->artist();
        for (auto it = add.cbegin(); it != add.cend(); ++it)
            a.insert(it.key(), it.value());
        self->m_roon->setArtist(a);
    };
    merge({{QStringLiteral("isComposer"), true}});
    // Composer "From my library" arrives via performerAlbums(..., "libraryGroups", true, true)
    // (BrowsePerformerAlbums returns the ComposedBy group for composers).
    oneBox(QStringLiteral("GetOneBoxComposerWorksByForm"), QStringLiteral("PerformerLite"), lite,
           QStringLiteral("ResultCallback<DataList<OneBox_WorksByForm>>"), [](const ObjectGraph &g, const QVariant &v, bool *complete) {
        QVariantList forms;
        const RoonObject *l = g.object(v.value<ObjRef>().oid);
        for (const QVariant &f : l ? l->items : QVariantList{}) {
            const QVariantMap m = f.toMap();
            QVariantList works;
            for (const RoonObject *w : g.resolveItems(g.object(m.value(QStringLiteral("Works")).value<ObjRef>().oid))) {
                if (w->str(QStringLiteral("Title")).isEmpty()) {
                    *complete = false;
                    continue;
                }
                works << workCard(g, *w);
            }
            if (!works.isEmpty())
                forms << QVariantMap{{QStringLiteral("form"), m.value(QStringLiteral("Form"))}, {QStringLiteral("works"), works}};
        }
        return QVariantMap{{QStringLiteral("worksByForm"), forms}};
    }, merge);
    for (const auto &[method, field] : QList<std::pair<QString, QString>>{{QStringLiteral("GetOneBoxSimilarComposers"), QStringLiteral("similarComposers")},
                                                                          {QStringLiteral("GetOneBoxComposerTopConductors"), QStringLiteral("topConductors")},
                                                                          {QStringLiteral("GetOneBoxComposerTopPerformers"), QStringLiteral("topPerformers")}})
        oneBox(method, QStringLiteral("PerformerLite"), lite, QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>"),
               [field](const ObjectGraph &g, const QVariant &v, bool *complete) {
            return QVariantMap{{field, peopleIn(g, v.value<ObjRef>().oid, complete)}};
        }, merge);
    // Compositions in my library: a second, library-only works browser, all of it.
    if (m_artistLibraryWorks)
        m_session->release(m_artistLibraryWorks);
    m_artistLibraryWorks = 0;
    Remoting &rem = m_session->remoting();
    const QByteArray spec = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.WorkBrowserSpec"),
        {{QStringLiteral("Ordering"), QStringLiteral("Popularity")},
         {QStringLiteral("Filter"), buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.WorkBrowserFilter"), {{QStringLiteral("RequireInLibrary"), true}})}});
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("BrowsePerformerWorks"),
                    {QStringLiteral("Profile"), QStringLiteral("PerformerLite"), QStringLiteral("WorkBrowserSpec"), QStringLiteral("ResultCallback<PerformerWorksBrowser>")},
                    Args().ref(profileObjectOid()).ref(lite).raw(spec).data(), [self, key, merge](const CallResult &r) {
        if (!self || !r.success || self->m_roon->artist().value(QStringLiteral("key")) != key)
            return;
        const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
        if (v.metaType() != QMetaType::fromType<ObjRef>())
            return;
        const quint64 browser = v.value<ObjRef>().oid;
        self->m_artistLibraryWorks = browser;
        self->m_session->retain(browser);
        auto loaded = std::make_shared<bool>(false);
        self->untilComplete([self, key, browser, merge, loaded] {
            if (!self || self->m_roon->artist().value(QStringLiteral("key")) != key)
                return true;
            const ObjectGraph &g = self->m_session->graph();
            const RoonObject *b = g.object(browser);
            const RoonObject *il = b ? g.object(b->ref(QStringLiteral("Items"))) : nullptr;
            if (!il)
                return false;
            if (!*loaded) {
                *loaded = true;
                if (!il->items.isEmpty())
                    self->m_session->call(browser, QStringLiteral("PerformerWorksBrowser"), QStringLiteral("Load"),
                                          {QStringLiteral("int"), QStringLiteral("int"), QStringLiteral("ResultCallback")},
                                          Args().integer(0).integer(int(il->items.size())).data(), [](const CallResult &) {}, 20000);
            }
            bool complete = true;
            QVariantList rows;
            for (const RoonObject *item : g.resolveItems(il)) {
                const RoonObject *w = g.object(item->ref(QStringLiteral("Work")));
                if (!w || w->str(QStringLiteral("Title")).isEmpty()) {
                    complete = false;
                    continue;
                }
                rows << workCard(g, *w);
            }
            merge({{QStringLiteral("libraryWorks"), rows}});
            return complete;
        }, 40);
    }, 20000);
}

void LiveSource::loadQueue()
{
    const RoonObject *zone = internalZone();
    const quint64 q = zone ? zone->ref(QStringLiteral("Queue")) : 0;
    if (q != m_queueOid) {
        for (quint64 o : std::exchange(m_queueItems, {}))
            m_session->release(o);
        m_queueOid = q;
        m_roon->rowQueue()->setRows({});
    }
    if (!q)
        return;
    QPointer<LiveSource> self(this);
    m_session->call(q, QStringLiteral("Queue"), QStringLiteral("GetItems"), {QStringLiteral("ResultCallback<IList<TransportItem>>")}, {},
                    [self, q](const CallResult &r) {
        if (!self || self->m_queueOid != q || !r.success)
            return;
        QList<quint64> items;
        if (r.payload.size() >= 2) {
            BinaryReader rd(r.payload);
            rd.integer();
            const quint32 n = rd.flexInt();
            for (quint32 i = 0; i < n && rd.ok(); ++i)
                items.append(rd.flexLong());
        }
        for (quint64 o : std::as_const(items))
            self->m_session->retain(o);
        for (quint64 o : std::exchange(self->m_queueItems, items))
            self->m_session->release(o);
        self->m_queueFillTries = 0;
        self->fillQueue();
    }, 15000);
}

void LiveSource::fillQueue()
{
    const ObjectGraph &g = m_session->graph();
    const RoonObject *q = g.object(m_queueOid);
    // CurrentItemIndex is int?: absent when nothing is current (Roon's "Z" end-of-queue state).
    const QVariant curV = q ? q->field(QStringLiteral("CurrentItemIndex")) : QVariant();
    const int current = curV.isValid() ? curV.toInt() : (q && q->fields.contains(QStringLiteral("Count")) ? -1 : 0);
    // Profile names by ProfileId, looked up once: scanning the whole graph per row made a
    // queue of thousands of tracks take minutes and pinned the event loop.
    QHash<QByteArray, QString> profileNames;
    for (const RoonObject *p : g.byType(QStringLiteral("Profile")))
        profileNames.insert(p->field(QStringLiteral("ProfileId")).toByteArray(), p->str(QStringLiteral("Name")));
    QVariantList rows;
    rows.reserve(m_queueItems.size());
    bool complete = true;
    for (int i = 0; i < m_queueItems.size(); ++i) {
        const RoonObject *item = g.object(m_queueItems.at(i));
        const auto tracks = g.resolveItems(item ? g.object(item->ref(QStringLiteral("Tracks"))) : nullptr);
        const RoonObject *t = tracks.isEmpty() ? nullptr : g.object(tracks.first()->ref(QStringLiteral("Track")));
        if (!t || t->str(QStringLiteral("Title")).isEmpty()) {
            complete = false;
            continue;
        }
        const RoonObject *album = g.object(t->ref(QStringLiteral("Album")));
        QString image = album ? imageKeyOf(g, *album) : QString();
        if (image.isEmpty())
            image = imageKeyOf(g, *t);
        const QByteArray trackProfId = tracks.first()->field(QStringLiteral("ProfileId")).toByteArray();
        // Roon's QueueItemBrowser: before the current item, "played" when any track has LastPlayed,
        // otherwise "skipped" (shown grouped); the current one "now"; after it "upcoming".
        bool anyPlayed = false;
        for (const RoonObject *tt : tracks)
            if (tt->field(QStringLiteral("LastPlayed")).isValid())
                anyPlayed = true;
        const QString kind = current < 0 ? QStringLiteral("played")
                           : i == current ? QStringLiteral("now")
                           : i > current ? QStringLiteral("upcoming")
                           : anyPlayed ? QStringLiteral("played") : QStringLiteral("skipped");
        const QString addedBy = trackProfId.isEmpty() ? QString() : profileNames.value(trackProfId);
        rows.append(QVariantMap{
            {QStringLiteral("id"), QString::number(m_queueItems.at(i))},
            {QStringLiteral("trackOid"), QString::number(t->oid)},
            {QStringLiteral("title"), t->str(QStringLiteral("Title"))},
            {QStringLiteral("artist"), plainCredits(album ? album->str(QStringLiteral("PerformedBy")) : t->str(QStringLiteral("PerformedBy")))},
            {QStringLiteral("album"), album ? albumTitle(*album) : QString()},
            {QStringLiteral("image"), image},
            {QStringLiteral("length"), t->field(QStringLiteral("LengthSeconds")).toInt()},
            {QStringLiteral("played"), current < 0 || i < current},
            {QStringLiteral("current"), i == current},
            {QStringLiteral("fromRadio"), item->field(QStringLiteral("IsFromSwim")).toBool()},
            {QStringLiteral("addedBy"), addedBy},
            {QStringLiteral("kind"), kind},
            {QStringLiteral("thumbsUp"), item->field(QStringLiteral("IsThumbsUp")).toBool()},
        });
    }
    m_roon->rowQueue()->setRows(rows);
    publishRadio();   // the Clear label depends on the rows
    // Tracks land a batch later: fill again once they have, backing off; a row that never
    // resolves must not keep the queue refetching forever.
    if (!complete && m_queueFillTries < 8) {
        m_queueFill.start(250 * (1 << qMin(m_queueFillTries, 4)));
        ++m_queueFillTries;
    }
}

// The Profile object of the profile in use (Library calls that take a Profile ref).
quint64 LiveSource::profileObjectOid() const
{
    const QByteArray id = m_session->profileId();
    quint64 fallback = 0;
    for (const RoonObject *p : m_session->graph().byType(QStringLiteral("Profile"))) {
        if (p->field(QStringLiteral("ProfileId")).toByteArray() == id)
            return p->oid;
        if (!fallback)
            fallback = p->oid;
    }
    return fallback;
}

// Library::GetAllTagLites(Profile) -> DataList<TagLite> (deep-roon tags.ts). Explicit tags
// are editable; smart tags fill themselves. "checked" = the open album carries the tag.
void LiveSource::loadTags(std::function<void()> then)
{
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetAllTagLites"),
                    {QStringLiteral("Profile"), QStringLiteral("ResultCallback<DataList<TagLite>>")}, Args().ref(profileObjectOid()).data(),
                    [self, then](const CallResult &r) {
        if (!self || !r.success)
            return;
        const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
        if (v.metaType() != QMetaType::fromType<ObjRef>())
            return;
        const quint64 listOid = v.value<ObjRef>().oid;
        self->m_session->retain(listOid);
        for (quint64 o : std::exchange(self->m_tagOids, {listOid}))
            self->m_session->release(o);
        auto fill = [self, listOid] {
            const ObjectGraph &g = self->m_session->graph();
            // Checked: the tags the target has (Album.Tags / GenreLite.Tags / Track.Tags / ...).
            QSet<QString> albumTags;
            QHash<QString, int> tagTargetCount;   // several targets (the queue's "Add to tag"): how many of them carry each tag
            const quint64 target = self->m_tagTarget ? self->m_tagTarget : self->m_albumOid;
            if (!self->m_tagTargets.isEmpty()) {
                for (quint64 o : std::as_const(self->m_tagTargets))
                    if (const RoonObject *tr = g.object(o))
                        for (const RoonObject *t : g.resolveItems(g.object(tr->ref(QStringLiteral("Tags")))))
                            ++tagTargetCount[t->str(QStringLiteral("Name"))];
            } else if (const RoonObject *al = target ? g.object(target) : nullptr) {
                for (const RoonObject *t : g.resolveItems(g.object(al->ref(QStringLiteral("Tags")))))
                    albumTags.insert(t->str(QStringLiteral("Name")));
            }
            const int targetCount = int(self->m_tagTargets.size());
            QVariantList rows;
            bool complete = true;
            for (const RoonObject *t : g.resolveItems(g.object(listOid))) {
                if (t->str(QStringLiteral("Name")).isEmpty()) {
                    complete = false;
                    continue;
                }
                const bool explicitTag = t->typeName.endsWith(QLatin1String("ExplicitTag")) || t->typeName.endsWith(QLatin1String("ExplicitTagLite"));
                rows.append(QVariantMap{{QStringLiteral("oid"), QString::number(t->oid)},
                                        {QStringLiteral("name"), t->str(QStringLiteral("Name"))},
                                        {QStringLiteral("count"), t->field(QStringLiteral("ItemCount")).toInt()},
                                        {QStringLiteral("created"), t->field(QStringLiteral("CreatedTime")).toLongLong() & ((qint64(1) << 62) - 1)},
                                        {QStringLiteral("modified"), t->field(QStringLiteral("ModifiedTime")).toLongLong() & ((qint64(1) << 62) - 1)},
                                        {QStringLiteral("editable"), explicitTag && !t->field(QStringLiteral("IsReadOnly")).toBool()},
                                        {QStringLiteral("checked"), targetCount ? tagTargetCount.value(t->str(QStringLiteral("Name"))) == targetCount
                                                                                : albumTags.contains(t->str(QStringLiteral("Name")))},
                                        {QStringLiteral("partial"), targetCount && tagTargetCount.value(t->str(QStringLiteral("Name"))) > 0
                                                                        && tagTargetCount.value(t->str(QStringLiteral("Name"))) < targetCount}});
            }
            std::sort(rows.begin(), rows.end(), [](const QVariant &a, const QVariant &b) {
                return a.toMap().value(QStringLiteral("name")).toString().localeAwareCompare(b.toMap().value(QStringLiteral("name")).toString()) < 0;
            });
            self->m_roon->setTags(rows);
            return complete;
        };
        if (!fill()) {
            auto *conn = new QMetaObject::Connection;
            *conn = connect(&self->m_session->graph(), &ObjectGraph::flushed, self.data(), [fill, conn] {
                if (fill()) {
                    QObject::disconnect(*conn);
                    delete conn;
                }
            });
        }
        if (then)
            then();
    }, 15000);
}

namespace {
// One row of a tag's page from a TagItem (exactly one of its refs is set).
QVariantMap tagItemRow(const ObjectGraph &g, const RoonObject &item, bool *complete)
{
    auto pending = [complete] { *complete = false; return QVariantMap(); };
    if (const RoonObject *al = g.object(item.ref(QStringLiteral("Album")))) {
        if (albumTitle(*al).isEmpty())
            return pending();
        QVariantMap row = albumRow(g, *al);
        row.insert(QStringLiteral("kind"), QStringLiteral("album"));
        row.insert(QStringLiteral("subtitle"), row.value(QStringLiteral("artist")));
        row.insert(QStringLiteral("detail"), row.value(QStringLiteral("format")));
        return row;
    }
    if (const RoonObject *t = g.object(item.ref(QStringLiteral("Track")))) {
        if (t->str(QStringLiteral("Title")).isEmpty())
            return pending();
        QVariantMap row = trackRow(g, *t);
        if (row.take(QStringLiteral("_incomplete")).toBool())
            *complete = false;
        return row;
    }
    for (const char *field : {"Performer", "Composer"}) {
        if (const RoonObject *p = g.object(item.ref(QLatin1String(field)))) {
            if (p->str(QStringLiteral("Name")).isEmpty())
                return pending();
            QVariantMap row = artistRow(g, *p);
            row.insert(QStringLiteral("kind"), qstrcmp(field, "Performer") == 0 ? QStringLiteral("artist") : QStringLiteral("composer"));
            row.insert(QStringLiteral("title"), row.value(QStringLiteral("name")));
            return row;
        }
    }
    if (const RoonObject *w = g.object(item.ref(QStringLiteral("Work")))) {
        if (w->str(QStringLiteral("Title")).isEmpty())
            return pending();
        return {{QStringLiteral("kind"), QStringLiteral("work")}, {QStringLiteral("key"), QString::number(w->field(QStringLiteral("WorkId")).toULongLong())},
                {QStringLiteral("oid"), QString::number(w->oid)}, {QStringLiteral("title"), w->str(QStringLiteral("Title"))},
                {QStringLiteral("subtitle"), namesIn(g, *w, QStringLiteral("Composers")).join(QStringLiteral(", "))}};
    }
    if (const RoonObject *pl = g.object(item.ref(QStringLiteral("Playlist")))) {
        if (pl->str(QStringLiteral("Name")).isEmpty())
            return pending();
        return {{QStringLiteral("kind"), QStringLiteral("playlist")}, {QStringLiteral("key"), QString::number(pl->oid)},
                {QStringLiteral("oid"), QString::number(pl->oid)}, {QStringLiteral("title"), pl->str(QStringLiteral("Name")).trimmed()},
                {QStringLiteral("image"), imageKeyOf(g, *pl)}};
    }
    if (const RoonObject *gen = g.object(item.ref(QStringLiteral("Genre")))) {
        if (gen->str(QStringLiteral("Name")).isEmpty())
            return pending();
        return {{QStringLiteral("kind"), QStringLiteral("genre")}, {QStringLiteral("key"), gen->str(QStringLiteral("Name"))},
                {QStringLiteral("title"), gen->str(QStringLiteral("Name"))}};
    }
    if (const RoonObject *tg = g.object(item.ref(QStringLiteral("Tag")))) {
        if (tg->str(QStringLiteral("Name")).isEmpty())
            return pending();
        return {{QStringLiteral("kind"), QStringLiteral("tag")}, {QStringLiteral("key"), QString::fromLatin1(tg->field(QStringLiteral("TagId")).toByteArray().toHex())},
                {QStringLiteral("title"), tg->str(QStringLiteral("Name"))}};
    }
    return pending();   // refs not pushed yet
}
} // namespace

// A tag's page (Roon's tag details): Library::GetTag(Profile, Sooid) -> Tag; an ExplicitTag's
// items come from ExplicitTag::GetItems(TagItemQueryCriteria) -> Query<TagItem>.
void LiveSource::openTag(const QString &idHex)
{
    ++m_listGen[QStringLiteral("tagItems")];   // the previous tag's items stop refilling now
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_pendingTag = idHex;
        return;
    }
    const int seq = ++m_tagSeq;
    const TagCall c = getTagCall(profileObjectOid(), QByteArray::fromHex(idHex.toLatin1()));
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), c.service, c.method, c.paramTypes, c.args,
                    [self, idHex, seq](const CallResult &r) {
        if (!self || seq != self->m_tagSeq)
            return;
        const QVariant v = r.success ? self->m_session->graph().decodeReturnValue(r.payload) : QVariant();
        const quint64 tagOid = v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
        if (!tagOid) {
            self->m_roon->setTagInfo({{QStringLiteral("id"), idHex},
                                      {QStringLiteral("state"), r.status == QLatin1String("NotFound") ? QStringLiteral("notfound") : QStringLiteral("error")},
                                      {QStringLiteral("status"), r.status}});
            return;
        }
        self->m_session->retain(tagOid);
        if (const quint64 old = std::exchange(self->m_tagOid, tagOid))
            self->m_session->release(old);
        const RoonObject *tg = self->m_session->graph().object(tagOid);
        const bool smart = tg && tg->typeName.contains(QLatin1String("SmartTag"));
        auto info = [self, idHex, tagOid, smart](const QVariantMap &counts, int count) {
            const RoonObject *t = self->m_session->graph().object(tagOid);
            self->m_roon->setTagInfo({{QStringLiteral("id"), idHex}, {QStringLiteral("oid"), QString::number(tagOid)},
                                      {QStringLiteral("name"), t ? t->str(QStringLiteral("Name")) : QString()},
                                      {QStringLiteral("smart"), smart}, {QStringLiteral("shared"), t && !t->ref(QStringLiteral("Profile"))},
                                      {QStringLiteral("count"), count}, {QStringLiteral("counts"), counts},
                                      {QStringLiteral("state"), QStringLiteral("ready")}});
        };
        if (smart) {
            info({}, -1);   // Roon fills it from its rules; it has no item list to read
            self->m_roon->listModel(QStringLiteral("tagItems"))->setRows({});
            return;
        }
        info({}, tg ? tg->field(QStringLiteral("ItemCount")).toInt() : 0);
        const TagCall items = tagItemsCall(self->m_session->remoting(), self->m_roon->enabledNameLanguages(), {});
        self->m_session->call(tagOid, items.service, items.method, items.paramTypes, items.args, [self, seq, info](const CallResult &ir) {
            if (!self || seq != self->m_tagSeq)
                return;
            const QVariant q = ir.success ? self->m_session->graph().decodeReturnValue(ir.payload) : QVariant();
            if (q.metaType() != QMetaType::fromType<ObjRef>()) {
                self->m_roon->notify(QStringLiteral("Roon didn't list what this tag holds (%1).").arg(ir.status));
                return;
            }
            const quint64 qOid = q.value<ObjRef>().oid;
            self->fillList(QStringLiteral("tagItems"), qOid, [qOid, info](const ObjectGraph &g, bool *complete) {
                QVariantList out;
                QVariantMap counts;
                for (const RoonObject *item : g.resolveItems(g.object(qOid))) {
                    const QVariantMap row = tagItemRow(g, *item, complete);
                    if (row.isEmpty())
                        continue;
                    const QString kind = row.value(QStringLiteral("kind")).toString();
                    counts.insert(kind, counts.value(kind).toInt() + 1);
                    out.append(row);
                }
                info(counts, int(out.size()));
                return out;
            });
        }, 15000);
    }, 15000);
}

void LiveSource::fillList(const QString &name, quint64 retainRoot, std::function<QVariantList(const ObjectGraph &, bool *)> rows)
{
    if (retainRoot)
        m_session->retain(retainRoot);
    if (const quint64 old = m_listRoots.value(name))
        m_session->release(old);
    m_listRoots.insert(name, retainRoot);
    // A newer fill of the same list (or openTag for tagItems) retires this one's refills.
    const int gen = ++m_listGen[name];
    QPointer<LiveSource> self(this);
    auto fill = [self, name, rows, gen] {
        if (!self || self->m_listGen.value(name) != gen)
            return true;   // stop refilling
        bool complete = true;
        const QVariantList r = rows(self->m_session->graph(), &complete);
        self->m_roon->listModel(name)->setRows(r);
        return complete;
    };
    if (!fill()) {
        auto *conn = new QMetaObject::Connection;
        auto *tries = new int(0);
        *conn = connect(&m_session->graph(), &ObjectGraph::flushed, this, [fill, conn, tries] {
            if (fill() || ++*tries > 20) {   // give up refilling after 20 batches
                QObject::disconnect(*conn);
                delete conn;
                delete tries;
            }
        });
    }
}

namespace {
// A station row (deep-roon radio.ts stationRow).
QVariantMap stationRow(const ObjectGraph &g, const RoonObject &c)
{
    return {{QStringLiteral("key"), QString::fromLatin1(c.field(QStringLiteral("ChannelId")).toByteArray().toHex())},
            {QStringLiteral("oid"), QString::number(c.oid)},
            {QStringLiteral("kind"), QStringLiteral("station")},
            {QStringLiteral("title"), c.str(QStringLiteral("Name"))},
            {QStringLiteral("subtitle"), c.str(QStringLiteral("Location"))},
            {QStringLiteral("detail"), c.str(QStringLiteral("Frequency"))},
            {QStringLiteral("image"), imageKeyOf(g, c)}};
}
// IList<string> as a struct member (propType 23): int(bodyLen) + flexInt(n) + strings.
QByteArray stringListMember(const QStringList &xs)
{
    BinaryWriter inner;
    inner.flexInt(xs.size());
    for (const QString &x : xs)
        inner.string(x);
    BinaryWriter out;
    out.integer(inner.size()).raw(inner.data());
    return out.data();
}
QString relativeDay(const QDateTime &at)
{
    const qint64 days = at.daysTo(QDateTime::currentDateTime());
    return days <= 0 ? QStringLiteral("Today") : days == 1 ? QStringLiteral("Yesterday")
         : days < 30 ? QStringLiteral("%1 days ago").arg(days) : QLocale().toString(at.date(), QLocale::ShortFormat);
}
} // namespace

void LiveSource::loadList(const QString &name, const QVariantMap &args)
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_pendingLists.insert(name, args);   // a page opened before the Core answered: ask once ready
        return;
    }
    if (loadDiscoverList(name, args))   // localradio / recentradio (LiveDiscover.cpp)
        return;
    const quint64 library = m_session->serviceOid(QStringLiteral("Library"));
    const quint64 radio = m_session->serviceOid(QStringLiteral("Radio"));
    QPointer<LiveSource> self(this);
    auto refOf = [self](const CallResult &r) -> quint64 {
        if (!self || !r.success)
            return 0;
        const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
        return v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
    };

    if (name == QLatin1String("folders")) {
        loadFolderToplevel();
        return;
    }
    if (name == QLatin1String("listenlater")) {
        // GetListenLater(Profile, IList<string> languageSettings) -> DataList<ListenLaterItem>
        m_session->call(library, QStringLiteral("Library"), QStringLiteral("GetListenLater"),
                        {QStringLiteral("Profile"), QStringLiteral("IList<string>"), QStringLiteral("ResultCallback<DataList<ListenLaterItem>>")},
                        Args().ref(profileObjectOid()).collection({Args().str(QStringLiteral("en")).data()}).data(),
                        [self, refOf, name](const CallResult &r) {
            const quint64 list = refOf(r);
            if (!list)
                return;
            self->fillList(name, list, [list](const ObjectGraph &g, bool *complete) {
                QList<std::pair<qint64, QVariantMap>> rows;
                for (const RoonObject *it : g.resolveItems(g.object(list))) {
                    const int state = it->field(QStringLiteral("State")).toInt();   // 1 waiting, 2 played
                    if (state != 1 && state != 2)
                        continue;
                    const qint64 ticks = it->field(QStringLiteral("Timestamp")).toLongLong() & ((qint64(1) << 62) - 1);
                    const QDateTime at = QDateTime::fromMSecsSinceEpoch((ticks - 621355968000000000LL) / 10000);
                    QVariantMap row;
                    if (const RoonObject *al = g.object(it->ref(QStringLiteral("Album")))) {
                        if (al->str(QStringLiteral("Title")).isEmpty()) { *complete = false; continue; }
                        row = albumRow(g, *al);
                        row.insert(QStringLiteral("kind"), QStringLiteral("album"));
                        row.insert(QStringLiteral("subtitle"), row.value(QStringLiteral("artist")));
                        row.insert(QStringLiteral("detail"), QStringLiteral("Album"));
                    } else if (const RoonObject *t = g.object(it->ref(QStringLiteral("Track")))) {
                        if (t->str(QStringLiteral("Title")).isEmpty()) { *complete = false; continue; }
                        row = trackRow(g, *t);
                        row.remove(QStringLiteral("_incomplete"));
                        row.insert(QStringLiteral("detail"), QStringLiteral("Track"));
                    } else if (const RoonObject *p = g.object(it->ref(QStringLiteral("Performer")))) {
                        if (p->str(QStringLiteral("Name")).isEmpty()) { *complete = false; continue; }
                        row = artistRow(g, *p);
                        row.insert(QStringLiteral("kind"), QStringLiteral("artist"));
                        row.insert(QStringLiteral("title"), row.value(QStringLiteral("name")));
                        row.insert(QStringLiteral("detail"), QStringLiteral("Artist"));
                    } else {
                        *complete = false;
                        continue;
                    }
                    row.insert(QStringLiteral("listenLaterOid"), QString::number(it->oid));
                    row.insert(QStringLiteral("trailing"), QStringLiteral("Added ") + relativeDay(at));
                    row.insert(QStringLiteral("played"), state == 2);
                    rows.append({ticks, row});
                }
                // Roon: waiting items first (newest first), then "N played items".
                std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
                    const bool pa = a.second.value(QStringLiteral("played")).toBool();
                    const bool pb = b.second.value(QStringLiteral("played")).toBool();
                    return pa != pb ? !pa : a.first > b.first;
                });
                qsizetype played = 0;
                for (const auto &r : rows)
                    played += r.second.value(QStringLiteral("played")).toBool() ? 1 : 0;
                const QString playedSection = played == 1 ? QStringLiteral("1 played item")
                                                          : QStringLiteral("%1 played items").arg(played);
                QVariantList out;
                for (auto &[_, row] : rows) {
                    row.insert(QStringLiteral("section"), row.value(QStringLiteral("played")).toBool() ? playedSection : QString());
                    out.append(row);
                }
                return out;
            });
        }, 15000);
        return;
    }
    if (name == QLatin1String("tags")) {
        // Roon's TagBrowser: Library::TagQuery(Sooid profile, TagQueryCriteria{Ordering, TextFilter,
        // IncludeTagsWithNoProfile ("Shared Tags"), RequireProfiles [the profile shown]}) -> Query<Tag>.
        const QVariantMap view = m_roon->tagsView();
        const QString sort = view.value(QStringLiteral("sort")).toString();
        const int ordering = sort == QLatin1String("created") ? 1 : sort == QLatin1String("modified") ? 2 : 0;   // TagOrdering
        QByteArray profile = QByteArray::fromHex(view.value(QStringLiteral("profile")).toString().toLatin1());
        if (profile.isEmpty())
            profile = m_session->profileId();
        const TagCall c = tagQueryCall(m_session->remoting(), m_session->profileId(), ordering, ordering == 0 ? 1 : 2, profile,
                                       view.value(QStringLiteral("shared")).toBool(), view.value(QStringLiteral("filter")).toString());
        const int seq = ++m_tagsSeq;
        m_session->call(library, c.service, c.method, c.paramTypes, c.args, [self, refOf, name, seq](const CallResult &r) {
            if (!self || seq != self->m_tagsSeq)
                return;   // a newer sort/filter is on its way
            const quint64 q = refOf(r);
            self->m_roon->setTagsReady(true);
            if (!q) {
                self->m_roon->notify(QStringLiteral("Roon didn't list the tags (%1).").arg(r.status));
                return;
            }
            self->fillList(name, q, [q](const ObjectGraph &g, bool *complete) {
                QVariantList out;
                for (const RoonObject *tg : g.resolveItems(g.object(q))) {
                    if (tg->str(QStringLiteral("Name")).isEmpty()) { *complete = false; continue; }
                    const bool smart = tg->typeName.contains(QLatin1String("SmartTag"));
                    const QVariant n = tg->field(QStringLiteral("ItemCount"));   // ExplicitTag only
                    out.append(RoonController::tagListRow(QString::fromLatin1(tg->field(QStringLiteral("TagId")).toByteArray().toHex()),
                                                          tg->str(QStringLiteral("Name")), smart, !tg->ref(QStringLiteral("Profile")),
                                                          n.isValid() ? n.toInt() : -1));
                }
                return out;
            });
        }, 15000);
        return;
    }
    if (name == QLatin1String("myliveradio")) {
        // Radio::ChannelQuery(Sooid, ChannelQueryCriteria{RequireInLibrary}) -> Query<Channel>
        const QByteArray crit = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.ChannelQueryCriteria"),
                                            {{QStringLiteral("RequireInLibrary"), true}});
        m_session->call(radio, QStringLiteral("Radio"), QStringLiteral("ChannelQuery"),
                        {QStringLiteral("Sooid"), QStringLiteral("ChannelQueryCriteria"), QStringLiteral("ResultCallback<Query<Channel>>")},
                        Args().sooid(m_session->profileId()).data() + crit, [self, refOf, name](const CallResult &r) {
            const quint64 q = refOf(r);
            if (!q)
                return;
            self->fillList(name, q, [q](const ObjectGraph &g, bool *complete) {
                QVariantList out;
                for (const RoonObject *c : g.resolveItems(g.object(q))) {
                    if (c->str(QStringLiteral("Name")).isEmpty()) { *complete = false; continue; }
                    out.append(stationRow(g, *c));
                }
                return out;
            });
        }, 15000);
        return;
    }
    if (name == QLatin1String("radiocategories")) {
        const QByteArray crit = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.RadioBrowseCriteria"), {});
        m_session->call(radio, QStringLiteral("Radio"), QStringLiteral("BrowseCategories"),
                        {QStringLiteral("Sooid"), QStringLiteral("RadioBrowseCriteria"), QStringLiteral("ResultCallback<DataList<RadioCategory>>")},
                        Args().sooid(m_session->profileId()).data() + crit, [self, refOf, name](const CallResult &r) {
            const quint64 list = refOf(r);
            if (!list)
                return;
            self->fillList(name, list, [list](const ObjectGraph &g, bool *complete) {
                QVariantList out;
                for (const QVariant &v : g.object(list) ? g.object(list)->items : QVariantList{}) {
                    QVariantMap c = v.toMap();   // RadioCategory is a value struct
                    if (v.metaType() == QMetaType::fromType<ObjRef>()) {
                        const RoonObject *o = g.object(v.value<ObjRef>().oid);
                        if (!o) { *complete = false; continue; }
                        c = {{QStringLiteral("CategoryId"), o->field(QStringLiteral("CategoryId"))}, {QStringLiteral("Name"), o->str(QStringLiteral("Name"))}};
                    }
                    out.append(QVariantMap{{QStringLiteral("key"), QString::fromLatin1(c.value(QStringLiteral("CategoryId")).toByteArray().toHex())},
                                           {QStringLiteral("kind"), QStringLiteral("category")}, {QStringLiteral("title"), c.value(QStringLiteral("Name"))}});
                }
                return out;
            });
        }, 15000);
        return;
    }
    if (name == QLatin1String("liveradio")) {
        // BrowseChannels(Sooid, RadioBrowseCriteria{Category?}, int? count) -> DataList<Channel>
        QList<std::pair<QString, QVariant>> m;
        const QString category = args.value(QStringLiteral("category")).toString();
        if (!category.isEmpty())
            m.append({QStringLiteral("Category"), buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.RadioCategory"),
                                                              {{QStringLiteral("CategoryId"), QByteArray::fromHex(category.toLatin1())}})});
        const QByteArray crit = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.RadioBrowseCriteria"), m);
        m_session->call(radio, QStringLiteral("Radio"), QStringLiteral("BrowseChannels"),
                        {QStringLiteral("Sooid"), QStringLiteral("RadioBrowseCriteria"), QStringLiteral("int?"), QStringLiteral("ResultCallback<DataList<Channel>>")},
                        Args().sooid(m_session->profileId()).data() + crit + Args().boolean(true).integer(100).data(),
                        [self, refOf, name](const CallResult &r) {
            const quint64 list = refOf(r);
            if (!list)
                return;
            self->fillList(name, list, [list](const ObjectGraph &g, bool *complete) {
                QVariantList out;
                for (const RoonObject *c : g.resolveItems(g.object(list))) {
                    if (c->str(QStringLiteral("Name")).isEmpty()) { *complete = false; continue; }
                    out.append(stationRow(g, *c));
                }
                return out;
            });
        }, 15000);
        return;
    }
    if (name == QLatin1String("genres")) {
        // GetToplevelGenres(GetGenreParameters{IncludeHidden}) -> ToplevelGenres{Genres: DataList<BrowserGenre>}
        const QByteArray params = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.GetGenreParameters"),
                                              {{QStringLiteral("IncludeHidden"), showHidden()}});
        m_session->call(library, QStringLiteral("Library"), QStringLiteral("GetToplevelGenres"),
                        {QStringLiteral("GetGenreParameters"), QStringLiteral("ResultCallback<ToplevelGenres>")}, params,
                        [self, refOf, name](const CallResult &r) {
            if (self && !r.success)
                self->m_roon->notify(QStringLiteral("Roon didn't send genres (%1).").arg(r.status));
            const quint64 top = refOf(r);
            if (!top)
                return;
            self->fillList(name, top, [self, top](const ObjectGraph &g, bool *complete) {
                QVariantList out;
                const RoonObject *t = g.object(top);
                for (const RoonObject *gen : g.resolveItems(t ? g.object(t->ref(QStringLiteral("Genres"))) : nullptr)) {
                    if (gen->str(QStringLiteral("Name")).isEmpty()) { *complete = false; continue; }
                    const int albums = gen->field(QStringLiteral("AlbumCount")).toInt();
                    out.append(QVariantMap{{QStringLiteral("key"), gen->str(QStringLiteral("Name"))}, {QStringLiteral("oid"), QString::number(gen->oid)},
                                           {QStringLiteral("albums"), albums},
                                           {QStringLiteral("kind"), QStringLiteral("genre")}, {QStringLiteral("title"), gen->str(QStringLiteral("Name"))},
                                           {QStringLiteral("image"), imageKeyOf(g, *gen)},
                                           {QStringLiteral("trailing"), albums == 1 ? QStringLiteral("1 album") : QStringLiteral("%1 albums").arg(albums)}});
                }
                if (t && !t->ref(QStringLiteral("Genres")))
                    *complete = false;
                if (self) {
                    // The Genres page's filter box is Roon's own client-side one (GenreBrowser._TransformList): every word of the
                    // text has to be in the genre's name, ignoring case and accents.
                    const QString filter = self->m_roon->browserView(QStringLiteral("genres")).value(QStringLiteral("filter")).toString().trimmed();
                    if (!filter.isEmpty()) {
                        auto fold = [](const QString &x) {
                            QString d = x.normalized(QString::NormalizationForm_D).toLower();
                            d.remove(QRegularExpression(QStringLiteral("\\p{Mn}")));
                            return d;
                        };
                        const QStringList words = fold(filter).split(QLatin1Char(' '), Qt::SkipEmptyParts);
                        QVariantList kept;
                        for (const QVariant &v : out) {
                            const QString title = fold(v.toMap().value(QStringLiteral("title")).toString());
                            if (std::ranges::all_of(words, [&](const QString &w) { return title.contains(w); }))
                                kept.append(v);
                        }
                        out = kept;
                    }
                }
                return self ? self->sortedRows(QStringLiteral("genres"), out) : out;
            });
        }, 15000);
        return;
    }
}

namespace {
// .NET DateTime ticks (with kind bits) -> local QDateTime.
QDateTime fromTicks(qint64 raw)
{
    const qint64 ticks = raw & ((qint64(1) << 62) - 1);
    return QDateTime::fromMSecsSinceEpoch((ticks - 621355968000000000LL) / 10000);
}
QString firstImage(const ObjectGraph &g, const RoonObject &o, const QString &field = QStringLiteral("Images"))
{
    for (const RoonObject *im : g.resolveItems(g.object(o.ref(field)))) {
        static const QRegularExpression keyRe(QStringLiteral("^broker:///image/([^.]+)\\."));
        const QString url = im->str(QStringLiteral("Url"));
        if (const auto m = keyRe.match(url); m.hasMatch())
            return m.captured(1);
        if (url.startsWith(QLatin1String("http")))
            return url;
    }
    return {};
}
QVariantMap personRow(const ObjectGraph &g, const RoonObject &p)
{
    QString image = imageKeyOf(g, p, QStringLiteral("Avatar"));
    return {{QStringLiteral("key"), QString::number(p.field(QStringLiteral("PerformerId")).toULongLong())},
            {QStringLiteral("oid"), QString::number(p.oid)},   // item menus act on this person
            {QStringLiteral("kind"), QStringLiteral("artist")},
            {QStringLiteral("title"), performerName(p)},
            {QStringLiteral("image"), image},
            {QStringLiteral("banner"), imageKeyOf(g, p, QStringLiteral("Photo"))}};
}
QVariantMap albumCard(const ObjectGraph &g, const RoonObject &a)
{
    QVariantMap r = albumRow(g, a);
    r.insert(QStringLiteral("kind"), QStringLiteral("album"));
    r.insert(QStringLiteral("type"), a.field(QStringLiteral("Type")).toInt());   // 0 main, 1 single, 5 EP ...
    // Roon's source badge on release cards: MediaSource flags (Local 1, Tidal 0x80, Qobuz 0x100),
    // AlbumLite.ContentSource, else AlbumBase.Source.
    const int src = (a.fields.contains(QStringLiteral("ContentSource")) ? a.field(QStringLiteral("ContentSource")) : a.field(QStringLiteral("Source"))).toInt();
    r.insert(QStringLiteral("source"), src & 0x80 ? QStringLiteral("tidal") : src & 0x100 ? QStringLiteral("qobuz") : src & 1 ? QStringLiteral("library") : QString());
    // Dates are flexInt(y<<16 | m<<8 | d) blobs (deep-roon dateParts).
    QByteArray rd = a.field(QStringLiteral("ReleaseDate")).toByteArray();
    if (rd.isEmpty())
        rd = a.field(QStringLiteral("OriginalReleaseDate")).toByteArray();
    if (!rd.isEmpty()) {
        BinaryReader dr(rd);
        const quint32 n = dr.flexInt();
        const QDate d(int(n >> 16), int((n >> 8) & 255), int(n & 255));
        if (d.isValid())
            rd = QLocale().toString(d, QStringLiteral("d MMMM yyyy")).toUtf8();   // Roon: "25 September 2026"
        else
            rd = (n >> 16) > 1000 ? QByteArray::number(n >> 16) : QByteArray();
    }
    r.insert(QStringLiteral("date"), QString::fromUtf8(rd));
    return r;
}
} // namespace

// One Home section's answer: hold the returned object (or the objects an inline struct points
// at) and rebuild once everything has landed.
void LiveSource::homeAnswer(const QString &section, const CallResult &r)
{
    if (!r.success)
        return;
    QPointer<LiveSource> self(this);
    const QVariant v = m_session->graph().decodeReturnValue(r.payload);
    if (v.metaType() == QMetaType::fromType<ObjRef>()) {
        const quint64 oid = v.value<ObjRef>().oid;
        m_session->retain(oid);
        if (const quint64 old = m_homeRoots.value(section))
            m_session->release(old);
        m_homeRoots.insert(section, oid);
    } else {
        // Inline struct (featured cards): hold the objects it points at, or the
        // sweep collects them before they're shown.
        const QVariantMap m = v.toMap();
        for (auto it = m.cbegin(); it != m.cend(); ++it)
            if (it.value().metaType() == QMetaType::fromType<ObjRef>())
                m_session->retain(it.value().value<ObjRef>().oid);
        m_homeInline.insert(section, v);
    }
    m_homeTries = 0;
    if (!buildHome() && !m_homeConn)
        m_homeConn = connect(&m_session->graph(), &ObjectGraph::flushed, this, [self] {
            if (self->buildHome() || ++self->m_homeTries > 30) {
                disconnect(self->m_homeConn);
                self->m_homeConn = {};
            }
        });
}

// What you've been listening to: Library::GetProfileStats(Profile, period). The Core knows
// "week" | "month" | "year" | "alltime" (ProfileStats.cs; Roon's labels Last week / Last month /
// Last year / All time) and answers with the period it actually used (it moves on to the next
// one when a period has no plays) plus ValidPeriods. Only the newest request may land.
void LiveSource::loadHomeStats()
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const int seq = ++m_statsSeq;
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetProfileStats"),
                    {QStringLiteral("Profile"), QStringLiteral("string"), QStringLiteral("ResultCallback<ProfileStats>")},
                    Args().ref(profileObjectOid()).str(m_roon->homeStatsPeriod()).data(), [self, seq](const CallResult &r) {
        if (!self || seq != self->m_statsSeq)
            return;
        if (!r.success) {
            // Keep the last answer and say so; rebuilding Home puts the switch back on its period.
            self->m_roon->notify(QStringLiteral("Roon couldn't load your listening stats (%1).").arg(r.status));
            self->buildHome();
            return;
        }
        self->homeAnswer(QStringLiteral("stats7"), r);
    }, 20000);
}

// Genre page (Roon's genre_browser, verified live with tools/callprobe on Electronic, House, Pop/Rock):
// Library::GetGenre(GetGenreParameters, string) -> Genre {Description, Image (16by7), AlbumCount,
// MainPerformerCount, Subgenres: BrowserGenre, Parent} (its SamplePerformers aren't all in the library,
// so the page's library rows come from the genreAlbums / genreArtists queries, which match the counts),
// then the OneBoxes (string genre, Sooid profile): GetOneBoxGenreNewReleases ("New releases for fans
// of"), GetOneBoxGenreRecommendedAlbums / RecommendedPerformers. GetOneBoxGenreTop* are streaming
// picks, not the library, so the library sections come from the Genre itself.
// Roon's Genres editor (Roon.Client.Models.GenreEdit): GetGenreEditInfo(string) -> GenreEditInfo
// {Genre, Parent: EditOptionalRefInfo<GenreLite>, Description: EditOptionalRefInfo<string>} (probed
// read-only on Electronic: Description has a metadata layer, Parent none). A unit starts on its custom
// value when it has an edit (EditValue, or ClearBaseValue for an optional ref), else on metadata
// (EditRefUnit.Init). Parent choices: the top-level genres (GetToplevelGenres).
void LiveSource::loadGenreEdit(const QString &name)
{
    if (!m_session || m_session->state() != Session::State::Ready || name.isEmpty())
        return;
    m_roon->setGenreEdit({{QStringLiteral("name"), name}, {QStringLiteral("loading"), true}});
    QPointer<LiveSource> self(this);
    const quint64 library = m_session->serviceOid(QStringLiteral("Library"));
    m_session->call(library, QStringLiteral("Library"), QStringLiteral("GetGenreEditInfo"),
                    {QStringLiteral("string"), QStringLiteral("ResultCallback<GenreEditInfo>")}, Args().str(name).data(),
                    [self, name](const CallResult &r) {
        if (!self || self->m_roon->genreEdit().value(QStringLiteral("name")).toString() != name)
            return;
        const QVariantMap info = r.success ? self->m_session->graph().decodeReturnValue(r.payload).toMap() : QVariantMap();
        if (info.isEmpty()) {
            self->m_roon->setGenreEdit({{QStringLiteral("name"), name}, {QStringLiteral("failed"), true}});
            self->m_roon->notify(QStringLiteral("Roon didn't send the editor for %1 (%2).").arg(name, r.status));
            return;
        }
        const quint64 genreOid = info.value(QStringLiteral("Genre")).value<ObjRef>().oid;
        if (self->m_genreEditOid)
            self->m_session->release(self->m_genreEditOid);
        self->m_genreEditOid = genreOid;
        if (genreOid)
            self->m_session->retain(genreOid);
        const QVariantMap parent = info.value(QStringLiteral("Parent")).toMap();
        const QVariantMap desc = info.value(QStringLiteral("Description")).toMap();
        auto genreName = [self](const QVariant &ref) {
            const RoonObject *o = self->m_session->graph().object(ref.value<ObjRef>().oid);
            return o ? o->str(QStringLiteral("Name")) : QString();
        };
        QVariantMap e = self->m_roon->genreEdit();
        e.insert(QStringLiteral("loading"), false);
        e.insert(QStringLiteral("parentMeta"), genreName(parent.value(QStringLiteral("MetadataValue"))));
        e.insert(QStringLiteral("parentEdit"), genreName(parent.value(QStringLiteral("EditValue"))));
        e.insert(QStringLiteral("parentEditOid"), QString::number(parent.value(QStringLiteral("EditValue")).value<ObjRef>().oid));
        e.insert(QStringLiteral("parentCustom"), parent.value(QStringLiteral("EditValue")).value<ObjRef>().oid != 0
                                                     || parent.value(QStringLiteral("ClearBaseValue")).toBool());
        e.insert(QStringLiteral("descriptionMeta"), plainCredits(desc.value(QStringLiteral("MetadataValue")).toString()));
        e.insert(QStringLiteral("descriptionEdit"), desc.value(QStringLiteral("EditValue")).toString());
        e.insert(QStringLiteral("descriptionCustom"), desc.value(QStringLiteral("EditValue")).isValid()
                                                          || desc.value(QStringLiteral("ClearBaseValue")).toBool());
        self->m_roon->setGenreEdit(e);
    }, 15000);
    // Parent choices: the top-level genres (not the genre itself).
    const QByteArray params = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.GetGenreParameters"),
                                          {{QStringLiteral("IncludeHidden"), showHidden()}});
    m_session->call(library, QStringLiteral("Library"), QStringLiteral("GetToplevelGenres"),
                    {QStringLiteral("GetGenreParameters"), QStringLiteral("ResultCallback<ToplevelGenres>")}, params,
                    [self, name](const CallResult &r) {
        if (!self || !r.success)
            return;
        const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
        if (v.metaType() != QMetaType::fromType<ObjRef>())
            return;
        const quint64 top = v.value<ObjRef>().oid;
        self->m_session->retain(top);
        if (const quint64 old = self->m_listRoots.value(QStringLiteral("genreEditChoices")))
            self->m_session->release(old);
        self->m_listRoots.insert(QStringLiteral("genreEditChoices"), top);
        auto fill = [self, name, top] {
            if (!self || self->m_roon->genreEdit().value(QStringLiteral("name")).toString() != name)
                return true;
            const ObjectGraph &g = self->m_session->graph();
            const RoonObject *t = g.object(top);
            QVariantList choices;
            bool complete = t && t->ref(QStringLiteral("Genres"));
            for (const RoonObject *gen : g.resolveItems(t ? g.object(t->ref(QStringLiteral("Genres"))) : nullptr)) {
                if (gen->str(QStringLiteral("Name")).isEmpty()) { complete = false; continue; }
                if (gen->str(QStringLiteral("Name")) != name)
                    choices << QVariantMap{{QStringLiteral("name"), gen->str(QStringLiteral("Name"))}, {QStringLiteral("oid"), QString::number(gen->oid)}};
            }
            std::sort(choices.begin(), choices.end(), [](const QVariant &a, const QVariant &b) {
                return a.toMap().value(QStringLiteral("name")).toString().localeAwareCompare(b.toMap().value(QStringLiteral("name")).toString()) < 0;
            });
            QVariantMap e = self->m_roon->genreEdit();
            e.insert(QStringLiteral("choices"), choices);
            self->m_roon->setGenreEdit(e);
            return complete;
        };
        if (!fill()) {
            auto *conn = new QMetaObject::Connection;
            auto *tries = new int(0);
            *conn = connect(&self->m_session->graph(), &ObjectGraph::flushed, self.data(), [fill, conn, tries] {
                if (fill() || ++*tries > 20) {
                    QObject::disconnect(*conn);
                    delete conn;
                    delete tries;
                }
            });
        }
    }, 15000);
}

void LiveSource::saveGenreEdit(const QVariantMap &args)
{
    const QVariantMap before = m_roon->genreEdit();
    const QString name = before.value(QStringLiteral("name")).toString();
    if (!m_session || m_session->state() != Session::State::Ready || name.isEmpty() || before.value(QStringLiteral("loading")).toBool())
        return;
    // A unit is saved only when it changed (EditRefUnit.property_changed): another choice, or another custom value.
    OptionalRefSave parent, description;
    parent.custom = args.value(QStringLiteral("parentCustom")).toBool();
    parent.value = args.value(QStringLiteral("parentOid")).toString().toULongLong();   // 0 = no parent
    parent.changed = parent.custom != before.value(QStringLiteral("parentCustom")).toBool()
                     || (parent.custom && parent.value.toULongLong() != before.value(QStringLiteral("parentEditOid")).toString().toULongLong());
    description.custom = args.value(QStringLiteral("descriptionCustom")).toBool();
    const QString text = args.value(QStringLiteral("description")).toString();
    description.value = text.isEmpty() ? QVariant() : QVariant(text);   // empty = no value
    description.changed = description.custom != before.value(QStringLiteral("descriptionCustom")).toBool()
                          || (description.custom && text != before.value(QStringLiteral("descriptionEdit")).toString());
    if (!parent.changed && !description.changed)
        return;
    const QByteArray edit = libraryGenreEdit(m_session->remoting(), name, parent, description);
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("Edit"),
                    {QStringLiteral("LibraryEdit"), QStringLiteral("ResultCallback")}, edit, [self, name](const CallResult &r) {
        if (!self)
            return;
        self->m_roon->notify(r.success ? QStringLiteral("Saved %1.").arg(name) : QStringLiteral("Roon refused the edit to %1 (%2).").arg(name, r.status));
        if (r.success && self->m_genreName == name) {
            self->m_genreName.clear();   // read the genre back
            self->openGenre(name);
        }
    }, 15000);
}

void LiveSource::openGenre(const QString &name)
{
    if (!m_session || m_session->state() != Session::State::Ready || name.isEmpty())
        return;
    if (name == m_genreName && !m_roon->genre().value(QStringLiteral("missing")).toBool())
        return;   // already asked (or back to the page we have)
    if (m_genreOid)
        m_session->release(m_genreOid);
    m_genreOid = 0;
    m_genreName = name;
    m_roon->setGenre({{QStringLiteral("name"), name}, {QStringLiteral("loading"), true}});
    QPointer<LiveSource> self(this);
    auto merge = [self, name](const QVariantMap &add) {
        if (!self || self->m_genreName != name)
            return;
        QVariantMap g = self->m_roon->genre();
        for (auto it = add.cbegin(); it != add.cend(); ++it)
            g.insert(it.key(), it.value());
        self->m_roon->setGenre(g);
    };
    const QByteArray params = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.GetGenreParameters"),
                                          {{QStringLiteral("IncludeHidden"), showHidden()}});
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetGenre"),
                    {QStringLiteral("GetGenreParameters"), QStringLiteral("string"), QStringLiteral("ResultCallback<Genre>")},
                    params + Args().str(name).data(), [self, name, merge](const CallResult &r) {
        if (!self || self->m_genreName != name)
            return;
        const QVariant v = r.success ? self->m_session->graph().decodeReturnValue(r.payload) : QVariant();
        if (v.metaType() != QMetaType::fromType<ObjRef>()) {
            merge({{QStringLiteral("loading"), false}, {QStringLiteral("missing"), true}});   // Roon: 'The genre "x" was not found in your library.'
            return;
        }
        const quint64 oid = v.value<ObjRef>().oid;
        self->m_genreOid = oid;
        self->m_session->retain(oid);
        auto fill = [self, name, oid, merge] {
            if (!self || self->m_genreName != name)
                return true;
            const ObjectGraph &g = self->m_session->graph();
            const RoonObject *o = g.object(oid);
            if (!o || o->str(QStringLiteral("Name")).isEmpty())
                return false;
            bool complete = true;
            QVariantList subgenres;
            // Subgenres the library has albums in, biggest first (Roon's subgenre tiles sort by number of albums).
            for (const RoonObject *sg : g.resolveItems(g.object(o->ref(QStringLiteral("Subgenres"))))) {
                if (sg->str(QStringLiteral("Name")).isEmpty()) { complete = false; continue; }
                const int n = sg->field(QStringLiteral("AlbumCount")).toInt();
                if (n > 0)
                    subgenres << QVariantMap{{QStringLiteral("name"), sg->str(QStringLiteral("Name"))},
                                             {QStringLiteral("image"), imageKeyOf(g, *sg)}, {QStringLiteral("albums"), n}};
            }
            std::stable_sort(subgenres.begin(), subgenres.end(), [](const QVariant &a, const QVariant &b) {
                return a.toMap().value(QStringLiteral("albums")).toInt() > b.toMap().value(QStringLiteral("albums")).toInt();
            });
            const RoonObject *parent = g.object(o->ref(QStringLiteral("Parent")));
            merge({{QStringLiteral("loading"), false},
                   {QStringLiteral("description"), plainCredits(o->str(QStringLiteral("Description")))},
                   {QStringLiteral("image"), imageKeyOf(g, *o)},
                   {QStringLiteral("albumCount"), o->field(QStringLiteral("AlbumCount")).toInt()},
                   {QStringLiteral("artistCount"), o->field(QStringLiteral("MainPerformerCount")).toInt()},
                   {QStringLiteral("parent"), parent ? parent->str(QStringLiteral("Name")) : QString()},
                   {QStringLiteral("subgenres"), subgenres}});
            return complete;
        };
        if (!fill()) {
            auto *conn = new QMetaObject::Connection;
            auto *tries = new int(0);
            *conn = connect(&self->m_session->graph(), &ObjectGraph::flushed, self.data(), [fill, conn, tries] {
                if (fill() || ++*tries > 20) {
                    QObject::disconnect(*conn);
                    delete conn;
                    delete tries;
                }
            });
        }
    }, 20000);

    const QByteArray boxArgs = Args().str(name).sooid(m_session->profileId()).data();
    // AlbumWithExtras {Album, Review}: inline items with an Album ref.
    auto releases = [](const QString &key) {
        return [key](const ObjectGraph &g, const QVariant &v, bool *complete) {
            QVariantList rows;
            const RoonObject *list = g.object(v.value<ObjRef>().oid);
            for (const QVariant &item : list ? list->items : QVariantList{}) {
                const QVariantMap x = item.toMap();
                const RoonObject *a = g.object(x.value(QStringLiteral("Album")).value<ObjRef>().oid);
                if (!a || a->str(QStringLiteral("Title")).isEmpty()) { *complete = false; continue; }
                QVariantMap row = albumCard(g, *a);
                row.insert(QStringLiteral("review"), plainCredits(x.value(QStringLiteral("Review")).toMap().value(QStringLiteral("Text")).toString()).simplified());
                rows << row;
                if (rows.size() >= 30)
                    break;
            }
            return QVariantMap{{key, rows}};
        };
    };
    oneBoxCall(QStringLiteral("GetOneBoxGenreNewReleases"),
               {QStringLiteral("string"), QStringLiteral("Sooid"), QStringLiteral("ResultCallback<DataList<AlbumWithExtras>>")},
               boxArgs, releases(QStringLiteral("newReleases")), merge);
    oneBoxCall(QStringLiteral("GetOneBoxGenreRecommendedAlbums"),
               {QStringLiteral("string"), QStringLiteral("Sooid"), QStringLiteral("ResultCallback<DataList<AlbumWithExtras>>")},
               boxArgs, releases(QStringLiteral("recommended")), merge);
    // PerformerWithExtras {Performer, Touchstones}: Roon's "If you like A, B, and C" under each.
    oneBoxCall(QStringLiteral("GetOneBoxGenreRecommendedPerformers"),
               {QStringLiteral("string"), QStringLiteral("Sooid"), QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>")},
               boxArgs, [](const ObjectGraph &g, const QVariant &v, bool *complete) {
        QVariantList rows;
        const RoonObject *list = g.object(v.value<ObjRef>().oid);
        for (const QVariant &item : list ? list->items : QVariantList{}) {
            const QVariantMap w = item.toMap();
            const RoonObject *p = g.object(w.value(QStringLiteral("Performer")).value<ObjRef>().oid);
            if (!p || p->str(QStringLiteral("Name")).isEmpty()) { *complete = false; continue; }
            QVariantMap row = personRow(g, *p);
            QStringList like;
            // Touchstones: DataList<string> of performer names (seen live: 3 per artist).
            const RoonObject *touch = g.object(w.value(QStringLiteral("Touchstones")).value<ObjRef>().oid);
            if (!touch && w.value(QStringLiteral("Touchstones")).value<ObjRef>().oid)
                *complete = false;
            for (const QVariant &t : touch ? touch->items : QVariantList{})
                if (!t.toString().isEmpty() && like.size() < 3)
                    like << t.toString();
            if (!like.isEmpty())
                row.insert(QStringLiteral("subtitle"), QStringLiteral("If you like ")
                           + (like.size() == 1 ? like.first()
                              : like.size() == 2 ? like.first() + QStringLiteral(" and ") + like.last()
                              : like.mid(0, like.size() - 1).join(QStringLiteral(", ")) + QStringLiteral(", and ") + like.last()));
            rows << row;
            if (rows.size() >= 30)
                break;
        }
        return QVariantMap{{QStringLiteral("recommendedArtists"), rows}};
    }, merge);
    // Popular stations for this genre: Radio::BrowseChannels(Sooid, RadioBrowseCriteria{Genre}, int? count) -> DataList<Channel>.
    if (const quint64 radio = m_session->serviceOid(QStringLiteral("Radio"))) {
        const QByteArray crit = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.RadioBrowseCriteria"),
                                            {{QStringLiteral("Genre"), name}});
        m_session->call(radio, QStringLiteral("Radio"), QStringLiteral("BrowseChannels"),
                        {QStringLiteral("Sooid"), QStringLiteral("RadioBrowseCriteria"), QStringLiteral("int?"), QStringLiteral("ResultCallback<DataList<Channel>>")},
                        Args().sooid(m_session->profileId()).data() + crit + Args().boolean(true).integer(12).data(),
                        [self, name, merge](const CallResult &r) {
            if (!self || !r.success || self->m_genreName != name)
                return;
            const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
            const quint64 list = v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
            if (!list)
                return;
            self->m_session->retain(list);
            auto read = [self, name, list, merge] {
                if (!self || self->m_genreName != name) {
                    if (self)
                        self->m_session->release(list);
                    return true;
                }
                const ObjectGraph &g = self->m_session->graph();
                const RoonObject *l = g.object(list);
                if (!l)
                    return false;
                bool complete = true;
                QVariantList rows;
                for (const RoonObject *c : g.resolveItems(l)) {
                    if (c->str(QStringLiteral("Name")).isEmpty()) { complete = false; continue; }
                    rows << stationRow(g, *c);
                }
                merge({{QStringLiteral("stations"), rows}});
                if (complete)
                    self->m_session->release(list);
                return complete;
            };
            self->untilDone(read, 20);
        }, 20000);
    }
}

// Home: every section's Core call (all verified live with tools/callprobe, 2026-11-25).
void LiveSource::loadHome()
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const quint64 library = m_session->serviceOid(QStringLiteral("Library"));
    const quint64 profile = profileObjectOid();
    const QDateTime now = QDateTime::currentDateTime();
    const QString localTime = now.toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
    QPointer<LiveSource> self(this);
    auto keep = [self](const QString &section) {
        return [self, section](const CallResult &r) {
            if (self)
                self->homeAnswer(section, r);
        };
    };
    auto call = [this, library](const QString &method, const QStringList &types, const QByteArray &args, std::function<void(const CallResult &)> cb) {
        m_session->call(library, QStringLiteral("Library"), method, types, args, std::move(cb), 20000);
    };
    const QByteArray sooid = Args().sooid(m_session->profileId()).data();
    call(QStringLiteral("GetRecents"), {QStringLiteral("Profile"), QStringLiteral("string"), QStringLiteral("ResultCallback<DataList<RecentItem>>")},
         Args().ref(profile).str(QStringLiteral("played")).data(), keep(QStringLiteral("recentPlayed")));
    call(QStringLiteral("GetRecents"), {QStringLiteral("Profile"), QStringLiteral("string"), QStringLiteral("ResultCallback<DataList<RecentItem>>")},
         Args().ref(profile).str(QStringLiteral("added")).data(), keep(QStringLiteral("recentAdded")));
    call(QStringLiteral("GetDailyPicks"), {QStringLiteral("Sooid"), QStringLiteral("DailyPicksParameters"), QStringLiteral("ResultCallback<DataList<DailyPicksBox>>")},
         sooid + buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.DailyPicksParameters"),
                             {{QStringLiteral("LocalTime"), localTime}, {QStringLiteral("OverrideCache"), false}}),
         keep(QStringLiteral("dailyPicks")));
    call(QStringLiteral("GetNewReleasesForYou"), {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<DataList<AlbumWithExtras>>")}, sooid,
         keep(QStringLiteral("newReleases")));
    // Daily Mixes: the Core asks Roon's servers with the client's name languages and hands back
    // PerformerName already localized (湊あくあ for her en,ko,ja; "Minato Aqua" without them).
    // Same call as the official client (brooexposure_BROKERLibrary.method_get_mixes):
    // GetMixes(Sooid, string localtime, cb, IList<string> LanguagePreferences), the list being the
    // enabled name languages then ">" + UI language (MetadataLocalization.UpdateLanguagePreferences).
    QList<QByteArray> languages;
    for (const QString &l : m_roon->enabledNameLanguages())
        languages << Args().str(l).data();
    languages << Args().str(QStringLiteral(">en")).data();   // DuxRoon's UI is English
    call(QStringLiteral("GetMixes"), {QStringLiteral("Sooid"), QStringLiteral("string"), QStringLiteral("ResultCallback<DataList<Mix>>"), QStringLiteral("IList<string>")},
         Args().sooid(m_session->profileId()).str(localTime).collection(languages).data(), keep(QStringLiteral("mixes")));
    call(QStringLiteral("GetRoonEditorialPlaylists"), {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<DataList<Playlist>>")}, sooid,
         keep(QStringLiteral("roonPlaylists")));
    // GetProfileListening(Profile, DateTime now): the local wall clock (the Core keeps now - UtcNow).
    const qint64 wallMs = now.toMSecsSinceEpoch() + qint64(now.offsetFromUtc()) * 1000;
    call(QStringLiteral("GetProfileListening"), {QStringLiteral("Profile"), QStringLiteral("DateTime"), QStringLiteral("ResultCallback<ProfileListening>")},
         Args().ref(profile).int64(quint64(wallMs * 10000 + 621355968000000000LL)).data(), keep(QStringLiteral("listening")));
    loadHomeStats();
    call(QStringLiteral("GetOneBoxTopPerformers"), {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<DataList<PerformerLite>>")}, sooid,
         keep(QStringLiteral("recentArtists")));
    call(QStringLiteral("GetOneBoxFeaturedCoveredPerformer"), {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<OneBox_FeaturedCoveredPerformer>")}, sooid,
         keep(QStringLiteral("covered")));
    call(QStringLiteral("GetOneBoxFeaturedCollaboration"), {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<OneBox_FeaturedCollaboration>")}, sooid,
         keep(QStringLiteral("collaboration")));
    // Popular local stations: Radio::BrowseChannels{MaxDistance 100 km}, a handful.
    const QByteArray crit = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.RadioBrowseCriteria"), {{QStringLiteral("MaxDistance"), 100}});
    m_session->call(m_session->serviceOid(QStringLiteral("Radio")), QStringLiteral("Radio"), QStringLiteral("BrowseChannels"),
                    {QStringLiteral("Sooid"), QStringLiteral("RadioBrowseCriteria"), QStringLiteral("int?"), QStringLiteral("ResultCallback<DataList<Channel>>")},
                    sooid + crit + Args().boolean(true).integer(6).data(), keep(QStringLiteral("stations")), 20000);
    buildHome();
}

// Returns true once every answered section has its objects.
bool LiveSource::buildHome()
{
    const ObjectGraph &g = m_session->graph();
    bool complete = true;
    QVariantMap h = m_roon->home();
    auto list = [&](const QString &section) { return g.resolveItems(g.object(m_homeRoots.value(section))); };
    auto items = [&](const QString &section) -> QVariantList {
        const RoonObject *o = g.object(m_homeRoots.value(section));
        return o ? o->items : QVariantList{};
    };

    // Greeting and library tiles (Library service fields; the Composers tile is the classical count).
    if (const RoonObject *p = g.object(profileObjectOid()))
        h.insert(QStringLiteral("greeting"), QStringLiteral("Hi, %1").arg(p->str(QStringLiteral("Name")).section(QLatin1Char(' '), 0, 0)));
    if (const RoonObject *lib = g.first(QStringLiteral("Library")))
        h.insert(QStringLiteral("stats"), QVariantMap{{QStringLiteral("artists"), lib->field(QStringLiteral("MainPerformerCount"))},
                                                      {QStringLiteral("albums"), lib->field(QStringLiteral("AlbumCount"))},
                                                      {QStringLiteral("tracks"), lib->field(QStringLiteral("TrackCount"))},
                                                      {QStringLiteral("composers"), lib->field(QStringLiteral("ClassicalComposerCount"))}});

    // Recent activity: RecentItem {Type play|radio|add_to_library, Time, Album|Track|...}.
    for (const QString &section : {QStringLiteral("recentPlayed"), QStringLiteral("recentAdded")}) {
        if (!m_homeRoots.contains(section))
            continue;
        QVariantList rows;
        for (const QVariant &v : items(section)) {
            const QVariantMap it = v.toMap();
            const QDateTime at = fromTicks(it.value(QStringLiteral("Time")).toLongLong());
            const qint64 days = at.daysTo(QDateTime::currentDateTime());
            const QString when = days <= 0 ? QStringLiteral("today") : days == 1 ? QStringLiteral("yesterday") : QStringLiteral("%1 days ago").arg(days);
            QVariantMap row;
            if (const RoonObject *a = g.object(it.value(QStringLiteral("Album")).value<ObjRef>().oid)) {
                if (a->str(QStringLiteral("Title")).isEmpty()) { complete = false; continue; }
                row = albumCard(g, *a);
            } else if (const RoonObject *t = g.object(it.value(QStringLiteral("Track")).value<ObjRef>().oid)) {
                if (t->str(QStringLiteral("Title")).isEmpty()) { complete = false; continue; }
                row = trackRow(g, *t);
                if (row.take(QStringLiteral("_incomplete")).toBool())
                    complete = false;
            } else {
                continue;   // stations, searches... aren't shown in Recent activity cards
            }
            row.insert(QStringLiteral("when"), (section == QLatin1String("recentAdded") ? QStringLiteral("Added ") : QStringLiteral("Played ")) + when);
            rows.append(row);
            if (rows.size() >= 20)
                break;
        }
        h.insert(section, rows);
    }

    // Daily Picks: DailyPicksBox {Reason, SeedAlbum|SeedPerformer, DisplayAlbums, GeneratedForDate}.
    if (m_homeRoots.contains(QStringLiteral("dailyPicks"))) {
        QVariantList boxes;
        for (const QVariant &v : items(QStringLiteral("dailyPicks"))) {
            const QVariantMap b = v.toMap();
            QVariantMap seed;
            if (const RoonObject *sa = g.object(b.value(QStringLiteral("SeedAlbum")).value<ObjRef>().oid)) {
                if (sa->str(QStringLiteral("Title")).isEmpty()) { complete = false; continue; }
                seed = albumCard(g, *sa);
            } else if (const RoonObject *sp = g.object(b.value(QStringLiteral("SeedPerformer")).value<ObjRef>().oid)) {
                seed = personRow(g, *sp);
            }
            QVariantList albums;
            for (const RoonObject *a : g.resolveItems(g.object(b.value(QStringLiteral("DisplayAlbums")).value<ObjRef>().oid))) {
                if (a->str(QStringLiteral("Title")).isEmpty()) { complete = false; continue; }
                albums.append(albumCard(g, *a));
            }
            boxes.append(QVariantMap{{QStringLiteral("reason"), b.value(QStringLiteral("Reason"))},
                                     {QStringLiteral("date"), b.value(QStringLiteral("GeneratedForDate"))},
                                     {QStringLiteral("seed"), seed}, {QStringLiteral("albums"), albums}});
        }
        h.insert(QStringLiteral("dailyPicks"), boxes);
    }

    // New releases for you: AlbumWithExtras {Album, Review{Text, Author}}; Albums vs Singles by Album.Type.
    if (m_homeRoots.contains(QStringLiteral("newReleases"))) {
        QVariantList albums, singles;
        for (const QVariant &v : items(QStringLiteral("newReleases"))) {
            const QVariantMap x = v.toMap();
            const RoonObject *a = g.object(x.value(QStringLiteral("Album")).value<ObjRef>().oid);
            if (!a || a->str(QStringLiteral("Title")).isEmpty()) { complete = false; continue; }
            QVariantMap row = albumCard(g, *a);
            const QVariantMap review = x.value(QStringLiteral("Review")).toMap();
            row.insert(QStringLiteral("review"), plainCredits(review.value(QStringLiteral("Text")).toString()).simplified());
            const int type = row.value(QStringLiteral("type")).toInt();
            (type == 1 || type == 5 ? singles : albums).append(row);
        }
        h.insert(QStringLiteral("newAlbums"), albums.mid(0, 30));
        h.insert(QStringLiteral("newSingles"), singles.mid(0, 30));
    }

    // Daily Mixes: Mix {PerformerMixDescription{PerformerName, Photo, Avatar, Touchstones} | GenreMixDescription}.
    if (m_homeRoots.contains(QStringLiteral("mixes"))) {
        QVariantList mixes;
        for (const RoonObject *m : list(QStringLiteral("mixes"))) {
            QVariantMap d = m->field(QStringLiteral("PerformerMixDescription")).toMap();
            const bool genre = d.isEmpty();
            if (genre)
                d = m->field(QStringLiteral("GenreMixDescription")).toMap();
            if (d.isEmpty()) { complete = false; continue; }
            const QString name = genre ? d.value(QStringLiteral("GenreName")).toString() : d.value(QStringLiteral("PerformerName")).toString();
            QStringList touch;
            if (const RoonObject *tl = g.object(d.value(QStringLiteral("Touchstones")).value<ObjRef>().oid))
                for (const QVariant &t : tl->items)
                    touch << t.toString();
            QString image;
            for (const char *f : {"Photo", "Avatar"}) {
                if (const RoonObject *im = g.object(d.value(QLatin1String(f)).value<ObjRef>().oid)) {
                    static const QRegularExpression keyRe(QStringLiteral("^broker:///image/([^.]+)\\."));
                    if (const auto mm = keyRe.match(im->str(QStringLiteral("Url"))); mm.hasMatch()) {
                        image = mm.captured(1);
                        break;
                    }
                }
            }
            if (image.isEmpty() && genre)
                if (const RoonObject *ims = g.object(d.value(QStringLiteral("Images")).value<ObjRef>().oid))
                    for (const RoonObject *im : g.resolveItems(ims)) {
                        static const QRegularExpression keyRe(QStringLiteral("^broker:///image/([^.]+)\\."));
                        if (const auto mm = keyRe.match(im->str(QStringLiteral("Url"))); mm.hasMatch()) {
                            image = mm.captured(1);
                            break;
                        }
                    }
            mixes.append(QVariantMap{{QStringLiteral("oid"), QString::number(m->oid)}, {QStringLiteral("kind"), QStringLiteral("mix")},
                                     {QStringLiteral("title"), name + QStringLiteral(" Mix")},
                                     {QStringLiteral("subtitle"), touch.isEmpty() ? QString() : QStringLiteral("Featuring %1 and more").arg(touch.mid(0, 3).join(QStringLiteral(", ")))},
                                     {QStringLiteral("image"), image}});
        }
        h.insert(QStringLiteral("mixes"), mixes);
    }

    // Playlists by Roon: Playlist {Name, CuratedBy, Images}.
    if (m_homeRoots.contains(QStringLiteral("roonPlaylists"))) {
        QVariantList rows;
        for (const RoonObject *p : list(QStringLiteral("roonPlaylists"))) {
            if (p->str(QStringLiteral("Name")).isEmpty()) { complete = false; continue; }
            rows.append(QVariantMap{{QStringLiteral("oid"), QString::number(p->oid)}, {QStringLiteral("kind"), QStringLiteral("playlist")},
                                    {QStringLiteral("title"), p->str(QStringLiteral("Name"))},
                                    {QStringLiteral("subtitle"), QStringLiteral("by ") + p->str(QStringLiteral("CuratedBy"))},
                                    {QStringLiteral("image"), firstImage(g, *p)}});
            if (rows.size() >= 20)
                break;
        }
        h.insert(QStringLiteral("roonPlaylists"), rows);
    }

    // Recent listening: ProfileListening {DailyPlayTimeMinutes, Dates, WeeklyPlayTimeMinutes, TotalPlayTimeMinutes}.
    if (const RoonObject *pl = g.object(m_homeRoots.value(QStringLiteral("listening")))) {
        const RoonObject *daily = g.object(pl->ref(QStringLiteral("DailyPlayTimeMinutes")));
        const RoonObject *weekly = g.object(pl->ref(QStringLiteral("WeeklyPlayTimeMinutes")));
        if (!daily || !weekly) {
            complete = false;
        } else {
            QVariantList weeks;
            for (int w = 0; w < weekly->items.size(); ++w) {
                QVariantList days;
                for (int d = w * 7; d < qMin(int(daily->items.size()), w * 7 + 7); ++d)
                    days.append(daily->items.at(d).toInt());
                weeks.append(QVariantMap{{QStringLiteral("minutes"), weekly->items.at(w).toInt()}, {QStringLiteral("days"), days}});
            }
            h.insert(QStringLiteral("listening"), QVariantMap{{QStringLiteral("total"), pl->field(QStringLiteral("TotalPlayTimeMinutes")).toInt()},
                                                              {QStringLiteral("maxWeek"), pl->field(QStringLiteral("MaxWeeklyPlayTimeMinutes")).toInt()},
                                                              {QStringLiteral("maxDay"), pl->field(QStringLiteral("MaxDailyPlayTimeMinutes")).toInt()},
                                                              {QStringLiteral("weeks"), weeks}});
        }
    }

    // What you've been listening to: ProfileStats {Genres, TopPerformers, TopAlbums: HistogramItem{Value, Count minutes}}.
    if (const RoonObject *st = g.object(m_homeRoots.value(QStringLiteral("stats7")))) {
        auto hist = [&](const QString &field, int max) {
            QVariantList rows;
            const RoonObject *l = g.object(st->ref(field));
            if (!l) { complete = false; return rows; }
            for (const QVariant &v : l->items) {
                const QVariantMap hi = v.toMap();
                const RoonObject *o = g.object(hi.value(QStringLiteral("Value")).value<ObjRef>().oid);
                if (!o || (o->str(QStringLiteral("Name")).isEmpty() && o->str(QStringLiteral("Title")).isEmpty())) { complete = false; continue; }
                QVariantMap row = field == QLatin1String("TopAlbums") ? albumCard(g, *o)
                                : field == QLatin1String("TopPerformers") ? personRow(g, *o)
                                : QVariantMap{{QStringLiteral("title"), o->str(QStringLiteral("Name"))}, {QStringLiteral("key"), o->str(QStringLiteral("Name"))},
                                              {QStringLiteral("oid"), QString::number(o->oid)}, {QStringLiteral("image"), imageKeyOf(g, *o)}};
                row.insert(QStringLiteral("minutes"), hi.value(QStringLiteral("Count")).toInt());
                rows.append(row);
                if (rows.size() >= max)
                    break;
            }
            return rows;
        };
        QStringList periods;
        if (const RoonObject *vp = g.object(st->ref(QStringLiteral("ValidPeriods"))))
            for (const QVariant &p : vp->items)
                periods << p.toString();
        h.insert(QStringLiteral("stats7"), QVariantMap{{QStringLiteral("period"), st->str(QStringLiteral("Period"))},
                                                       {QStringLiteral("periods"), periods},
                                                       {QStringLiteral("genres"), hist(QStringLiteral("Genres"), 6)},
                                                       {QStringLiteral("artists"), hist(QStringLiteral("TopPerformers"), 4)},
                                                       {QStringLiteral("albums"), hist(QStringLiteral("TopAlbums"), 4)},
                                                       {QStringLiteral("maxArtist"), st->field(QStringLiteral("MaxPerformerPlayTimeMinutes")).toInt()},
                                                       {QStringLiteral("maxAlbum"), st->field(QStringLiteral("MaxAlbumPlayTimeMinutes")).toInt()}});
    }

    // Popular local stations.
    if (m_homeRoots.contains(QStringLiteral("stations"))) {
        QVariantList rows;
        for (const RoonObject *c : list(QStringLiteral("stations"))) {
            if (c->str(QStringLiteral("Name")).isEmpty()) { complete = false; continue; }
            rows.append(stationRow(g, *c));
        }
        h.insert(QStringLiteral("stations"), rows);
    }

    // Your recent artists.
    if (m_homeRoots.contains(QStringLiteral("recentArtists"))) {
        QVariantList rows;
        for (const RoonObject *p : list(QStringLiteral("recentArtists"))) {
            if (p->str(QStringLiteral("Name")).isEmpty()) { complete = false; continue; }
            rows.append(personRow(g, *p));
            if (rows.size() >= 20)
                break;
        }
        h.insert(QStringLiteral("recentArtists"), rows);
    }

    // Genres for you: the featured cards (Performing the music of / Collaborators) with their tracks.
    QVariantList featured;
    auto tracksOf = [&](const QVariantMap &card, QVariantList *people) {
        QStringList oids;
        for (const RoonObject *t : g.resolveItems(g.object(card.value(QStringLiteral("Tracks")).value<ObjRef>().oid))) {
            oids << QString::number(t->oid);
            if (people && people->size() < 3) {
                const RoonObject *al = g.object(t->ref(QStringLiteral("Album")));
                const QVariantList perf = [&] { bool c = true; return creditsOf(g, *t, &c).value(QStringLiteral("performedBy")).toList(); }();
                if (!perf.isEmpty()) {
                    QVariantMap who = perf.first().toMap();
                    who.insert(QStringLiteral("subtitle"), t->str(QStringLiteral("Title")));
                    who.insert(QStringLiteral("image"), al ? imageKeyOf(g, *al) : QString());
                    people->append(who);
                }
            }
        }
        return oids;
    };
    if (m_homeInline.contains(QStringLiteral("covered"))) {
        const QVariantMap c = m_homeInline.value(QStringLiteral("covered")).toMap();
        if (const RoonObject *p = g.object(c.value(QStringLiteral("Performer")).value<ObjRef>().oid)) {
            QVariantList people;
            const QStringList tracks = tracksOf(c, &people);
            QVariantMap card = personRow(g, *p);
            card.insert(QStringLiteral("kind"), QStringLiteral("covered"));
            card.insert(QStringLiteral("label"), QStringLiteral("Performing the music of"));
            card.insert(QStringLiteral("tracks"), tracks);
            card.insert(QStringLiteral("people"), people);
            featured.append(card);
        }
    }
    if (m_homeInline.contains(QStringLiteral("collaboration"))) {
        const QVariantMap c = m_homeInline.value(QStringLiteral("collaboration")).toMap();
        QStringList names;
        QVariantList who;
        for (const RoonObject *p : g.resolveItems(g.object(c.value(QStringLiteral("Performers")).value<ObjRef>().oid))) {
            names << performerName(*p);
            who.append(personRow(g, *p));
        }
        if (!names.isEmpty()) {
            featured.append(QVariantMap{{QStringLiteral("kind"), QStringLiteral("collaboration")}, {QStringLiteral("label"), QStringLiteral("Collaborators")},
                                        {QStringLiteral("title"), names.mid(0, 2).join(QStringLiteral(" and "))},
                                        {QStringLiteral("people"), who}, {QStringLiteral("tracks"), tracksOf(c, nullptr)}});
        }
    }
    h.insert(QStringLiteral("featured"), featured);
    m_roon->setHome(h);
    return complete;
}

// My playlists: the Playlists service's AllPlaylists and AllPlaylistFolders.
void LiveSource::publishPlaylists()
{
    const ObjectGraph &g = m_session->graph();
    const RoonObject *svc = g.first(QStringLiteral("Playlists"));
    const RoonObject *rootFolder = svc ? g.object(svc->ref(QStringLiteral("RootFolder"))) : nullptr;
    const QString rootFolderHex = rootFolder ? QString::fromLatin1(rootFolder->field(QStringLiteral("PlaylistFolderId")).toByteArray().toHex()) : QString();
    QVariantList folders;
    for (const RoonObject *f : g.resolveItems(svc ? g.object(svc->ref(QStringLiteral("AllPlaylistFolders"))) : nullptr)) {
        if (f->field(QStringLiteral("IsDeleted")).toBool())
            continue;
        const QString fid = QString::fromLatin1(f->field(QStringLiteral("PlaylistFolderId")).toByteArray().toHex());
        if (fid.isEmpty() || fid == rootFolderHex)
            continue;
        const int ftype = f->field(QStringLiteral("FolderType")).toInt();
        const int count = f->field(QStringLiteral("TotalPlaylistCount")).toInt();
        // Custom(0), Profile(1), Shared(2), Tidal(5) always shown when present; Imported(3)/ITunes(4)/Qobuz(6)/KKBox(7) when non-empty.
        if (ftype != 0 && ftype != 1 && ftype != 2 && ftype != 5 && count <= 0)
            continue;
        const RoonObject *parentObj = g.object(f->ref(QStringLiteral("Parent")));
        QString parentHex = parentObj ? QString::fromLatin1(parentObj->field(QStringLiteral("PlaylistFolderId")).toByteArray().toHex()) : QString();
        if (parentHex == rootFolderHex)
            parentHex.clear();
        folders.append(QVariantMap{
            {QStringLiteral("id"), fid},
            {QStringLiteral("name"), f->str(QStringLiteral("Name")).trimmed()},
            {QStringLiteral("folderType"), ftype},
            {QStringLiteral("count"), count},
            {QStringLiteral("parentId"), parentHex},
            {QStringLiteral("custom"), ftype == 0},
            {QStringLiteral("tidal"), ftype == 5},
        });
    }
    QVariantList rows;
    for (const RoonObject *p : g.resolveItems(svc ? g.object(svc->ref(QStringLiteral("AllPlaylists"))) : nullptr)) {
        if (p->str(QStringLiteral("Name")).isEmpty())
            continue;
        QString image;
        for (const RoonObject *im : g.resolveItems(g.object(p->ref(QStringLiteral("Images"))))) {
            static const QRegularExpression keyRe(QStringLiteral("^broker:///image/([^.]+)\\."));
            const auto m = keyRe.match(im->str(QStringLiteral("Url")));
            if (m.hasMatch()) {
                image = m.captured(1);
                break;
            }
        }
        const int tracks = p->field(QStringLiteral("TrackCount")).isValid() ? p->field(QStringLiteral("TrackCount")).toInt() : p->field(QStringLiteral("ItemCount")).toInt();
        const qint64 length = p->field(QStringLiteral("LengthSeconds")).toLongLong();
        // PlaylistType (catalog): Sooloos 5 and Smart 15 are Roon's own and editable; TIDAL,
        // Qobuz, iTunes... are not ("You can't make changes to TIDAL playlists.").
        const int type = p->field(QStringLiteral("Type")).toInt();
        const QString name = p->str(QStringLiteral("Name")).trimmed();
        QString folderHex = QString::fromLatin1(p->field(QStringLiteral("PlaylistFolderId")).toByteArray().toHex());
        if (folderHex == rootFolderHex)
            folderHex.clear();
        const quint64 ownerOid = p->ref(QStringLiteral("Profile"));
        rows.append(QVariantMap{
            {QStringLiteral("key"), QString::fromLatin1(p->field(QStringLiteral("PlaylistId")).toByteArray().toHex())},
            {QStringLiteral("oid"), QString::number(p->oid)},
            {QStringLiteral("title"), name},
            {QStringLiteral("sortKey"), p->str(QStringLiteral("SortKey")).isEmpty() ? name.toLower() : p->str(QStringLiteral("SortKey"))},
            {QStringLiteral("subtitle"), playlistSubtitle(tracks, length)},
            {QStringLiteral("smart"), type == 15},
            {QStringLiteral("image"), image},
            {QStringLiteral("tracks"), tracks},
            {QStringLiteral("length"), length},
            // .NET DateTime.ToBinary: the top two bits are the Kind, the rest ticks.
            {QStringLiteral("modified"), qint64(p->field(QStringLiteral("ModificationTime")).toULongLong() & 0x3fffffffffffffffULL)},
            {QStringLiteral("deletable"), p->field(QStringLiteral("IsDeletable")).toBool()},
            {QStringLiteral("editable"), !p->field(QStringLiteral("IsReadOnly")).toBool() && (type == 5 || type == 15)},
            {QStringLiteral("folderId"), folderHex},
            {QStringLiteral("owner"), ownerOid ? QString::number(ownerOid) : QString()},
        });
    }
    m_roon->setPlaylistFolders(folders);
    m_roon->setPlaylistRows(rows);
}

void LiveSource::followZone()
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const ObjectGraph &g = m_session->graph();
    const QString wanted = m_roon->currentZoneId();
    const RoonObject *zone = nullptr;
    for (const RoonObject *z : liveZones())
        if (QString::fromLatin1(z->field(QStringLiteral("ZoneId")).toByteArray().toHex()) == wanted) {
            zone = z;
            break;
        }
    quint64 track = 0;
    if (zone) {
        const RoonObject *np = g.object(zone->ref(QStringLiteral("NowPlaying")));
        for (const RoonObject *tt : g.resolveItems(np ? g.object(np->ref(QStringLiteral("Tracks"))) : nullptr))
            if (tt->field(QStringLiteral("IsCurrent")).toBool() || !track)
                track = tt->ref(QStringLiteral("Track"));
        // Position and play state come from the public link (zones_seek_changed).
    }
    // Zone settings mirror (name, crossfade, volume leveling, sleep timer) from the internal Zone.
    if (zone) {
        QVariantMap zs{{QStringLiteral("name"), zone->str(QStringLiteral("Name"))},
                       {QStringLiteral("crossfade"), zone->field(QStringLiteral("CrossFade")).toInt()},
                       {QStringLiteral("leveling"), zone->field(QStringLiteral("VolumeLeveling")).toInt()},
                       {QStringLiteral("sleepOn"), zone->field(QStringLiteral("IsSleepTimerEnabled")).toBool()},
                       {QStringLiteral("sleepMinutes"), zone->field(QStringLiteral("SleepTimerDurationMinutes")).toInt()}};
        const qint64 exp = zone->field(QStringLiteral("SleepTimerExpiration")).toLongLong();
        if (exp)
            zs.insert(QStringLiteral("sleepUntil"), QDateTime::fromMSecsSinceEpoch(((exp & ((qint64(1) << 62) - 1)) - 621355968000000000LL) / 10000));
        m_roon->setZoneSettings(zs);
    }
    // Links and credits for the player bar and Now Playing; re-published as people load.
    if (const RoonObject *t = track ? g.object(track) : nullptr) {
        bool complete = true;
        QVariantMap info = creditsOf(g, *t, &complete);
        const RoonObject *album = g.object(t->ref(QStringLiteral("Album")));
        info.insert(QStringLiteral("oid"), QString::number(track));
        info.insert(QStringLiteral("trackKey"), QString::number(t->field(QStringLiteral("TrackId")).toULongLong()));
        info.insert(QStringLiteral("albumKey"), album ? QString::number(album->field(QStringLiteral("AlbumId")).toULongLong()) : QString());
        info.insert(QStringLiteral("albumTitle"), album ? albumTitle(*album) : QString());
        info.insert(QStringLiteral("format"), t->str(QStringLiteral("Format")));
        info.insert(QStringLiteral("favorite"), profileFlag(t->field(QStringLiteral("IsFavorite")), m_session->profileId()));
        // Now Playing's other pages: the artist (Roon's MainPerformer credit, else the first
        // performer), the album review and the composition text. Loaded once per track/artist
        // while the page is open; followZone runs every second, so the answers are kept in
        // m_npExtra and put back into each rebuilt info.
        if (m_npDetails) {
            const QVariantList main = info.value(QStringLiteral("mainPerformers")).toList();
            const QVariantList performers = main.isEmpty() ? info.value(QStringLiteral("performedBy")).toList() : main;
            loadNowPlayingDetails(track, performers.value(0).toMap().value(QStringLiteral("key")).toString());
        }
        if (m_npDetailsTrack == track)
            for (auto it = m_npExtra.cbegin(); it != m_npExtra.cend(); ++it)
                info.insert(it.key(), it.value());
        m_roon->setNowPlayingInfo(info);
        m_npIncomplete = !complete;
    } else {
        m_roon->setNowPlayingInfo({});
        m_npIncomplete = false;
    }
    if (track == m_lyricsTrack)
        return;
    if (m_lyricsTrack)
        m_session->release(m_lyricsTrack);
    m_lyricsTrack = track;
    if (!track) {
        m_roon->clearLyricsData();
        return;
    }
    m_session->retain(track);
    const RoonObject *t = g.object(track);
    const RoonObject *album = t ? g.object(t->ref(QStringLiteral("Album"))) : nullptr;
    RoonController::LyricsQuery q;
    q.title = t ? t->str(QStringLiteral("Title")) : QString();
    q.artist = album ? plainCredits(album->str(QStringLiteral("PerformedBy"))) : QString();
    q.album = album ? album->str(QStringLiteral("Title")) : QString();
    q.durationSeconds = t ? t->field(QStringLiteral("LengthSeconds")).toInt() : 0;
    QPointer<LiveSource> self(this);
    m_roon->requestLyrics(q, [self, track] {
        if (!self || !self->m_session || self->m_lyricsTrack != track)
            return;
        self->m_session->call(self->m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetLyrics"),
                              {QStringLiteral("TrackBase"), QStringLiteral("ResultCallback<Lyrics>")}, Args().ref(track).data(),
                              [self, track](const CallResult &r) {
            if (!self || self->m_lyricsTrack != track)
                return;
            if (!r.success) {   // NotFound: Roon has no lyrics for this track either
                self->m_roon->clearLyricsData();
                return;
            }
            const QVariantMap m = self->m_session->graph().decodeReturnValue(r.payload).toMap();
            const QString lrc = m.value(QStringLiteral("LRC")).toString();
            self->m_roon->setLyricsData(lrc, m.value(QStringLiteral("Text")).toString(),
                                        QStringLiteral("Roon"));
            // Handoff Roon's internal LRC to DMS's lyrics-provider.js so DMS doesn't need
            // a separate display_zone extension when DuxRoon is running.
            if (!lrc.trimmed().isEmpty()) {
                const QVariantMap np = self->m_roon->nowPlaying();
                const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
                    + QStringLiteral("/DankMaterialShell/plugins/roon/lyrics");
                QDir().mkpath(dir);
                QSaveFile sf(dir + QStringLiteral("/loom-state.json"));
                if (sf.open(QIODevice::WriteOnly)) {
                    const QJsonObject obj{
                        {QStringLiteral("pid"), qint64(QCoreApplication::applicationPid())},
                        {QStringLiteral("title"), np.value(QStringLiteral("title")).toString()},
                        {QStringLiteral("artist"), np.value(QStringLiteral("artist")).toString()},
                        {QStringLiteral("length"), np.value(QStringLiteral("length")).toDouble()},
                        {QStringLiteral("lrc"), lrc},
                    };
                    sf.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
                    sf.commit();
                }
            }
        });
    });
}

void LiveSource::updateServices()
{
    // Sooloos.Broker.Api.LoginStatus: 4 = LoginSucceeded.
    QVariantList services;
    const ObjectGraph &g = m_session->graph();
    const QList<std::pair<QString, QString>> known = {{QStringLiteral("Tidal"), QStringLiteral("TIDAL")},
                                                      {QStringLiteral("Qobuz"), QStringLiteral("Qobuz")},
                                                      {QStringLiteral("KKBox"), QStringLiteral("KKBOX")},
                                                      {QStringLiteral("Nugs"), QStringLiteral("nugs")}};
    for (const auto &[type, name] : known) {
        const RoonObject *o = g.first(type);
        // nugs also needs an account that can stream (IsStreamingCapable / HasValidSubscription).
        if (type == QLatin1String("Nugs") && o && !o->field(QStringLiteral("IsStreamingCapable")).toBool() && !o->field(QStringLiteral("HasValidSubscription")).toBool())
            continue;
        if (o && o->field(QStringLiteral("LoginStatus")).toInt() == 4)
            services.append(QVariantMap{{QStringLiteral("id"), type.toLower()}, {QStringLiteral("name"), name}});
    }
    if (services != m_roon->services())
        m_roon->setServices(services);
    // Shelves a page asked for before the service was signed in and loaded.
    const QHash<QString, QVariantMap> pending = std::exchange(m_pendingShelves, {});
    for (const QVariantMap &a : pending)
        loadShelf(a);   // parks itself again if its service still isn't there
}

// A streaming shelf: <Service>::<method>(int offset, int count, cb<PartialList<T>>), the
// TIDAL genre/mood ones with the TidalGenre/TidalMood struct first, GetGenres/GetMoods
// (cb<IList<TidalGenre|TidalMood>>). Sections and methods follow Roon's desktoptidal.broo;
// every call verified read-only with tools/callprobe (2026-11-26). args: service, method,
// key, kind ("genre"|"mood") + name + path for the genre/mood shelves, more (next page).
void LiveSource::loadShelf(const QVariantMap &a)
{
    const QString service = a.value(QStringLiteral("service")).toString();
    const QString method = a.value(QStringLiteral("method")).toString();
    const QString key = a.value(QStringLiteral("key")).toString();
    const QString type = service == QLatin1String("tidal") ? QStringLiteral("Tidal") : service == QLatin1String("kkbox") ? QStringLiteral("KKBox")
                       : service == QLatin1String("nugs") ? QStringLiteral("Nugs") : QStringLiteral("Qobuz");
    if (key.isEmpty())
        return;
    const bool ready = m_session && m_session->state() == Session::State::Ready;
    const RoonObject *svcObj = ready ? m_session->graph().first(type) : nullptr;
    if (!svcObj || svcObj->field(QStringLiteral("LoginStatus")).toInt() != 4) {
        // A page asked before the link (or the service) was up: answer it once it is
        // (updateServices replays these).
        if (!a.value(QStringLiteral("more")).toBool()) {
            m_pendingShelves.insert(key, a);
            m_roon->shelfModel(key)->setLoading(true);
        }
        return;
    }
    const quint64 svc = svcObj->oid;
    const bool more = a.value(QStringLiteral("more")).toBool();
    if (more && (m_shelfLoading.contains(key) || m_shelfRetained.value(key).size() >= m_shelfTotal.value(key)))
        return;
    const int offset = more ? int(m_shelfRetained.value(key).size()) : 0;
    const int gen = more ? m_shelfGen.value(key) : ++m_shelfGen[key];
    constexpr int kPage = 50;   // Roon's services answer up to 100 per call
    // Qobuz / KKBOX / nugs: the shelf table (intern/GapCalls.h) names each method's element type and, for Qobuz, the
    // genre filter (a comma separated list of Qobuz genre ids in `path`; none = "All genres").
    const bool tidal = type == QLatin1String("Tidal");
    const auto spec = tidal ? std::optional<calls::ShelfSpec>() : calls::shelfSpec(type, method);
    const bool qobuzGenres = type == QLatin1String("Qobuz") && method == QLatin1String("GetGenres");
    if (!tidal && !spec && !qobuzGenres)
        return;
    const bool lists = tidal ? (method == QLatin1String("GetGenres") || method == QLatin1String("GetMoods")) : qobuzGenres;
    QString of = QStringLiteral("AlbumLite");
    if (method.contains(QLatin1String("Playlists")) || method.contains(QLatin1String("Mixes")))
        of = QStringLiteral("Playlist");
    else if (method.contains(QLatin1String("Artists")))
        of = QStringLiteral("PerformerLite");
    else if (method.contains(QLatin1String("Tracks")))
        of = QStringLiteral("TrackLite");
    if (spec)
        of = spec->element;
    QStringList params;
    QByteArray args;
    const QString by = a.value(QStringLiteral("kind")).toString();   // genre / mood shelves
    if (qobuzGenres) {
        const Call c = calls::qobuzGenres(a.value(QStringLiteral("parent")).toString());
        params = c.types;
        args = c.args;
    } else if (spec) {
        QStringList genres = a.value(QStringLiteral("path")).toString().split(QLatin1Char(','), Qt::SkipEmptyParts);
        const Call c = calls::shelfCall(*spec, offset, kPage, genres);
        params = c.types;
        args = c.args;
    } else if (lists) {
        params << QStringLiteral("ResultCallback<IList<%1%2>>").arg(type, method == QLatin1String("GetGenres") ? QStringLiteral("Genre") : QStringLiteral("Mood"));
    } else {
        if (by == QLatin1String("genre") || by == QLatin1String("mood")) {
            const QString structType = QStringLiteral("%1%2").arg(type, by == QLatin1String("genre") ? QStringLiteral("Genre") : QStringLiteral("Mood"));
            params << structType;
            args += buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.") + structType,
                                {{QStringLiteral("Name"), a.value(QStringLiteral("name")).toString()},
                                 {QStringLiteral("Path"), a.value(QStringLiteral("path")).toString()}});
        }
        params << QStringLiteral("int") << QStringLiteral("int") << QStringLiteral("ResultCallback<PartialList<%1>>").arg(of);
        args += Args().integer(offset).integer(kPage).data();
    }
    m_shelfLoading.insert(key);
    m_roon->shelfModel(key)->setLoading(true);
    const QString rowKind = method == QLatin1String("GetMoods") ? QStringLiteral("mood") : QStringLiteral("genre");
    QPointer<LiveSource> self(this);
    m_session->call(svc, type, method, params, args, [self, key, of, lists, gen, offset, rowKind](const CallResult &r) {
        if (!self || !self->m_session || self->m_shelfGen.value(key) != gen)
            return;   // a reload superseded this answer
        self->m_shelfLoading.remove(key);
        RowModel *model = self->m_roon->shelfModel(key);
        model->setLoading(false);
        if (!r.success) {
            qWarning("duxroon: %s: %s", qPrintable(key), qPrintable(r.status));
            if (offset == 0)
                model->setTotal(model->count());
            return;
        }
        ObjectGraph &g = self->m_session->graph();
        if (lists) {
            QVariantList rows = decodeNamedList(g, r.payload);
            for (QVariant &row : rows) {
                QVariantMap m = row.toMap();
                m.insert(QStringLiteral("kind"), rowKind);
                row = m;
            }
            model->setRows(rows);
            model->setTotal(int(rows.size()));
            return;
        }
        const QVariant v = g.decodeReturnValue(r.payload);
        QVariantMap root;
        if (v.metaType() == QMetaType::fromType<ObjRef>()) {
            if (const RoonObject *o = g.object(v.value<ObjRef>().oid))
                for (auto it = o->fields.cbegin(); it != o->fields.cend(); ++it)
                    root.insert(it.key(), it.value());
        } else {
            root = v.toMap();
        }
        QList<quint64> refs;
        const QVariant items = root.value(QStringLiteral("Items"));
        if (items.metaType() == QMetaType::fromType<ObjRef>()) {
            if (const RoonObject *list = g.object(items.value<ObjRef>().oid))
                for (const RoonObject *o : g.resolveItems(list))
                    refs.append(o->oid);
        } else if (items.metaType() == QMetaType::fromType<QByteArray>() && of == QLatin1String("NugsArtist")) {
            // PartialList<NugsArtist>: inline {ArtistId, NumShows, NumAlbums, ArtistName, Artist} structs; the shelf shows the PerformerLite.
            for (const QVariant &v : g.decodeInlineList(items.toByteArray())) {
                const QVariant ar = v.toMap().value(QStringLiteral("Artist"));
                if (ar.metaType() == QMetaType::fromType<ObjRef>() && ar.value<ObjRef>().oid)
                    refs.append(ar.value<ObjRef>().oid);
            }
        } else if (items.metaType() == QMetaType::fromType<QByteArray>()) {
            BinaryReader rd(items.toByteArray());
            const quint32 n = rd.flexInt();
            for (quint32 i = 0; i < n && rd.ok(); ++i)
                refs.append(rd.flexLong());
        }
        for (quint64 oid : std::as_const(refs))
            self->m_session->retain(oid);
        QList<quint64> &kept = self->m_shelfRetained[key];
        if (offset == 0) {
            for (quint64 oid : std::as_const(kept))
                self->m_session->release(oid);
            kept = refs;
        } else {
            kept += refs;
        }
        // TotalCount is absent on an empty shelf; a short page also means the end.
        const QVariant tc = root.value(QStringLiteral("TotalCount"));
        int total = tc.isValid() ? tc.toInt() : int(kept.size());
        if (refs.size() < kPage)
            total = qMin(total, int(kept.size()));
        self->m_shelfTotal.insert(key, total);
        const QString rowOf = of == QLatin1String("NugsArtist") ? QStringLiteral("PerformerLite") : of;
        auto fill = [self, key, rowOf, gen] {
            const QString &of = rowOf;
            if (!self || !self->m_session || self->m_shelfGen.value(key) != gen)
                return true;
            const ObjectGraph &g = self->m_session->graph();
            QVariantList rows;
            bool complete = true;
            for (quint64 oid : self->m_shelfRetained.value(key)) {
                const RoonObject *o = g.object(oid);
                if (!o || !o->loaded || !hasName(*o)) {
                    complete = false;
                    continue;
                }
                const int source = o->field(QStringLiteral("ContentSource")).toInt();   // MediaSource flags
                if (of == QLatin1String("AlbumLite")) {
                    QVariantMap row = albumCard(g, *o);
                    row.insert(QStringLiteral("explicit"), o->field(QStringLiteral("ContainsExplicitContent")).toBool());
                    row.insert(QStringLiteral("tidal"), bool(source & 0x80));
                    row.insert(QStringLiteral("inLibrary"), bool(source & 0x01) || o->field(QStringLiteral("LibraryAlbumId")).toULongLong() != 0);
                    rows.append(row);
                } else if (of == QLatin1String("PerformerLite")) {
                    QVariantMap row = artistRow(g, *o);
                    row.insert(QStringLiteral("kind"), QStringLiteral("artist"));
                    row.insert(QStringLiteral("title"), row.value(QStringLiteral("name")));
                    rows.append(row);
                } else if (of == QLatin1String("TrackLite")) {
                    const QVariantMap t = trackRow(g, *o);
                    if (t.contains(QStringLiteral("_incomplete")))
                        complete = false;
                    QString artistKey;
                    if (const RoonObject *album = g.object(o->ref(QStringLiteral("Album"))))
                        for (const RoonObject *p : g.resolveItems(g.object(album->ref(QStringLiteral("MainPerformers")))))
                            if (p->field(QStringLiteral("PerformerId")).toULongLong()) {
                                artistKey = QString::number(p->field(QStringLiteral("PerformerId")).toULongLong());
                                break;
                            }
                    rows.append(QVariantMap{
                        {QStringLiteral("kind"), QStringLiteral("track")},
                        {QStringLiteral("key"), t.value(QStringLiteral("key"))},
                        {QStringLiteral("oid"), t.value(QStringLiteral("oid"))},
                        {QStringLiteral("title"), t.value(QStringLiteral("title"))},
                        {QStringLiteral("artist"), t.value(QStringLiteral("subtitle"))},
                        {QStringLiteral("artistKey"), artistKey},
                        {QStringLiteral("album"), t.value(QStringLiteral("detail"))},
                        {QStringLiteral("albumKey"), t.value(QStringLiteral("albumKey"))},
                        {QStringLiteral("length"), t.value(QStringLiteral("trailing"))},
                        {QStringLiteral("image"), t.value(QStringLiteral("image"))},
                        {QStringLiteral("explicit"), o->field(QStringLiteral("ContainsExplicitContent")).toBool()},
                        {QStringLiteral("tidal"), bool(source & 0x80)},
                        {QStringLiteral("inLibrary"), bool(source & 0x01) || o->field(QStringLiteral("LibraryTrackId")).toULongLong() != 0},
                    });
                } else if (of == QLatin1String("Playlist")) {
                    // Library images are broker:///image/<key> on the Core; streaming
                    // playlists point at the service's own http(s) image URLs.
                    const RoonObject *images = g.object(o->ref(QStringLiteral("Images")));
                    QString image;
                    for (const RoonObject *im : g.resolveItems(images)) {
                        static const QRegularExpression keyRe(QStringLiteral("^broker:///image/([^.]+)\\."));
                        const QString url = im->str(QStringLiteral("Url"));
                        if (const auto m = keyRe.match(url); m.hasMatch()) {
                            image = m.captured(1);
                            break;
                        }
                        if (url.startsWith(QLatin1String("http://")) || url.startsWith(QLatin1String("https://"))) {
                            image = QStringLiteral("https://") + url.section(QStringLiteral("://"), 1);
                            break;
                        }
                    }
                    if (image.isEmpty() && images && images->count > 0)
                        complete = false;   // image objects can land a batch later; refill then
                    // Mix cards: "A, B, C, and more" from SampleArtistNames (Roon's tidal_mix_card).
                    QStringList sample;
                    if (const RoonObject *names = g.object(o->ref(QStringLiteral("SampleArtistNames"))))
                        for (const QVariant &n : names->items)
                            if (n.metaType() == QMetaType::fromType<QString>() && !n.toString().isEmpty())
                                sample << n.toString();
                    QString sampleLine = sample.mid(0, 3).join(QStringLiteral(", "));
                    if (sample.size() > 3)
                        sampleLine += QStringLiteral(", and more");
                    const int tracks = o->field(QStringLiteral("ItemCount")).toInt();
                    rows.append(QVariantMap{
                        {QStringLiteral("kind"), QStringLiteral("playlist")},
                        {QStringLiteral("oid"), QString::number(o->oid)},
                        {QStringLiteral("key"), QString::fromLatin1(o->field(QStringLiteral("PlaylistId")).toByteArray().toHex())},
                        {QStringLiteral("title"), o->str(QStringLiteral("Name")).trimmed()},
                        {QStringLiteral("artist"), tracks ? QStringLiteral("%1 tracks").arg(tracks) : QString()},
                        {QStringLiteral("subtitle"), sampleLine},
                        {QStringLiteral("image"), image},
                        {QStringLiteral("tidal"), bool(source & 0x80) || o->field(QStringLiteral("Source")).toInt() & 0x80},
                    });
                }
            }
            RowModel *m = self->m_roon->shelfModel(key);
            m->setRows(rows);
            m->setTotal(qMax(int(rows.size()), self->m_shelfTotal.value(key)));
            return complete;
        };
        if (!fill()) {
            // Item objects stream in after the answer; refill on the next batches.
            auto *conn = new QMetaObject::Connection;
            *conn = connect(&self->m_session->graph(), &ObjectGraph::flushed, self.data(), [fill, conn] {
                if (fill()) {
                    QObject::disconnect(*conn);
                    delete conn;
                }
            });
        }
    }, 30000);
}

void LiveSource::onClosed(const QString &reason)
{
    qWarning("duxroon: internal link closed: %s", qPrintable(reason));
    // Shelf items were this session's objects: every shelf asks again on its next showing.
    m_shelfRetained.clear();
    m_shelfTotal.clear();
    m_shelfLoading.clear();
    m_roon->refreshShelves();
    m_roon->setInternalLink(QStringLiteral("offline"));
    m_albumOid = 0;
    m_searchRoot = 0;
    m_searchWatch.clear();
    m_recentsRoot = 0;
    m_recentsLoading = false;
    m_recentsWatch.clear();
    m_recentItems.clear();
    m_genreOid = 0;
    m_genreName.clear();   // the next session asks for the genre again
    // These oids went with the session: never release, Discard or read them on the next one.
    m_folderOid = 0;   // the folder page resolves its location again
    m_listRoots.clear();
    resetGapState();
    dropFocus();
    if (m_session)
        m_session->deleteLater();
    m_session = nullptr;
    publishCorePrefs();
    m_coreSettingsTimer.start();
    scheduleRetry();
}

void LiveSource::scheduleRetry()
{
    const int n = int(std::size(kRetryMs));
    m_retry.start(kRetryMs[qMin(m_attempt, n - 1)]);
    ++m_attempt;
}

void LiveSource::handleCommand(const QString &command, const QVariantMap &args)
{
    if (handleFocusCommand(command, args))
        return;
    if (handleViewCommand(command, args) || handleMoreCommand(command, args))
        return;
    if (handleEditCommand(command, args) || handleCoreSettingsCommand(command, args) || handleDiscoverCommand(command, args))
        return;
    if (command == QLatin1String("rescan")) {
        QStringList hosts;
        const QString manual = m_roon->manualCoreHost();
        if (!manual.isEmpty())
            hosts << manual;
        m_sood.query(2500, hosts);
        return;
    }
    if (command == QLatin1String("connectManualCore")) {
        if (args.contains(QStringLiteral("host"))) {
            const QString h = args.value(QStringLiteral("host")).toString().trimmed();
            m_roon->setManualCoreHost(h);
            QSettings().remove(QStringLiteral("core/uniqueId"));
        }
        m_retry.stop();
        m_attempt = 0;
        m_haveCore = false;
        if (m_session) {
            m_session->disconnect(this);
            m_session->deleteLater();
            m_session = nullptr;
        }
        discover();
        return;
    }
    if (command == QLatin1String("chooseCore")) {
        const QString id = args.value(QStringLiteral("id")).toString();
        for (const CoreInfo &c : m_sood.cores())
            if (c.uniqueId == id) {
                m_core = c;
                m_haveCore = true;
                QSettings().setValue(QStringLiteral("core/uniqueId"), id);
                QSettings().remove(QStringLiteral("core/profile"));
                connectTo(c);
                publishCores();
            }
        return;
    }
    if (command == QLatin1String("reconnect")) {
        if (m_haveCore)
            connectTo(m_core);
        return;
    }
    if (command == QLatin1String("forgetPairing")) {
        m_public.forgetPairing();
        return;
    }
    if (command == QLatin1String("prefsChanged")) {
        // Sort, hidden-items and album-display prefs. Taken in before the Ready check: a pref
        // changed while connecting is applied now, and onReady() runs the library with it.
        applyPrefs();
        const QString key = args.value(QStringLiteral("key")).toString();
        if (key == QLatin1String("albumCompilation"))
            return;   // the badge is drawn from Roon.prefs in QML; rows don't change
        if (!m_session || m_session->state() != Session::State::Ready)
            return;
        restartLibrary();
        if (m_artistOid) {
            const QString artistKey = m_roon->artist().value(QStringLiteral("key")).toString();
            if (!artistKey.isEmpty()) {
                performerAlbums(m_artistOid, artistKey, QStringLiteral("discography"), false, false);
                performerAlbums(m_artistOid, artistKey, QStringLiteral("libraryGroups"), true, true);
            }
        }
        if (m_genreAlbums && !m_genreName.isEmpty())
            m_genreAlbums->start(m_session, withPrefs(QStringLiteral("Album"), {{QStringLiteral("RequireGenres"), stringListMember({m_genreName})}}));
        if (key == QLatin1String("albumFormat") || key == QLatin1String("albumLoudness"))
            loadHome();   // Home's album cards carry the same line
        return;
    }
    // The search page can open before the link is up: these two wait for it (onReady).
    if (command == QLatin1String("search")) {
        search(args.value(QStringLiteral("terms")).toString());
        return;
    }
    if (command == QLatin1String("loadRecentSearches")) {
        loadRecentSearches();
        return;
    }
    // Work and artist pages can open before the Core answers (bookmark, startup): they keep the key for onReady.
    if (command == QLatin1String("openWork")) {
        openWork(args.value(QStringLiteral("key")).toString());
        return;
    }
    if (command == QLatin1String("openArtist")) {
        openArtist(args.value(QStringLiteral("key")).toString());
        loadArtistExtras(args.value(QStringLiteral("key")).toString());   // Essentials + upcoming concerts (LiveDiscover.cpp)
        return;
    }
    // Page loads wait for the session themselves (onReady asks again), so they pass the guard.
    if (command == QLatin1String("loadList")) {
        loadList(args.value(QStringLiteral("name")).toString(), args);
        return;
    }
    if (command == QLatin1String("openTag")) {
        openTag(args.value(QStringLiteral("id")).toString());
        return;
    }
    // Streaming shelves wait for the link themselves (loadShelf parks them until then).
    if (command == QLatin1String("shelf")) {
        loadShelf(args);
        return;
    }
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    if (folderCommand(command, args))
        return;
    if (command == QLatin1String("playAlbum")) {
        const QString how = args.value(QStringLiteral("how")).toString();
        const QString key = args.value(QStringLiteral("key")).toString();
        QString title = m_roon->album().value(QStringLiteral("title")).toString();
        // The open album, or (a cover's play button in a grid or shelf) the AlbumLite that cell
        // shows: PlayAlbum takes any AlbumBase (deep-roon's play passes the AlbumLite).
        quint64 albumOid = m_albumOid && key == m_roon->album().value(QStringLiteral("key")).toString() ? m_albumOid : 0;
        if (!albumOid) {
            for (const RoonObject *a : m_session->graph().byType(QStringLiteral("AlbumLite")))
                if (a->loaded && QString::number(a->field(QStringLiteral("AlbumId")).toULongLong()) == key) {
                    albumOid = a->oid;
                    title = albumTitle(*a);
                    break;
                }
        }
        if (!albumOid && how != QLatin1String("radio")) {
            // Not in the graph yet (e.g. a shelf/grid cover): ask the Library for the AlbumLite.
            QPointer<LiveSource> self(this);
            m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetAlbumLite"),
                            {QStringLiteral("long"), QStringLiteral("ResultCallback<AlbumLite>")}, Args().int64(key.toULongLong()).data(),
                            [self, how](const CallResult &r) {
                if (!self || !r.success)
                    return;
                const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
                const RoonObject *a = v.metaType() == QMetaType::fromType<ObjRef>() ? self->m_session->graph().object(v.value<ObjRef>().oid) : nullptr;
                if (!a) {
                    self->m_roon->notify(QStringLiteral("Roon couldn't find that album."));
                    return;
                }
                self->play(QStringLiteral("PlayAlbum"), {QStringLiteral("AlbumBase"), QStringLiteral("bool"), QStringLiteral("bool")},
                           Args().ref(a->oid).boolean(false).boolean(false).data(), how, albumTitle(*a));
            });
            return;
        }
        if (!albumOid) {
            m_roon->notify(QStringLiteral("The album is still loading."));
            return;
        }
        if (how == QLatin1String("radio")) {
            // Roon Radio seeded by this album: Transport::PlaySwim(Zone, Sooid, SwimParameters{Albums}).
            const RoonObject *zone = internalZone();
            if (!zone) {
                m_roon->notify(QStringLiteral("Couldn't start radio: pick a zone first."));
                return;
            }
            const QByteArray swim = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.SwimParameters"),
                                                {{QStringLiteral("Albums"), refListMember({albumOid})}});
            QPointer<LiveSource> self(this);
            m_session->call(m_session->serviceOid(QStringLiteral("Transport")), QStringLiteral("Transport"), QStringLiteral("PlaySwim"),
                            {QStringLiteral("Zone"), QStringLiteral("Sooid"), QStringLiteral("SwimParameters"), QStringLiteral("ResultCallback<PlayFeedback>")},
                            Args().ref(zone->oid).sooid(m_session->profileId()).data() + swim, [self, title](const CallResult &r) {
                if (self && !r.success)
                    self->m_roon->notify(QStringLiteral("Roon couldn't start radio from %1 (%2).").arg(title, r.status));
            }, 15000);
            return;
        }
        // PlayAlbum(..., AlbumBase album, bool favoritesonly, bool includehidden)
        play(QStringLiteral("PlayAlbum"), {QStringLiteral("AlbumBase"), QStringLiteral("bool"), QStringLiteral("bool")},
             Args().ref(albumOid).boolean(false).boolean(false).data(), how, title);
        return;
    }
    if (command == QLatin1String("clearQueue") || command == QLatin1String("removeQueueItem")) {
        // deep-roon control.ts queueClear: Queue::RemoveAll() or RemoveItems(IEnumerable<TransportItem>).
        if (!m_queueOid)
            return;
        if (command == QLatin1String("clearQueue") && args.value(QStringLiteral("all")).toBool()) {
            m_session->callNoReply(m_queueOid, QStringLiteral("Queue"), QStringLiteral("RemoveAll"), {}, {});
        } else {
            QList<quint64> remove;
            if (command == QLatin1String("removeQueueItem")) {
                remove << args.value(QStringLiteral("id")).toString().toULongLong();
            } else {
                const RoonObject *q = m_session->graph().object(m_queueOid);
                const int at = q ? q->field(QStringLiteral("CurrentItemIndex")).toInt() : 0;
                remove = m_queueItems.mid(at + 1);
            }
            if (!remove.isEmpty())
                m_session->callNoReply(m_queueOid, QStringLiteral("Queue"), QStringLiteral("RemoveItems"), {QStringLiteral("IEnumerable<TransportItem>")},
                                       Args().refCollection(remove).data());
        }
        m_queueRefresh.start();
        return;
    }
    if (command == QLatin1String("queueFrom")) {
        // Queue::PlayFromHere(TransportItem) answers nothing (deep-roon sends it without a reply).
        if (m_queueOid)
            m_session->callNoReply(m_queueOid, QStringLiteral("Queue"), QStringLiteral("PlayFromHere"), {QStringLiteral("TransportItem")},
                                   Args().ref(args.value(QStringLiteral("id")).toString().toULongLong()).data());
        return;
    }
    if (command == QLatin1String("activateRow")) {
        const QString kind = args.value(QStringLiteral("kind")).toString();
        if (kind == QLatin1String("station")) {
            // Transport::PlayChannel(Zone, Sooid, Channel, ResultCallback<PlayFeedback>)
            const RoonObject *zone = internalZone();
            if (!zone) {
                m_roon->notify(QStringLiteral("Couldn't play the station: pick a zone first."));
                return;
            }
            const QString title = args.value(QStringLiteral("title")).toString();
            QPointer<LiveSource> self(this);
            m_session->call(m_session->serviceOid(QStringLiteral("Transport")), QStringLiteral("Transport"), QStringLiteral("PlayChannel"),
                            {QStringLiteral("Zone"), QStringLiteral("Sooid"), QStringLiteral("Channel"), QStringLiteral("ResultCallback<PlayFeedback>")},
                            Args().ref(zone->oid).sooid(m_session->profileId()).ref(args.value(QStringLiteral("oid")).toString().toULongLong()).data(),
                            [self, title](const CallResult &r) {
                if (self && !r.success)
                    self->m_roon->notify(QStringLiteral("Roon couldn't play %1 (%2).").arg(title, r.status));
            }, 15000);
        } else if (kind == QLatin1String("track")) {
            trackAction(args.value(QStringLiteral("oid")).toString().toULongLong(), QStringLiteral("now"));
        }
        return;
    }
    if (command == QLatin1String("corePref")) {
        // Core-side: Library::SetPreferEditedVersions(bool) / SetMqaPreference(string). The Core
        // pushes the changed Library object back, which publishCorePrefs() shows.
        if (!m_session || m_session->state() != Session::State::Ready
            || !m_roon->corePrefs().value(QStringLiteral("supported")).toBool())
            return;   // Roon shows the section only when is_streaming_content_preferences_supported_v2
        const auto c = corePrefCall(args.value(QStringLiteral("key")).toString(), args.value(QStringLiteral("value")));
        if (!c)
            return;
        QPointer<LiveSource> self(this);
        m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), c->method, c->types, c->args,
                        [self](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(QStringLiteral("Roon didn't take that setting (%1).").arg(r.status));
            self->publishCorePrefs();
        });
        return;
    }
    if (command == QLatin1String("listenLaterThreshold")) {
        const QString key = args.value(QStringLiteral("key")).toString();
        const QVariant val = args.value(QStringLiteral("value"));
        const auto c = key == QLatin1String("duration")
            ? listenLaterDurationCall(m_session->profileId(), val.toInt())
            : key == QLatin1String("percent") ? listenLaterPercentCall(m_session->profileId(), val.toDouble())
                                              : std::nullopt;
        if (!c)
            return;
        QPointer<LiveSource> self(this);
        m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), c->method, c->types, c->args,
                        [self](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(QStringLiteral("Roon didn't take that setting (%1).").arg(r.status));
            self->loadListenLaterPrefs();
        });
        return;
    }
    if (command == QLatin1String("setDisplayActive")) {
        const quint64 oid = args.value(QStringLiteral("oid")).toString().toULongLong();
        const bool active = args.value(QStringLiteral("active")).toBool();
        const RoonObject *zone = internalZone();
        if (!oid || (active && !zone))
            return;
        const Call c = active ? calls::zoneDisplayActivate(zone->oid) : calls::zoneDisplayDeactivate();
        QPointer<LiveSource> self(this);
        m_session->call(oid, c.service, c.method, c.types, c.args, [self](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(QStringLiteral("Roon couldn't change the display (%1).").arg(r.status));
            self->publishDisplays();
        }, 10000);
        return;
    }
    if (command == QLatin1String("enableAudioDevice") || command == QLatin1String("disableAudioDevice")
        || command == QLatin1String("resetAudioDevice")) {
        const quint64 oid = args.value(QStringLiteral("oid")).toString().toULongLong();
        const QString devType = args.value(QStringLiteral("deviceType")).toString();
        if (!oid || devType.isEmpty() || !m_session || m_session->state() != Session::State::Ready)
            return;
        QPointer<LiveSource> self(this);
        if (command == QLatin1String("enableAudioDevice")) {
            m_session->call(oid, devType, QStringLiteral("Enable"), {QStringLiteral("ResultCallback<Endpoint>")}, {},
                            [self](const CallResult &r) {
                if (!self) return;
                if (!r.success)
                    self->m_roon->notify(QStringLiteral("Couldn't enable audio device (%1).").arg(r.status));
                self->publishAudioDevices();
            }, 10000);
        } else if (command == QLatin1String("disableAudioDevice")) {
            m_session->call(oid, devType, QStringLiteral("Disable"), {QStringLiteral("ResultCallback")}, {},
                            [self](const CallResult &r) {
                if (!self) return;
                if (!r.success)
                    self->m_roon->notify(QStringLiteral("Couldn't disable audio device (%1).").arg(r.status));
                self->publishAudioDevices();
            }, 10000);
        } else {
            m_session->call(oid, devType, QStringLiteral("Disable"), {QStringLiteral("ResultCallback")}, {},
                            [self, oid, devType](const CallResult &) {
                if (!self) return;
                QTimer::singleShot(800, self, [self, oid, devType] {
                    if (!self || !self->m_session || self->m_session->state() != Session::State::Ready)
                        return;
                    self->m_session->call(oid, devType, QStringLiteral("Enable"), {QStringLiteral("ResultCallback<Endpoint>")}, {},
                                          [self](const CallResult &r) {
                        if (!self) return;
                        if (!r.success)
                            self->m_roon->notify(QStringLiteral("Couldn't re-enable audio device (%1).").arg(r.status));
                        self->publishAudioDevices();
                    }, 10000);
                });
            }, 10000);
        }
        return;
    }
    if (command == QLatin1String("renameAudioZone")) {
        const quint64 zoneOid = args.value(QStringLiteral("zoneOid")).toString().toULongLong();
        const QString name = args.value(QStringLiteral("name")).toString().trimmed();
        if (!zoneOid || name.isEmpty() || !m_session || m_session->state() != Session::State::Ready)
            return;
        m_session->callNoReply(zoneOid, QStringLiteral("Zone"), QStringLiteral("SetName"),
                               {QStringLiteral("string")}, Args().str(name).data());
        m_audioDevicesTimer.start();
        return;
    }
    if (command == QLatin1String("autoApproveChanged")) {
        if (args.value(QStringLiteral("on")).toBool()) {
            m_autoPairAttempted.clear();
            m_autoAuthAttempted.clear();
            publishExtensions();
        }
        return;
    }
    if (command == QLatin1String("authorizeExtension") || command == QLatin1String("deauthorizeExtension")
        || command == QLatin1String("pairExtension") || command == QLatin1String("revokeAuthorization")) {
        const quint64 oid = args.value(QStringLiteral("oid")).toString().toULongLong();
        if (!oid)
            return;
        const RoonObject *obj = m_session->graph().object(oid);
        const QString extId = obj ? obj->str(QStringLiteral("ExtensionId")) : QString();
        const bool removing = command == QLatin1String("deauthorizeExtension") || command == QLatin1String("revokeAuthorization");
        if (removing && extId == m_roon->selfExtensionId())
            return;   // Loom's own link stays
        // Remember what the user turned off (by extension id, across reconnects and restarts) so
        // auto-approve leaves it alone; turning it back on forgets that.
        if (!extId.isEmpty()) {
            if (removing)
                m_userDisabledExtensions.insert(extId);
            else
                m_userDisabledExtensions.remove(extId);
            QSettings().setValue(QStringLiteral("extensions/userDisabled"), QStringList(m_userDisabledExtensions.cbegin(), m_userDisabledExtensions.cend()));
        }
        const Call c = command == QLatin1String("authorizeExtension") ? calls::extensionAuthorize()
                     : command == QLatin1String("deauthorizeExtension") ? calls::extensionDeauthorize()
                     : command == QLatin1String("pairExtension") ? calls::extensionPair()
                     : calls::authorizationDeauthorize();
        QPointer<LiveSource> self(this);
        m_session->call(oid, c.service, c.method, c.types, c.args, [self, command](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(QStringLiteral("Roon couldn't update that extension (%1).").arg(r.status));
            self->publishExtensions();
        }, 10000);
        return;
    }
    if (command == QLatin1String("museDump")) {   // dev: the raw DspConfig tree as a message event
        const quint64 oid = args.value(QStringLiteral("oid")).toULongLong();
        const RoonObject *z = args.value(QStringLiteral("zone")).toBool() ? internalZone() : nullptr;
        const QString svc = args.value(QStringLiteral("service")).toString();
        const quint64 svcOid = svc.isEmpty() ? 0 : m_session->serviceOid(svc);
        m_roon->notify(QString::fromUtf8(QJsonDocument::fromVariant(museDump(svcOid ? svcOid : z ? z->oid : oid ? oid : m_dspConfigOid, args.value(QStringLiteral("depth"), 8).toInt())).toJson(QJsonDocument::Compact)));
        return;
    }
    if (handleMuseCommand(command, args))
        return;
    if (handleRadioCommand(command, args))
        return;
    if (handleStorageCommand(command, args))
        return;
    if (handleUpdatesCommand(command, args))
        return;
    if (command == QLatin1String("languagesChanged")) {
        g_nameLanguages = m_roon->enabledNameLanguages();
        restartLibrary();   // rows map names again
        loadHome();
        return;
    }
    if (command == QLatin1String("zoneSetting")) {
        // Zone methods (client Roon.Broker.Api.Zone): SetName(string), SetCrossFade(int),
        // SetVolumeLeveling(VolumeLeveling), SetSleepTimer(bool?, int?, ResultCallback).
        const RoonObject *zone = internalZone();
        if (!zone)
            return;
        const QString key = args.value(QStringLiteral("key")).toString();
        const QVariant v = args.value(QStringLiteral("value"));
        if (key == QLatin1String("name"))
            m_session->callNoReply(zone->oid, QStringLiteral("Zone"), QStringLiteral("SetName"), {QStringLiteral("string")}, Args().str(v.toString()).data());
        else if (key == QLatin1String("crossfade"))
            m_session->callNoReply(zone->oid, QStringLiteral("Zone"), QStringLiteral("SetCrossFade"), {QStringLiteral("int")}, Args().integer(v.toInt()).data());
        else if (key == QLatin1String("leveling"))
            m_session->callNoReply(zone->oid, QStringLiteral("Zone"), QStringLiteral("SetVolumeLeveling"), {QStringLiteral("VolumeLeveling")}, Args().enumValue(v.toInt()).data());
        else if (key == QLatin1String("sleep")) {
            // deep-roon zones.ts sleep(): optionalBoolean(on) + boolean(on)[+ integer(minutes)].
            const int minutes = v.toInt();
            BinaryWriter w;
            w.optionalBoolean(minutes > 0).boolean(minutes > 0);
            if (minutes > 0)
                w.integer(minutes);
            QPointer<LiveSource> self(this);
            m_session->call(zone->oid, QStringLiteral("Zone"), QStringLiteral("SetSleepTimer"),
                            {QStringLiteral("bool?"), QStringLiteral("int?"), QStringLiteral("ResultCallback")}, w.data(),
                            [self, minutes](const CallResult &r) {
                if (self)
                    self->m_roon->notify(!r.success ? QStringLiteral("Roon refused the sleep timer (%1).").arg(r.status)
                                         : minutes > 0 ? QStringLiteral("Sleep timer set: %1 minutes.").arg(minutes) : QStringLiteral("Sleep timer off."));
            }, 15000);
        }
        return;
    }
    if (command == QLatin1String("loadHome")) {
        loadHome();
        return;
    }
    if (command == QLatin1String("homeStatsPeriod")) {
        loadHomeStats();
        return;
    }
    if (command == QLatin1String("playHome")) {
        const QString kind = args.value(QStringLiteral("kind")).toString();
        const QString how = args.value(QStringLiteral("how")).toString().isEmpty() ? QStringLiteral("now") : args.value(QStringLiteral("how")).toString();
        const quint64 oid = args.value(QStringLiteral("oid")).toString().toULongLong();
        if (kind == QLatin1String("mix")) {
            // PlayMix(Zone, Sooid, PlayParameters, Mix, int from_index) (deep-roon mixes.ts)
            play(QStringLiteral("PlayMix"), {QStringLiteral("Mix"), QStringLiteral("int")}, Args().ref(oid).integer(0).data(), how,
                 QStringLiteral("the mix"));
        } else if (kind == QLatin1String("playlist")) {
            play(QStringLiteral("PlayPlaylist"), {QStringLiteral("Playlist"), QStringLiteral("PlaylistItem")}, Args().ref(oid).ref(0).data(),
                 how, QStringLiteral("the playlist"));
        } else if (kind == QLatin1String("tracks")) {
            QList<quint64> oids;
            for (const QString &s : args.value(QStringLiteral("oid")).toString().split(QLatin1Char(',')))
                oids << s.toULongLong();
            play(QStringLiteral("PlayTracks"), {QStringLiteral("IEnumerable<TrackBase>")}, Args().refCollection(oids).data(), how,
                 QStringLiteral("these tracks"));
        }
        return;
    }
    if (command == QLatin1String("openPlaylist")) {
        // Playlist::GetItems(ResultCallback<Query<PlaylistItem>>) on the playlist (deep-roon more.ts).
        const quint64 p = args.value(QStringLiteral("oid")).toString().toULongLong();
        const RoonObject *pl = m_session->graph().object(p);
        if (!pl)
            return;
        if (m_playlistOid)
            m_session->release(m_playlistOid);
        m_playlistOid = p;
        m_session->retain(p);
        m_roon->listModel(QStringLiteral("playlist"))->setRows({});
        const int trCount = pl->field(QStringLiteral("TrackCount")).isValid() ? pl->field(QStringLiteral("TrackCount")).toInt() : pl->field(QStringLiteral("ItemCount")).toInt();
        const qint64 lenSec = pl->field(QStringLiteral("LengthSeconds")).toLongLong();
        const int plType = pl->field(QStringLiteral("Type")).toInt();
        const bool editable = !pl->field(QStringLiteral("IsReadOnly")).toBool() && plType == 5;
        QVariantMap info{
            {QStringLiteral("oid"), QString::number(p)},
            {QStringLiteral("title"), pl->str(QStringLiteral("Name")).trimmed()},
            {QStringLiteral("tracks"), trCount},
            {QStringLiteral("length"), lenSec},
            {QStringLiteral("subtitle"), playlistSubtitle(trCount, lenSec)},
            {QStringLiteral("editable"), editable},
            {QStringLiteral("smart"), plType == 15},
        };
        m_roon->setPlaylistInfo(info);
        if (const RoonObject *ih = m_session->graph().object(pl->ref(QStringLiteral("ImproverHelper")))) {
            const ObjectGraph &gg = m_session->graph();
            auto icount = [&](const char *f) { const RoonObject *imp = gg.object(ih->ref(QLatin1String(f))); return imp ? imp->field(QStringLiteral("ImproveCount")).toInt() : 0; };
            m_roon->setPlaylistImprover({
                {QStringLiteral("oid"), QString::number(p)},
                {QStringLiteral("loading"), ih->field(QStringLiteral("IsLoading")).toBool()},
                {QStringLiteral("total"), ih->field(QStringLiteral("NotificationBadgeCount")).toInt()},
                {QStringLiteral("unavailable"), icount("MatchUnavailable")},
                {QStringLiteral("quality"), icount("UpgradeQuality")},
                {QStringLiteral("duplicates"), icount("RemoveDuplicates")},
                {QStringLiteral("library"), icount("MatchToLibrary")},
            });
        } else {
            m_roon->setPlaylistImprover({{QStringLiteral("oid"), QString::number(p)}, {QStringLiteral("loading"), false}, {QStringLiteral("total"), 0}});
        }
        QPointer<LiveSource> self(this);
        m_session->call(p, QStringLiteral("Playlist"), QStringLiteral("GetItems"), {QStringLiteral("ResultCallback<Query<PlaylistItem>>")}, {},
                        [self, p](const CallResult &r) {
            if (!self || self->m_playlistOid != p || !r.success)
                return;
            const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
            if (v.metaType() != QMetaType::fromType<ObjRef>())
                return;
            const quint64 q = v.value<ObjRef>().oid;
            self->fillList(QStringLiteral("playlist"), q, [q](const ObjectGraph &g, bool *complete) {
                QVariantList out;
                int n = 0;
                for (const RoonObject *item : g.resolveItems(g.object(q))) {
                    const RoonObject *t = g.object(item->ref(QStringLiteral("Track")));
                    if (!t || t->str(QStringLiteral("Title")).isEmpty()) { *complete = false; continue; }
                    QVariantMap row = trackRow(g, *t);
                    if (row.take(QStringLiteral("_incomplete")).toBool())
                        *complete = false;
                    row.insert(QStringLiteral("key"), QString::number(item->oid));   // the PlaylistItem: "play from here"
                    row.insert(QStringLiteral("subtitle"), QStringLiteral("%1. %2").arg(++n).arg(row.value(QStringLiteral("subtitle")).toString()));
                    out.append(row);
                }
                return out;
            });
        }, 15000);
        return;
    }
    if (command == QLatin1String("playPlaylist")) {
        // PlayPlaylist(Zone, Sooid, PlayParameters, Playlist, PlaylistItem from (null = start))
        const quint64 pl = args.value(QStringLiteral("playlist")).toString().isEmpty() ? m_playlistOid
                                                                                      : args.value(QStringLiteral("playlist")).toString().toULongLong();
        if (!pl)
            return;
        const QString how = args.value(QStringLiteral("how")).toString();
        const RoonObject *plo = m_session->graph().object(pl);
        play(QStringLiteral("PlayPlaylist"), {QStringLiteral("Playlist"), QStringLiteral("PlaylistItem")},
             Args().ref(pl).ref(args.value(QStringLiteral("from")).toString().toULongLong()).data(), how,
             plo ? plo->str(QStringLiteral("Name")).trimmed() : m_roon->playlistInfo().value(QStringLiteral("title")).toString());
        return;
    }
    if (command == QLatin1String("createPlaylist") || command == QLatin1String("renamePlaylist") || command == QLatin1String("deletePlaylist")) {
        // The official client's calls on a Core with SupportsPlaylistParameters (hers: true);
        // encodings checked byte for byte in tst_intern playlistEditEncoding.
        const ObjectGraph &g = m_session->graph();
        const RoonObject *svc = g.first(QStringLiteral("Playlists"));
        if (!svc)
            return;
        const QString name = args.value(QStringLiteral("name")).toString();
        const quint64 pl = args.value(QStringLiteral("oid")).toString().toULongLong();
        const RoonObject *plo = g.object(pl);
        const QString oldName = plo ? plo->str(QStringLiteral("Name")).trimmed() : QString();
        PlaylistCall c;
        if (command == QLatin1String("createPlaylist")) {
            // New playlists go to the root folder (PlaylistParameters.PlaylistFolderId; the
            // client's CreatePlaylist dereferences it, so it is never null).
            const RoonObject *rootFolder = g.object(svc->ref(QStringLiteral("RootFolder")));
            const QByteArray folderId = rootFolder ? rootFolder->field(QStringLiteral("PlaylistFolderId")).toByteArray() : QByteArray();
            if (folderId.isEmpty()) {
                m_roon->notify(QStringLiteral("Couldn't create the playlist: Roon hasn't sent its playlist folders yet."));
                return;
            }
            c = createPlaylistCall(m_session->remoting(), profileObjectOid(), name, folderId);
        } else if (!plo) {
            return;
        } else if (command == QLatin1String("renamePlaylist")) {
            c = renamePlaylistCall(pl, name);
        } else {
            c = deletePlaylistCall(pl);
        }
        QPointer<LiveSource> self(this);
        const QString oid = QString::number(pl);
        m_session->call(svc->oid, QStringLiteral("Playlists"), c.method, c.paramTypes, c.args,
                        [self, command, name, oldName, oid](const CallResult &r) {
            if (!self)
                return;
            if (command == QLatin1String("createPlaylist"))
                self->m_roon->notify(r.success ? QStringLiteral("Created playlist \"%1\"").arg(name)
                                     : r.status == QLatin1String("Duplicate") ? QStringLiteral("Playlist already exists")
                                     : QStringLiteral("Couldn't create the playlist (%1).").arg(r.status));
            else if (command == QLatin1String("renamePlaylist")) {
                if (!r.success)
                    self->m_roon->notify(r.status == QLatin1String("Duplicate") ? QStringLiteral("Playlist already exists")
                                                                                : QStringLiteral("Couldn't save changes. Please try again."));
                else if (self->m_roon->playlistInfo().value(QStringLiteral("oid")).toString() == oid) {
                    QVariantMap info = self->m_roon->playlistInfo();
                    info.insert(QStringLiteral("title"), name);
                    self->m_roon->setPlaylistInfo(info);
                }
            } else {
                self->m_roon->notify(r.success ? QStringLiteral("Deleted playlist \"%1\"").arg(oldName) : QStringLiteral("Error deleting playlist"));
                if (r.success)
                    emit self->m_roon->playlistDeleted(oid);
            }
        }, 15000);
        return;
    }
    if (command == QLatin1String("createPlaylistFolder") || command == QLatin1String("renamePlaylistFolder")
        || command == QLatin1String("deletePlaylistFolder") || command == QLatin1String("movePlaylist")
        || command == QLatin1String("setPlaylistOwner") || command == QLatin1String("createTrackSmartPlaylist")
        || command == QLatin1String("loadPlaylistImprover") || command == QLatin1String("releasePlaylistImprover")) {
        const ObjectGraph &g = m_session->graph();
        const RoonObject *svc = g.first(QStringLiteral("Playlists"));
        if (!svc)
            return;
        const RoonObject *rootFolder = g.object(svc->ref(QStringLiteral("RootFolder")));
        const QByteArray rootId = rootFolder ? rootFolder->field(QStringLiteral("PlaylistFolderId")).toByteArray() : QByteArray();
        if (command == QLatin1String("createPlaylistFolder")) {
            const QString name = args.value(QStringLiteral("name")).toString().trimmed();
            const QString pidHex = args.value(QStringLiteral("parentId")).toString();
            const QByteArray parentId = pidHex.isEmpty() ? rootId : QByteArray::fromHex(pidHex.toLatin1());
            if (name.isEmpty() || parentId.isEmpty())
                return;
            sendCall(svc->oid, calls::playlistNewFolder(name, parentId), QStringLiteral("Created folder \"%1\".").arg(name),
                     QStringLiteral("Couldn't create folder (%1)."));
        } else if (command == QLatin1String("renamePlaylistFolder")) {
            const QByteArray fid = QByteArray::fromHex(args.value(QStringLiteral("folderId")).toString().toLatin1());
            const QString name = args.value(QStringLiteral("name")).toString().trimmed();
            if (fid.isEmpty() || name.isEmpty())
                return;
            sendCall(svc->oid, calls::playlistRenameFolder(fid, name), QStringLiteral("Renamed folder to \"%1\".").arg(name),
                     QStringLiteral("Couldn't rename folder (%1)."));
        } else if (command == QLatin1String("deletePlaylistFolder")) {
            const QByteArray fid = QByteArray::fromHex(args.value(QStringLiteral("folderId")).toString().toLatin1());
            if (fid.isEmpty())
                return;
            sendCall(svc->oid, calls::playlistDeleteFolder(fid), QStringLiteral("Deleted folder."),
                     QStringLiteral("Couldn't delete folder (%1)."));
        } else if (command == QLatin1String("movePlaylist")) {
            const quint64 pl = args.value(QStringLiteral("oid")).toString().toULongLong();
            const QString fidHex = args.value(QStringLiteral("folderId")).toString();
            const QByteArray destId = fidHex.isEmpty() ? rootId : QByteArray::fromHex(fidHex.toLatin1());
            if (!pl || destId.isEmpty())
                return;
            sendCall(svc->oid, calls::playlistMove(pl, destId), QStringLiteral("Moved playlist."),
                     QStringLiteral("Couldn't move playlist (%1)."));
        } else if (command == QLatin1String("setPlaylistOwner")) {
            const quint64 pl = args.value(QStringLiteral("oid")).toString().toULongLong();
            const quint64 prof = args.value(QStringLiteral("profileOid")).toString().toULongLong();
            if (!pl)
                return;
            sendCall(svc->oid, calls::playlistSetProfile(pl, prof),
                     prof ? QStringLiteral("Updated playlist owner.") : QStringLiteral("Playlist is now shared."),
                     QStringLiteral("Couldn't change playlist owner (%1)."));
        } else if (command == QLatin1String("createTrackSmartPlaylist")) {
            const QString name = args.value(QStringLiteral("name")).toString().trimmed();
            if (name.isEmpty())
                return;
            QList<std::pair<QString, QVariant>> crit{{QStringLiteral("UiLanguage"), QStringLiteral("en")}};
            const QString filter = args.value(QStringLiteral("filter")).toString().trimmed();
            if (!filter.isEmpty())
                crit.append({QStringLiteral("TextFilter"), filter});
            if (args.value(QStringLiteral("favorites")).toBool())
                crit.append({QStringLiteral("RequireIsFavorite"), true});
            const QByteArray a = trackSmartPlaylistArgs(m_session->remoting(), profileObjectOid(), name, crit);
            QPointer<LiveSource> self(this);
            m_session->call(svc->oid, QStringLiteral("Playlists"), QStringLiteral("CreatePlaylistFromParameters"),
                            smartPlaylistParamTypes(), a, [self, name](const CallResult &r) {
                if (!self)
                    return;
                self->m_roon->notify(r.success ? QStringLiteral("Created smart playlist \"%1\".").arg(name)
                                               : QStringLiteral("Couldn't create smart playlist (%1).").arg(r.status));
            }, 15000);
        } else if (command == QLatin1String("loadPlaylistImprover")) {
            const quint64 pl = args.value(QStringLiteral("oid")).toString().toULongLong();
            if (!pl)
                return;
            m_roon->setPlaylistImprover({{QStringLiteral("oid"), QString::number(pl)}, {QStringLiteral("loading"), true}, {QStringLiteral("total"), 0}});
            QPointer<LiveSource> self(this);
            sendCall(svc->oid, calls::playlistGenerateImprover(pl), {}, QStringLiteral("Couldn't run playlist improver (%1)."), [self, pl] {
                if (!self)
                    return;
                QTimer::singleShot(500, self.data(), [self, pl] {
                    if (!self)
                        return;
                    const ObjectGraph &gg = self->m_session->graph();
                    const RoonObject *plo = gg.object(pl);
                    const RoonObject *ih = plo ? gg.object(plo->ref(QStringLiteral("ImproverHelper"))) : nullptr;
                    if (!ih) {
                        self->m_roon->setPlaylistImprover({{QStringLiteral("oid"), QString::number(pl)}, {QStringLiteral("loading"), false}, {QStringLiteral("total"), 0}});
                        return;
                    }
                    auto icount = [&](const char *f) { const RoonObject *imp = gg.object(ih->ref(QLatin1String(f))); return imp ? imp->field(QStringLiteral("ImproveCount")).toInt() : 0; };
                    self->m_roon->setPlaylistImprover({
                        {QStringLiteral("oid"), QString::number(pl)},
                        {QStringLiteral("loading"), ih->field(QStringLiteral("IsLoading")).toBool()},
                        {QStringLiteral("total"), ih->field(QStringLiteral("NotificationBadgeCount")).toInt()},
                        {QStringLiteral("unavailable"), icount("MatchUnavailable")},
                        {QStringLiteral("quality"), icount("UpgradeQuality")},
                        {QStringLiteral("duplicates"), icount("RemoveDuplicates")},
                        {QStringLiteral("library"), icount("MatchToLibrary")},
                    });
                });
            });
        } else if (command == QLatin1String("releasePlaylistImprover")) {
            const quint64 pl = args.value(QStringLiteral("oid")).toString().toULongLong();
            if (pl)
                sendCall(svc->oid, calls::playlistReleaseImprover(pl), {}, {});
        }
        return;
    }
    if (command == QLatin1String("renameTag") || command == QLatin1String("setTagOwner") || command == QLatin1String("deleteTag")) {
        const quint64 lib = m_session->serviceOid(QStringLiteral("Library"));
        const quint64 oid = args.value(QStringLiteral("oid")).toString().toULongLong();
        const quint64 tagOid = oid ? oid : m_tagOid;
        if (!lib || !tagOid)
            return;
        QPointer<LiveSource> self(this);
        if (command == QLatin1String("renameTag")) {
            const QString name = args.value(QStringLiteral("name")).toString().trimmed();
            if (name.isEmpty())
                return;
            const TagCall c = renameTagCall(m_session->remoting(), tagOid, name);
            m_session->call(lib, c.service, c.method, c.paramTypes, c.args, [self, name](const CallResult &r) {
                if (!self)
                    return;
                if (!r.success) {
                    self->m_roon->notify(QStringLiteral("Roon didn't rename the tag (%1).").arg(r.status));
                    return;
                }
                QVariantMap info = self->m_roon->tagInfo();
                info.insert(QStringLiteral("name"), name);
                self->m_roon->setTagInfo(info);
                self->m_roon->notify(QStringLiteral("Renamed tag to \"%1\".").arg(name));
            }, 15000);
        } else if (command == QLatin1String("setTagOwner")) {
            const quint64 prof = args.value(QStringLiteral("profileOid")).toString().toULongLong();
            const TagCall c = setTagOwnerCall(m_session->remoting(), tagOid, prof);
            m_session->call(lib, c.service, c.method, c.paramTypes, c.args, [self, prof](const CallResult &r) {
                if (!self)
                    return;
                if (!r.success) {
                    self->m_roon->notify(QStringLiteral("Roon didn't update the tag (%1).").arg(r.status));
                    return;
                }
                QVariantMap info = self->m_roon->tagInfo();
                info.insert(QStringLiteral("shared"), prof == 0);
                self->m_roon->setTagInfo(info);
                self->m_roon->notify(prof ? QStringLiteral("Updated tag owner.") : QStringLiteral("Tag is now shared."));
            }, 15000);
        } else {
            const TagCall c = deleteTagCall(tagOid);
            m_session->call(lib, c.service, c.method, c.paramTypes, c.args, [self](const CallResult &r) {
                if (!self)
                    return;
                self->m_roon->notify(r.success ? QStringLiteral("Deleted tag.") : QStringLiteral("Roon didn't delete the tag (%1).").arg(r.status));
            }, 15000);
        }
        return;
    }
    if (command == QLatin1String("goToFolder")) {
        const QString kind = args.value(QStringLiteral("kind")).toString();
        const quint64 target = menuTarget(kind, args.value(QStringLiteral("oid")).toString().toULongLong());
        const quint64 lib = m_session->serviceOid(QStringLiteral("Library"));
        if (!lib || !target)
            return;
        const Call c = kind == QLatin1String("album") ? calls::getFolderForAlbum(target) : calls::getFolderForTrack(target);
        QPointer<LiveSource> self(this);
        m_session->call(lib, c.service, c.method, c.types, c.args, [self](const CallResult &r) {
            if (!self)
                return;
            if (!r.success) {
                self->m_roon->notify(QStringLiteral("Couldn't open folder (%1).").arg(r.status));
                return;
            }
            const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
            const RoonObject *f = v.metaType() == QMetaType::fromType<ObjRef>() ? self->m_session->graph().object(v.value<ObjRef>().oid) : nullptr;
            if (!f) {
                self->m_roon->notify(QStringLiteral("This item has no local folder."));
                return;
            }
            const QVariantMap loc = f->field(QStringLiteral("ContentLocation")).toMap();
            const QString locHex = QString::fromLatin1(loc.value(QStringLiteral("LocationId")).toByteArray().toHex());
            const QString relPath = loc.value(QStringLiteral("RelativePath")).toString();
            if (locHex.isEmpty()) {
                self->m_roon->notify(QStringLiteral("This item has no local folder."));
                return;
            }
            self->m_roon->emitFolderResolved(locHex, relPath);
        }, 15000);
        return;
    }
    if (command == QLatin1String("previewDelete")) {
        const QString kind = args.value(QStringLiteral("kind")).toString();
        const quint64 oid = args.value(QStringLiteral("oid")).toString().toULongLong();
        if (kind == QLatin1String("album") && oid && oid != m_albumOid
            && !(m_session->graph().object(oid) && m_session->graph().object(oid)->typeName.endsWith(QLatin1String(".Album")))) {
            QPointer<LiveSource> self(this);
            resolveAlbum(oid, [self, args](quint64 album) {
                if (!self || !album)
                    return;
                QVariantMap a = args;
                a.insert(QStringLiteral("oid"), QString::number(album));
                self->handleCommand(QStringLiteral("previewDelete"), a);
            });
            return;
        }
        const QList<quint64> ids = trackIdsOf(kind, oid, {});
        const quint64 lib = m_session->serviceOid(QStringLiteral("Library"));
        if (!lib || ids.isEmpty()) {
            m_roon->notify(QStringLiteral("Nothing to remove."));
            return;
        }
        const Call c = calls::previewDelete(ids);
        const QString title = m_roon->trackMenu().value(QStringLiteral("title")).toString();
        QPointer<LiveSource> self(this);
        m_session->call(lib, c.service, c.method, c.types, c.args, [self, kind, oid, title](const CallResult &r) {
            if (!self)
                return;
            if (!r.success) {
                self->m_roon->notify(QStringLiteral("Couldn't check removal (%1).").arg(r.status));
                return;
            }
            // Roon's win_delete: one row per DeletePreview (DeleteAction: DeleteFile 0, ITunesTrackCantDelete 1,
            // NotFoundCantDelete 2, RemoveFromTidal 3, RemoveFromQobuz 4, RemoveFromKKBox 5); rows 1/2 can't be ticked.
            const ObjectGraph &g = self->m_session->graph();
            // IList<DeletePreview>: int(bodyLen) + flexInt(count) + inline structs.
            const QVariantList items = g.decodeListReturn(r.payload);
            self->m_pendingDeletes.clear();
            QVariantList rows;
            int local = 0, tidal = 0, qobuz = 0, kkbox = 0, blocked = 0;
            for (const QVariant &v : items) {
                const QVariantMap pm = v.toMap();
                const int action = pm.value(QStringLiteral("Action"), 0).toInt();
                const quint64 tOid = pm.value(QStringLiteral("Track")).value<ObjRef>().oid;
                const quint64 aOid = pm.value(QStringLiteral("Album")).value<ObjRef>().oid;
                const RoonObject *t = g.object(tOid);
                const RoonObject *al = g.object(aOid);
                const bool can = action == 0 || action >= 3;
                if (action == 0) ++local; else if (action == 3) ++tidal; else if (action == 4) ++qobuz; else if (action == 5) ++kkbox; else ++blocked;
                const int index = int(self->m_pendingDeletes.size());
                self->m_pendingDeletes.append(QVariantMap{
                    {QStringLiteral("action"), action}, {QStringLiteral("trackOid"), QVariant::fromValue(tOid)},
                    {QStringLiteral("albumOid"), QVariant::fromValue(aOid)}, {QStringLiteral("selected"), can}});
                rows.append(QVariantMap{
                    {QStringLiteral("index"), index}, {QStringLiteral("action"), action}, {QStringLiteral("selectable"), can},
                    {QStringLiteral("selected"), can},
                    {QStringLiteral("title"), t ? t->str(QStringLiteral("Title")) : QString()},
                    {QStringLiteral("album"), al ? al->str(QStringLiteral("Title")) : QString()},
                    {QStringLiteral("reason"), action == 1 ? QStringLiteral("In iTunes: delete it from iTunes")
                                              : action == 2 ? QStringLiteral("File not found") : QString()}});
            }
            if (rows.isEmpty()) {
                self->m_roon->notify(QStringLiteral("Nothing here can be deleted."));
                return;
            }
            self->m_roon->setDeletePreview({
                {QStringLiteral("open"), true}, {QStringLiteral("kind"), kind}, {QStringLiteral("oid"), QString::number(oid)},
                {QStringLiteral("title"), title}, {QStringLiteral("items"), rows},
                {QStringLiteral("counts"), QVariantMap{{QStringLiteral("local"), local}, {QStringLiteral("tidal"), tidal},
                                                       {QStringLiteral("qobuz"), qobuz}, {QStringLiteral("kkbox"), kkbox},
                                                       {QStringLiteral("blocked"), blocked}}},
                {QStringLiteral("count"), local + tidal + qobuz + kkbox},
                {QStringLiteral("summary"), deleteSummary(local, tidal, qobuz, kkbox)},
            });
        }, 15000);
        return;
    }
    if (command == QLatin1String("clearDeletePreview")) {   // the dialog closed: nothing may be deleted later
        m_pendingDeletes.clear();
        return;
    }
    if (command == QLatin1String("setDeleteSelection")) {
        // {indexes:[int]} the rows ticked in "View items"; the rest stay out of Library::Delete.
        QSet<int> on;
        for (const QVariant &v : args.value(QStringLiteral("indexes")).toList())
            on.insert(v.toInt());
        int local = 0, tidal = 0, qobuz = 0, kkbox = 0;
        QVariantMap dp = m_roon->deletePreview();
        QVariantList rows = dp.value(QStringLiteral("items")).toList();
        for (int i = 0; i < m_pendingDeletes.size(); ++i) {
            QVariantMap pm = m_pendingDeletes.at(i).toMap();
            const int action = pm.value(QStringLiteral("action")).toInt();
            const bool sel = on.contains(i) && (action == 0 || action >= 3);
            pm.insert(QStringLiteral("selected"), sel);
            m_pendingDeletes[i] = pm;
            if (i < rows.size()) {
                QVariantMap rm = rows.at(i).toMap();
                rm.insert(QStringLiteral("selected"), sel);
                rows[i] = rm;
            }
            if (sel) {
                if (action == 0) ++local; else if (action == 3) ++tidal; else if (action == 4) ++qobuz; else ++kkbox;
            }
        }
        dp.insert(QStringLiteral("items"), rows);
        dp.insert(QStringLiteral("counts"), QVariantMap{{QStringLiteral("local"), local}, {QStringLiteral("tidal"), tidal},
                                                         {QStringLiteral("qobuz"), qobuz}, {QStringLiteral("kkbox"), kkbox},
                                                         {QStringLiteral("blocked"), dp.value(QStringLiteral("counts")).toMap().value(QStringLiteral("blocked"))}});
        dp.insert(QStringLiteral("count"), local + tidal + qobuz + kkbox);
        dp.insert(QStringLiteral("summary"), deleteSummary(local, tidal, qobuz, kkbox));
        m_roon->setDeletePreview(dp);
        return;
    }
    if (command == QLatin1String("confirmDelete")) {
        const quint64 lib = m_session->serviceOid(QStringLiteral("Library"));
        QList<calls::DeletePreviewItem> items;
        for (const QVariant &v : std::as_const(m_pendingDeletes)) {
            const QVariantMap pm = v.toMap();
            if (!pm.value(QStringLiteral("selected")).toBool())
                continue;
            items.append({pm.value(QStringLiteral("action")).toInt(),
                          pm.value(QStringLiteral("trackOid")).toULongLong(),
                          pm.value(QStringLiteral("albumOid")).toULongLong()});
        }
        m_pendingDeletes.clear();
        m_roon->setDeletePreview({});
        if (!lib || items.isEmpty())
            return;
        // Library::Delete -> IList<DeleteResult{Preview, Status}>; DeleteStatus: Deleted 0, FailedPermissions 1,
        // FailedITunes 2, FailedOther 3, FailedNotAvailable 4, FailedNotFound 5, FailedInUse 6 (Api/DeleteStatus.cs).
        const Call c = calls::commitDelete(m_session->remoting(), items);
        QPointer<LiveSource> self(this);
        m_session->call(lib, c.service, c.method, c.types, c.args, [self](const CallResult &r) {
            if (!self)
                return;
            if (!r.success) {
                self->m_roon->notify(QStringLiteral("Unknown error while attempting to delete (%1).").arg(r.status));
                return;
            }
            const ObjectGraph &g = self->m_session->graph();
            const QVariantList results = g.decodeListReturn(r.payload);   // IList<DeleteResult>
            int ok = 0;
            QVariantList failed;
            for (const QVariant &v : results) {
                const QVariantMap m = v.toMap();
                const int status = m.value(QStringLiteral("Status"), 0).toInt();
                if (status == 0) {
                    ++ok;
                    continue;
                }
                const QVariantMap prev = m.value(QStringLiteral("Preview")).toMap();
                const int action = prev.value(QStringLiteral("Action"), 0).toInt();
                const RoonObject *t = g.object(prev.value(QStringLiteral("Track")).value<ObjRef>().oid);
                QString why = action == 3 ? QStringLiteral("TIDAL failure") : action == 4 ? QStringLiteral("Qobuz failure")
                            : action == 5 ? QStringLiteral("KKBOX failure")
                            : status == 1 ? QStringLiteral("Permission denied") : status == 4 ? QStringLiteral("File not available")
                            : status == 6 ? QStringLiteral("File in use") : status == 5 ? QStringLiteral("File not found")
                            : status == 2 ? QStringLiteral("In iTunes") : QStringLiteral("Unknown error");
                failed.append(QVariantMap{{QStringLiteral("title"), t ? t->str(QStringLiteral("Title")) : QString()},
                                          {QStringLiteral("status"), status}, {QStringLiteral("reason"), why}});
            }
            self->m_roon->setDeleteResult({{QStringLiteral("ok"), ok}, {QStringLiteral("failed"), failed}});
            if (failed.isEmpty())
                self->m_roon->notify(ok == 1 ? QStringLiteral("Deleted 1 item.") : QStringLiteral("Deleted %1 items.").arg(ok));
        }, 30000);
        return;
    }
    if (command == QLatin1String("createProfile") || command == QLatin1String("renameProfile") || command == QLatin1String("deleteProfile")) {
        if (command == QLatin1String("createProfile")) {
            const quint64 account = m_session->serviceOid(QStringLiteral("Account"));
            const QString name = args.value(QStringLiteral("name")).toString().trimmed();
            const QString birthDate = args.value(QStringLiteral("birthDate")).toString().trimmed();
            if (!account || name.isEmpty())
                return;
            sendCall(account, calls::createProfile(m_session->remoting(), name, birthDate),
                     QStringLiteral("Created profile \"%1\".").arg(name), QStringLiteral("Couldn't create profile (%1)."));
        } else if (command == QLatin1String("renameProfile")) {
            const quint64 prof = args.value(QStringLiteral("oid")).toString().toULongLong();
            const QString name = args.value(QStringLiteral("name")).toString().trimmed();
            if (!prof || name.isEmpty())
                return;
            sendCall(prof, calls::editProfile(m_session->remoting(), name),
                     QStringLiteral("Renamed profile to \"%1\".").arg(name), QStringLiteral("Couldn't rename profile (%1)."));
        } else {
            const quint64 prof = args.value(QStringLiteral("oid")).toString().toULongLong();
            if (!prof)
                return;
            sendCall(prof, calls::deleteProfile(), QStringLiteral("Deleted profile."), QStringLiteral("Couldn't delete profile (%1)."));
        }
        return;
    }
    if (command == QLatin1String("albumsView")) {
        m_albums->start(m_session, albumsCriteria());
        if (m_focusWatched)
            queryFocus();
        return;
    }
    if (command == QLatin1String("playAlbumsView")) {
        // PlayAlbumQuery(Zone, Sooid, PlayParameters, AlbumQueryCriteria)
        QList<std::pair<QString, QVariant>> c = albumsCriteria();
        c.prepend({QStringLiteral("UiLanguage"), QStringLiteral("en")});
        play(QStringLiteral("PlayAlbumQuery"), {QStringLiteral("AlbumQueryCriteria")},
             buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.AlbumQueryCriteria"), c),
             args.value(QStringLiteral("how")).toString(), QStringLiteral("your albums"));
        return;
    }
    if (command == QLatin1String("openGenre")) {
        openGenre(args.value(QStringLiteral("name")).toString());
        return;
    }
    if (command == QLatin1String("genreAlbums")) {
        // The genre's MORE grid: VirtualAlbumQuery{RequireGenres: [name]} (deep-roon focusMembers).
        m_genreName = args.value(QStringLiteral("name")).toString();
        m_genreAlbums->start(m_session, withPrefs(QStringLiteral("Album"), {{QStringLiteral("RequireGenres"), stringListMember({m_genreName})}}));
        return;
    }
    if (command == QLatin1String("genreArtists")) {
        // Artists in your library for a genre: main performers, like My Artists.
        const QString name = args.value(QStringLiteral("name")).toString();
        m_genreArtists->start(m_session, withPrefs(QStringLiteral("Performer"), {{QStringLiteral("RequireIsMainPerformer"), true},
                                                                                 {QStringLiteral("RequireGenres"), stringListMember({name})}}));
        return;
    }
    if (command == QLatin1String("playGenre")) {
        // Roon's play_genres: Transport::PlaySwim(Zone, Sooid, SwimParameters{Genres: [name], ...}).
        const QString name = args.value(QStringLiteral("name")).toString();
        const RoonObject *zone = internalZone();
        if (!zone) {
            m_roon->notify(QStringLiteral("Couldn't play %1: pick a zone first.").arg(name));
            return;
        }
        const RoonObject *broker = m_session->graph().object(m_session->serviceOid(QStringLiteral("Broker")));
        const QByteArray swim = swimParameters(m_session->remoting(), QStringLiteral("Genres"), stringListMember({name}),
                                               broker ? broker->field(QStringLiteral("BrokerId")).toByteArray() : QByteArray(),
                                               args.value(QStringLiteral("how")).toString(), showHidden());
        QPointer<LiveSource> self(this);
        m_session->call(m_session->serviceOid(QStringLiteral("Transport")), QStringLiteral("Transport"), QStringLiteral("PlaySwim"),
                        {QStringLiteral("Zone"), QStringLiteral("Sooid"), QStringLiteral("SwimParameters"), QStringLiteral("ResultCallback<PlayFeedback>")},
                        Args().ref(zone->oid).sooid(m_session->profileId()).data() + swim, [self, name](const CallResult &r) {
            if (self && !r.success)
                self->m_roon->notify(QStringLiteral("Roon couldn't play %1 (%2).").arg(name, r.status));
        }, 15000);
        return;
    }
    if (command == QLatin1String("loadGenreEdit")) {
        loadGenreEdit(args.value(QStringLiteral("name")).toString());
        return;
    }
    if (command == QLatin1String("saveGenreEdit")) {
        saveGenreEdit(args);
        return;
    }
    if (command == QLatin1String("composersView")) {
        startBrowser(QStringLiteral("composers"));
        return;
    }
    if (command == QLatin1String("loadTags")) {
        // target: "album" (the open album, the default) or "genre" (the open genre page).
        m_tagTarget = args.value(QStringLiteral("target")).toString() == QLatin1String("genre") ? m_genreOid : 0;
        m_tagTargets.clear();
        loadTags();
        return;
    }
    if (command == QLatin1String("loadTagsFor")) {
        // The tag picker opened from a ⋯ menu (or genre page): check the tags of that item.
        const QString kind = args.value(QStringLiteral("kind")).toString();
        m_tagTargets.clear();
        if (kind == QLatin1String("queueAll")) {
            // The queue's own ⋮: "Add to tag" for previously queued / upcoming / all items (the tracks of those queue items).
            m_tagTargets = queueTrackObjects(args.value(QStringLiteral("scope"), QStringLiteral("all")).toString());
            m_tagTarget = 0;
            if (m_tagTargets.isEmpty()) {
                m_roon->notify(QStringLiteral("Nothing to tag."));
                return;
            }
        } else if (kind == QLatin1String("genre")) {
            m_tagTarget = m_genreOid;
        } else {
            quint64 target = menuTarget(kind, args.value(QStringLiteral("oid")).toString().toULongLong());
            if (kind == QLatin1String("queue"))
                if (const RoonObject *t = queueTrack(m_session->graph(), target))
                    target = t->oid;
            m_tagTarget = kind == QLatin1String("album") && !args.value(QStringLiteral("oid")).toString().toULongLong() ? 0 : target;
        }
        loadTags();
        return;
    }
    if (command == QLatin1String("tagAlbum") || command == QLatin1String("tagTarget") || command == QLatin1String("tagItem")) {
        // EditTag(TagBase, EditTagParameters{EditExplicitTag: EditExplicitTagParameters{Add|Remove<Albums|Tracks|
        // Performers|Playlists|Genres>}}) (official client brooexposure_BROKERTagBase.method_add_*).
        const quint64 tag = args.value(QStringLiteral("tag")).toString().toULongLong();
        const bool on = args.value(QStringLiteral("on")).toBool();
        const quint64 subject = !m_tagTargets.isEmpty() ? m_tagTargets.first() : m_tagTarget ? m_tagTarget : m_albumOid;
        const RoonObject *so = m_session->graph().object(subject);
        if (!so || !tag)
            return;
        const QList<quint64> subjects = m_tagTargets.isEmpty() ? QList<quint64>{subject} : m_tagTargets;
        const QString what = (so->typeName.endsWith(QLatin1String("Track")) || so->typeName.endsWith(QLatin1String("TrackLite"))) ? QStringLiteral("Tracks")
                           : so->typeName.contains(QLatin1String("Performer")) ? QStringLiteral("Performers")
                           : so->typeName.endsWith(QLatin1String("Playlist")) ? QStringLiteral("Playlists")
                           : so->typeName.contains(QLatin1String("Work")) ? QStringLiteral("Works")
                           : so->typeName.contains(QLatin1String("Genre")) ? QStringLiteral("Genres") : QStringLiteral("Albums");
        Remoting &rem = m_session->remoting();
        const QByteArray explicitEdit = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.EditExplicitTagParameters"),
                                                    {{(on ? QStringLiteral("Add") : QStringLiteral("Remove")) + what, refListMember(subjects)}});
        const QByteArray edit = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.EditTagParameters"), {{QStringLiteral("EditExplicitTag"), explicitEdit}});
        QPointer<LiveSource> self(this);
        m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("EditTag"),
                        {QStringLiteral("TagBase"), QStringLiteral("EditTagParameters"), QStringLiteral("ResultCallback<EditTagResult>")},
                        Args().ref(tag).data() + edit, [self](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(QStringLiteral("Roon refused the tag change (%1).").arg(r.status));
            QTimer::singleShot(400, self.data(), [self] { if (self) self->loadTags(); });   // read back what the Core has now
        }, 15000);
        return;
    }
    if (command == QLatin1String("createTag")) {
        // RootBase.method_create_tag: CreateTag(CreateTagParameters{Profile, Name}) -> CreateTagResult
        // {NewTag | DuplicatedTag}. forAlbum (the album page's picker) then tags the open album/target.
        const QString name = args.value(QStringLiteral("name")).toString().trimmed();
        const bool forAlbum = args.value(QStringLiteral("forAlbum")).toBool();
        if (name.isEmpty())
            return;
        const TagCall c = createTagCall(m_session->remoting(), profileObjectOid(), name);
        QPointer<LiveSource> self(this);
        m_session->call(m_session->serviceOid(QStringLiteral("Library")), c.service, c.method, c.paramTypes, c.args,
                        [self, name, forAlbum](const CallResult &r) {
            if (!self)
                return;
            if (!r.success) {
                self->m_roon->notify(QStringLiteral("Roon refused to create %1 (%2).").arg(name, r.status));
                return;
            }
            const QVariantMap res = self->m_session->graph().decodeReturnValue(r.payload).toMap();
            if (res.value(QStringLiteral("DuplicatedTag")).value<ObjRef>().oid && !res.value(QStringLiteral("NewTag")).value<ObjRef>().oid) {
                self->m_roon->notify(QStringLiteral("There is already a tag called \u201c%1\u201d.").arg(name));
                return;
            }
            if (!forAlbum) {
                self->m_roon->notify(QStringLiteral("Created tag \u201c%1\u201d.").arg(name));
                self->loadList(QStringLiteral("tags"), {});
                return;
            }
            // Then tag the open album (or target) with it, once the tag list shows it.
            QTimer::singleShot(300, self.data(), [self, name] {
                if (!self)
                    return;
                self->loadTags([self, name] {
                    QTimer::singleShot(300, self.data(), [self, name] {
                        if (!self)
                            return;
                        for (const QVariant &v : self->m_roon->tags())
                            if (v.toMap().value(QStringLiteral("name")).toString().compare(name, Qt::CaseInsensitive) == 0)
                                self->handleCommand(QStringLiteral("tagTarget"), {{QStringLiteral("tag"), v.toMap().value(QStringLiteral("oid"))}, {QStringLiteral("on"), true}});
                    });
                });
            });
        }, 15000);
        return;
    }
    if (command == QLatin1String("playTag")) {
        // brooexposure_BROKERZone.method_play_tags: PlaySwim with SwimParameters{Tags [tag], ...}.
        const RoonObject *zone = internalZone();
        if (!zone) {
            m_roon->notify(QStringLiteral("Couldn't play the tag: pick a zone first."));
            return;
        }
        if (!m_tagOid)
            return;
        const QString title = m_roon->tagInfo().value(QStringLiteral("name")).toString();
        const RoonObject *broker = m_session->graph().object(m_session->serviceOid(QStringLiteral("Broker")));
        const TagCall c = playTagCall(m_session->remoting(), zone->oid, m_session->profileId(),
                                      broker ? broker->field(QStringLiteral("BrokerId")).toByteArray() : QByteArray(), m_tagOid,
                                      args.value(QStringLiteral("how")).toString(), m_roon->prefs().value(QStringLiteral("showHidden")).toBool());
        QPointer<LiveSource> self(this);
        m_session->call(m_session->serviceOid(QStringLiteral("Transport")), c.service, c.method, c.paramTypes, c.args, [self, title](const CallResult &r) {
            if (self && !r.success)
                self->m_roon->notify(QStringLiteral("Roon couldn't play %1 (%2).").arg(title, r.status));
        }, 15000);
        return;
    }
    if (command == QLatin1String("albumAction")) {
        const QString action = args.value(QStringLiteral("action")).toString();
        const RoonObject *al = m_albumOid ? m_session->graph().object(m_albumOid) : nullptr;
        if (!al) {
            m_roon->notify(QStringLiteral("The album is still loading."));
            return;
        }
        const QString title = al->str(QStringLiteral("Title"));
        const quint64 library = m_session->serviceOid(QStringLiteral("Library"));
        QPointer<LiveSource> self(this);
        auto done = [self](const QString &ok, const QString &failed) {
            return [self, ok, failed](const CallResult &r) {
                if (self)
                    self->m_roon->notify(r.success ? ok : failed.arg(r.status));
            };
        };
        if (action == QLatin1String("favorite") || action == QLatin1String("unfavorite")) {
            // FavoriteOrBan(Sooid, IEnumerable<AlbumBase>, FavoriteBanState) with an AlbumLink
            // {AlbumId, Broker, Source}, as deep-roon's roon_favorite sends it.
            QList<std::pair<QString, QVariant>> link{{QStringLiteral("AlbumId"), al->field(QStringLiteral("AlbumId"))},
                                                     {QStringLiteral("Broker"), m_session->serviceOid(QStringLiteral("Broker"))}};
            if (al->fields.contains(QStringLiteral("Source")))
                link.append({QStringLiteral("Source"), al->field(QStringLiteral("Source"))});
            const QByteArray item = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.AlbumLink"), link);
            const bool on = action == QLatin1String("favorite");
            m_session->call(library, QStringLiteral("Library"), QStringLiteral("FavoriteOrBan"),
                            {QStringLiteral("Sooid"), QStringLiteral("IEnumerable<AlbumBase>"), QStringLiteral("FavoriteBanState"), QStringLiteral("ResultCallback")},
                            Args().sooid(m_session->profileId()).collection({item}).enumValue(on ? 1 : 0).data(),
                            [self, on, title](const CallResult &r) {
                if (!self)
                    return;
                if (!r.success) {
                    self->m_roon->notify(QStringLiteral("Roon didn't change the heart (%1).").arg(r.status));
                    return;
                }
                QVariantMap a = self->m_roon->album();
                a.insert(QStringLiteral("favorite"), on);
                self->m_roon->setAlbum(a);
                self->m_roon->notify(on ? QStringLiteral("Added %1 to favourites.").arg(title) : QStringLiteral("Removed %1 from favourites.").arg(title));
            }, 15000);
            return;
        }
        if (action == QLatin1String("listenLater")) {
            m_session->call(library, QStringLiteral("Library"), QStringLiteral("SetListenLaterState"),
                            {QStringLiteral("Sooid"), QStringLiteral("AlbumBase"), QStringLiteral("ListenLaterState"), QStringLiteral("ResultCallback")},
                            Args().sooid(m_session->profileId()).ref(m_albumOid).enumValue(1).data(),
                            done(QStringLiteral("Added %1 to Listen Later.").arg(title), QStringLiteral("Roon didn't add it to Listen Later (%1).")), 15000);
            return;
        }
        return;
    }
    if (command == QLatin1String("itemMenu")) {
        itemMenu(args.value(QStringLiteral("kind")).toString(), args.value(QStringLiteral("oid")).toString().toULongLong(),
                 args.value(QStringLiteral("hint")).toMap());
        return;
    }
    if (command == QLatin1String("itemAction")) {
        itemAction(args.value(QStringLiteral("kind")).toString(), args.value(QStringLiteral("oid")).toString().toULongLong(),
                   args.value(QStringLiteral("action")).toString(), args.value(QStringLiteral("args")).toMap());
        return;
    }
    if (command == QLatin1String("moveQueueItem")) {
        moveQueueItem(args.value(QStringLiteral("id")).toString().toULongLong(), args.value(QStringLiteral("on")).toString().toULongLong());
        return;
    }
    if (command == QLatin1String("movePlaylistItem")) {
        const quint64 item = args.value(QStringLiteral("item")).toString().toULongLong();
        const quint64 on = args.value(QStringLiteral("on")).toString().toULongLong();
        const quint64 svc = m_session->serviceOid(QStringLiteral("Playlists"));
        if (!svc || !m_playlistOid || !item || !on || item == on)
            return;
        auto *model = m_roon->list(QStringLiteral("playlist"));
        int from = -1, to = -1;
        for (int i = 0; model && i < model->count(); ++i) {
            const quint64 k = model->get(i).value(QStringLiteral("key")).toString().toULongLong();
            if (k == item)
                from = i;
            if (k == on)
                to = i;
        }
        const Insertion where = (from >= 0 && to >= 0 && to > from) ? Insertion::After : Insertion::Before;
        const quint64 pl = m_playlistOid;
        const Call c = calls::playlistMoveItems(pl, {item}, where, on);
        QPointer<LiveSource> self(this);
        m_session->call(svc, c.service, c.method, c.types, c.args, [self, pl](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(QStringLiteral("Roon didn't move that track (%1).").arg(r.status));
            if (self->m_playlistOid == pl)
                self->handleCommand(QStringLiteral("openPlaylist"), {{QStringLiteral("oid"), QString::number(pl)}});
        }, 15000);
        return;
    }
    if (command == QLatin1String("removeListenLater")) {
        const quint64 library = m_session->serviceOid(QStringLiteral("Library"));
        const quint64 itemOid = args.value(QStringLiteral("itemOid")).toString().toULongLong();
        const quint64 targetOid = args.value(QStringLiteral("oid")).toString().toULongLong();
        const QString kind = args.value(QStringLiteral("kind")).toString();
        const QString title = args.value(QStringLiteral("title")).toString();
        if (!library)
            return;
        Call c;
        if (itemOid) {
            c = calls::setListenLaterItems(m_session->profileId(), {itemOid}, 0);
        } else if (targetOid) {
            const QString base = kind == QLatin1String("album") ? QStringLiteral("AlbumBase")
                               : kind == QLatin1String("artist") ? QStringLiteral("PerformerBase")
                               : QStringLiteral("TrackBase");
            c = calls::setListenLater(m_session->profileId(), base, targetOid, 0);
        } else {
            return;
        }
        QPointer<LiveSource> self(this);
        m_session->call(library, c.service, c.method, c.types, c.args, [self, title](const CallResult &r) {
            if (!self)
                return;
            if (!r.success) {
                self->m_roon->notify(QStringLiteral("Roon didn't remove it from Listen Later (%1).").arg(r.status));
                return;
            }
            self->m_roon->notify(title.isEmpty() ? QStringLiteral("Removed from Listen Later.")
                                                 : QStringLiteral("Removed %1 from Listen Later.").arg(title));
            self->loadList(QStringLiteral("listenlater"), {});
        }, 15000);
        return;
    }
    if (command == QLatin1String("addRadioStation")) {
        const quint64 radio = m_session->serviceOid(QStringLiteral("Radio"));
        const QString url = args.value(QStringLiteral("url")).toString().trimmed();
        const QString name = args.value(QStringLiteral("name")).toString().trimmed();
        const QString desc = args.value(QStringLiteral("description")).toString().trimmed();
        if (!radio || url.isEmpty())
            return;
        QPointer<LiveSource> self(this);
        auto create = [self, radio](const QString &stName, const QString &stUrl, const QString &stDesc) {
            if (!self || !self->m_session)
                return;
            const Call c = calls::radioCreateStation(self->m_session->remoting(), stName.isEmpty() ? stUrl : stName, stUrl, stDesc);
            self->m_session->call(radio, c.service, c.method, c.types, c.args, [self, stName, stUrl](const CallResult &r) {
                if (!self)
                    return;
                if (!r.success) {
                    self->m_roon->notify(QStringLiteral("Roon didn't add the station (%1).").arg(r.status));
                    return;
                }
                self->m_roon->notify(QStringLiteral("Added %1 to My Live Radio.").arg(stName.isEmpty() ? stUrl : stName));
                self->loadList(QStringLiteral("myliveradio"), {});
            }, 20000);
        };
        if (!name.isEmpty()) {
            create(name, url, desc);
        } else {
            const Call c = calls::radioAddChannelByUrl(url);
            m_session->call(radio, c.service, c.method, c.types, c.args, [self, url, desc, create](const CallResult &r) {
                if (!self)
                    return;
                if (!r.success) {
                    self->m_roon->notify(QStringLiteral("Roon couldn't resolve that station URL (%1).").arg(r.status));
                    return;
                }
                const QVariantMap ch = self->m_session->graph().decodeReturnValue(r.payload).toMap();
                const QString resolvedName = ch.value(QStringLiteral("Name")).toString().trimmed();
                const QString resolvedDesc = desc.isEmpty() ? ch.value(QStringLiteral("Description")).toString().trimmed() : desc;
                create(resolvedName.isEmpty() ? url : resolvedName, url, resolvedDesc);
            }, 20000);
        }
        return;
    }
    if (command == QLatin1String("trackAction")) {
        trackAction(args.value(QStringLiteral("oid")).toString().toULongLong(), args.value(QStringLiteral("action")).toString());
        return;
    }
    if (command == QLatin1String("nowPlayingDetails")) {
        setNowPlayingDetails(args.value(QStringLiteral("on")).toBool());
        return;
    }
    if (command == QLatin1String("workView")) {
        QVariantMap w = m_roon->work();
        w.insert(QStringLiteral("view"), args);
        m_roon->setWork(w);
        loadWorkBrowser();
        return;
    }
    if (command == QLatin1String("workMore")) {
        moreWork();
        return;
    }
    if (command == QLatin1String("playWork")) {
        // Transport::PlayWork(Zone, Sooid, PlayParameters, WorkBase, bool includehidden,
        // bool includeallperformances, ResultCallback<PlayFeedback>) (catalog + Core Transport/Module.cs).
        const quint64 given = args.value(QStringLiteral("oid")).toString().toULongLong();
        const RoonObject *wo = given ? m_session->graph().object(given) : nullptr;
        const quint64 work = wo ? given : m_workOid;
        if (!work) {
            m_roon->notify(QStringLiteral("The composition is still loading."));
            return;
        }
        play(QStringLiteral("PlayWork"), {QStringLiteral("WorkBase"), QStringLiteral("bool"), QStringLiteral("bool")},
             Args().ref(work).boolean(false).boolean(false).data(), args.value(QStringLiteral("how")).toString(),
             wo ? wo->str(QStringLiteral("Title")) : m_roon->work().value(QStringLiteral("title")).toString());
        return;
    }
    if (command == QLatin1String("playRecording")) {
        const int index = args.value(QStringLiteral("index")).toInt();
        QVariantMap row;
        for (const QVariant &r : m_roon->work().value(QStringLiteral("rows")).toList())
            if (r.toMap().value(QStringLiteral("index")).toInt() == index)
                row = r.toMap();
        QList<quint64> oids;
        for (const QVariant &o : row.value(QStringLiteral("oids")).toList())
            oids << o.toString().toULongLong();
        if (oids.isEmpty()) {
            m_roon->notify(QStringLiteral("That recording isn't loaded any more; open the composition again."));
            return;
        }
        play(QStringLiteral("PlayTracks"), {QStringLiteral("IEnumerable<TrackBase>")}, Args().refCollection(oids).data(),
             args.value(QStringLiteral("how")).toString(), row.value(QStringLiteral("title")).toString());
        return;
    }
    if (command == QLatin1String("artistWorksView")) {
        QVariantMap a = m_roon->artist();
        a.insert(QStringLiteral("worksView"), args);
        m_roon->setArtist(a);
        loadArtistWorks();
        return;
    }
    if (command == QLatin1String("artistWorksMore")) {
        moreArtistWorks();
        return;
    }
    if (command == QLatin1String("playArtist")) {
        const QString how = args.value(QStringLiteral("how")).toString();
        const QString name = m_roon->artist().value(QStringLiteral("name")).toString();
        if (!m_artistOid) {
            m_roon->notify(QStringLiteral("The artist is still loading."));
            return;
        }
        if (how == QLatin1String("radio")) {
            const RoonObject *zone = internalZone();
            if (!zone) {
                m_roon->notify(QStringLiteral("Couldn't start radio: pick a zone first."));
                return;
            }
            const QByteArray swim = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.SwimParameters"),
                                                {{QStringLiteral("Performers"), refListMember({m_artistOid})}});
            QPointer<LiveSource> self(this);
            m_session->call(m_session->serviceOid(QStringLiteral("Transport")), QStringLiteral("Transport"), QStringLiteral("PlaySwim"),
                            {QStringLiteral("Zone"), QStringLiteral("Sooid"), QStringLiteral("SwimParameters"), QStringLiteral("ResultCallback<PlayFeedback>")},
                            Args().ref(zone->oid).sooid(m_session->profileId()).data() + swim, [self, name](const CallResult &r) {
                if (self && !r.success)
                    self->m_roon->notify(QStringLiteral("Roon couldn't start radio from %1 (%2).").arg(name, r.status));
            }, 15000);
            return;
        }
        // PlayPerformer(..., PerformerBase performer, bool includehidden)
        play(QStringLiteral("PlayPerformer"), {QStringLiteral("PerformerBase"), QStringLiteral("bool")},
             Args().ref(m_artistOid).boolean(false).data(), how, name);
        return;
    }
    if (command == QLatin1String("playAlbumDisc")) {
        const int disc = args.value(QStringLiteral("disc")).toInt();
        const QString how = args.value(QStringLiteral("how"), QStringLiteral("now")).toString();
        const ObjectGraph &g = m_session->graph();
        QList<quint64> discTracks;
        for (quint64 oid : albumTrackOids()) {
            const RoonObject *t = g.object(oid);
            if (!t)
                continue;
            const int m = t->field(QStringLiteral("MediaNumber")).toInt();
            if ((m > 0 ? m : 1) != disc)
                continue;
            if (profileFlag(t->field(QStringLiteral("IsBanned")), m_session->profileId()))
                continue;
            discTracks.append(oid);
        }
        if (discTracks.isEmpty()) {
            m_roon->notify(QStringLiteral("No playable tracks on Disc %1.").arg(disc));
            return;
        }
        play(QStringLiteral("PlayTracks"), {QStringLiteral("IEnumerable<TrackBase>")},
             Args().refCollection(discTracks).data(), how, QStringLiteral("Disc %1").arg(disc));
        return;
    }
    if (command == QLatin1String("playAlbumTrack")) {
        const QList<quint64> tracks = albumTrackOids();
        const int index = args.value(QStringLiteral("index")).toInt();
        if (index < 0 || index >= tracks.size()) {
            m_roon->notify(QStringLiteral("The album is still loading."));
            return;
        }
        const QString how = args.value(QStringLiteral("how")).toString();
        const QString title = m_session->graph().object(tracks.at(index))->str(QStringLiteral("Title"));
        if (how == QLatin1String("from"))   // this track, then the rest of the album
            play(QStringLiteral("PlayTracks"), {QStringLiteral("IEnumerable<TrackBase>")},
                 Args().refCollection(tracks.mid(index)).data(), QStringLiteral("now"), title);
        else
            play(QStringLiteral("PlayTrack"), {QStringLiteral("TrackBase")}, Args().ref(tracks.at(index)).data(), how, title);
        return;
    }
    if (command == QLatin1String("profile")) {
        const QByteArray id = QByteArray::fromHex(args.value(QStringLiteral("id")).toByteArray());
        QSettings().setValue(QStringLiteral("core/profile"), args.value(QStringLiteral("id")).toString());
        m_session->setProfileOverride(id);
        publishProfiles();
        loadListenLaterPrefs();
        m_genreName.clear();   // another profile gets other genre picks: ask again on the next open
        restartLibrary();
        resetRecents();   // recents are per profile
        return;
    }
    if (command == QLatin1String("addRecentSearch")) {
        addRecentSearch(args);
        return;
    }
    if (command == QLatin1String("removeRecentSearch")) {
        removeRecentSearches({args.value(QStringLiteral("id")).toString()});
        return;
    }
    if (command == QLatin1String("clearRecentSearches")) {
        QStringList ids;
        for (const QVariant &v : m_roon->recentSearches())
            ids << v.toMap().value(QStringLiteral("id")).toString();
        removeRecentSearches(ids);
        return;
    }
    if (command == QLatin1String("openAlbum"))
        openAlbum(args.value(QStringLiteral("key")).toString());
}

// --- search --------------------------------------------------------------------------
// Roon's results page (common-unified-search-results) from Library::UnifiedSearch. Results
// stream in (library first, then the streaming services), so the page is rebuilt on the FLUSH
// after any object it showed or waited for changed; nothing runs while nothing changes.

namespace {
// MediaSource flags (Roon.Broker.Api.MediaSource): Local = 1 is "in the library".
bool inLibrary(const RoonObject &o)
{
    return (o.field(QStringLiteral("Source")).toInt() & 1) != 0;
}
QString sourceName(const RoonObject &o)
{
    const int s = o.field(QStringLiteral("Source")).toInt();
    if (s & 1) return QStringLiteral("library");
    if (s & 0x80) return QStringLiteral("tidal");
    if (s & 0x100) return QStringLiteral("qobuz");
    if (s & 0x800) return QStringLiteral("kkbox");
    if (s & 0x1000) return QStringLiteral("nugs");
    return {};
}
} // namespace

// Rows for search results and recent searches. `watch` collects every oid the rows read, so a
// change to any of them (or the arrival of one still missing) rebuilds the page.
struct LiveSource::ResultRows {
    const ObjectGraph &g;
    QSet<quint64> &watch;

    const RoonObject *get(quint64 oid) const
    {
        if (!oid)
            return nullptr;
        watch.insert(oid);
        const RoonObject *o = g.object(oid);
        return o && (o->loaded || o->isCollection) ? o : nullptr;
    }
    QList<const RoonObject *> items(quint64 list) const
    {
        QList<const RoonObject *> out;
        if (const RoonObject *l = get(list))
            for (const QVariant &v : l->items)
                if (const RoonObject *o = get(v.value<ObjRef>().oid))
                    out << o;
        return out;
    }
    // The objects a row reads besides its own fields: album, art, format, composers.
    void refs(const RoonObject &o) const
    {
        for (const char *f : {"Album", "Image", "Avatar", "Photo", "AlbumFormat", "CoverImage"})
            if (const RoonObject *x = get(o.ref(QLatin1String(f))))
                refs(*x);
        for (const char *f : {"Composers", "Images"})
            items(o.ref(QLatin1String(f)));
    }
    QVariantMap person(const RoonObject &p, const QString &kind) const
    {
        refs(p);
        QVariantMap r = artistRow(g, p);
        r.insert(QStringLiteral("kind"), kind);
        r.insert(QStringLiteral("title"), r.value(QStringLiteral("name")));
        r.insert(QStringLiteral("lib"), inLibrary(p));
        return r;
    }
    QVariantMap album(const RoonObject &a) const
    {
        refs(a);
        QVariantMap r = albumRow(g, a);
        r.insert(QStringLiteral("kind"), QStringLiteral("album"));
        r.insert(QStringLiteral("subtitle"), r.value(QStringLiteral("artist")));
        r.insert(QStringLiteral("lib"), inLibrary(a));
        return r;
    }
    QVariantMap track(const RoonObject &t) const
    {
        refs(t);
        QVariantMap r = trackRow(g, t);
        r.remove(QStringLiteral("_incomplete"));
        r.insert(QStringLiteral("lib"), inLibrary(t));
        return r;
    }
    QVariantMap work(const RoonObject &w) const
    {
        refs(w);
        QVariantMap r = workRow(g, w);
        // "Composed by <name>" links the first composer (Roon's composition card).
        for (const RoonObject *c : items(w.ref(QStringLiteral("Composers"))))
            if (!c->str(QStringLiteral("Name")).isEmpty()) {
                r.insert(QStringLiteral("composerKey"), QString::number(c->field(QStringLiteral("PerformerId")).toULongLong()));
                break;
            }
        r.insert(QStringLiteral("lib"), inLibrary(w));
        return r;
    }
    QVariantMap playlist(const RoonObject &p) const
    {
        refs(p);
        QString image = firstImage(g, p);
        if (image.isEmpty())
            image = imageKeyOf(g, p, QStringLiteral("CoverImage"));
        const int tracks = p.field(QStringLiteral("TrackCount")).isValid() ? p.field(QStringLiteral("TrackCount")).toInt() : p.field(QStringLiteral("ItemCount")).toInt();
        return {{QStringLiteral("kind"), QStringLiteral("playlist")}, {QStringLiteral("oid"), QString::number(p.oid)},
                {QStringLiteral("key"), QString::fromLatin1(p.field(QStringLiteral("PlaylistId")).toByteArray().toHex())},
                {QStringLiteral("title"), p.str(QStringLiteral("Name")).trimmed()},
                {QStringLiteral("subtitle"), tracks == 1 ? QStringLiteral("1 track") : QStringLiteral("%1 tracks").arg(tracks)},
                {QStringLiteral("image"), image}, {QStringLiteral("lib"), inLibrary(p)}, {QStringLiteral("sources"), QStringList{sourceName(p)}}};
    }
    QVariantMap station(const RoonObject &c) const
    {
        refs(c);
        QVariantMap r = stationRow(g, c);
        r.insert(QStringLiteral("lib"), false);
        return r;
    }
    // AlbumLiteVersions / TrackLiteVersions: the Core's preferred copy first. Library only
    // shows the library copy, so that one rides along as libRow when it isn't the first.
    QVariantMap versions(const RoonObject &v, bool tracks) const
    {
        const RoonObject *first = nullptr, *lib = nullptr;
        QStringList sources;
        for (const RoonObject *x : items(v.ref(tracks ? QStringLiteral("Tracks") : QStringLiteral("Albums")))) {
            if (!hasName(*x))
                continue;
            if (!first)
                first = x;
            if (!lib && inLibrary(*x))
                lib = x;
            const QString s = sourceName(*x);
            if (!s.isEmpty() && !sources.contains(s))
                sources << s;
        }
        if (!first)
            return {};
        QVariantMap r = tracks ? track(*first) : album(*first);
        r.insert(QStringLiteral("sources"), sources);
        r.insert(QStringLiteral("lib"), lib != nullptr);
        if (lib && lib != first) {
            QVariantMap l = tracks ? track(*lib) : album(*lib);
            l.insert(QStringLiteral("sources"), sources);
            r.insert(QStringLiteral("libRow"), l);
        }
        return r;
    }
};

void LiveSource::search(const QString &terms)
{
    // Every call is a new generation, the empty field included: an answer still on its way
    // for older terms is dropped instead of filling the page again.
    const int seq = ++m_searchSeq;
    if (m_searchRoot && m_session)
        m_session->release(m_searchRoot);
    m_searchRoot = 0;
    disconnect(m_searchConn);
    disconnect(m_searchObjConn);
    m_searchWatch.clear();
    m_pendingSearch.clear();
    if (terms.trimmed().isEmpty()) {
        m_roon->setSearchView({});
        return;
    }
    m_roon->setSearchView({{QStringLiteral("terms"), terms}, {QStringLiteral("state"), QStringLiteral("searching")}});
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_pendingSearch = terms;   // runs once the Core is there (onReady)
        return;
    }
    const QByteArray params = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.SearchParameters"), {
        {QStringLiteral("ProfileId"), m_session->profileId()},
        {QStringLiteral("Terms"), terms},
        {QStringLiteral("MaxCount"), 50},
        {QStringLiteral("MaxTopResultCount"), 20},
    });
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("UnifiedSearch"),
                    {QStringLiteral("SearchParameters"), QStringLiteral("ResultCallback<UnifiedSearchResults>")}, params,
                    [self, seq, terms](const CallResult &r) {
        if (!self || seq != self->m_searchSeq)
            return;
        const QVariant res = r.success ? self->m_session->graph().decodeReturnValue(r.payload) : QVariant();
        if (res.metaType() != QMetaType::fromType<ObjRef>()) {
            self->m_roon->setSearchView({{QStringLiteral("terms"), terms}, {QStringLiteral("state"), QStringLiteral("error")}});
            return;
        }
        self->m_searchRoot = res.value<ObjRef>().oid;
        self->m_session->retain(self->m_searchRoot);
        self->m_searchTerms = terms;
        const ObjectGraph *graph = &self->m_session->graph();
        self->m_searchObjConn = connect(graph, &ObjectGraph::objectChanged, self.data(), [self](quint64 oid) {
            if (self->m_searchWatch.contains(oid))
                self->m_searchDirty = true;
        });
        self->m_searchConn = connect(graph, &ObjectGraph::flushed, self.data(), [self] {
            if (self->m_searchDirty)
                self->evaluateSearch();
        });
        self->evaluateSearch();
    }, 30000);
}

void LiveSource::evaluateSearch()
{
    m_searchDirty = false;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *root = g.object(m_searchRoot);
    if (!root)
        return;
    QSet<quint64> watch{m_searchRoot};
    const ResultRows rows{g, watch};
    auto list = [&](const char *field, auto make) {
        QVariantList out;
        for (const RoonObject *o : rows.items(root->ref(QLatin1String(field)))) {
            const QVariantMap r = make(*o);
            if (!r.isEmpty() && !r.value(QStringLiteral("title")).toString().isEmpty())
                out << r;
        }
        return out;
    };
    auto named = [](const RoonObject &o) { return hasName(o); };
    // The one top result the Core picked (UnifiedSearchResults.SetTopResult), and the library one.
    auto top = [&](bool library) -> QVariantMap {
        const QString p = library ? QStringLiteral("TopLibrary") : QStringLiteral("Top");
        QVariantMap r;
        if (const RoonObject *o = rows.get(root->ref(p + QStringLiteral("Performer"))); o && named(*o)) {
            r = rows.person(*o, QStringLiteral("artist"));
            r.insert(QStringLiteral("label"), QStringLiteral("Artist"));
        } else if (const RoonObject *c = rows.get(root->ref(p + QStringLiteral("Composer"))); c && named(*c)) {
            r = rows.person(*c, QStringLiteral("composer"));
            r.insert(QStringLiteral("label"), QStringLiteral("Composer"));
        } else if (const RoonObject *a = rows.get(root->ref(p + QStringLiteral("Album")))) {
            r = rows.versions(*a, false);
            if (library && r.contains(QStringLiteral("libRow")))
                r = r.value(QStringLiteral("libRow")).toMap();
            r.insert(QStringLiteral("label"), QStringLiteral("Album"));
        } else if (const RoonObject *t = rows.get(root->ref(p + QStringLiteral("Track")))) {
            r = rows.versions(*t, true);
            if (library && r.contains(QStringLiteral("libRow")))
                r = r.value(QStringLiteral("libRow")).toMap();
            r.insert(QStringLiteral("label"), QStringLiteral("Track"));
        } else if (const RoonObject *w = rows.get(root->ref(p + QStringLiteral("Work"))); w && named(*w)) {
            r = rows.work(*w);
            r.insert(QStringLiteral("label"), QStringLiteral("Composition"));
        }
        return r.value(QStringLiteral("title")).toString().isEmpty() ? QVariantMap() : r;
    };
    // SearchResultState: Complete 0 (the default, not sent), Timeout 1, Error 2, Cancelled 3.
    const int state = root->field(QStringLiteral("SearchResultState")).toInt();
    QVariantMap view{
        {QStringLiteral("terms"), m_searchTerms},
        {QStringLiteral("state"), state == 1 ? QStringLiteral("timeout") : state == 2 ? QStringLiteral("error") : QStringLiteral("done")},
        {QStringLiteral("top"), top(false)},
        {QStringLiteral("libTop"), top(true)},
        {QStringLiteral("artists"), list("Performers", [&](const RoonObject &o) { return named(o) ? rows.person(o, QStringLiteral("artist")) : QVariantMap(); })},
        {QStringLiteral("albums"), list("Albums", [&](const RoonObject &o) { return rows.versions(o, false); })},
        {QStringLiteral("tracks"), list("Tracks", [&](const RoonObject &o) { return rows.versions(o, true); })},
        {QStringLiteral("composers"), list("Composers", [&](const RoonObject &o) { return named(o) ? rows.person(o, QStringLiteral("composer")) : QVariantMap(); })},
        {QStringLiteral("works"), list("Works", [&](const RoonObject &o) { return named(o) ? rows.work(o) : QVariantMap(); })},
        {QStringLiteral("playlists"), list("Playlists", [&](const RoonObject &o) { return named(o) ? rows.playlist(o) : QVariantMap(); })},
        {QStringLiteral("tags"), list("Tags", [&](const RoonObject &o) {
             return named(o) ? QVariantMap{{QStringLiteral("kind"), QStringLiteral("tag")}, {QStringLiteral("oid"), QString::number(o.oid)},
                                           {QStringLiteral("key"), QString::fromLatin1(o.field(QStringLiteral("TagId")).toByteArray().toHex())},
                                           {QStringLiteral("title"), o.str(QStringLiteral("Name"))}, {QStringLiteral("lib"), true}}
                             : QVariantMap();
         })},
        {QStringLiteral("genres"), list("Genres", [&](const RoonObject &o) {
             rows.refs(o);
             return named(o) ? QVariantMap{{QStringLiteral("kind"), QStringLiteral("genre")}, {QStringLiteral("key"), o.str(QStringLiteral("Name"))},
                                           {QStringLiteral("oid"), QString::number(o.oid)}, {QStringLiteral("title"), o.str(QStringLiteral("Name"))},
                                           {QStringLiteral("image"), imageKeyOf(g, o)}, {QStringLiteral("lib"), true}}
                             : QVariantMap();
         })},
        {QStringLiteral("stations"), list("Channels", [&](const RoonObject &o) { return named(o) ? rows.station(o) : QVariantMap(); })},
    };
    m_searchWatch = watch;
    m_roon->setSearchView(view);
}

// --- recent searches -------------------------------------------------------------------
// Roon keeps them on the Core per profile: Library::GetRecents(Profile, "searches") answers a
// live DataList<RecentItem> (LibraryApi.RecentsList, newest first, one entry per query/object),
// which the Core updates itself after AddRecentSearch / RemoveRecent.

void LiveSource::loadRecentSearches()
{
    m_recentsWanted = true;   // (re)load on the next ready if the link isn't up
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    if (m_recentsRoot) {
        buildRecents();
        return;
    }
    if (m_recentsLoading)
        return;
    m_recentsLoading = true;
    QPointer<LiveSource> self(this);
    QPointer<Session> session(m_session);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetRecents"),
                    {QStringLiteral("Profile"), QStringLiteral("string"), QStringLiteral("ResultCallback<DataList<RecentItem>>")},
                    Args().ref(profileObjectOid()).str(QStringLiteral("searches")).data(), [self, session](const CallResult &r) {
        if (!self || !session || self->m_session != session)
            return;
        self->m_recentsLoading = false;
        const QVariant v = r.success ? self->m_session->graph().decodeReturnValue(r.payload) : QVariant();
        if (v.metaType() != QMetaType::fromType<ObjRef>())
            return;
        self->m_recentsRoot = v.value<ObjRef>().oid;
        self->m_session->retain(self->m_recentsRoot);
        const ObjectGraph *graph = &self->m_session->graph();
        self->m_recentsObjConn = connect(graph, &ObjectGraph::objectChanged, self.data(), [self](quint64 oid) {
            if (self->m_recentsWatch.contains(oid))
                self->m_recentsDirty = true;
        });
        self->m_recentsConn = connect(graph, &ObjectGraph::flushed, self.data(), [self] {
            if (self->m_recentsDirty)
                self->buildRecents();
        });
        self->buildRecents();
    }, 20000);
}

void LiveSource::resetRecents()
{
    if (m_recentsRoot && m_session)
        m_session->release(m_recentsRoot);
    m_recentsRoot = 0;
    m_recentsLoading = false;
    disconnect(m_recentsConn);
    disconnect(m_recentsObjConn);
    m_recentsWatch.clear();
    m_recentItems.clear();
    m_roon->setRecentSearches({});
    if (m_recentsWanted)
        loadRecentSearches();   // the new profile's list
}

void LiveSource::buildRecents()
{
    m_recentsDirty = false;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *list = g.object(m_recentsRoot);
    if (!list)
        return;
    QSet<quint64> watch{m_recentsRoot};
    const ResultRows rows{g, watch};
    QVariantList out;
    QHash<QString, QVariantMap> items;
    for (const QVariant &v : list->items) {
        const QVariantMap it = v.toMap();
        const QString id = QString::number(it.value(QStringLiteral("RecentId")).toULongLong());
        items.insert(id, it);
        auto ref = [&](const char *f) { return rows.get(it.value(QLatin1String(f)).value<ObjRef>().oid); };
        QVariantMap row;
        if (!it.value(QStringLiteral("Text")).toString().isEmpty()) {
            row = {{QStringLiteral("kind"), QStringLiteral("query")}, {QStringLiteral("title"), it.value(QStringLiteral("Text"))}};
        } else if (const RoonObject *a = ref("Album"); a && hasName(*a)) {
            row = rows.album(*a);
            row.insert(QStringLiteral("label"), QStringLiteral("Album"));
        } else if (const RoonObject *t = ref("Track"); t && hasName(*t)) {
            row = rows.track(*t);
            row.insert(QStringLiteral("label"), QStringLiteral("Track"));
        } else if (const RoonObject *p = ref("Performer"); p && hasName(*p)) {
            row = rows.person(*p, QStringLiteral("artist"));
            row.insert(QStringLiteral("label"), QStringLiteral("Artist"));
        } else if (const RoonObject *w = ref("Work"); w && hasName(*w)) {
            row = rows.work(*w);
            row.insert(QStringLiteral("label"), QStringLiteral("Composition"));
        } else if (const RoonObject *pl = ref("Playlist"); pl && hasName(*pl)) {
            row = rows.playlist(*pl);
            row.insert(QStringLiteral("label"), QStringLiteral("Playlist"));
        } else if (const RoonObject *tag = ref("Tag"); tag && hasName(*tag)) {
            row = {{QStringLiteral("kind"), QStringLiteral("tag")}, {QStringLiteral("oid"), QString::number(tag->oid)},
                   {QStringLiteral("key"), QString::fromLatin1(tag->field(QStringLiteral("TagId")).toByteArray().toHex())},
                   {QStringLiteral("title"), tag->str(QStringLiteral("Name"))}, {QStringLiteral("label"), QStringLiteral("Tag")}};
        } else if (const RoonObject *c = ref("Channel"); c && hasName(*c)) {
            row = rows.station(*c);
            row.insert(QStringLiteral("label"), QStringLiteral("Live radio"));
        } else {
            continue;   // its object hasn't arrived yet: it's watched, the next FLUSH shows it
        }
        row.insert(QStringLiteral("id"), id);
        out << row;
    }
    m_recentItems = items;
    m_recentsWatch = watch;
    m_roon->setRecentSearches(out);
}

void LiveSource::addRecentSearch(const QVariantMap &item)
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    // Library::AddRecentSearch(Profile, <one of 9 overloads>), no callback (catalog: expectsResponse false).
    const QString kind = item.value(QStringLiteral("kind")).toString();
    QString type;
    Args args;
    args.ref(profileObjectOid());
    if (kind == QLatin1String("query")) {
        const QString text = item.value(QStringLiteral("title")).toString().trimmed();
        if (text.isEmpty())
            return;
        type = QStringLiteral("string");
        args.str(text);
    } else {
        static const QHash<QString, QString> types{
            {QStringLiteral("album"), QStringLiteral("AlbumBase")}, {QStringLiteral("track"), QStringLiteral("TrackBase")},
            {QStringLiteral("artist"), QStringLiteral("PerformerBase")}, {QStringLiteral("composer"), QStringLiteral("PerformerBase")},
            {QStringLiteral("work"), QStringLiteral("WorkBase")}, {QStringLiteral("tag"), QStringLiteral("TagBase")},
            {QStringLiteral("playlist"), QStringLiteral("PlaylistBase")}, {QStringLiteral("station"), QStringLiteral("Channel")},
            {QStringLiteral("genre"), QStringLiteral("BrowserGenre")}};
        type = types.value(kind);
        const quint64 oid = item.value(QStringLiteral("oid")).toString().toULongLong();
        if (type.isEmpty() || !oid || !m_session->graph().object(oid))
            return;
        args.ref(oid);
    }
    m_session->callNoReply(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("AddRecentSearch"),
                           {QStringLiteral("Profile"), type}, args.data());
    loadRecentSearches();
}

void LiveSource::removeRecentSearches(const QStringList &ids)
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const quint64 library = m_session->serviceOid(QStringLiteral("Library"));
    QVariantList left;
    for (const QVariant &v : m_roon->recentSearches())
        if (!ids.contains(v.toMap().value(QStringLiteral("id")).toString()))
            left << v;
    for (const QString &id : ids) {
        const auto it = m_recentItems.constFind(id);
        if (it == m_recentItems.cend())
            continue;
        // Library::RemoveRecent(RecentItem), no callback: the RecentItem as the Core sent it. The Core
        // matches ProfileId + RecentId and drops every identical entry (LibraryApi.RemoveRecent).
        m_session->callNoReply(library, QStringLiteral("Library"), QStringLiteral("RemoveRecent"), {QStringLiteral("RecentItem")},
                               rebuildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.RecentItem"), *it));
    }
    m_roon->setRecentSearches(left);   // shown at once; the Core's update confirms it
}

// --- album page ----------------------------------------------------------------------

void LiveSource::openAlbum(const QString &key)
{
    // Find the AlbumLite we already show; otherwise ask the Library for it by id.
    const ObjectGraph &g = m_session->graph();
    for (const RoonObject *a : g.byType(QStringLiteral("AlbumLite"))) {
        if (QString::number(a->field(QStringLiteral("AlbumId")).toULongLong()) == key) {
            showAlbum(a->oid, albumRow(g, *a));
            return;
        }
    }
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetAlbumLite"),
                    {QStringLiteral("long"), QStringLiteral("ResultCallback<AlbumLite>")}, Args().int64(key.toULongLong()).data(),
                    [self](const CallResult &r) {
        if (!self || !r.success)
            return;
        const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
        if (v.metaType() != QMetaType::fromType<ObjRef>())
            return;
        const RoonObject *a = self->m_session->graph().object(v.value<ObjRef>().oid);
        if (a)
            self->showAlbum(a->oid, albumRow(self->m_session->graph(), *a));
    });
}

// Roon's per-track recordings count (client AlbumDetail.MergeWorkCountsToTrackLines):
// Album::GetWorkCounts(GetWorkCountsMode.All, only_complete_performances) -> DataList<WorkCounts
// {Work, LibraryCount, TotalCount, LibraryCompleteCount, TotalCompleteCount}>. With "only complete
// performances" on and TotalCompleteCount > 0 the *Complete* pair is used, else the plain pair.
// Verified read-only on Kessoku Band (182319): 青春コンプレックス total 7 / library 3, as the lab shows.
void LiveSource::loadWorkCounts(const QString &albumKey)
{
    const bool onlyComplete = m_roon->prefs().value(QStringLiteral("onlyCompletePerformances")).toBool();
    QPointer<LiveSource> self(this);
    const quint64 album = m_albumOid;
    m_session->call(album, QStringLiteral("Album"), QStringLiteral("GetWorkCounts"),
                    {QStringLiteral("GetWorkCountsMode"), QStringLiteral("bool"), QStringLiteral("ResultCallback<DataList<WorkCounts>>")},
                    Args().enumValue(1).boolean(onlyComplete).data(), [self, albumKey, album, onlyComplete](const CallResult &r) {
        if (!self || !r.success || self->m_albumOid != album)
            return;
        const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
        if (v.metaType() != QMetaType::fromType<ObjRef>())
            return;
        const quint64 list = v.value<ObjRef>().oid;
        self->m_session->retain(list);
        // The Work refs may land a FLUSH after the answer: read until every one is here.
        auto read = [self, albumKey, album, list, onlyComplete] {
            if (!self)
                return true;
            if (self->m_albumOid != album) {
                self->m_session->release(list);
                return true;
            }
            const ObjectGraph &g = self->m_session->graph();
            const RoonObject *l = g.object(list);
            if (!l)
                return false;
            QHash<quint64, QVariantMap> counts;
            for (const QVariant &item : l->items) {
                const QVariantMap m = item.toMap();
                const RoonObject *w = g.object(m.value(QStringLiteral("Work")).value<ObjRef>().oid);
                if (!w || !w->fields.contains(QStringLiteral("WorkId")))
                    return false;
                const bool complete = onlyComplete && m.value(QStringLiteral("TotalCompleteCount")).toInt() > 0;
                counts.insert(w->field(QStringLiteral("WorkId")).toULongLong(),
                              {{QStringLiteral("recordings"), m.value(complete ? QStringLiteral("TotalCompleteCount") : QStringLiteral("TotalCount")).toInt()},
                               {QStringLiteral("libraryRecordings"), m.value(complete ? QStringLiteral("LibraryCompleteCount") : QStringLiteral("LibraryCount")).toInt()}});
            }
            self->m_workCounts = counts;
            self->m_workCountsFor = albumKey;
            self->m_session->release(list);
            // Patch the rows already on the page; later refills read m_workCounts themselves.
            QVariantMap a = self->m_roon->album();
            if (a.value(QStringLiteral("key")).toString() == albumKey) {
                QVariantList rows = a.value(QStringLiteral("tracks")).toList();
                for (QVariant &rv : rows) {
                    QVariantMap row = rv.toMap();
                    const QVariantMap c = counts.value(row.value(QStringLiteral("workId")).toULongLong());
                    for (auto it = c.cbegin(); it != c.cend(); ++it)
                        row.insert(it.key(), it.value());
                    rv = row;
                }
                a.insert(QStringLiteral("tracks"), rows);
                self->m_roon->setAlbum(a);
            }
            return true;
        };
        if (!read()) {
            auto *conn = new QMetaObject::Connection;
            auto *tries = new int(0);
            *conn = connect(&self->m_session->graph(), &ObjectGraph::flushed, self.data(), [read, conn, tries] {
                if (read() || ++*tries > 20) {
                    QObject::disconnect(*conn);
                    delete conn;
                    delete tries;
                }
            });
        }
    }, 20000);
}

void LiveSource::showAlbum(quint64 albumLiteOid, const QVariantMap &base)
{
    if (m_albumOid)
        m_session->release(m_albumOid);
    m_albumOid = 0;
    disconnect(m_albumConn);
    m_roon->setAlbum(base);
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetAlbum"),
                    {QStringLiteral("AlbumBase"), QStringLiteral("ResultCallback<Album>")}, Args().ref(albumLiteOid).data(),
                    [self, base](const CallResult &r) {
        if (!self || !r.success)
            return;
        const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
        if (v.metaType() != QMetaType::fromType<ObjRef>())
            return;
        self->m_albumOid = v.value<ObjRef>().oid;
        self->m_session->retain(self->m_albumOid);
        self->loadWorkCounts(base.value(QStringLiteral("key")).toString());
        // Album page sections (Roon: Similar Albums, Recommended for you, More from <artist> in my library).
        {
            const QString albumKey = base.value(QStringLiteral("key")).toString();
            auto albumsIn = [](const ObjectGraph &g, quint64 list, bool *complete) {
                QVariantList rows;
                for (const RoonObject *a : g.resolveItems(g.object(list))) {
                    if (a->str(QStringLiteral("Title")).isEmpty()) { *complete = false; continue; }
                    rows << albumRow(g, *a);
                }
                return rows;
            };
            auto apply = [self, albumKey](const QVariantMap &add) {
                if (self->m_roon->album().value(QStringLiteral("key")) != albumKey)
                    return;
                QVariantMap a = self->m_roon->album();
                for (auto it = add.cbegin(); it != add.cend(); ++it)
                    a.insert(it.key(), it.value());
                self->m_roon->setAlbum(a);
            };
            const QString lite = QStringLiteral("AlbumLite");
            self->oneBox(QStringLiteral("GetOneBoxSimilarAlbums"), lite, self->m_albumOid, QStringLiteral("ResultCallback<OneBox_SimilarAlbums>"),
                         [albumsIn](const ObjectGraph &g, const QVariant &v, bool *c) {
                return QVariantMap{{QStringLiteral("similar"), albumsIn(g, v.toMap().value(QStringLiteral("Albums")).value<ObjRef>().oid, c)}};
            }, apply);
            self->oneBox(QStringLiteral("GetOneBoxAlbumRecommendedForYou"), lite, self->m_albumOid, QStringLiteral("ResultCallback<DataList<AlbumLite>>"),
                         [albumsIn](const ObjectGraph &g, const QVariant &v, bool *c) {
                return QVariantMap{{QStringLiteral("recommended"), albumsIn(g, v.value<ObjRef>().oid, c)}};
            }, apply);
            self->oneBox(QStringLiteral("GetOneBoxAlbumMoreFromArtist"), lite, self->m_albumOid, QStringLiteral("ResultCallback<AlbumMoreFromArtist>"),
                         [albumsIn](const ObjectGraph &g, const QVariant &v, bool *c) {
                return QVariantMap{{QStringLiteral("moreFromArtist"), albumsIn(g, v.toMap().value(QStringLiteral("InLibrary")).value<ObjRef>().oid, c)}};
            }, apply);
        }
        auto fill = [self, base] {
            const ObjectGraph &g = self->m_session->graph();
            const RoonObject *al = g.object(self->m_albumOid);
            if (!al)
                return;
            const RoonObject *list = g.object(al->ref(QStringLiteral("Tracks")));
            const auto tracks = g.resolveItems(list);
            if (!list || tracks.size() != list->count)
                return;   // not all here yet; the next FLUSH tries again
            QVariantList rows;
            QSet<int> discs;
            QHash<int, QString> discTitles;
            if (const RoonObject *discList = g.object(al->ref(QStringLiteral("Discs")))) {
                for (const QVariant &v : discList->items) {
                    const QVariantMap dm = v.toMap();
                    const int num = dm.value(QStringLiteral("MediaNumber")).toInt();
                    const QString dt = dm.value(QStringLiteral("Title")).toString().trimmed();
                    if (num > 0 && !dt.isEmpty())
                        discTitles.insert(num, dt);
                }
            }
            QHash<int, int> discTrackCounts, discLengths;
            bool complete = true;
            for (const RoonObject *t : tracks) {
                const int dn = qMax(1, t->field(QStringLiteral("MediaNumber")).toInt());
                discs.insert(dn);
                discTrackCounts[dn] += 1;
                discLengths[dn] += t->field(QStringLiteral("LengthSeconds")).toInt();
                if (!discTitles.contains(dn)) {
                    const QString mt = t->str(QStringLiteral("MediaTitle")).trimmed();
                    if (!mt.isEmpty())
                        discTitles.insert(dn, mt);
                }
            }
            const bool multiDisc = discs.size() > 1 || !discTitles.isEmpty();
            for (const RoonObject *t : tracks) {
                QVariantMap row = creditsOf(g, *t, &complete);
                row.insert(QStringLiteral("oid"), QString::number(t->oid));
                row.insert(QStringLiteral("favorite"), profileFlag(t->field(QStringLiteral("IsFavorite")), self->m_session->profileId()));
                row.insert(QStringLiteral("hidden"), t->field(QStringLiteral("IsHidden")).toBool());
                row.insert(QStringLiteral("isPick"), t->field(QStringLiteral("IsPick")).toBool());
                row.insert(QStringLiteral("albumKey"), base.value(QStringLiteral("key")));
                row.insert(QStringLiteral("key"), QString::number(t->field(QStringLiteral("TrackId")).toULongLong()));
                row.insert(QStringLiteral("number"), t->field(QStringLiteral("TrackNumber")));
                const int dn = qMax(1, t->field(QStringLiteral("MediaNumber")).toInt());
                row.insert(QStringLiteral("disc"), multiDisc ? QVariant(dn) : QVariant());
                row.insert(QStringLiteral("title"), t->str(QStringLiteral("Title")));
                row.insert(QStringLiteral("artist"), plainCredits(t->str(QStringLiteral("PerformedBy"))));
                row.insert(QStringLiteral("length"), t->field(QStringLiteral("LengthSeconds")));
                row.insert(QStringLiteral("format"), t->str(QStringLiteral("Format")));
                // Roon's ▶24 (this profile's plays) and ◉5 (other recordings of the same performance).
                // "Playlists: …" / "Tags: …" lines (Track.Playlists DataList<Playlist>, Track.Tags DataList<TagLite>).
                {
                    QVariantList pls, tags;
                    for (const RoonObject *pl : g.resolveItems(g.object(t->ref(QStringLiteral("Playlists")))))
                        if (!pl->str(QStringLiteral("Name")).isEmpty())   // Playlist.Name (not Title)
                            pls << QVariantMap{{QStringLiteral("key"), QString::number(pl->oid)}, {QStringLiteral("name"), pl->str(QStringLiteral("Name"))}};
                    for (const RoonObject *tg : g.resolveItems(g.object(t->ref(QStringLiteral("Tags")))))
                        if (!tg->str(QStringLiteral("Name")).isEmpty())
                            tags << QVariantMap{{QStringLiteral("key"), QString::fromLatin1(tg->field(QStringLiteral("TagId")).toByteArray().toHex())},
                                                {QStringLiteral("name"), tg->str(QStringLiteral("Name"))}};
                    row.insert(QStringLiteral("playlists"), pls);

                    row.insert(QStringLiteral("tags"), tags);
                }
                row.insert(QStringLiteral("plays"), playCountFor(t->field(QStringLiteral("PlayInfo")).toByteArray(), self->m_session->profileId()));
                // Roon's ◉N: recordings of this track's composition, from Album::GetWorkCounts (loadWorkCounts);
                // the page picks library-only or library + streaming by the libraryCounts pref.
                if (const RoonObject *perf = g.object(t->ref(QStringLiteral("Performance"))))
                    if (const RoonObject *w = g.object(perf->ref(QStringLiteral("Work")))) {
                        const quint64 workId = w->field(QStringLiteral("WorkId")).toULongLong();
                        row.insert(QStringLiteral("workId"), QString::number(workId));
                        if (self->m_workCountsFor == base.value(QStringLiteral("key")).toString() && self->m_workCounts.contains(workId)) {
                            const QVariantMap c = self->m_workCounts.value(workId);
                            for (auto it = c.cbegin(); it != c.cend(); ++it)
                                row.insert(it.key(), it.value());
                        }
                    }
                rows.append(row);
            }
            QVariantMap album = base;
            album.insert(QStringLiteral("favorite"), profileFlag(al->field(QStringLiteral("IsFavorite")), self->m_session->profileId()));
            // Hide / pick / rating (docs "Library edits"): IsHidden is true for user-hidden and auto-flagged duplicates;
            // rating and profileRating are half stars 0..10, -1 when there is none.
            album.insert(QStringLiteral("hidden"), al->field(QStringLiteral("IsHidden")).toBool());
            album.insert(QStringLiteral("isDuplicate"), al->field(QStringLiteral("IsDuplicate")).toBool());
            album.insert(QStringLiteral("isPick"), al->field(QStringLiteral("IsPick")).toBool());
            album.insert(QStringLiteral("rating"), al->field(QStringLiteral("Rating")).isValid() ? al->field(QStringLiteral("Rating")).toInt() : -1);
            album.insert(QStringLiteral("profileRating"), profileRatingFor(al->field(QStringLiteral("ProfileRating")).toByteArray(), self->m_session->profileId()));
            // Review: same call as the artist bio, kind "review", album-kind editorial sources in her order.
            const QString albumKey = base.value(QStringLiteral("key")).toString();
            if (self->m_reviewFor != albumKey && self->albumReview(*al, [self, albumKey](const QVariantList &texts) {
                    if (!self || self->m_roon->album().value(QStringLiteral("key")) != albumKey)
                        return;
                    QVariantMap a = self->m_roon->album();
                    a.insert(QStringLiteral("reviews"), texts);
                    self->m_roon->setAlbum(a);
                }))
                self->m_reviewFor = albumKey;
            album.insert(QStringLiteral("reviews"), self->m_roon->album().value(QStringLiteral("key")) == albumKey
                                                        ? self->m_roon->album().value(QStringLiteral("reviews")) : QVariant());
            // VERSIONS tab (deep-roon library.ts versions(): AlternateAlbumVersions groups, items {Album, TrackCount})
            // and Similar Albums (Album.SimilarAlbums), both on the full Album.
            {
                QVariantList versions;
                const QString selfKey = base.value(QStringLiteral("key")).toString();
                // The Core looks the streaming ones up by itself and says when it has them, which can be after the tracks.
                complete = complete && al->field(QStringLiteral("AlternateVersionsReady")).toBool();
                // AlternateAlbumVersions may be an object or an inline struct.
                const QVariant avField = al->field(QStringLiteral("AlternateAlbumVersions"));
                const RoonObject *avObj = avField.metaType() == QMetaType::fromType<ObjRef>() ? g.object(avField.value<ObjRef>().oid) : nullptr;
                const QVariantMap avMap = avField.toMap();
                if (avObj || !avMap.isEmpty())
                    for (const auto &[group, inLibrary] : {std::pair{QStringLiteral("LibraryGroupVersions"), true},
                                                           std::pair{QStringLiteral("LibraryOtherVersions"), true},
                                                           std::pair{QStringLiteral("StreamingVersions"), false}}) {
                        const RoonObject *list = g.object(avObj ? avObj->ref(group) : avMap.value(group).value<ObjRef>().oid);
                        for (const QVariant &item : list ? list->items : QVariantList{}) {
                            const QVariantMap x = item.metaType() == QMetaType::fromType<QVariantMap>() ? item.toMap() : QVariantMap{};
                            const RoonObject *va = g.object(x.isEmpty() ? item.value<ObjRef>().oid : x.value(QStringLiteral("Album")).value<ObjRef>().oid);
                            if (!va || va->str(QStringLiteral("Title")).isEmpty()) {
                                complete = false;
                                continue;
                            }
                            QVariantMap row = albumRow(g, *va);
                            row.insert(QStringLiteral("tracks"), x.value(QStringLiteral("TrackCount")));
                            row.insert(QStringLiteral("library"), inLibrary);
                            row.insert(QStringLiteral("grouped"), group == QLatin1String("LibraryGroupVersions"));   // already in this album's version group
                            row.insert(QStringLiteral("current"), row.value(QStringLiteral("key")).toString() == selfKey);
                            // Roon's "Primary version" marker: the one album of a version group that is not a duplicate of another
                            // (the client's show_is_primary; AlbumLite.IsDuplicate, inferred: the script isn't readable).
                            row.insert(QStringLiteral("isDuplicate"), va->field(QStringLiteral("IsDuplicate")).toBool());
                            row.insert(QStringLiteral("primary"), group == QLatin1String("LibraryGroupVersions") && !va->field(QStringLiteral("IsDuplicate")).toBool());
                            versions << row;
                        }
                    }
                album.insert(QStringLiteral("versions"), versions);

            }
            // Roon's facts box: "Mixed Formats" when tracks differ (AlbumFormat.IsMixed or >1 distinct
            // track format), otherwise the long track format ("FLAC 44.1kHz 16bit").
            {
                const RoonObject *alFmt = g.object(al->ref(QStringLiteral("AlbumFormat")));
                QSet<QString> trackFormats;
                for (const RoonObject *t : tracks)
                    if (!t->str(QStringLiteral("Format")).isEmpty())
                        trackFormats.insert(t->str(QStringLiteral("Format")));
                const bool mixed = (alFmt && alFmt->field(QStringLiteral("IsMixed")).toBool()) || trackFormats.size() > 1;
                album.insert(QStringLiteral("mixedFormats"), mixed);
                album.insert(QStringLiteral("formatLong"), mixed ? QStringLiteral("Mixed Formats")
                                                                 : (tracks.isEmpty() ? QString() : tracks.first()->str(QStringLiteral("Format"))));
            }
            album.insert(QStringLiteral("dynamicRange"), al->field(QStringLiteral("LoudnessRange")).toDouble() > 0
                                                             ? QStringLiteral("\u222B\u2009%1").arg(qRound(al->field(QStringLiteral("LoudnessRange")).toDouble())) : QString());
            // Roon's meta line: length | type | format | Added <date>; genre chips; title localized.
            album.insert(QStringLiteral("title"), albumTitle(*al));
            {
                int secs = 0;
                for (const RoonObject *t : tracks)
                    secs += t->field(QStringLiteral("LengthSeconds")).toInt();
                album.insert(QStringLiteral("lengthSeconds"), secs);
                static const QStringList types = {QStringLiteral("Album"), QStringLiteral("Single"), QStringLiteral("Compilation"), QStringLiteral("Other"),
                                                  QString(), QStringLiteral("EP"), QStringLiteral("Soundtrack"), QStringLiteral("Show")};
                const int type = al->field(QStringLiteral("Type")).toInt();
                album.insert(QStringLiteral("typeName"), type >= 0 && type < types.size() ? types[type] : QString());
                const qint64 imported = al->field(QStringLiteral("ImportDate")).toLongLong();
                if (imported)
                    album.insert(QStringLiteral("added"), QLocale().toString(fromTicks(imported).date(), QStringLiteral("d MMMM yyyy")));   // Roon: "5 December 2022"
                QStringList genres;
                for (const RoonObject *gObj : g.resolveItems(g.object(al->ref(QStringLiteral("GenreObjects")))))
                    if (!gObj->str(QStringLiteral("Name")).isEmpty())
                        genres << gObj->str(QStringLiteral("Name"));
                album.insert(QStringLiteral("genres"), genres);
                album.insert(QStringLiteral("discs"), discs.size());
                album.insert(QStringLiteral("multiDisc"), multiDisc);
                QVariantMap discHeaders;
                for (int dn : discs) {
                    discHeaders.insert(QString::number(dn), QVariantMap{
                        {QStringLiteral("number"), dn},
                        {QStringLiteral("title"), discTitles.value(dn)},
                        {QStringLiteral("tracks"), discTrackCounts.value(dn)},
                        {QStringLiteral("lengthSeconds"), discLengths.value(dn)},
                    });
                }
                album.insert(QStringLiteral("discHeaders"), discHeaders);
                // CREDITS tab: everyone credited on the album, their roles and track count, ordered
                // main performers first (Roon's "Credited on <album>").
                QHash<quint64, QVariantMap> people;
                QList<quint64> order;
                for (const RoonObject *t : tracks)
                    if (const RoonObject *list = g.object(t->ref(QStringLiteral("Credits"))))
                        for (const QVariant &item : list->items) {
                            const QVariantMap c = item.toMap();
                            const quint64 poid = c.value(QStringLiteral("Performer")).value<ObjRef>().oid;
                            const RoonObject *p = g.object(poid);
                            if (!p || p->str(QStringLiteral("Name")).isEmpty())
                                continue;
                            QVariantMap &e = people[poid];
                            if (e.isEmpty()) {
                                order << poid;
                                QString image = imageKeyOf(g, *p, QStringLiteral("Avatar"));
                                e = {{QStringLiteral("key"), QString::number(p->field(QStringLiteral("PerformerId")).toULongLong())},
                                     {QStringLiteral("oid"), QString::number(p->oid)},
                                     {QStringLiteral("name"), performerName(*p)}, {QStringLiteral("image"), image},
                                     {QStringLiteral("rank"), 9}, {QStringLiteral("tracks"), QVariantList{}}};
                            }
                            QStringList roles = e.value(QStringLiteral("roles")).toStringList();
                            const QString role = c.value(QStringLiteral("Role")).toString();
                            if (!role.isEmpty() && !roles.contains(role))
                                roles << role;
                            e.insert(QStringLiteral("roles"), roles);
                            const int type = c.value(QStringLiteral("Type")).toInt();
                            e.insert(QStringLiteral("rank"), qMin(e.value(QStringLiteral("rank")).toInt(), type == 3 ? 0 : type == 5 ? 1 : type == 1 ? 2 : 5));
                            QVariantList ts = e.value(QStringLiteral("tracks")).toList();
                            if (!ts.contains(QString::number(t->oid)))
                                ts << QString::number(t->oid);
                            e.insert(QStringLiteral("tracks"), ts);
                        }
                QVariantList credited;
                for (quint64 poid : order) {
                    QVariantMap e = people.value(poid);
                    e.insert(QStringLiteral("trackCount"), e.value(QStringLiteral("tracks")).toList().size());
                    e.insert(QStringLiteral("role"), e.value(QStringLiteral("roles")).toStringList().join(QStringLiteral(", ")));
                    credited << e;
                }
                std::stable_sort(credited.begin(), credited.end(), [](const QVariant &a, const QVariant &b) {
                    return a.toMap().value(QStringLiteral("rank")).toInt() < b.toMap().value(QStringLiteral("rank")).toInt();
                });
                album.insert(QStringLiteral("credited"), credited);
            }
            // Header artists: Roon's own string with each linked name clickable, joiners kept.
            album.insert(QStringLiteral("artists"), albumArtistParts(&g, *al));
            album.insert(QStringLiteral("tracks"), rows);
            {
                // Roon's album header date, per "Album dates" (Original release date / Release date).
                const bool original = self->m_roon->prefs().value(QStringLiteral("albumDates")).toString() != QLatin1String("release");
                const Ymd orig = ymdOf(al->field(QStringLiteral("OriginalReleaseDate")));
                const Ymd rel = ymdOf(al->field(QStringLiteral("ReleaseDate")));
                const Ymd d = original ? (orig.y > 0 ? orig : rel) : (rel.y > 0 ? rel : orig);
                const QDate full(d.y, d.m, d.d);
                album.insert(QStringLiteral("year"), d.y > 0 ? QString::number(d.y) : QString());
                album.insert(QStringLiteral("date"), full.isValid() ? QLocale().toString(full, QStringLiteral("d MMMM yyyy"))
                                                     : d.y > 0 ? QString::number(d.y) : QString());
            }
            self->m_roon->setAlbum(album);
            if (complete)   // credits' people and other versions come in a batch later; refill then
                disconnect(self->m_albumConn);
        };
        self->m_albumConn = connect(&self->m_session->graph(), &ObjectGraph::flushed, self.data(), fill);
        fill();
    });
}

// --- Folders (My Library > Folders) ---------------------------------------------------
// Roon's folder browser: storage roots and favourite folders, then one folder at a time
// as a VirtualFolderItemQuery (subfolders, tracks, other files). Calls: intern/FolderCalls.h.

namespace {
// Roon's folder table columns (folderbrowser_col_*): number, name, length, albumArtist, artist,
// composer, album, format, date, added, modified, size, plays, lastPlayed.
const QStringList kFolderRoles = {QStringLiteral("key"), QStringLiteral("oid"), QStringLiteral("kind"), QStringLiteral("title"),
                                  QStringLiteral("subtitle"), QStringLiteral("detail"), QStringLiteral("image"), QStringLiteral("trailing"),
                                  QStringLiteral("albumKey"), QStringLiteral("trackKey"), QStringLiteral("location"), QStringLiteral("path"),
                                  QStringLiteral("number"), QStringLiteral("name"), QStringLiteral("length"), QStringLiteral("albumArtist"),
                                  QStringLiteral("artist"), QStringLiteral("composer"), QStringLiteral("album"), QStringLiteral("format"),
                                  QStringLiteral("date"), QStringLiteral("added"), QStringLiteral("modified"), QStringLiteral("size"),
                                  QStringLiteral("plays"), QStringLiteral("lastPlayed")};

// Sizes the way Roon prints them on a folder page: decimal units, one decimal ("110.6 MB").
QString fileSizeText(qint64 bytes)
{
    if (bytes <= 0)
        return {};
    static const char *units[] = {"KB", "MB", "GB", "TB"};
    if (bytes < 1000)
        return QStringLiteral("%1 bytes").arg(bytes);
    double v = double(bytes) / 1000;
    int u = 0;
    while (v >= 1000 && u < 3) {
        v /= 1000;
        ++u;
    }
    return QStringLiteral("%1 %2").arg(QString::number(v, 'f', 1), QLatin1String(units[u]));
}
QString trackCountText(int n)
{
    return n == 1 ? QStringLiteral("1 track") : QStringLiteral("%1 tracks").arg(n);
}
// FolderItem.ContentLocation {LocationId (Guid), RelativePath}: what names a folder or file.
QString locationHex(const RoonObject &o)
{
    return QString::fromLatin1(o.field(QStringLiteral("ContentLocation")).toMap().value(QStringLiteral("LocationId")).toByteArray().toHex());
}
QString relativePath(const RoonObject &o)
{
    return o.field(QStringLiteral("ContentLocation")).toMap().value(QStringLiteral("RelativePath")).toString();
}
QStringList pathParts(const QString &path)
{
    static const QRegularExpression sep(QStringLiteral("[/\\\\]"));
    return path.split(sep, Qt::SkipEmptyParts);
}

// FolderItem.AddedTime / ModificationTime (DateTime?): a short date, blank when missing.
QString folderDate(const RoonObject &o, const QString &field)
{
    const qint64 raw = o.field(field).toLongLong();
    return raw > 0 ? QLocale().toString(fromTicks(raw).date(), QLocale::ShortFormat) : QString();
}
// What every FolderItem has: its name in the folder, size and dates.
QVariantMap folderItemBase(const RoonObject &o, const QString &kind)
{
    const QString size = fileSizeText(o.field(QStringLiteral("FileSize")).toLongLong());
    return {{QStringLiteral("key"), locationHex(o) + QLatin1Char('/') + relativePath(o)},
            {QStringLiteral("oid"), QString::number(o.oid)},
            {QStringLiteral("kind"), kind},
            {QStringLiteral("title"), o.str(QStringLiteral("PathName"))},
            {QStringLiteral("name"), o.str(QStringLiteral("PathName"))},
            {QStringLiteral("size"), size},
            {QStringLiteral("trailing"), size},
            {QStringLiteral("added"), folderDate(o, QStringLiteral("AddedTime"))},
            {QStringLiteral("modified"), folderDate(o, QStringLiteral("ModificationTime"))},
            {QStringLiteral("location"), locationHex(o)},
            {QStringLiteral("path"), relativePath(o)}};
}

QVariantMap folderRow(const ObjectGraph &g, const RoonObject &f)
{
    QVariantMap row = folderItemBase(f, QStringLiteral("folder"));
    row.insert(QStringLiteral("subtitle"), trackCountText(f.field(QStringLiteral("TrackCount")).toInt()));
    // Folder.Image: the cover Roon found for it (album folders); QML shows it when
    // "Folder browser shows cover art" is on.
    row.insert(QStringLiteral("image"), imageKeyOf(g, f));
    return row;
}

// One row of a folder: Folder | TrackLite (a library track, played like one) | AuxFile /
// SkippedFileFolderItem (booklets, scans, files Roon didn't import: listed, not playable).
QVariantMap folderItemRow(const ObjectGraph &g, const RoonObject &o, const QByteArray &profileId)
{
    if (o.typeName.endsWith(QLatin1String(".Folder")))
        return folderRow(g, o);
    if (o.fields.contains(QStringLiteral("TrackId"))) {
        QVariantMap row = trackRow(g, o);
        const QVariantMap base = folderItemBase(o, QStringLiteral("track"));
        for (const QString &k : {QStringLiteral("name"), QStringLiteral("size"), QStringLiteral("added"), QStringLiteral("modified"),
                                 QStringLiteral("location"), QStringLiteral("path")})
            row.insert(k, base.value(k));
        const int number = o.field(QStringLiteral("TrackNumber")).toInt();
        row.insert(QStringLiteral("number"), number > 0 ? QString::number(number) : QString());
        row.insert(QStringLiteral("length"), clock(o.field(QStringLiteral("LengthSeconds")).toInt()));
        row.insert(QStringLiteral("albumArtist"), row.value(QStringLiteral("subtitle")));
        row.insert(QStringLiteral("album"), row.value(QStringLiteral("detail")));
        row.insert(QStringLiteral("format"), o.str(QStringLiteral("Format")));
        // Artist / Composer columns: the track's main performers and composers (Credit.Type 3/5, 1).
        bool complete = true;
        const QVariantMap credits = creditsOf(g, o, &complete);
        auto names = [](const QVariantList &people) {
            QStringList out;
            for (const QVariant &p : people)
                out << p.toMap().value(QStringLiteral("name")).toString();
            return out.join(QStringLiteral(", "));
        };
        row.insert(QStringLiteral("artist"), names(credits.value(QStringLiteral("performedBy")).toList()));
        row.insert(QStringLiteral("composer"), names(credits.value(QStringLiteral("composedBy")).toList()));
        if (!complete)
            row.insert(QStringLiteral("_incomplete"), true);
        // Release Date: the album's (the album page's date, ReleaseDate then OriginalReleaseDate).
        if (const RoonObject *album = g.object(o.ref(QStringLiteral("Album"))))
            row.insert(QStringLiteral("date"), albumCard(g, *album).value(QStringLiteral("date")));
        const QByteArray play = o.field(QStringLiteral("PlayInfo")).toByteArray();
        const int plays = playCountFor(play, profileId);
        row.insert(QStringLiteral("plays"), plays > 0 ? QString::number(plays) : QString());
        const qint64 last = lastPlayedFor(play, profileId);
        row.insert(QStringLiteral("lastPlayed"), last > 0 ? QLocale().toString(fromTicks(last).date(), QLocale::ShortFormat) : QString());
        row.insert(QStringLiteral("trailing"), row.value(QStringLiteral("length")));
        return row;
    }
    const bool skipped = o.typeName.endsWith(QLatin1String(".SkippedFileFolderItem"));
    QVariantMap row = folderItemBase(o, skipped ? QStringLiteral("skipped") : QStringLiteral("file"));
    if (skipped) {
        const QString reason = o.str(QStringLiteral("Reason"));
        row.insert(QStringLiteral("subtitle"), reason.isEmpty() ? QStringLiteral("Not imported") : QStringLiteral("Not imported: ") + reason);
    } else {
        // AuxFile: booklets and scans; Title/Subtitle when Roon read them from the file.
        row.insert(QStringLiteral("subtitle"), QStringList{o.str(QStringLiteral("Title")), o.str(QStringLiteral("Subtitle"))}
                                                   .filter(QRegularExpression(QStringLiteral("\\S"))).join(QStringLiteral(" · ")));
    }
    return row;
}
} // namespace

void LiveSource::setupFolders()
{
    m_folderItems = new PagedQuery(QStringLiteral("FolderItem"), kFolderRoles, [this](const ObjectGraph &g, const RoonObject &o) {
        return folderItemRow(g, o, m_session ? m_session->profileId() : QByteArray());
    }, this);
    m_folderItems->setNames(QStringLiteral("VirtualFolderItemQuery"), QStringLiteral("VirtualFolderItemQuery"),
                            QStringLiteral("FolderItemQueryCriteria"), false);
    m_roon->setLibraryModel(QStringLiteral("folderItems"), m_folderItems);
}

// Where a folder lives, the way Roon's Folders page writes it under a root:
// "<Core> › <drive root> › <storage path...> › <relative path...>".
QString LiveSource::folderPathText(const RoonObject &folder) const
{
    const ObjectGraph &g = m_session->graph();
    const QByteArray id = folder.field(QStringLiteral("ContentLocation")).toMap().value(QStringLiteral("LocationId")).toByteArray();
    QStringList parts{m_core.name};
    for (const RoonObject *l : g.byType(QStringLiteral("Location"))) {
        if (l->field(QStringLiteral("LocationId")).toByteArray() != id)
            continue;
        // Location.Config (StorageConfig).Location (FileSystemEntry): DisplayPath "/Music" on drive root "/".
        const RoonObject *cfg = g.object(l->ref(QStringLiteral("Config")));
        const RoonObject *entry = cfg ? g.object(cfg->ref(QStringLiteral("Location"))) : nullptr;
        const RoonObject *drive = entry ? g.object(entry->ref(QStringLiteral("Drive"))) : nullptr;
        const RoonObject *root = drive ? g.object(drive->ref(QStringLiteral("Root"))) : nullptr;
        if (root && !root->str(QStringLiteral("Name")).trimmed().isEmpty())
            parts << root->str(QStringLiteral("Name")).trimmed();
        if (entry)
            parts << pathParts(entry->str(QStringLiteral("DisplayPath")));
        else
            parts << l->str(QStringLiteral("DisplayName"));
        break;
    }
    parts << pathParts(relativePath(folder));
    parts.removeAll(QString());
    return parts.join(QStringLiteral(" › "));
}

void LiveSource::loadFolderToplevel()
{
    QPointer<LiveSource> self(this);
    if (m_roon->list(QStringLiteral("folderRoots"))->count() == 0)
        m_roon->setFoldersStatus(QStringLiteral("loading"));
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetFolderBrowserToplevel"),
                    folders::kToplevelTypes, Args().sooid(m_session->profileId()).data(), [self](const CallResult &r) {
        if (!self)
            return;
        if (!r.success) {
            self->m_roon->setFoldersStatus(QStringLiteral("Roon couldn't list your folders (%1).").arg(r.status));
            return;
        }
        const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
        const quint64 top = v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
        if (!top)
            return;
        // Let the previous toplevel go: Discard unregisters it on the Core (LibraryApi.RemoveFolderBrowser),
        // the UI script's "discard". m_listRoots only holds this session's oids (cleared on teardown).
        if (const quint64 old = self->m_listRoots.value(QStringLiteral("folderRoots")); old && old != top)
            self->m_session->callNoReply(old, QStringLiteral("FolderBrowserToplevel"), QStringLiteral("Discard"), {}, {});
        self->fillList(QStringLiteral("folderRoots"), top, [self, top](const ObjectGraph &g, bool *complete) {
            auto rows = [&](const QString &field) {
                QVariantList out;
                const RoonObject *t = g.object(top);
                const RoonObject *list = t ? g.object(t->ref(field)) : nullptr;
                if (!list) {
                    *complete = false;
                    return out;
                }
                for (const RoonObject *f : g.resolveItems(list)) {
                    if (f->str(QStringLiteral("PathName")).isEmpty()) {
                        *complete = false;
                        continue;
                    }
                    QVariantMap row = folderRow(g, *f);
                    row.insert(QStringLiteral("subtitle"), self->folderPathText(*f));
                    row.insert(QStringLiteral("trailing"), trackCountText(f->field(QStringLiteral("TrackCount")).toInt()));
                    out.append(row);
                }
                return out;
            };
            self->m_roon->listModel(QStringLiteral("folderFavorites"))->setRows(rows(QStringLiteral("FavoriteFolders")));
            return rows(QStringLiteral("RootFolders"));
        });
        self->m_roon->setFoldersStatus(QStringLiteral("ready"));
    }, 15000);
}

// The storage's name for a location id: Location.DisplayName ("Music"), else the root's row.
QString LiveSource::folderRootName(const QString &location) const
{
    const QByteArray id = QByteArray::fromHex(location.toLatin1());
    if (m_session)
        for (const RoonObject *l : m_session->graph().byType(QStringLiteral("Location")))
            if (l->field(QStringLiteral("LocationId")).toByteArray() == id && !l->str(QStringLiteral("DisplayName")).isEmpty())
                return l->str(QStringLiteral("DisplayName"));
    ListModelBase *roots = m_roon->list(QStringLiteral("folderRoots"));
    for (int i = 0; i < roots->count(); ++i)
        if (const QVariantMap r = roots->get(i); r.value(QStringLiteral("location")).toString() == location)
            return r.value(QStringLiteral("title")).toString();
    return {};
}

// The page header for a folder from its name alone (location + relative path): the storage,
// then each folder, the last one this folder. Loading and error states show it too.
QVariantMap LiveSource::folderHeader(const QString &location, const QString &path, QString rootName) const
{
    if (rootName.isEmpty())
        rootName = folderRootName(location);
    QVariantList crumbs{QVariantMap{{QStringLiteral("name"), rootName}, {QStringLiteral("path"), QString()}}};
    QStringList so;
    const QStringList parts = pathParts(path);
    for (const QString &part : parts) {
        so << part;
        crumbs.append(QVariantMap{{QStringLiteral("name"), part}, {QStringLiteral("path"), so.join(QLatin1Char('/'))}});
    }
    return {{QStringLiteral("location"), location}, {QStringLiteral("path"), path},
            {QStringLiteral("title"), parts.isEmpty() ? rootName : parts.last()}, {QStringLiteral("crumbs"), crumbs},
            {QStringLiteral("filter"), m_folderFilter}};
}

// FolderItemQueryCriteria from the page (filter), its table (sort column and direction) and
// Settings > Browsing (sort prefs, name languages); VirtualFolderItemQuery and
// PlayFolderItemQuery both get it, so Play now plays in the order the page shows.
folders::FolderQuery LiveSource::folderQuery() const
{
    folders::FolderQuery q;
    q.textFilter = m_folderFilter;
    const QVariantMap view = m_roon->folderView();
    q.ordering = view.value(QStringLiteral("sort"), 1).toInt();
    q.direction = view.value(QStringLiteral("direction"), 1).toInt();
    const QVariantMap prefs = m_roon->prefs();
    q.artistsByLastName = prefs.value(QStringLiteral("artistSort")).toString() == QLatin1String("last");
    q.composersByLastName = prefs.value(QStringLiteral("composerSort")).toString() != QLatin1String("first");
    q.compilationsByTitle = prefs.value(QStringLiteral("compilationSort")).toString() != QLatin1String("various");
    q.albumDate = prefs.value(QStringLiteral("albumDates")).toString() == QLatin1String("release") ? 1 : 0;
    // MetadataLocalization.UpdateLanguagePreferences: a Core with localized names off gets just
    // "en"; otherwise the enabled name languages, then ">" + the UI language (DuxRoon's is English).
    const RoonObject *library = m_session ? m_session->graph().object(m_session->serviceOid(QStringLiteral("Library"))) : nullptr;
    if (library && library->fields.contains(QStringLiteral("IsLocalizedNamesEnabled"))
        && !library->field(QStringLiteral("IsLocalizedNamesEnabled")).toBool()) {
        q.languages = {QStringLiteral("en")};
    } else {
        q.languages = m_roon->enabledNameLanguages();
        q.languages << QStringLiteral(">en");
    }
    return q;
}

void LiveSource::openFolder(const QString &location, const QString &path, const QString &filter)
{
    const QVariantMap shown = m_roon->folderInfo();
    m_folderFilter = filter;
    // Same folder, new filter or sort: query it again without looking it up.
    if (m_folderOid && shown.value(QStringLiteral("location")).toString() == location && shown.value(QStringLiteral("path")).toString() == path
        && m_session->graph().object(m_folderOid)) {
        QVariantMap info = shown;
        info.insert(QStringLiteral("filter"), m_folderFilter);
        m_roon->setFolderInfo(info);
        m_folderItems->start(m_session, folders::criteriaFields(m_session->remoting(), folderQuery()));
        return;
    }
    const int seq = ++m_folderSeq;
    // The folder shown until now goes: nothing may read or play it under the new one's name.
    if (m_folderOid) {
        m_session->release(m_folderOid);
        m_folderOid = 0;
    }
    m_folderItems->clear();
    QVariantMap loading = folderHeader(location, path);
    loading.insert(QStringLiteral("loading"), true);
    m_roon->setFolderInfo(loading);
    const QByteArray id = QByteArray::fromHex(location.toLatin1());
    if (id.size() != 16) {
        QVariantMap info = folderHeader(location, path);
        info.insert(QStringLiteral("error"), QStringLiteral("That isn't a folder Roon knows."));
        m_roon->setFolderInfo(info);
        return;
    }
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetFolder"),
                    folders::kGetFolderTypes, folders::getFolderArgs(id, path), [self, seq, location, path](const CallResult &r) {
        if (!self || seq != self->m_folderSeq)
            return;
        if (!r.success) {
            // Roon's own words for a folder that went away (folderbrowser.broo).
            QVariantMap info = self->folderHeader(location, path);
            info.insert(QStringLiteral("error"), r.status == QLatin1String("NotFound")
                                                     ? QStringLiteral("This folder is no longer available.")
                                                     : QStringLiteral("Roon couldn't open this folder (%1).").arg(r.status));
            self->m_roon->setFolderInfo(info);
            return;
        }
        const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
        const quint64 oid = v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
        if (!oid)
            return;
        self->m_session->retain(oid);
        self->m_folderOid = oid;
        self->publishFolder();
        self->m_folderItems->setSubject(QStringLiteral("Folder"), oid);
        self->m_folderItems->start(self->m_session, folders::criteriaFields(self->m_session->remoting(), self->folderQuery()));
    }, 15000);
}

// folderInfo for the page header: breadcrumbs from the relative path (the storage's
// name, then each folder; the last one is this folder), counts, cover, heart.
void LiveSource::publishFolder()
{
    if (!m_session || !m_folderOid)
        return;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *f = g.object(m_folderOid);
    if (!f)
        return;
    const QString path = relativePath(*f);
    // A storage root's own PathName is the storage's name ("Music").
    QVariantMap info = folderHeader(locationHex(*f), path, path.isEmpty() ? f->str(QStringLiteral("PathName")) : QString());
    if (!path.isEmpty())
        info.insert(QStringLiteral("title"), f->str(QStringLiteral("PathName")));
    QStringList counts{trackCountText(f->field(QStringLiteral("TrackCount")).toInt())};
    if (const QString size = fileSizeText(f->field(QStringLiteral("FileSize")).toLongLong()); !size.isEmpty())
        counts << size;
    info.insert(QStringLiteral("subtitle"), counts.join(QStringLiteral(" · ")));
    info.insert(QStringLiteral("image"), imageKeyOf(g, *f));
    info.insert(QStringLiteral("favorite"), profileFlag(f->field(QStringLiteral("IsFavorite")), m_session->profileId()));
    m_roon->setFolderInfo(info);
}

bool LiveSource::folderCommand(const QString &command, const QVariantMap &args)
{
    if (command == QLatin1String("loadList") && args.value(QStringLiteral("name")).toString() == QLatin1String("folders")) {
        loadFolderToplevel();
        return true;
    }
    if (command == QLatin1String("openFolder")) {
        openFolder(args.value(QStringLiteral("location")).toString(), args.value(QStringLiteral("path")).toString(),
                   args.value(QStringLiteral("filter")).toString());
        return true;
    }
    // A new sort column / direction, or Settings > Browsing changed what the criteria carry:
    // the open folder asks again (same folder: no new GetFolder).
    if (command == QLatin1String("folderView") || command == QLatin1String("prefsChanged") || command == QLatin1String("languagesChanged")) {
        if (m_folderOid && m_session->graph().object(m_folderOid))
            m_folderItems->start(m_session, folders::criteriaFields(m_session->remoting(), folderQuery()));
        return command == QLatin1String("folderView");   // the others have their own handlers too
    }
    if (command != QLatin1String("playFolder") && command != QLatin1String("favoriteFolder"))
        return false;
    const QString title = m_roon->folderInfo().value(QStringLiteral("title")).toString();
    if (!m_folderOid || !m_session->graph().object(m_folderOid)) {
        m_roon->notify(QStringLiteral("The folder is still loading."));
        return true;
    }
    if (command == QLatin1String("playFolder")) {
        // Everything under the folder, subfolders included, in the order the page shows
        // (the Core expands it: GetFolderItemFocusTracksForPlayback).
        play(QStringLiteral("PlayFolderItemQuery"), folders::kPlayExtraTypes,
             folders::playExtraArgs(m_folderOid, folders::criteria(m_session->remoting(), folderQuery())),
             args.value(QStringLiteral("how")).toString(), title);
        return true;
    }
    const bool on = args.value(QStringLiteral("on")).toBool();
    const quint64 folder = m_folderOid;
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("FavoriteOrBan"),
                    folders::kFavoriteTypes, folders::favoriteArgs(m_session->profileId(), folder, on), [self, on, title, folder](const CallResult &r) {
        if (!self)
            return;
        if (!r.success) {
            self->m_roon->notify(QStringLiteral("Roon didn't change the heart (%1).").arg(r.status));
            return;
        }
        // The page may show another folder by now: only that folder's own header changes.
        if (folder == self->m_folderOid) {
            QVariantMap info = self->m_roon->folderInfo();
            info.insert(QStringLiteral("favorite"), on);
            self->m_roon->setFolderInfo(info);
        }
        self->m_roon->notify(on ? QStringLiteral("Added %1 to favourite folders.").arg(title) : QStringLiteral("Removed %1 from favourite folders.").arg(title));
    }, 15000);
    return true;
}

// --- ⋯ menus ------------------------------------------------------------------------------
// Roon's add menu for one thing (track, album, artist, playlist, queue item, the queue): a header,
// the quick actions Add to library / Add to playlist / Add to Listen Later, then the entries
// that apply to it (docs/roon-ui-survey.md [N9a] [N9b] [N7], queue strings in ui.broox).

namespace {
// Sooloos.Broker.Api.MediaSource bits: Local 1, Tidal 128, Qobuz 256, KKBox 2048.
QString serviceOf(int source)
{
    if (source & 128)
        return QStringLiteral("TIDAL");
    if (source & 256)
        return QStringLiteral("Qobuz");
    if (source & 2048)
        return QStringLiteral("KKBOX");
    return {};
}
const RoonObject *queueTrack(const ObjectGraph &g, quint64 item)
{
    const RoonObject *it = g.object(item);
    const auto tracks = g.resolveItems(it ? g.object(it->ref(QStringLiteral("Tracks"))) : nullptr);
    return tracks.isEmpty() ? nullptr : g.object(tracks.first()->ref(QStringLiteral("Track")));
}
} // namespace

quint64 LiveSource::menuTarget(const QString &kind, quint64 oid) const
{
    if (oid)
        return oid;
    if (kind == QLatin1String("album"))
        return m_albumOid;
    if (kind == QLatin1String("artist"))
        return m_artistOid;
    if (kind == QLatin1String("playlist"))
        return m_playlistOid;
    if (kind == QLatin1String("work"))
        return m_workOid;
    return 0;
}

// The link struct FavoriteOrBan takes (deep-roon favorite: {Id, Broker, Source}).
QByteArray LiveSource::linkFor(const RoonObject &o, const QString &kind) const
{
    const QString idField = kind == QLatin1String("album") ? QStringLiteral("AlbumId")
                          : kind == QLatin1String("artist") ? QStringLiteral("PerformerId")
                          : kind == QLatin1String("work") ? QStringLiteral("WorkId") : QStringLiteral("TrackId");
    const QString type = kind == QLatin1String("album") ? QStringLiteral("Sooloos.Broker.Api.AlbumLink")
                       : kind == QLatin1String("artist") ? QStringLiteral("Sooloos.Broker.Api.PerformerLink")
                       : kind == QLatin1String("work") ? QStringLiteral("Sooloos.Broker.Api.WorkLink") : QStringLiteral("Sooloos.Broker.Api.TrackLink");
    QList<std::pair<QString, QVariant>> link{{idField, o.field(idField)}, {QStringLiteral("Broker"), m_session->serviceOid(QStringLiteral("Broker"))}};
    if (o.fields.contains(QStringLiteral("Source")))
        link.append({QStringLiteral("Source"), o.field(QStringLiteral("Source"))});
    return buildStruct(m_session->remoting(), type, link);
}

void LiveSource::sendCall(quint64 target, const Call &c, const QString &ok, const QString &failed, std::function<void()> after)
{
    if (!c.reply) {
        m_session->callNoReply(target, c.service, c.method, c.types, c.args);
        if (!ok.isEmpty())
            m_roon->notify(ok);
        if (after)
            after();
        return;
    }
    QPointer<LiveSource> self(this);
    m_session->call(target, c.service, c.method, c.types, c.args, [self, ok, failed, after](const CallResult &r) {
        if (!self)
            return;
        if (!r.success) {
            self->m_roon->notify(failed.arg(r.status));
            return;
        }
        if (!ok.isEmpty())
            self->m_roon->notify(ok);
        if (after)
            after();
    }, 15000);
}

// The full Album for an album menu's oid: the open album, an Album object, or (for an AlbumLite
// from a grid/shelf) Library::GetAlbum, held for two minutes while the action runs.
void LiveSource::resolveAlbum(quint64 oid, std::function<void(quint64)> fn)
{
    const ObjectGraph &g = m_session->graph();
    const RoonObject *o = oid ? g.object(oid) : nullptr;
    const RoonObject *open = m_albumOid ? g.object(m_albumOid) : nullptr;
    if (!oid || oid == m_albumOid || (o && open && o->field(QStringLiteral("AlbumId")) == open->field(QStringLiteral("AlbumId")))) {
        fn(m_albumOid);
        return;
    }
    if (o && o->typeName.endsWith(QLatin1String(".Album"))) {
        fn(oid);
        return;
    }
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetAlbum"),
                    {QStringLiteral("AlbumBase"), QStringLiteral("ResultCallback<Album>")}, Args().ref(oid).data(),
                    [self, fn](const CallResult &r) {
        if (!self)
            return;
        const QVariant v = r.success ? self->m_session->graph().decodeReturnValue(r.payload) : QVariant();
        const quint64 album = v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
        if (!album) {
            self->m_roon->notify(QStringLiteral("Roon couldn't open that album (%1).").arg(r.status));
            return;
        }
        self->m_session->retain(album);
        fn(album);
        QTimer::singleShot(120000, self.data(), [self, album] {
            if (self && self->m_session && album != self->m_albumOid)
                self->m_session->release(album);
        });
    }, 15000);
}

// Track ids ("media ids") for Add to playlist / New playlist.
QList<quint64> LiveSource::trackIdsOf(const QString &kind, quint64 oid, const QVariantMap &args) const
{
    const ObjectGraph &g = m_session->graph();
    QList<quint64> ids;
    auto add = [&](const RoonObject *t) {
        if (t && t->field(QStringLiteral("TrackId")).isValid())
            ids.append(t->field(QStringLiteral("TrackId")).toULongLong());
    };
    if (kind == QLatin1String("track")) {
        add(g.object(oid));
    } else if (kind == QLatin1String("queue")) {
        add(queueTrack(g, oid));
    } else if (kind == QLatin1String("album")) {
        // The given album (a full Album, see resolveAlbum); the open page only when none is given.
        const RoonObject *al = oid ? g.object(oid) : nullptr;
        if (al && al->typeName.endsWith(QLatin1String(".Album"))) {
            for (const RoonObject *t : g.resolveItems(g.object(al->ref(QStringLiteral("Tracks")))))
                add(t);
        } else if (!oid || oid == m_albumOid) {
            for (quint64 t : albumTrackOids())
                add(g.object(t));
        }
    } else if (kind == QLatin1String("queueAll")) {
        // Roon's queue picker: previously queued items / upcoming items / everything.
        const RoonObject *q = g.object(m_queueOid);
        const int at = q ? q->field(QStringLiteral("CurrentItemIndex")).toInt() : 0;
        const QString scope = args.value(QStringLiteral("scope")).toString();
        for (int i = 0; i < m_queueItems.size(); ++i)
            if (scope == QLatin1String("all") || (scope == QLatin1String("previous") ? i < at : i > at))
                add(queueTrack(g, m_queueItems.at(i)));
    }
    return ids;
}

// The Track objects of the queue's previous / upcoming / all items (what "Add to tag" and Export take; trackIdsOf has the ids).
QList<quint64> LiveSource::queueTrackObjects(const QString &scope) const
{
    QList<quint64> out;
    if (!m_session)
        return out;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *q = g.object(m_queueOid);
    const int at = q ? q->field(QStringLiteral("CurrentItemIndex")).toInt() : 0;
    for (int i = 0; i < m_queueItems.size(); ++i)
        if (scope == QLatin1String("all") || (scope == QLatin1String("previous") ? i < at : i > at))
            if (const RoonObject *t = queueTrack(g, m_queueItems.at(i)); t && !out.contains(t->oid))
                out.append(t->oid);
    return out;
}

void LiveSource::itemMenu(const QString &kind, quint64 oid, const QVariantMap &hint)
{
    const ObjectGraph &g = m_session->graph();
    const QByteArray profile = m_session->profileId();
    QVariantMap m = hint;
    m.insert(QStringLiteral("kind"), kind);
    m.insert(QStringLiteral("oid"), QString::number(oid));
    const quint64 target = menuTarget(kind, oid);
    const RoonObject *o = g.object(kind == QLatin1String("queue") ? 0 : target);
    auto flags = [&](const RoonObject &x) {
        m.insert(QStringLiteral("favorite"), profileFlag(x.field(QStringLiteral("IsFavorite")), profile));
        m.insert(QStringLiteral("banned"), profileFlag(x.field(QStringLiteral("IsBanned")), profile));
        m.insert(QStringLiteral("listenLater"), profileFlag(x.field(QStringLiteral("IsListenLater")), profile));
        // Hide / Unhide (docs "Library edits"): IsHidden covers user-hidden and auto-flagged duplicates.
        m.insert(QStringLiteral("hidden"), x.field(QStringLiteral("IsHidden")).toBool());
    };
    auto trackFacts = [&](const RoonObject &t) {
        bool complete = true;
        const QVariantMap credits = creditsOf(g, t, &complete);
        const RoonObject *album = g.object(t.ref(QStringLiteral("Album")));
        QVariantList artists;
        for (const QVariant &v : credits.value(QStringLiteral("performedBy")).toList())
            artists.append(v);
        for (const QVariant &v : credits.value(QStringLiteral("composedBy")).toList())
            if (!artists.contains(v))
                artists.append(v);
        const int source = t.field(QStringLiteral("Source")).toInt();
        const bool inLibrary = (source & 1) || t.field(QStringLiteral("LibraryTrackId")).toULongLong() != 0;
        m.insert(QStringLiteral("trackOid"), QString::number(t.oid));
        m.insert(QStringLiteral("title"), t.str(QStringLiteral("Title")));
        m.insert(QStringLiteral("subtitle"), plainCredits(album ? album->str(QStringLiteral("PerformedBy")) : t.str(QStringLiteral("PerformedBy"))));
        m.insert(QStringLiteral("image"), album ? imageKeyOf(g, *album) : imageKeyOf(g, t));
        m.insert(QStringLiteral("artists"), artists);
        m.insert(QStringLiteral("albumKey"), album ? QString::number(album->field(QStringLiteral("AlbumId")).toULongLong()) : QString());
        m.insert(QStringLiteral("albumTitle"), album ? albumTitle(*album) : QString());
        m.insert(QStringLiteral("inLibrary"), inLibrary);
        m.insert(QStringLiteral("local"), bool(source & 1));
        m.insert(QStringLiteral("service"), serviceOf(source));
        m.insert(QStringLiteral("hasLyrics"), t.field(QStringLiteral("HasLyrics")).toBool() || t.field(QStringLiteral("HasLRC")).toBool());
        // Roon's "Go to composition": the recording's Performance -> Work (WorkLite.WorkId).
        const RoonObject *perf = g.object(t.ref(QStringLiteral("Performance")));
        const RoonObject *w = perf ? g.object(perf->ref(QStringLiteral("Work"))) : nullptr;
        m.insert(QStringLiteral("workKey"), w && w->field(QStringLiteral("WorkId")).isValid()
                                                ? QString::number(w->field(QStringLiteral("WorkId")).toLongLong()) : QString());
        flags(t);
    };
    if (kind == QLatin1String("track") && o) {
        trackFacts(*o);
    } else if (kind == QLatin1String("queue")) {
        if (const RoonObject *t = queueTrack(g, oid))
            trackFacts(*t);
        const int at = m_queueItems.indexOf(oid);
        const RoonObject *q = g.object(m_queueOid);
        const int current = q ? q->field(QStringLiteral("CurrentItemIndex")).toInt() : 0;
        m.insert(QStringLiteral("current"), at == current);
    } else if (kind == QLatin1String("album") && o) {
        const int source = o->field(QStringLiteral("Source")).toInt();
        m.insert(QStringLiteral("title"), albumTitle(*o));
        m.insert(QStringLiteral("subtitle"), albumArtistText(*o));
        m.insert(QStringLiteral("image"), imageKeyOf(g, *o));
        m.insert(QStringLiteral("inLibrary"), (source & 1) || o->field(QStringLiteral("LibraryAlbumId")).toULongLong() != 0);
        m.insert(QStringLiteral("local"), bool(source & 1));
        m.insert(QStringLiteral("service"), serviceOf(source));
        m.insert(QStringLiteral("albumKey"), QString::number(o->field(QStringLiteral("AlbumId")).toULongLong()));
        flags(*o);
    } else if (kind == QLatin1String("artist") && o) {
        m.insert(QStringLiteral("title"), performerName(*o));
        m.insert(QStringLiteral("artistOid"), QString::number(o->oid));
        m.insert(QStringLiteral("artistName"), performerName(*o));
        m.insert(QStringLiteral("round"), true);
        m.insert(QStringLiteral("inLibrary"), true);   // Roon: Add to library is greyed out on artists
        flags(*o);
    } else if (kind == QLatin1String("work") && o) {
        m.insert(QStringLiteral("title"), o->str(QStringLiteral("Title")));
        m.insert(QStringLiteral("subtitle"), m_roon->work().value(QStringLiteral("year")).toString());
        m.insert(QStringLiteral("inLibrary"), true);
        flags(*o);
    } else if (kind == QLatin1String("playlist") && o) {
        const int type = o->field(QStringLiteral("Type")).toInt();
        const int tracks = o->field(QStringLiteral("TrackCount")).isValid() ? o->field(QStringLiteral("TrackCount")).toInt() : o->field(QStringLiteral("ItemCount")).toInt();
        m.insert(QStringLiteral("title"), o->str(QStringLiteral("Name")).trimmed());
        m.insert(QStringLiteral("subtitle"), tracks == 1 ? QStringLiteral("1 track") : QStringLiteral("%1 tracks").arg(tracks));
        m.insert(QStringLiteral("editable"), !o->field(QStringLiteral("IsReadOnly")).toBool() && type != 15);
        m.insert(QStringLiteral("deletable"), o->field(QStringLiteral("IsDeletable")).toBool());
        m.insert(QStringLiteral("smart"), type == 15);
        m.insert(QStringLiteral("service"), type == 10 ? QStringLiteral("TIDAL") : type == 12 ? QStringLiteral("Qobuz") : type == 14 ? QStringLiteral("KKBOX") : QString());
        m.insert(QStringLiteral("inLibrary"), true);   // Roon: Add to library greyed out on own playlists
    } else if (kind == QLatin1String("queueAll")) {
        const RoonObject *q = g.object(m_queueOid);
        const int at = q ? q->field(QStringLiteral("CurrentItemIndex")).toInt() : 0;
        m.insert(QStringLiteral("title"), QStringLiteral("Queue"));
        m.insert(QStringLiteral("previous"), qMax(0, at));
        m.insert(QStringLiteral("upcoming"), qMax(0, int(m_queueItems.size()) - at - 1));
    }
    // Rows in an editable playlist get "Remove from playlist" (the PlaylistItem comes with the hint).
    if (const RoonObject *pl = g.object(m_playlistOid); pl && hint.contains(QStringLiteral("playlistItem")))
        m.insert(QStringLiteral("inEditablePlaylist"), !pl->field(QStringLiteral("IsReadOnly")).toBool() && pl->field(QStringLiteral("Type")).toInt() != 15);
    m_roon->setTrackMenu(m);
}

void LiveSource::itemAction(const QString &kind, quint64 oid, const QString &action, const QVariantMap &args)
{
    const ObjectGraph &g = m_session->graph();
    const QByteArray profile = m_session->profileId();
    const quint64 library = m_session->serviceOid(QStringLiteral("Library"));
    const quint64 playlists = m_session->serviceOid(QStringLiteral("Playlists"));
    // A queue item acts on its track for everything that isn't about the queue itself.
    QString k = kind;
    quint64 target = menuTarget(kind, oid);
    if (kind == QLatin1String("queue")) {
        if (action == QLatin1String("playNow")) {
            const Call c = calls::queuePlay(oid);
            m_session->callNoReply(m_queueOid, c.service, c.method, c.types, c.args);
            return;
        }
        if (action == QLatin1String("playFromHere")) {
            handleCommand(QStringLiteral("queueFrom"), {{QStringLiteral("id"), QString::number(oid)}});
            return;
        }
        if (action == QLatin1String("remove")) {
            handleCommand(QStringLiteral("removeQueueItem"), {{QStringLiteral("id"), QString::number(oid)}});
            return;
        }
        const RoonObject *t = queueTrack(g, oid);
        if (!t) {
            m_roon->notify(QStringLiteral("That queue item isn't loaded any more."));
            return;
        }
        k = QStringLiteral("track");
        target = t->oid;
    }
    // An album menu opened on a grid/shelf album acts on that album, never the open page: get its
    // full Album first (tracks, link) and run the action on it.
    if (k == QLatin1String("album") && oid && target != m_albumOid) {
        const RoonObject *ao = g.object(target);
        if (!ao || !ao->typeName.endsWith(QLatin1String(".Album"))) {
            const RoonObject *open = m_albumOid ? g.object(m_albumOid) : nullptr;
            if (!(ao && open && ao->field(QStringLiteral("AlbumId")) == open->field(QStringLiteral("AlbumId")))) {
                QPointer<LiveSource> self(this);
                resolveAlbum(target, [self, action, args](quint64 album) {
                    if (self && album)
                        self->itemAction(QStringLiteral("album"), album, action, args);
                });
                return;
            }
            target = m_albumOid;
        }
    }
    const RoonObject *o = g.object(target);
    if (!o && k != QLatin1String("queueAll")) {
        m_roon->notify(QStringLiteral("That isn't loaded any more; open it again."));
        return;
    }
    const QString title = !o ? QStringLiteral("the queue")
                        : k == QLatin1String("album") ? albumTitle(*o)
                        : k == QLatin1String("artist") ? performerName(*o)
                        : k == QLatin1String("playlist") ? o->str(QStringLiteral("Name")).trimmed() : o->str(QStringLiteral("Title"));
    const QString base = k == QLatin1String("album") ? QStringLiteral("AlbumBase")
                       : k == QLatin1String("artist") ? QStringLiteral("PerformerBase")
                       : k == QLatin1String("work") ? QStringLiteral("WorkBase") : QStringLiteral("TrackBase");

    if (k == QLatin1String("track") && (action == QLatin1String("menu") || action == QLatin1String("now") || action == QLatin1String("next")
                                        || action == QLatin1String("queue") || action == QLatin1String("radio") || action == QLatin1String("lyrics")
                                        || action == QLatin1String("credits") || action == QLatin1String("favorite") || action == QLatin1String("unfavorite")
                                        || action == QLatin1String("listenLater"))) {
        trackAction(target, action);
        return;
    }
    if (k == QLatin1String("album") && (action == QLatin1String("favorite") || action == QLatin1String("unfavorite") || action == QLatin1String("listenLater"))) {
        if (target == m_albumOid) {   // the open album page: keeps its own heart state in sync
            handleCommand(QStringLiteral("albumAction"), {{QStringLiteral("action"), action}});
            return;
        }
        if (action == QLatin1String("listenLater")) {
            sendCall(library, calls::setListenLater(profile, base, target, 1), QStringLiteral("Added %1 to Listen Later.").arg(title),
                     QStringLiteral("Roon didn't add it to Listen Later (%1)."));
            return;
        }
        const bool on = action == QLatin1String("favorite");
        sendCall(library, calls::favoriteOrBan(profile, base, {linkFor(*o, k)}, on ? FavBan::Favorite : FavBan::None),
                 on ? QStringLiteral("Added %1 to favourites.").arg(title) : QStringLiteral("Removed %1 from favourites.").arg(title),
                 QStringLiteral("Roon didn't change the heart (%1)."));
        return;
    }
    if (action == QLatin1String("addLibrary") && (k == QLatin1String("track") || k == QLatin1String("album"))) {
        sendCall(library, calls::addToLibrary(profileObjectOid(), base, target), QStringLiteral("Adding %1 to your library.").arg(title), {});
        return;
    }
    if (action == QLatin1String("listenLater") && k == QLatin1String("artist")) {
        sendCall(library, calls::setListenLater(profile, base, target, 1), QStringLiteral("Added %1 to Listen Later.").arg(title),
                 QStringLiteral("Roon didn't add it to Listen Later (%1)."));
        return;
    }
    if ((action == QLatin1String("favorite") || action == QLatin1String("unfavorite")) && (k == QLatin1String("artist") || k == QLatin1String("work"))) {
        const bool on = action == QLatin1String("favorite");
        const Call c = calls::favoriteOrBan(profile, base, {linkFor(*o, k)}, on ? FavBan::Favorite : FavBan::None);
        QPointer<LiveSource> self(this);
        m_session->call(library, c.service, c.method, c.types, c.args, [self, k, on, title](const CallResult &r) {
            if (!self)
                return;
            if (!r.success) {
                self->m_roon->notify(QStringLiteral("Roon didn't change the heart (%1).").arg(r.status));
                return;
            }
            if (k == QLatin1String("artist")) {
                QVariantMap a = self->m_roon->artist();
                a.insert(QStringLiteral("favorite"), on);
                self->m_roon->setArtist(a);
            } else if (k == QLatin1String("work")) {
                QVariantMap w = self->m_roon->work();
                w.insert(QStringLiteral("favorite"), on);
                self->m_roon->setWork(w);
            }
            self->m_roon->notify(on ? QStringLiteral("Added %1 to favourites.").arg(title)
                                    : QStringLiteral("Removed %1 from favourites.").arg(title));
        }, 15000);
        return;
    }
    if ((action == QLatin1String("ban") || action == QLatin1String("unban")) && (k == QLatin1String("track") || k == QLatin1String("album") || k == QLatin1String("artist") || k == QLatin1String("work"))) {
        const bool on = action == QLatin1String("ban");
        sendCall(library, calls::favoriteOrBan(profile, base, {linkFor(*o, k)}, on ? FavBan::Ban : FavBan::None),
                 on ? QStringLiteral("Banned %1.").arg(title) : QStringLiteral("Unbanned %1.").arg(title), QStringLiteral("Roon didn't change the ban (%1)."));
        return;
    }
    if (action == QLatin1String("playlist")) {
        // Add to an existing playlist (Roon's playlist picker).
        const quint64 pl = args.value(QStringLiteral("playlist")).toString().toULongLong();
        const RoonObject *plo = g.object(pl);
        const QString plName = plo ? plo->str(QStringLiteral("Name")).trimmed() : QStringLiteral("the playlist");
        const QString ok = QStringLiteral("Added %1 to %2.").arg(title, plName);
        const QString failed = QStringLiteral("Roon didn't add it to the playlist (%1).");
        if (k == QLatin1String("album"))
            sendCall(playlists, calls::playlistAddAlbums(pl, {target}), ok, failed);
        else if (k == QLatin1String("artist"))
            sendCall(playlists, calls::playlistAddPerformers(pl, {target}), ok, failed);
        else if (k == QLatin1String("playlist"))
            sendCall(playlists, calls::playlistAddPlaylists(profileObjectOid(), pl, {target}), ok, failed);
        else {
            const QList<quint64> ids = trackIdsOf(k, target, args);
            if (ids.isEmpty()) {
                m_roon->notify(QStringLiteral("Nothing to add."));
                return;
            }
            sendCall(playlists, calls::playlistAddMedia(pl, ids), ids.size() == 1 ? ok : QStringLiteral("Added %1 tracks to %2.").arg(ids.size()).arg(plName), failed);
        }
        return;
    }
    if (action == QLatin1String("newPlaylist")) {
        const QString name = args.value(QStringLiteral("name")).toString().trimmed();
        const QList<quint64> ids = trackIdsOf(k, target, args);
        if (name.isEmpty() || ids.isEmpty())
            return;
        sendCall(playlists, calls::playlistCreate(profileObjectOid(), name, ids), QStringLiteral("Made the playlist %1.").arg(name),
                 QStringLiteral("Roon didn't make the playlist (%1)."));
        return;
    }
    if (action == QLatin1String("removeFromPlaylist")) {
        const quint64 item = args.value(QStringLiteral("item")).toString().toULongLong();
        if (!m_playlistOid || !item)
            return;
        const quint64 pl = m_playlistOid;
        QPointer<LiveSource> self(this);
        sendCall(playlists, calls::playlistRemoveItems(pl, {item}), QStringLiteral("Removed %1 from the playlist.").arg(title), {}, [self, pl] {
            if (self)
                QTimer::singleShot(400, self.data(), [self, pl] {
                    if (self)
                        self->handleCommand(QStringLiteral("openPlaylist"), {{QStringLiteral("oid"), QString::number(pl)}});   // read back
                });
        });
        return;
    }
    if (k == QLatin1String("playlist")) {
        const QString name = args.value(QStringLiteral("name")).toString().trimmed();
        if (action == QLatin1String("rename") && !name.isEmpty()) {
            QPointer<LiveSource> self(this);
            sendCall(playlists, calls::playlistRename(target, name), QStringLiteral("Renamed to %1.").arg(name), QStringLiteral("Roon didn't rename it (%1)."),
                     [self, target, name] {
                if (self && self->m_playlistOid == target) {
                    QVariantMap info = self->m_roon->playlistInfo();
                    info.insert(QStringLiteral("title"), name);
                    self->m_roon->setPlaylistInfo(info);
                }
            });
        } else if (action == QLatin1String("copy") && !name.isEmpty()) {
            sendCall(playlists, calls::playlistCopy(profileObjectOid(), name, target), QStringLiteral("Copied to %1.").arg(name), QStringLiteral("Roon didn't copy it (%1)."));
        } else if (action == QLatin1String("delete")) {
            sendCall(playlists, calls::playlistDelete(target), QStringLiteral("Deleted %1.").arg(title), QStringLiteral("Roon didn't delete it (%1)."));
        }
        return;
    }
    if (action == QLatin1String("fileInfo") && k == QLatin1String("track")) {
        showFileInfo(target);
        return;
    }
}

// "View file info…" / "View TIDAL info…": Library::GetExtendedTrackInfo (a read) into the side sheet.
void LiveSource::showFileInfo(quint64 track)
{
    const Call c = calls::extendedTrackInfo({track});
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), c.service, c.method, c.types, c.args, [self, track](const CallResult &r) {
        if (!self)
            return;
        if (!r.success) {
            self->m_roon->notify(QStringLiteral("Roon has no file info for that track (%1).").arg(r.status));
            return;
        }
        // IList<ExtendedTrackInfo> comes inline: int(bodyLen) + flexInt(n) + refs (as Queue::GetItems).
        BinaryReader rd(r.payload);
        rd.integer();
        const quint32 n = rd.flexInt();
        const quint64 info = n && rd.ok() ? rd.flexLong() : 0;
        if (!info) {
            self->m_roon->notify(QStringLiteral("Roon has no file info for that track."));
            return;
        }
        auto fill = [self, info, track] {
            const ObjectGraph &g = self->m_session->graph();
            const RoonObject *x = g.object(info);
            const RoonObject *t = g.object(track);
            if (!x || !t)
                return false;
            QVariantList rows;
            auto row = [&rows](const QString &label, const QString &value) {
                if (!value.isEmpty())
                    rows.append(QVariantMap{{QStringLiteral("label"), label}, {QStringLiteral("value"), value}});
            };
            const QVariantMap path = x->field(QStringLiteral("PathInfo")).toMap();
            row(QStringLiteral("File path"), path.value(QStringLiteral("UserVisiblePath")).toString());
            row(QStringLiteral("Format"), t->str(QStringLiteral("Format")));
            if (const int sr = x->field(QStringLiteral("SampleRate")).toInt())
                row(QStringLiteral("Sample rate"), QStringLiteral("%1 kHz").arg(QLocale::c().toString(sr / 1000.0, 'g', 4)));
            if (const int bits = x->field(QStringLiteral("BitsPerSample")).toInt())
                row(QStringLiteral("Bits per sample"), QString::number(bits));
            if (const int ch = x->field(QStringLiteral("Channels")).toInt())
                row(QStringLiteral("Channels"), QString::number(ch));
            if (const int kbps = x->field(QStringLiteral("Bitrate")).toInt())
                row(QStringLiteral("Bitrate"), QStringLiteral("%1 kbps").arg(kbps));
            if (const qint64 size = t->field(QStringLiteral("FileSize")).toLongLong())
                row(QStringLiteral("Size"), QLocale().formattedDataSize(size, 1, QLocale::DataSizeTraditionalFormat));
            const QVariantMap vn = x->field(QStringLiteral("VolumeNormalizationData")).toMap();
            if (vn.contains(QStringLiteral("TrackGainDb")))
                row(QStringLiteral("Track gain"), QStringLiteral("%1 dB").arg(vn.value(QStringLiteral("TrackGainDb")).toDouble(), 0, 'f', 1));
            if (vn.contains(QStringLiteral("AlbumGainDb")))
                row(QStringLiteral("Album gain"), QStringLiteral("%1 dB").arg(vn.value(QStringLiteral("AlbumGainDb")).toDouble(), 0, 'f', 1));
            if (x->field(QStringLiteral("LoudnessRange")).isValid())
                row(QStringLiteral("Dynamic range (R128)"), QString::number(x->field(QStringLiteral("LoudnessRange")).toDouble(), 'f', 1));
            if (const qint64 imported = x->field(QStringLiteral("ImportDate")).toLongLong())
                row(QStringLiteral("Imported"), QLocale().toString(fromTicks(imported).date(), QStringLiteral("d MMMM yyyy")));
            const QString service = serviceOf(t->field(QStringLiteral("Source")).toInt());
            self->m_roon->setTrackSheet({{QStringLiteral("kind"), QStringLiteral("info")},
                                         {QStringLiteral("heading"), service.isEmpty() ? QStringLiteral("File info") : service + QStringLiteral(" info")},
                                         {QStringLiteral("title"), t->str(QStringLiteral("Title"))},
                                         {QStringLiteral("rows"), rows},
                                         {QStringLiteral("url"), x->str(QStringLiteral("ViewOnServiceUrl"))},
                                         {QStringLiteral("service"), service}});
            return true;
        };
        if (!fill()) {
            auto *conn = new QMetaObject::Connection;
            *conn = connect(&self->m_session->graph(), &ObjectGraph::flushed, self.data(), [fill, conn] {
                if (fill()) {
                    QObject::disconnect(*conn);
                    delete conn;
                }
            });
        }
    }, 15000);
}

// Drag-to-reorder: Roon's QueueMovePlanner (DropBeforeIndex + ToDrop), then Queue::MoveItems.
void LiveSource::moveQueueItem(quint64 item, quint64 onItem)
{
    const int from = m_queueItems.indexOf(item), to = m_queueItems.indexOf(onItem);
    const RoonObject *q = m_session->graph().object(m_queueOid);
    if (!q || from < 0 || to < 0 || from == to)
        return;
    const int current = q->field(QStringLiteral("CurrentItemIndex")).toInt();
    const int dropBefore = to > from ? to + 1 : to;
    const auto plan = planQueueDrop(int(m_queueItems.size()), current, from, dropBefore);
    if (!plan)
        return;
    const quint64 anchor = plan->anchorIndex >= 0 ? m_queueItems.at(plan->anchorIndex) : 0;
    // Show the move at once; the Queue change that follows (or a failure) reloads the real order.
    QList<quint64> order = m_queueItems;
    order.move(from, to);
    m_queueItems = order;
    fillQueue();
    // On success the Core pushes the Queue change, which reloads it; on failure put its order back.
    const Call c = calls::queueMove({item}, plan->where, anchor);
    QPointer<LiveSource> self(this);
    m_session->call(m_queueOid, c.service, c.method, c.types, c.args, [self](const CallResult &r) {
        if (!self || r.success)
            return;
        self->m_roon->notify(QStringLiteral("Roon didn't move it (%1).").arg(r.status));
        self->loadQueue();
    }, 15000);
}

// Row builders for LiveEdit.cpp / LiveCoreSettings.cpp / LiveDiscover.cpp (see LiveRows.h).
QVariantMap liveAlbumRow(const ObjectGraph &g, const RoonObject &a) { return albumRow(g, a); }
QVariantMap liveArtistRow(const ObjectGraph &g, const RoonObject &p) { return artistRow(g, p); }
QVariantMap liveTrackRow(const ObjectGraph &g, const RoonObject &t) { return trackRow(g, t); }
QVariantMap liveWorkRow(const ObjectGraph &g, const RoonObject &w) { return workRow(g, w); }
QVariantMap liveStationRow(const ObjectGraph &g, const RoonObject &c) { return stationRow(g, c); }
QString liveImageKey(const ObjectGraph &g, const RoonObject &o, const QString &field) { return imageKeyOf(g, o, field); }
bool liveHasName(const RoonObject &o) { return hasName(o); }

} // namespace loom
