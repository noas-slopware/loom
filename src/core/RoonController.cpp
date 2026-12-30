#include "RoonController.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QDir>
#include <QJsonObject>
#include <QSettings>
#include <QCollator>
#include <QDate>
#include <QLocale>

#include <algorithm>

namespace loom {

// --- RoonController -----------------------------------------------------------------

namespace {
RoonController *s_instance = nullptr;
const QStringList kAlbumRoles = {QStringLiteral("key"), QStringLiteral("title"), QStringLiteral("artist"),
                                 QStringLiteral("format"), QStringLiteral("image"), QStringLiteral("subtitle"),
                                 QStringLiteral("badge")};
const QStringList kPlaylistRoles = {QStringLiteral("key"), QStringLiteral("oid"), QStringLiteral("title"), QStringLiteral("subtitle"),
                                    QStringLiteral("smart"), QStringLiteral("image"), QStringLiteral("tracks"), QStringLiteral("length"),
                                    QStringLiteral("deletable"), QStringLiteral("editable"), QStringLiteral("folderId"), QStringLiteral("owner"),
                                    QStringLiteral("images"), QStringLiteral("collage"), QStringLiteral("shared"), QStringLiteral("service")};
} // namespace

RoonController::RoonController(QObject *parent)
    : QObject(parent)
    , m_queue({QStringLiteral("id"), QStringLiteral("title"), QStringLiteral("artist"), QStringLiteral("album"),
               QStringLiteral("image"), QStringLiteral("length"), QStringLiteral("played"), QStringLiteral("current"),
               QStringLiteral("fromRadio"), QStringLiteral("trackOid"), QStringLiteral("addedBy"),
               QStringLiteral("kind"), QStringLiteral("thumbsUp"), QStringLiteral("viewParts"), QStringLiteral("partCount"),
               // loomd2 (docs "Roon Radio and the queue")
               QStringLiteral("secondsPlayed"), QStringLiteral("playedPercent"), QStringLiteral("lastPlayed"), QStringLiteral("playedBy"),
               QStringLiteral("available"), QStringLiteral("corrupt"), QStringLiteral("favorite"), QStringLiteral("hasLyrics"),
               QStringLiteral("artists"), QStringLiteral("currentPart"), QStringLiteral("banned")})
    , m_albums(kAlbumRoles)
    , m_artists({QStringLiteral("key"), QStringLiteral("name"), QStringLiteral("image"), QStringLiteral("subtitle")})
    , m_recent(kAlbumRoles)
    , m_dailyPicks({QStringLiteral("key"), QStringLiteral("reason"), QStringLiteral("title"), QStringLiteral("images")})
    , m_playlists(kPlaylistRoles)
    , m_railPlaylists(kPlaylistRoles)
{
    setArcMode(false);   // the features to assume until a daemon says what it has
    s_instance = this;
    m_currentZoneId = QSettings().value(QStringLiteral("ui/zone")).toString();
    loadSorts();
    m_posTick.setInterval(1000);
    connect(&m_posTick, &QTimer::timeout, this, &RoonController::positionChanged);
}

// Preferences (QSettings: ~/.config/DuxRoon/DuxRoon.conf).
bool RoonController::lyricsFromDms() const { return boolSetting("lyricsFromDms", QStringLiteral("lyrics/fromDms"), true); }
void RoonController::setLyricsFromDms(bool on) { storeSetting("lyricsFromDms", QStringLiteral("lyrics/fromDms"), on); }
bool RoonController::lyricsRoonFallback() const { return boolSetting("lyricsRoonFallback", QStringLiteral("lyrics/roonFallback"), true); }
void RoonController::setLyricsRoonFallback(bool on) { storeSetting("lyricsRoonFallback", QStringLiteral("lyrics/roonFallback"), on); }
bool RoonController::playlistsInRail() const { return boolSetting("playlistsInRail", QStringLiteral("ui/playlistsInRail"), true); }
void RoonController::setPlaylistsInRail(bool on) { storeSetting("playlistsInRail", QStringLiteral("ui/playlistsInRail"), on); }

// --- playlists ------------------------------------------------------------------------
// Roon's row line: "181 tracks, 12 hours". Hours round up: her "Songs for driving" is
// 40363 s (11 h 13 min) and Roon shows "12 hours" on the row and the playlist header.
QString playlistSubtitle(int tracks, qint64 seconds)
{
    QString s = tracks == 1 ? QStringLiteral("1 track") : QStringLiteral("%1 tracks").arg(tracks);
    if (seconds <= 0)
        return s;
    if (seconds >= 3600) {
        const qint64 h = (seconds + 3599) / 3600;
        return s + (h == 1 ? QStringLiteral(", 1 hour") : QStringLiteral(", %1 hours").arg(h));
    }
    const qint64 m = (seconds + 59) / 60;
    return s + (m == 1 ? QStringLiteral(", 1 minute") : QStringLiteral(", %1 minutes").arg(m));
}
// Sort keys as Roon's playlist sort menus name them: Name, Track count, Length, Date
// modified (default, newest first). Name goes up first, the others down.
namespace {
bool defaultAscending(const QString &key) { return key == QLatin1String("name"); }
QString sortPrefKey(const QString &where) { return where == QLatin1String("rail") ? QStringLiteral("ui/railPlaylistsSort") : QStringLiteral("ui/playlistsSort"); }
} // namespace
QVariantMap RoonController::playlistSort(const QString &where) const
{
    const QVariant r = remoteSetting(where == QLatin1String("rail") ? "railPlaylistsSort" : "playlistsSort");
    if (r.isValid()) {
        const QVariantMap m = r.toMap();
        const QString k = m.value(QStringLiteral("key"), QStringLiteral("modified")).toString();
        return {{QStringLiteral("key"), k}, {QStringLiteral("ascending"), m.value(QStringLiteral("ascending"), defaultAscending(k)).toBool()}};
    }
    QSettings st;
    const QString key = st.value(sortPrefKey(where), QStringLiteral("modified")).toString();
    return {{QStringLiteral("key"), key},
            {QStringLiteral("ascending"), st.value(sortPrefKey(where) + QStringLiteral("Asc"), defaultAscending(key)).toBool()}};
}
void RoonController::sortPlaylists(const QString &where, const QString &key)
{
    static const QStringList keys = {QStringLiteral("name"), QStringLiteral("tracks"), QStringLiteral("length"), QStringLiteral("modified")};
    if (!keys.contains(key))
        return;
    const QVariantMap cur = playlistSort(where);
    const bool asc = cur.value(QStringLiteral("key")).toString() == key ? !cur.value(QStringLiteral("ascending")).toBool() : defaultAscending(key);
    setPlaylistSortOrder(where, key, asc);
}
void RoonController::setPlaylistSortOrder(const QString &where, const QString &key, bool ascending)
{
    static const QStringList keys = {QStringLiteral("name"), QStringLiteral("tracks"), QStringLiteral("length"), QStringLiteral("modified")};
    if (!keys.contains(key) || (where != QLatin1String("page") && where != QLatin1String("rail")))
        return;
    const QVariantMap v{{QStringLiteral("key"), key}, {QStringLiteral("ascending"), ascending}};
    if (forwardSetting(where == QLatin1String("rail") ? QStringLiteral("railPlaylistsSort") : QStringLiteral("playlistsSort"), v))
        return;
    QSettings st;
    st.setValue(sortPrefKey(where), key);
    st.setValue(sortPrefKey(where) + QStringLiteral("Asc"), ascending);
    republishPlaylists();
}
void RoonController::setPlaylistsFilter(const QString &text)
{
    if (text == m_playlistsFilter)
        return;
    m_playlistsFilter = text;
    republishPlaylists();
}
void RoonController::setPlaylistRows(const QVariantList &rows)
{
    m_playlistRows = rows;
    republishPlaylists();
}
QVariantMap RoonController::playlistRow(const QString &oid) const
{
    for (const QVariant &r : m_playlistRows)
        if (r.toMap().value(QStringLiteral("oid")).toString() == oid)
            return r.toMap();
    return {};
}
void RoonController::setPlaylistFolderId(const QString &id)
{
    if (id == m_playlistFolderId)
        return;
    m_playlistFolderId = id;
    republishPlaylists();
}
void RoonController::republishPlaylists()
{
    const auto sorted = [this](const QString &where) {
        const QVariantMap s = playlistSort(where);
        const QString key = s.value(QStringLiteral("key")).toString();
        const bool asc = s.value(QStringLiteral("ascending")).toBool();
        QVariantList rows = m_playlistRows;
        std::stable_sort(rows.begin(), rows.end(), [&](const QVariant &va, const QVariant &vb) {
            const QVariantMap a = va.toMap(), b = vb.toMap();
            int c = 0;
            if (key == QLatin1String("name"))
                c = QString::localeAwareCompare(a.value(QStringLiteral("sortKey")).toString(), b.value(QStringLiteral("sortKey")).toString());
            else {
                const QString f = key == QLatin1String("tracks") ? QStringLiteral("tracks") : key == QLatin1String("length") ? QStringLiteral("length") : QStringLiteral("modified");
                const qint64 x = a.value(f).toLongLong(), y = b.value(f).toLongLong();
                c = x < y ? -1 : x > y ? 1 : 0;
            }
            return asc ? c < 0 : c > 0;
        });
        return rows;
    };
    QVariantList page;
    for (const QVariant &r : sorted(QStringLiteral("page"))) {
        const QVariantMap m = r.toMap();
        if (!m_playlistsFilter.isEmpty()) {
            if (m.value(QStringLiteral("title")).toString().contains(m_playlistsFilter, Qt::CaseInsensitive))
                page.append(r);
        } else {
            const QString fid = m.value(QStringLiteral("folderId")).toString();
            if (m_playlistFolderId.isEmpty() ? fid.isEmpty() : (fid == m_playlistFolderId))
                page.append(r);
        }
    }
    m_playlists.setRows(page);
    m_railPlaylists.setRows(sorted(QStringLiteral("rail")));
    emit playlistsChanged();
}
void RoonController::createPlaylist(const QString &name)
{
    const QString n = name.trimmed();
    if (n.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("createPlaylist"), {{QStringLiteral("name"), n}});
        return;
    }
    for (const QVariant &r : std::as_const(m_playlistRows))
        if (r.toMap().value(QStringLiteral("title")).toString().compare(n, Qt::CaseInsensitive) == 0) {
            notify(QStringLiteral("Playlist already exists"));
            return;
        }
    const QString oid = QString::number(++m_mockPlaylistOid);
    QVariantList rows = m_playlistRows;
    rows.append(QVariantMap{{QStringLiteral("key"), oid}, {QStringLiteral("oid"), oid}, {QStringLiteral("title"), n},
                            {QStringLiteral("sortKey"), n.toLower()}, {QStringLiteral("subtitle"), QStringLiteral("0 tracks")},
                            {QStringLiteral("smart"), false}, {QStringLiteral("image"), QString()}, {QStringLiteral("tracks"), 0}, {QStringLiteral("length"), 0},
                            {QStringLiteral("modified"), QDateTime::currentMSecsSinceEpoch()},
                            {QStringLiteral("deletable"), true}, {QStringLiteral("editable"), true}});
    setPlaylistRows(rows);
    notify(QStringLiteral("Created playlist \"%1\"").arg(n));
}
void RoonController::renamePlaylist(const QString &oid, const QString &name)
{
    const QString n = name.trimmed();
    if (n.isEmpty() || oid.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("renamePlaylist"), {{QStringLiteral("oid"), oid}, {QStringLiteral("name"), n}});
        return;
    }
    QVariantList rows = m_playlistRows;
    for (QVariant &r : rows) {
        QVariantMap m = r.toMap();
        if (m.value(QStringLiteral("oid")).toString() != oid)
            continue;
        m.insert(QStringLiteral("title"), n);
        m.insert(QStringLiteral("sortKey"), n.toLower());
        m.insert(QStringLiteral("modified"), QDateTime::currentMSecsSinceEpoch());
        r = m;
    }
    setPlaylistRows(rows);
    if (m_playlistInfo.value(QStringLiteral("oid")).toString() == oid) {
        m_playlistInfo.insert(QStringLiteral("title"), n);
        emit playlistInfoChanged();
    }
}
void RoonController::deletePlaylist(const QString &oid)
{
    if (oid.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("deletePlaylist"), {{QStringLiteral("oid"), oid}});
        return;
    }
    const QString title = playlistRow(oid).value(QStringLiteral("title")).toString();
    QVariantList rows;
    for (const QVariant &r : std::as_const(m_playlistRows))
        if (r.toMap().value(QStringLiteral("oid")).toString() != oid)
            rows.append(r);
    setPlaylistRows(rows);
    notify(QStringLiteral("Deleted playlist \"%1\"").arg(title));
    emit playlistDeleted(oid);
}

void RoonController::createPlaylistFolder(const QString &name, const QString &parentId)
{
    const QString n = name.trimmed();
    if (n.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("createPlaylistFolder"), {{QStringLiteral("name"), n}, {QStringLiteral("parentId"), parentId}});
        return;
    }
    const QString id = QStringLiteral("mock-folder-") + QString::number(++m_mockPlaylistOid);
    QVariantList f = m_playlistFolders;
    f.append(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("name"), n}, {QStringLiteral("folderType"), 0},
                         {QStringLiteral("count"), 0}, {QStringLiteral("parentId"), parentId},
                         {QStringLiteral("custom"), true}, {QStringLiteral("tidal"), false}});
    setPlaylistFolders(f);
    notify(QStringLiteral("Created folder \"%1\".").arg(n));
}

void RoonController::renamePlaylistFolder(const QString &folderId, const QString &name)
{
    const QString n = name.trimmed();
    if (folderId.isEmpty() || n.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("renamePlaylistFolder"), {{QStringLiteral("folderId"), folderId}, {QStringLiteral("name"), n}});
        return;
    }
    QVariantList f = m_playlistFolders;
    for (QVariant &v : f) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == folderId) {
            m.insert(QStringLiteral("name"), n);
            v = m;
        }
    }
    setPlaylistFolders(f);
    notify(QStringLiteral("Renamed folder to \"%1\".").arg(n));
}

void RoonController::deletePlaylistFolder(const QString &folderId)
{
    if (folderId.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("deletePlaylistFolder"), {{QStringLiteral("folderId"), folderId}});
        return;
    }
    QVariantList f;
    for (const QVariant &v : std::as_const(m_playlistFolders))
        if (v.toMap().value(QStringLiteral("id")).toString() != folderId)
            f.append(v);
    if (m_playlistFolderId == folderId)
        m_playlistFolderId.clear();
    setPlaylistFolders(f);
    notify(QStringLiteral("Deleted folder."));
}

void RoonController::movePlaylist(const QString &oid, const QString &destFolderId)
{
    if (oid.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("movePlaylist"), {{QStringLiteral("oid"), oid}, {QStringLiteral("folderId"), destFolderId}});
        return;
    }
    QVariantList rows = m_playlistRows;
    for (QVariant &r : rows) {
        QVariantMap m = r.toMap();
        if (m.value(QStringLiteral("oid")).toString() == oid) {
            m.insert(QStringLiteral("folderId"), destFolderId);
            r = m;
        }
    }
    setPlaylistRows(rows);
    notify(QStringLiteral("Moved playlist."));
}

void RoonController::setPlaylistOwner(const QString &oid, const QString &profileOid)
{
    if (oid.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("setPlaylistOwner"), {{QStringLiteral("oid"), oid}, {QStringLiteral("profileOid"), profileOid}});
        return;
    }
    QVariantList rows = m_playlistRows;
    for (QVariant &r : rows) {
        QVariantMap m = r.toMap();
        if (m.value(QStringLiteral("oid")).toString() == oid) {
            m.insert(QStringLiteral("owner"), profileOid);
            r = m;
        }
    }
    setPlaylistRows(rows);
    notify(profileOid.isEmpty() ? QStringLiteral("Playlist is now shared.") : QStringLiteral("Updated playlist owner."));
}

void RoonController::createTrackSmartPlaylist(const QString &name, const QString &filterText, bool favoritesOnly)
{
    const QString n = name.trimmed();
    if (n.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("createTrackSmartPlaylist"),
                              {{QStringLiteral("name"), n}, {QStringLiteral("filter"), filterText.trimmed()}, {QStringLiteral("favorites"), favoritesOnly}});
        return;
    }
    const QString oid = QString::number(++m_mockPlaylistOid);
    QVariantList rows = m_playlistRows;
    rows.append(QVariantMap{{QStringLiteral("key"), oid}, {QStringLiteral("oid"), oid}, {QStringLiteral("title"), n},
                            {QStringLiteral("sortKey"), n.toLower()}, {QStringLiteral("subtitle"), QStringLiteral("Smart playlist (tracks)")},
                            {QStringLiteral("smart"), true}, {QStringLiteral("image"), QString()}, {QStringLiteral("tracks"), 0}, {QStringLiteral("length"), 0},
                            {QStringLiteral("modified"), QDateTime::currentMSecsSinceEpoch()},
                            {QStringLiteral("deletable"), true}, {QStringLiteral("editable"), false},
                            {QStringLiteral("folderId"), QString()}, {QStringLiteral("owner"), QString()}});
    setPlaylistRows(rows);
    notify(QStringLiteral("Created smart playlist \"%1\".").arg(n));
}

void RoonController::loadPlaylistImprover(const QString &oid)
{
    if (oid.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("loadPlaylistImprover"), {{QStringLiteral("oid"), oid}});
        return;
    }
    setPlaylistImprover({
        {QStringLiteral("oid"), oid}, {QStringLiteral("loading"), false}, {QStringLiteral("total"), 5},
        {QStringLiteral("unavailable"), 1}, {QStringLiteral("quality"), 2},
        {QStringLiteral("duplicates"), 1}, {QStringLiteral("library"), 1},
    });
}

void RoonController::releasePlaylistImprover(const QString &oid)
{
    if (oid.isEmpty() || m_mock)
        return;
    emit commandRequested(QStringLiteral("releasePlaylistImprover"), {{QStringLiteral("oid"), oid}});
}

void RoonController::renameTag(const QString &oid, const QString &name)
{
    const QString n = name.trimmed();
    if (oid.isEmpty() || n.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("renameTag"), {{QStringLiteral("oid"), oid}, {QStringLiteral("name"), n}});
        return;
    }
    QVariantMap info = m_tagInfo;
    info.insert(QStringLiteral("name"), n);
    setTagInfo(info);
    notify(QStringLiteral("Renamed tag to \"%1\".").arg(n));
}

void RoonController::setTagOwner(const QString &oid, const QString &profileOid)
{
    if (oid.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("setTagOwner"), {{QStringLiteral("oid"), oid}, {QStringLiteral("profileOid"), profileOid}});
        return;
    }
    QVariantMap info = m_tagInfo;
    info.insert(QStringLiteral("shared"), profileOid.isEmpty());
    setTagInfo(info);
    notify(profileOid.isEmpty() ? QStringLiteral("Tag is now shared.") : QStringLiteral("Updated tag owner."));
}

void RoonController::deleteTag(const QString &oid)
{
    if (oid.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("deleteTag"), {{QStringLiteral("oid"), oid}});
        return;
    }
    notify(QStringLiteral("Deleted tag."));
}

void RoonController::goToFolder(const QString &kind, const QString &oid)
{
    if (oid.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("goToFolder"), {{QStringLiteral("kind"), kind}, {QStringLiteral("oid"), oid}});
        return;
    }
    emitFolderResolved(QStringLiteral("mock-loc"), QStringLiteral("Music"));
}

void RoonController::requestRemoveFromLibrary(const QString &kind, const QString &oid)
{
    if (oid.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("previewDelete"), {{QStringLiteral("kind"), kind}, {QStringLiteral("oid"), oid}});
        return;
    }
    setDeletePreview({
        {QStringLiteral("open"), true},
        {QStringLiteral("kind"), kind},
        {QStringLiteral("oid"), oid},
        {QStringLiteral("title"), m_trackMenu.value(QStringLiteral("title")).toString()},
        {QStringLiteral("summary"), QStringLiteral("1 TIDAL item will be removed from your library.")},
        {QStringLiteral("count"), 1},
    });
}

void RoonController::confirmRemoveFromLibrary()
{
    if (m_mock) {
        const QString title = m_deletePreview.value(QStringLiteral("title")).toString();
        setDeletePreview({});
        notify(QStringLiteral("Removed %1 from your library.").arg(title));
        return;
    }
    emit commandRequested(QStringLiteral("confirmDelete"), {});
}

void RoonController::createProfile(const QString &name, const QString &birthDate)
{
    const QString n = name.trimmed();
    if (n.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("createProfile"), {{QStringLiteral("name"), n}, {QStringLiteral("birthDate"), birthDate.trimmed()}});
        return;
    }
    const QString id = QStringLiteral("mock-prof-") + QString::number(++m_mockPlaylistOid);
    QVariantList p = m_profiles;
    p.append(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("oid"), id}, {QStringLiteral("name"), n}, {QStringLiteral("image"), QString()}});
    setProfiles(p, m_profileId);
    notify(QStringLiteral("Created profile \"%1\".").arg(n));
}

void RoonController::renameProfile(const QString &oid, const QString &name)
{
    const QString n = name.trimmed();
    if (oid.isEmpty() || n.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("renameProfile"), {{QStringLiteral("oid"), oid}, {QStringLiteral("name"), n}});
        return;
    }
    QVariantList p = m_profiles;
    for (QVariant &v : p) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("oid")).toString() == oid || m.value(QStringLiteral("id")).toString() == oid) {
            m.insert(QStringLiteral("name"), n);
            v = m;
        }
    }
    setProfiles(p, m_profileId);
    notify(QStringLiteral("Renamed profile to \"%1\".").arg(n));
}

void RoonController::deleteProfile(const QString &oid)
{
    if (oid.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("deleteProfile"), {{QStringLiteral("oid"), oid}});
        return;
    }
    QVariantList p;
    for (const QVariant &v : std::as_const(m_profiles)) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("oid")).toString() != oid && m.value(QStringLiteral("id")).toString() != oid)
            p.append(v);
    }
    setProfiles(p, m_profileId);
    notify(QStringLiteral("Deleted profile."));
}

// Roon's own client keeps this in Settings/localized_name_preferences (JSON). DuxRoon starts
// from the user's Roon (Bottles or a plain Wine prefix) the first time, then owns a copy.
namespace {
QVariantList importRoonLanguages()
{
    const QString home = QDir::homePath();
    const QStringList candidates = {
        home + QStringLiteral("/.var/app/com.usebottles.bottles/data/bottles/bottles/Roon/drive_c/users/steamuser/AppData/Local/Roon/Settings/localized_name_preferences"),
        home + QStringLiteral("/.local/share/bottles/bottles/Roon/drive_c/users/steamuser/AppData/Local/Roon/Settings/localized_name_preferences"),
    };
    for (const QString &path : candidates) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            continue;
        QVariantList out;
        for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("languages")).toArray()) {
            const QJsonObject o = v.toObject();
            out.append(QVariantMap{{QStringLiteral("tag"), o.value(QStringLiteral("tag")).toString()},
                                   {QStringLiteral("native"), o.value(QStringLiteral("native")).toString()},
                                   {QStringLiteral("enabled"), o.value(QStringLiteral("enabled")).toBool()}});
        }
        if (!out.isEmpty())
            return out;
    }
    // Roon's default: English only, the rest listed off (languages.json order).
    QVariantList out;
    const QList<std::pair<const char *, const char *>> all = {{"en", "English"}, {"de", "Deutsch"}, {"fr", "Français"}, {"nl", "Nederlands"},
        {"ru", "Русский"}, {"it", "Italiano"}, {"pl", "Polski"}, {"hu", "Magyar"}, {"zh-Hans", "简体中文"}, {"sv", "Svenska"}, {"ja", "日本語"},
        {"no", "Norsk"}, {"ko", "한국어"}, {"es", "Español"}, {"da", "Dansk"}, {"vi", "Tiếng Việt"}, {"zh-Hant", "繁體中文"}, {"th", "ภาษาไทย"},
        {"pt", "Português"}, {"pt-BR", "Português Brasileiro"}, {"uk", "Українська"}};
    for (const auto &[tag, native] : all)
        out.append(QVariantMap{{QStringLiteral("tag"), QString::fromUtf8(tag)}, {QStringLiteral("native"), QString::fromUtf8(native)},
                               {QStringLiteral("enabled"), qstrcmp(tag, "en") == 0}});
    return out;
}
} // namespace

QVariantList RoonController::nameLanguages() const
{
    const QVariant r = remoteSetting("nameLanguages");
    if (r.isValid())
        return r.toList();
    const QVariant v = QSettings().value(QStringLiteral("names/languages"));
    if (v.isValid())
        return QJsonDocument::fromJson(v.toByteArray()).array().toVariantList();
    return importRoonLanguages();
}
void RoonController::setNameLanguages(const QVariantList &langs)
{
    if (forwardSetting(QStringLiteral("nameLanguages"), langs))
        return;
    QSettings().setValue(QStringLiteral("names/languages"), QJsonDocument(QJsonArray::fromVariantList(langs)).toJson(QJsonDocument::Compact));
    emit prefsChanged();
    emit commandRequested(QStringLiteral("languagesChanged"), {});
}
namespace {
QString roonSetting(const QString &name)
{
    QFile f(QDir::homePath() + QStringLiteral("/.var/app/com.usebottles.bottles/data/bottles/bottles/Roon/drive_c/users/steamuser/AppData/Local/Roon/Settings/") + name);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}
} // namespace

namespace {
// prefs() entries that are booleans (QSettings hands back strings for bools written by another run).
const QStringList kBoolPrefs{QStringLiteral("showHidden"), QStringLiteral("albumFormat"), QStringLiteral("albumLoudness"),
                             QStringLiteral("albumCompilation"), QStringLiteral("albumExplicit"), QStringLiteral("albumTidal"),
                             QStringLiteral("albumInLibrary"), QStringLiteral("allowMoreCovers"), QStringLiteral("libraryCounts"),
                             QStringLiteral("onlyCompletePerformances"), QStringLiteral("folderArt"), QStringLiteral("showScrollToTop")};
} // namespace

QVariantMap RoonController::prefs() const
{
    const QVariant remote = remoteSetting("prefs");
    if (remote.isValid())
        return remote.toMap();
    // Seeds: her Roon's own files (ui.brooxgz keys, values verified 2026-11-26).
    static const QList<std::pair<QString, std::function<QVariant()>>> seeds{
        {QStringLiteral("showHidden"), [] { return QVariant(roonSetting(QStringLiteral("showhidden")) == QLatin1String("1")); }},
        {QStringLiteral("albumDates"), [] { return QVariant(roonSetting(QStringLiteral("album_dates_sort_to")) == QLatin1String("releasedate") ? QStringLiteral("release") : QStringLiteral("original")); }},
        {QStringLiteral("artistSort"), [] { return QVariant(roonSetting(QStringLiteral("artists_sort_to")) == QLatin1String("lastname") ? QStringLiteral("last") : QStringLiteral("first")); }},
        {QStringLiteral("composerSort"), [] { return QVariant(roonSetting(QStringLiteral("composers_sort_to")) == QLatin1String("firstname") ? QStringLiteral("first") : QStringLiteral("last")); }},
        {QStringLiteral("compilationSort"), [] { return QVariant(roonSetting(QStringLiteral("various_artists_sorts")).isEmpty() ? QStringLiteral("title") : QStringLiteral("various")); }},
        {QStringLiteral("albumFormat"), [] { return QVariant(roonSetting(QStringLiteral("album_format")) == QLatin1String("true")); }},
        {QStringLiteral("albumLoudness"), [] { return QVariant(roonSetting(QStringLiteral("album_loudness_range")) == QLatin1String("true")); }},
        {QStringLiteral("albumCompilation"), [] { return QVariant(roonSetting(QStringLiteral("show_album_compilation")) == QLatin1String("true")); }},
        {QStringLiteral("albumExplicit"), [] { return QVariant(roonSetting(QStringLiteral("show_album_explicit")) != QLatin1String("false")); }},
        {QStringLiteral("albumTidal"), [] { return QVariant(roonSetting(QStringLiteral("show_album_tidal")) != QLatin1String("false")); }},
        {QStringLiteral("albumInLibrary"), [] { return QVariant(roonSetting(QStringLiteral("show_album_in_library")) != QLatin1String("false")); }},
        {QStringLiteral("allowMoreCovers"), [] { return QVariant(roonSetting(QStringLiteral("small_covers")) == QLatin1String("true")); }},
        // "Show library counts for recordings" (settings_general.show_library_counts): the album page's
        // per-track count is library-only instead of library + streaming.
        {QStringLiteral("libraryCounts"), [] { return QVariant(roonSetting(QStringLiteral("performances_count")) == QLatin1String("true")); }},
        // Work details' "Only complete performances" (on unless the file says "false"); the album page
        // counts complete performances with it when the Core has any (client AlbumDetail).
        {QStringLiteral("onlyCompletePerformances"), [] { return QVariant(roonSetting(QStringLiteral("work_details_only_complete_performances")) != QLatin1String("false")); }},
        // Roon's default is on; her Roon writes "0" when it is turned off.
        {QStringLiteral("folderArt"), [] { return QVariant(roonSetting(QStringLiteral("showalbumcoversforfolders")) != QLatin1String("0")); }},
        {QStringLiteral("showScrollToTop"), [] { return QVariant(true); }},
    };
    QSettings s;
    QVariantMap out;
    for (const auto &[key, seed] : seeds) {
        const QString k = QStringLiteral("prefs/") + key;
        if (!s.contains(k))
            s.setValue(k, seed());   // seed once, then DuxRoon's own value wins
        out.insert(key, s.value(k));
    }
    // QSettings hands back strings for bools written by another run: normalise.
    for (const QString &b : kBoolPrefs)
        out.insert(b, QVariant(out.value(b).toString() == QLatin1String("true")));
    return out;
}

QString RoonController::webDisplayUrl() const
{
    const QUrl u(m_artBase);
    if (!u.isValid() || u.host().isEmpty())
        return {};
    return QStringLiteral("%1://%2:%3/display/").arg(u.scheme(), u.host()).arg(u.port(9330));
}

void RoonController::setListenLaterThreshold(const QString &key, const QVariant &value)
{
    if (m_mock) {
        QVariantMap m = m_listenLaterPrefs;
        m.insert(QStringLiteral("loaded"), true);
        m.insert(key, value);
        setListenLaterPrefs(m);
        return;
    }
    emit commandRequested(QStringLiteral("listenLaterThreshold"), {{QStringLiteral("key"), key}, {QStringLiteral("value"), value}});
}

void RoonController::setDisplayActive(const QString &oid, bool active)
{
    if (m_mock) {
        QVariantList next = m_displays;
        const QString zn = currentZone().value(QStringLiteral("name")).toString();
        for (QVariant &v : next) {
            QVariantMap d = v.toMap();
            if (d.value(QStringLiteral("oid")).toString() == oid) {
                d.insert(QStringLiteral("activeOnCurrent"), active);
                d.insert(QStringLiteral("activeZoneName"), active ? zn : QString());
                v = d;
            }
        }
        setDisplays(next);
        return;
    }
    emit commandRequested(QStringLiteral("setDisplayActive"), {{QStringLiteral("oid"), oid}, {QStringLiteral("active"), active}});
}

void RoonController::loadZoneDsp()
{
    if (!m_mock)
        emit commandRequested(QStringLiteral("loadZoneDsp"), {});
}

void RoonController::setDspEnabled(bool on)
{
    if (m_mock) {
        QVariantMap m = m_zoneDsp;
        m.insert(QStringLiteral("enabled"), on);
        setZoneDsp(m);
        return;
    }
    emit commandRequested(QStringLiteral("setDspEnabled"), {{QStringLiteral("on"), on}});
}

void RoonController::loadDspPreset(const QString &oid)
{
    if (m_mock) {
        QVariantMap m = m_zoneDsp;
        for (const QVariant &pv : m.value(QStringLiteral("presets")).toList())
            if (pv.toMap().value(QStringLiteral("oid")).toString() == oid)
                m.insert(QStringLiteral("activePreset"), pv.toMap().value(QStringLiteral("name")));
        setZoneDsp(m);
        return;
    }
    emit commandRequested(QStringLiteral("loadDspPreset"), {{QStringLiteral("oid"), oid}});
}

void RoonController::setDspItemEnabled(const QString &oid, bool on)
{
    if (m_mock) {
        QVariantMap m = m_zoneDsp;
        QVariantList items = m.value(QStringLiteral("items")).toList();
        for (QVariant &iv : items) {
            QVariantMap it = iv.toMap();
            if (it.value(QStringLiteral("oid")).toString() == oid) {
                it.insert(QStringLiteral("enabled"), on);
                iv = it;
            }
        }
        m.insert(QStringLiteral("items"), items);
        setZoneDsp(m);
        return;
    }
    emit commandRequested(QStringLiteral("setDspItemEnabled"), {{QStringLiteral("oid"), oid}, {QStringLiteral("on"), on}});
}

void RoonController::setRaatEndpointConfig(const QVariantMap &patch)
{
    if (m_mock) {
        QVariantMap m = m_raatEndpoint;
        for (auto it = patch.cbegin(); it != patch.cend(); ++it)
            m.insert(it.key(), it.value());
        const bool en = m.value(QStringLiteral("enabled")).toBool();
        m.insert(QStringLiteral("running"), en);
        m.insert(QStringLiteral("managerPort"), en ? 9200 : 0);
        setRaatEndpoint(m);
        return;
    }
    emit commandRequested(QStringLiteral("setRaatEndpoint"), patch);
}

void RoonController::setMprisEnabled(bool enabled)
{
    if (m_mock) {
        QVariantMap m = m_mprisStatus;
        m.insert(QStringLiteral("enabled"), enabled);
        const bool dms = m.value(QStringLiteral("dmsDetected")).toBool();
        m.insert(QStringLiteral("active"), enabled && !dms);
        m.insert(QStringLiteral("autoDisabled"), enabled && dms);
        setMprisStatus(m);
        return;
    }
    emit commandRequested(QStringLiteral("setMprisEnabled"), {{QStringLiteral("enabled"), enabled}});
}

void RoonController::enableAudioDevice(const QString &oid, const QString &deviceType)
{
    if (m_mock) {
        for (QVariant &gv : m_audioDevices) {
            QVariantMap g = gv.toMap();
            QVariantList devs = g.value(QStringLiteral("devices")).toList();
            for (QVariant &dv : devs) {
                QVariantMap d = dv.toMap();
                if (d.value(QStringLiteral("oid")).toString() == oid) {
                    d.insert(QStringLiteral("enabled"), true);
                    d.insert(QStringLiteral("hasZone"), true);
                    d.insert(QStringLiteral("status"), QStringLiteral("Enabled"));
                    dv = d;
                }
            }
            g.insert(QStringLiteral("devices"), devs);
            gv = g;
        }
        emit audioDevicesChanged();
        return;
    }
    emit commandRequested(QStringLiteral("enableAudioDevice"), {{QStringLiteral("oid"), oid}, {QStringLiteral("deviceType"), deviceType}});
}

void RoonController::disableAudioDevice(const QString &oid, const QString &deviceType)
{
    if (m_mock) {
        for (QVariant &gv : m_audioDevices) {
            QVariantMap g = gv.toMap();
            QVariantList devs = g.value(QStringLiteral("devices")).toList();
            for (QVariant &dv : devs) {
                QVariantMap d = dv.toMap();
                if (d.value(QStringLiteral("oid")).toString() == oid) {
                    d.insert(QStringLiteral("enabled"), false);
                    d.insert(QStringLiteral("hasZone"), false);
                    d.insert(QStringLiteral("status"), QStringLiteral("Disabled"));
                    dv = d;
                }
            }
            g.insert(QStringLiteral("devices"), devs);
            gv = g;
        }
        emit audioDevicesChanged();
        return;
    }
    emit commandRequested(QStringLiteral("disableAudioDevice"), {{QStringLiteral("oid"), oid}, {QStringLiteral("deviceType"), deviceType}});
}

void RoonController::resetAudioDevice(const QString &oid, const QString &deviceType)
{
    if (m_mock)
        return;
    emit commandRequested(QStringLiteral("resetAudioDevice"), {{QStringLiteral("oid"), oid}, {QStringLiteral("deviceType"), deviceType}});
}

void RoonController::renameAudioZone(const QString &zoneOid, const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return;
    if (m_mock) {
        for (QVariant &gv : m_audioDevices) {
            QVariantMap g = gv.toMap();
            QVariantList devs = g.value(QStringLiteral("devices")).toList();
            for (QVariant &dv : devs) {
                QVariantMap d = dv.toMap();
                if (d.value(QStringLiteral("zoneOid")).toString() == zoneOid) {
                    d.insert(QStringLiteral("zoneName"), trimmed);
                    dv = d;
                }
            }
            g.insert(QStringLiteral("devices"), devs);
            gv = g;
        }
        emit audioDevicesChanged();
        return;
    }
    emit commandRequested(QStringLiteral("renameAudioZone"), {{QStringLiteral("zoneOid"), zoneOid}, {QStringLiteral("name"), trimmed}});
}

QString RoonController::selfExtensionId() const
{
    return m_mock ? QStringLiteral("codes.noa.loom") : m_selfExtensionId;
}

bool RoonController::autoApproveExtensions() const
{
    return boolSetting("autoApproveExtensions", QStringLiteral("extensions/autoApprove"), true);
}

void RoonController::setAutoApproveExtensions(bool on)
{
    if (on == autoApproveExtensions())
        return;
    if (forwardSetting(QStringLiteral("autoApproveExtensions"), on))
        return;
    QSettings().setValue(QStringLiteral("extensions/autoApprove"), on);
    emit prefsChanged();
    emit commandRequested(QStringLiteral("autoApproveChanged"), {{QStringLiteral("on"), on}});
}

QString RoonController::manualCoreHost() const
{
    const QVariant r = remoteSetting("manualCoreHost");
    if (r.isValid())
        return r.toString().trimmed();
    QString env = qEnvironmentVariable("LOOM_CORE_HOST").trimmed();
    if (env.isEmpty())
        env = qEnvironmentVariable("DUXROON_CORE_HOST").trimmed();
    if (!env.isEmpty())
        return env;
    return QSettings().value(QStringLiteral("core/manualHost")).toString().trimmed();
}

void RoonController::setManualCoreHost(const QString &host)
{
    const QString h = host.trimmed();
    if (forwardSetting(QStringLiteral("manualCoreHost"), h))
        return;
    if (h == QSettings().value(QStringLiteral("core/manualHost")).toString().trimmed())
        return;
    if (h.isEmpty())
        QSettings().remove(QStringLiteral("core/manualHost"));
    else
        QSettings().setValue(QStringLiteral("core/manualHost"), h);
    emit prefsChanged();
}

void RoonController::connectManualCore(const QString &host)
{
    const QString h = host.trimmed();
    if (m_remoteMode && m_remoteLive) {
        // loomd stores the host and forgets the saved core when it handles the command.
        cacheRemoteSetting(QStringLiteral("manualCoreHost"), h);
        emit commandRequested(QStringLiteral("connectManualCore"), {{QStringLiteral("host"), h}});
        return;
    }
    if (h.isEmpty())
        QSettings().remove(QStringLiteral("core/manualHost"));
    else
        QSettings().setValue(QStringLiteral("core/manualHost"), h);
    QSettings().remove(QStringLiteral("core/uniqueId"));
    emit prefsChanged();
    emit commandRequested(QStringLiteral("connectManualCore"), {{QStringLiteral("host"), h}});
}

void RoonController::authorizeExtension(const QString &oid)
{
    if (m_mock) {
        QVariantList next = m_extensions;
        for (QVariant &v : next) {
            QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("oid")).toString() == oid) {
                m.insert(QStringLiteral("isEnabled"), true);
                m.insert(QStringLiteral("needsAuthorization"), false);
                m.insert(QStringLiteral("status"), QStringLiteral("Connected"));
                v = m;
            }
        }
        setExtensions(next);
        return;
    }
    emit commandRequested(QStringLiteral("authorizeExtension"), {{QStringLiteral("oid"), oid}});
}

void RoonController::deauthorizeExtension(const QString &oid)
{
    if (m_mock) {
        QVariantList next = m_extensions;
        for (QVariant &v : next) {
            QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("oid")).toString() == oid) {
                m.insert(QStringLiteral("isEnabled"), false);
                m.insert(QStringLiteral("needsAuthorization"), true);
                m.insert(QStringLiteral("status"), QString());
                v = m;
            }
        }
        setExtensions(next);
        return;
    }
    emit commandRequested(QStringLiteral("deauthorizeExtension"), {{QStringLiteral("oid"), oid}});
}

void RoonController::pairExtension(const QString &oid)
{
    if (m_mock) {
        QVariantList next = m_extensions;
        for (QVariant &v : next) {
            QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("oid")).toString() == oid) {
                m.insert(QStringLiteral("needsPairing"), false);
                v = m;
            }
        }
        setExtensions(next);
        return;
    }
    emit commandRequested(QStringLiteral("pairExtension"), {{QStringLiteral("oid"), oid}});
}

void RoonController::revokeAuthorization(const QString &oid)
{
    if (m_mock) {
        QVariantList next;
        for (const QVariant &v : m_extensionAuthorizations)
            if (v.toMap().value(QStringLiteral("oid")).toString() != oid)
                next.append(v);
        setExtensionAuthorizations(next);
        return;
    }
    emit commandRequested(QStringLiteral("revokeAuthorization"), {{QStringLiteral("oid"), oid}});
}

void RoonController::setPref(const QString &key, const QVariant &value)
{
    if (forwardSetting(QStringLiteral("prefs.") + key, value))
        return;
    QSettings().setValue(QStringLiteral("prefs/") + key, value);
    emit prefsChanged();
    emit commandRequested(QStringLiteral("prefsChanged"), {{QStringLiteral("key"), key}});
}

// The `setSetting` whitelist (RoonControllerIpc.cpp lists the keys): typed, validated, then through
// the same setter the Qt side uses, so it persists and notifies exactly like it. False = rejected.
bool RoonController::applySetting(const QString &key, const QVariant &value)
{
    const auto isBool = [&] { return value.typeId() == QMetaType::Bool; };
    const auto isString = [&] { return value.typeId() == QMetaType::QString; };
    const auto isList = [&] { return value.typeId() == QMetaType::QVariantList; };
    const auto isMap = [&] { return value.typeId() == QMetaType::QVariantMap; };
    const auto boolKey = [&](const char *name) { return key == QLatin1String(name); };

    if (key.startsWith(QLatin1String("prefs."))) {
        const QString name = key.mid(6);
        if (!prefs().contains(name))
            return false;
        if (kBoolPrefs.contains(name) ? !isBool() : !isString())
            return false;
        setPref(name, value);
        return true;
    }
    if (key == QLatin1String("prefs")) {
        if (!isMap())
            return false;
        bool ok = true;
        const QVariantMap patch = value.toMap();
        for (auto it = patch.cbegin(); it != patch.cend(); ++it)
            ok = applySetting(QStringLiteral("prefs.") + it.key(), it.value()) && ok;
        return ok;
    }
    if (boolKey("lyricsFromDms") || boolKey("lyricsRoonFallback") || boolKey("playlistsInRail") || boolKey("railStartsExpanded")
        || boolKey("nowPlayingLyrics") || boolKey("nowPlayingFormat") || boolKey("showTrackNumbers") || boolKey("showPlaylistLinks")
        || boolKey("showTagLinks") || boolKey("listenLaterOnHome") || boolKey("composersClassicalOnly") || boolKey("autoApproveExtensions")) {
        if (!isBool())
            return false;
        const bool on = value.toBool();
        if (key == QLatin1String("lyricsFromDms")) setLyricsFromDms(on);
        else if (key == QLatin1String("lyricsRoonFallback")) setLyricsRoonFallback(on);
        else if (key == QLatin1String("playlistsInRail")) setPlaylistsInRail(on);
        else if (key == QLatin1String("railStartsExpanded")) setRailStartsExpanded(on);
        else if (key == QLatin1String("nowPlayingLyrics")) setNowPlayingLyrics(on);
        else if (key == QLatin1String("nowPlayingFormat")) setNowPlayingFormat(on);
        else if (key == QLatin1String("showTrackNumbers")) setShowTrackNumbers(on);
        else if (key == QLatin1String("showPlaylistLinks")) setShowPlaylistLinks(on);
        else if (key == QLatin1String("showTagLinks")) setShowTagLinks(on);
        else if (key == QLatin1String("listenLaterOnHome")) setListenLaterOnHome(on);
        else if (key == QLatin1String("composersClassicalOnly")) setComposersClassicalOnly(on);
        else setAutoApproveExtensions(on);
        return true;
    }
    if (key == QLatin1String("composerCredits")) {
        static const QStringList levels{QStringLiteral("less"), QStringLiteral("default"), QStringLiteral("more"), QStringLiteral("always")};
        if (!isString() || !levels.contains(value.toString()))
            return false;
        setComposerCredits(value.toString());
        return true;
    }
    if (key == QLatin1String("homeStatsPeriod")) {
        static const QStringList periods{QStringLiteral("week"), QStringLiteral("month"), QStringLiteral("year"), QStringLiteral("alltime")};
        if (!isString() || !periods.contains(value.toString()))
            return false;
        setHomeStatsPeriod(value.toString());
        return true;
    }
    if (key == QLatin1String("manualCoreHost")) {
        if (!isString())
            return false;
        setManualCoreHost(value.toString());
        return true;
    }
    if (key == QLatin1String("nowPlayingPages")) {
        if (!isList())
            return false;
        QVariantList out;
        for (const QVariant &v : value.toList()) {
            QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("type")).toString().isEmpty())
                return false;
            m.insert(QStringLiteral("checked"), m.value(QStringLiteral("checked")).toBool());
            out.append(m);
        }
        setNowPlayingPages(out);
        return true;
    }
    if (key == QLatin1String("nameLanguages")) {
        if (!isList())
            return false;
        QVariantList out;
        for (const QVariant &v : value.toList()) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("tag")).toString().isEmpty())
                return false;
            out.append(QVariantMap{{QStringLiteral("tag"), m.value(QStringLiteral("tag")).toString()},
                                   {QStringLiteral("native"), m.value(QStringLiteral("native")).toString()},
                                   {QStringLiteral("enabled"), m.value(QStringLiteral("enabled")).toBool()}});
        }
        setNameLanguages(out);
        return true;
    }
    if (key == QLatin1String("editorialList")) {
        if (!isList())
            return false;
        QVariantList out;
        for (const QVariant &v : value.toList()) {
            const QVariantMap m = v.toMap();
            if (!m.value(QStringLiteral("source")).toString().contains(QLatin1Char(':')))
                return false;
            out.append(QVariantMap{{QStringLiteral("name"), m.value(QStringLiteral("name")).toString()},
                                   {QStringLiteral("source"), m.value(QStringLiteral("source")).toString()},
                                   {QStringLiteral("enabled"), m.value(QStringLiteral("enabled")).toBool()}});
        }
        setEditorialList(out);
        return true;
    }
    if (key == QLatin1String("subgenreOrder")) {
        const QVariantMap m = value.toMap();
        if (!isMap() || m.value(QStringLiteral("ascending")).typeId() != QMetaType::Bool)
            return false;
        const QString order = m.value(QStringLiteral("order")).toString();
        if (order != QLatin1String("albums") && order != QLatin1String("name"))
            return false;
        setSubgenreOrder(order, m.value(QStringLiteral("ascending")).toBool());
        return true;
    }
    if (key == QLatin1String("folderView")) {
        if (!isMap())
            return false;
        const QVariantMap m = value.toMap();
        if (m.contains(QStringLiteral("columns")) && m.value(QStringLiteral("columns")).typeId() != QMetaType::QVariantList
            && m.value(QStringLiteral("columns")).typeId() != QMetaType::QStringList)
            return false;
        QVariantMap patch;
        for (const QString &k : {QStringLiteral("columns"), QStringLiteral("sort"), QStringLiteral("direction")})
            if (m.contains(k))
                patch.insert(k, m.value(k));
        setFolderView(patch);
        return true;
    }
    if (key == QLatin1String("playlistsSort") || key == QLatin1String("railPlaylistsSort")) {
        if (!isMap())
            return false;
        const QVariantMap m = value.toMap();
        const QString k = m.value(QStringLiteral("key")).toString();
        if (!QStringList{QStringLiteral("name"), QStringLiteral("tracks"), QStringLiteral("length"), QStringLiteral("modified")}.contains(k))
            return false;
        setPlaylistSortOrder(key == QLatin1String("railPlaylistsSort") ? QStringLiteral("rail") : QStringLiteral("page"), k,
                             m.contains(QStringLiteral("ascending")) ? m.value(QStringLiteral("ascending")).toBool() : defaultAscending(k));
        return true;
    }
    return false;
}

namespace {
QJsonArray defaultEditorialSources()
{
    struct Row { const char *src; const char *lang; const char *name; bool on; };
    static const Row kDefaults[] = {
        {"Rovi-albums", "en", "TiVo album reviews", true},
        {"Wikipedia", "en", "English Wikipedia", true},
        {"Rovi-artists", "en", "TiVo artist biographies", true},
        {"Rovi-compositions", "en", "TiVo composition synopses", true},
        {"Wikipedia", "en-simple", "Simple English Wikipedia", false},
        {"Wikipedia", "da", "Dansk Wikipedia", false},
        {"Wikipedia", "de", "Deutschsprachige Wikipedia", false},
        {"Wikipedia", "es", "Wikipedia en español", false},
        {"Wikipedia", "fr", "Wikipédia en français", false},
        {"Wikipedia", "it", "Wikipedia in italiano", false},
        {"Wikipedia", "hu", "Magyar Wikipédia", false},
        {"Wikipedia", "nl", "Nederlandstalige Wikipedia", false},
        {"Wikipedia", "no", "Norsk Wikipedia", false},
        {"Wikipedia", "pl", "Polskojęzyczna Wikipedia", false},
        {"Wikipedia", "pt", "Wikipédia em português", false},
        {"Wikipedia", "sv", "Svenskspråkiga Wikipedia", false},
        {"Wikipedia", "vi", "Wikipedia tiếng Việt", false},
        {"Wikipedia", "ru", "Русская Википедия", false},
        {"Wikipedia", "uk", "Українська Вікіпедія", false},
        {"Wikipedia", "ja", "ウィキペディア日本語版", false},
        {"Wikipedia", "zh-Hans", "中文维基百科", false},
        {"Wikipedia", "zh-Hant", "中文維基百科", false},
        {"Wikipedia", "ko", "한국어 위키백과", false},
        {"Wikipedia", "th", "วิกิพีเดียภาษาไทย", false},
    };
    QJsonArray out;
    for (const Row &r : kDefaults) {
        out.append(QJsonObject{
            {QStringLiteral("source_name"), QString::fromUtf8(r.src)},
            {QStringLiteral("language_tag"), QString::fromUtf8(r.lang)},
            {QStringLiteral("display_name"), QString::fromUtf8(r.name)},
            {QStringLiteral("enabled"), r.on},
        });
    }
    return out;
}
} // namespace

QVariantList RoonController::editorialList() const
{
    const QVariant r = remoteSetting("editorialList");
    if (r.isValid())
        return r.toList();
    QVariant v = QSettings().value(QStringLiteral("names/editorial"));
    QJsonArray sources;
    if (v.isValid())
        sources = QJsonDocument::fromJson(v.toByteArray()).array();
    else
        sources = QJsonDocument::fromJson(roonSetting(QStringLiteral("editorial_source_preferences_v3")).toUtf8()).object().value(QStringLiteral("sources")).toArray();
    if (sources.isEmpty())
        sources = defaultEditorialSources();
    QVariantList out;
    for (const QJsonValue &x : sources) {
        const QJsonObject o = x.toObject();
        out << QVariantMap{{QStringLiteral("name"), o.value(QStringLiteral("display_name")).toString()},
                           {QStringLiteral("source"), o.value(QStringLiteral("source_name")).toString() + QLatin1Char(':') + o.value(QStringLiteral("language_tag")).toString()},
                           {QStringLiteral("enabled"), o.value(QStringLiteral("enabled")).toBool()}};
    }
    return out;
}

void RoonController::setEditorialList(const QVariantList &list)
{
    if (forwardSetting(QStringLiteral("editorialList"), list))
        return;
    QJsonArray a;
    for (const QVariant &x : list) {
        const QVariantMap m = x.toMap();
        const QString src = m.value(QStringLiteral("source")).toString();
        a.append(QJsonObject{{QStringLiteral("display_name"), m.value(QStringLiteral("name")).toString()},
                             {QStringLiteral("source_name"), src.section(QLatin1Char(':'), 0, 0)},
                             {QStringLiteral("language_tag"), src.section(QLatin1Char(':'), 1)},
                             {QStringLiteral("enabled"), m.value(QStringLiteral("enabled")).toBool()}});
    }
    QSettings().setValue(QStringLiteral("names/editorial"), QJsonDocument(a).toJson(QJsonDocument::Compact));
    emit prefsChanged();
}

bool RoonController::listenLaterOnHome() const
{
    const QVariant r = remoteSetting("listenLaterOnHome");
    if (r.isValid())
        return r.toBool();
    const QVariant v = QSettings().value(QStringLiteral("ui/listenLaterOnHome"));
    if (v.isValid())
        return v.toBool();
    const QDir roon(QDir::homePath() + QStringLiteral("/.var/app/com.usebottles.bottles/data/bottles/bottles/Roon/drive_c/users/steamuser/AppData/Local/Roon/Settings"));
    const bool seeded = roon.entryList({QStringLiteral("hide_listen_later_on_home_*")}, QDir::Files).isEmpty();
    QSettings().setValue(QStringLiteral("ui/listenLaterOnHome"), seeded);   // seed once
    return seeded;
}

QHash<QString, QString> RoonController::editorialSourceNames() const
{
    QHash<QString, QString> names;
    for (const QJsonValue &s : defaultEditorialSources()) {
        const QJsonObject o = s.toObject();
        names.insert(o.value(QStringLiteral("source_name")).toString() + QLatin1Char(':') + o.value(QStringLiteral("language_tag")).toString(),
                     o.value(QStringLiteral("display_name")).toString());
    }
    for (const QVariant &v : editorialList()) {
        const QVariantMap m = v.toMap();
        const QString src = m.value(QStringLiteral("source")).toString();
        const QString name = m.value(QStringLiteral("name")).toString();
        if (!src.isEmpty() && !name.isEmpty())
            names.insert(src, name);
    }
    return names;
}

QStringList RoonController::editorialSources() const
{
    QStringList out;
    for (const QVariant &v : editorialList()) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("enabled")).toBool())
            out << m.value(QStringLiteral("source")).toString();
    }
    if (out.isEmpty())
        out = {QStringLiteral("Rovi-albums:en"), QStringLiteral("Rovi-artists:en"), QStringLiteral("Wikipedia:en")};
    return out;
}

QStringList RoonController::enabledNameLanguages() const
{
    QStringList out;
    for (const QVariant &v : nameLanguages())
        if (v.toMap().value(QStringLiteral("enabled")).toBool())
            out << v.toMap().value(QStringLiteral("tag")).toString();
    return out.isEmpty() ? QStringList{QStringLiteral("en")} : out;
}

// Seeded from the user's Roon (Settings/composer_verbosity: minimal | "" | more | all).
QString RoonController::composerCredits() const
{
    const QVariant r = remoteSetting("composerCredits");
    if (r.isValid())
        return r.toString();
    const QVariant v = QSettings().value(QStringLiteral("ui/composerCredits"));
    if (v.isValid())
        return v.toString();
    QFile f(QDir::homePath() + QStringLiteral("/.var/app/com.usebottles.bottles/data/bottles/bottles/Roon/drive_c/users/steamuser/AppData/Local/Roon/Settings/composer_verbosity"));
    const QString roon = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
    const QString seeded = roon == QLatin1String("all") ? QStringLiteral("always") : roon == QLatin1String("minimal") ? QStringLiteral("less")
                         : roon == QLatin1String("more") ? QStringLiteral("more") : QStringLiteral("default");
    QSettings().setValue(QStringLiteral("ui/composerCredits"), seeded);   // seed once, like the name languages
    return seeded;
}
void RoonController::setComposerCredits(const QString &v)
{
    if (forwardSetting(QStringLiteral("composerCredits"), v))
        return;
    QSettings().setValue(QStringLiteral("ui/composerCredits"), v);
    emit prefsChanged();
}

bool RoonController::nowPlayingLyrics() const { return boolSetting("nowPlayingLyrics", QStringLiteral("ui/nowPlayingLyrics"), true); }
// Roon keeps the pages in Settings/nowplaying_pages_v2 as JSON [{type, bg, checked}]. Until
// Customize saves our own copy, read hers (missing file: the same list her Roon has). Lyrics that
// were switched off with the old Now Playing toggle (ui/nowPlayingLyrics=false) stay off.
QVariantList RoonController::nowPlayingPages() const
{
    const QVariant r = remoteSetting("nowPlayingPages");
    if (r.isValid())
        return r.toList();
    QSettings s;
    const QVariant stored = s.value(QStringLiteral("ui/nowPlayingPages"));
    if (stored.isValid())
        return QJsonDocument::fromJson(stored.toByteArray()).array().toVariantList();
    QJsonArray pages;
    QFile f(QDir::homePath() + QStringLiteral("/.var/app/com.usebottles.bottles/data/bottles/bottles/Roon/drive_c/users/steamuser/AppData/Local/Roon/Settings/nowplaying_pages_v2"));
    if (f.open(QIODevice::ReadOnly))
        pages = QJsonDocument::fromJson(f.readAll()).array();
    if (pages.isEmpty())
        pages = QJsonDocument::fromJson(R"([{"type":"Nowplaying","bg":"Album","checked":true},{"type":"Lyrics","bg":"Blur","checked":true},)"
                                        R"({"type":"Clean","bg":null,"checked":false},{"type":"Composition","bg":"Blur","checked":true},)"
                                        R"({"type":"Review","bg":"Blur","checked":true},{"type":"Bio","bg":"Blur","checked":true},)"
                                        R"({"type":"Credits","bg":"Blur","checked":true}])").array();
    QVariantList out = pages.toVariantList();
    if (!s.value(QStringLiteral("ui/nowPlayingLyrics"), true).toBool())
        for (QVariant &v : out) {
            QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("type")) == QLatin1String("Lyrics")) {
                m.insert(QStringLiteral("checked"), false);
                v = m;
            }
        }
    return out;
}

void RoonController::setNowPlayingPages(const QVariantList &pages)
{
    if (forwardSetting(QStringLiteral("nowPlayingPages"), pages))
        return;
    QSettings().setValue(QStringLiteral("ui/nowPlayingPages"), QJsonDocument(QJsonArray::fromVariantList(pages)).toJson(QJsonDocument::Compact));
    emit prefsChanged();
}

void RoonController::setNowPlayingLyrics(bool on) { storeSetting("nowPlayingLyrics", QStringLiteral("ui/nowPlayingLyrics"), on); }
bool RoonController::railStartsExpanded() const { return boolSetting("railStartsExpanded", QStringLiteral("ui/railExpanded"), true); }
void RoonController::setRailStartsExpanded(bool on) { storeSetting("railStartsExpanded", QStringLiteral("ui/railExpanded"), on); }

QString RoonController::homeStatsPeriod() const
{
    const QVariant r = remoteSetting("homeStatsPeriod");
    if (r.isValid() && !r.toString().isEmpty())
        return r.toString();
    return QSettings().value(QStringLiteral("ui/homeStatsPeriod"), QStringLiteral("week")).toString();
}

void RoonController::setHomeStatsPeriod(const QString &period)
{
    if (forwardSetting(QStringLiteral("homeStatsPeriod"), period))
        return;
    QSettings().setValue(QStringLiteral("ui/homeStatsPeriod"), period);
    emit prefsChanged();
    emit commandRequested(QStringLiteral("homeStatsPeriod"), {{QStringLiteral("period"), period}});
}

QVariantMap RoonController::subgenreOrder() const
{
    const QVariant r = remoteSetting("subgenreOrder");
    QString order;
    bool ascending;
    if (r.isValid()) {
        order = r.toMap().value(QStringLiteral("order")).toString();
        ascending = r.toMap().value(QStringLiteral("ascending")).toBool();
    } else {
        QSettings s;
        order = s.value(QStringLiteral("ui/subgenreOrder"), QStringLiteral("albums")).toString();
        ascending = s.value(QStringLiteral("ui/subgenreAscending"), false).toBool();
    }
    return {{QStringLiteral("order"), order == QLatin1String("name") ? order : QStringLiteral("albums")},
            {QStringLiteral("ascending"), ascending}};
}

void RoonController::setSubgenreOrder(const QString &order, bool ascending)
{
    if (forwardSetting(QStringLiteral("subgenreOrder"), QVariantMap{{QStringLiteral("order"), order}, {QStringLiteral("ascending"), ascending}}))
        return;
    QSettings s;
    s.setValue(QStringLiteral("ui/subgenreOrder"), order);
    s.setValue(QStringLiteral("ui/subgenreAscending"), ascending);
    emit prefsChanged();
}

void RoonController::setComposersClassicalOnly(bool on)
{
    if (on == composersClassicalOnly())
        return;
    if (forwardSetting(QStringLiteral("composersClassicalOnly"), on))
        return;
    QSettings().setValue(QStringLiteral("ui/composersClassicalOnly"), on);
    emit prefsChanged();
    emit commandRequested(QStringLiteral("composersView"), {});
}

void RoonController::requestLyrics(const LyricsQuery &q, std::function<void()> roonFallback)
{
    const int seq = ++m_lyricsSeq;
    m_lyrics.setLoading();
    if (!lyricsRoonFallback())
        roonFallback = {};
    if (!m_lyricsProvider || !lyricsFromDms()) {
        if (roonFallback)
            roonFallback();
        else
            clearLyricsData();
        return;
    }
    m_lyricsProvider(q, [this, seq, roonFallback](const QJsonObject &r) {
        if (seq != m_lyricsSeq)
            return;   // the track changed meanwhile
        if (!r.isEmpty())
            m_lyrics.setDms(r);
        else if (roonFallback)
            roonFallback();
        else
            clearLyricsData();
    });
}

double RoonController::position() const
{
    return m_posAnchor + (m_posPlaying && m_posClock.isValid() ? m_posClock.elapsed() / 1000.0 : 0.0);
}

void RoonController::setPlayback(double seconds, bool playing, bool exactTick)
{
    m_posAnchor = seconds;
    m_posPlaying = playing;
    m_posClock.start();
    if (playing)
        m_posTick.start();
    else
        m_posTick.stop();
    m_lyrics.setPosition(qint64(seconds * 1000.0), playing, exactTick);
    emit positionChanged();
    emit playbackUpdated(seconds, playing, exactTick);
}

RoonController *RoonController::instance()
{
    return s_instance;
}

void RoonController::setConnection(const QString &coreName, const QString &publicLink, const QString &internalLink)
{
    m_coreName = coreName;
    m_publicLink = publicLink;
    m_internalLink = internalLink;
    emit connectionChanged();
}

void RoonController::setZones(const QVariantList &zones)
{
    m_zones = zones;
    emit zonesChanged();
    // The zone the user picked wins whenever it exists. When it is gone for a moment (the Core
    // recreates a zone after a device-setup commit, a bridge reconnects), show another zone
    // meanwhile but keep the choice, and go back to it as soon as it is listed again.
    auto listed = [this](const QString &id) {
        for (const QVariant &z : m_zones)
            if (z.toMap().value(QStringLiteral("id")).toString() == id)
                return true;
        return false;
    };
    if (m_chosenZoneId.isEmpty())
        m_chosenZoneId = m_currentZoneId;
    if (!m_chosenZoneId.isEmpty() && listed(m_chosenZoneId))
        m_currentZoneId = m_chosenZoneId;
    else if (!listed(m_currentZoneId) && !m_zones.isEmpty())
        m_currentZoneId = m_zones.first().toMap().value(QStringLiteral("id")).toString();
    emit currentZoneChanged();
    emit nowPlayingChanged();
}

void RoonController::setCurrentZoneId(const QString &id)
{
    if (!id.isEmpty())
        m_chosenZoneId = id;
    if (id == m_currentZoneId)
        return;
    m_currentZoneId = id;
    if (!m_mock && !id.isEmpty())
        QSettings().setValue(QStringLiteral("ui/zone"), id);
    emit currentZoneChanged();
    emit nowPlayingChanged();
    if (m_remoteMode && !m_applyingRemote)
        emit remotePropertyRequested(QStringLiteral("currentZoneId"), id);
}

QVariantMap RoonController::currentZone() const
{
    for (const QVariant &z : m_zones) {
        const QVariantMap m = z.toMap();
        if (m.value(QStringLiteral("id")).toString() == m_currentZoneId)
            return m;
    }
    return {};
}

QVariantMap RoonController::nowPlaying() const
{
    return currentZone().value(QStringLiteral("nowPlaying")).toMap();
}

QUrl RoonController::artUrl(const QString &key, int size, const QString &aspect) const
{
    if (key.startsWith(QLatin1String("data:")) || key.startsWith(QLatin1String("https://")) || key.startsWith(QLatin1String("http://")))
        return QUrl(key);   // streaming service artwork, radio station logos
    if (key.startsWith(QLatin1String("api:")) && !m_artBase.isEmpty()) {
        // Public Extension API image keys.
        const int s = size > 0 ? size : 1000;
        return QUrl(QStringLiteral("%1/api/image/%2?scale=fit&width=%3&height=%3").arg(m_artBase, key.mid(4)).arg(s));
    }
    if (key.isEmpty() || m_artBase.isEmpty())
        return {};
    // Internal image keys: /image/<key>.jpg, scaled /image/<key>.<size>.jpg.
    return QUrl(size > 0 ? QStringLiteral("%1/image/%2.%3_%4.jpg").arg(m_artBase, key, aspect).arg(size)
                         : QStringLiteral("%1/image/%2.jpg").arg(m_artBase, key));
}

RowModel *RoonController::listModel(const QString &name)
{
    RowModel *&m = m_lists[name];
    if (!m) {
        m = new RowModel({QStringLiteral("key"), QStringLiteral("oid"), QStringLiteral("kind"), QStringLiteral("title"), QStringLiteral("subtitle"),
                          QStringLiteral("detail"), QStringLiteral("image"), QStringLiteral("trailing"), QStringLiteral("albumKey"),
                          QStringLiteral("trackKey"), QStringLiteral("section"), QStringLiteral("played"), QStringLiteral("artistKey"),
                          QStringLiteral("artists")}, this);
        emit modelCreated(QStringLiteral("list:") + name, m);
    }
    return m;
}

ListModelBase *RoonController::list(const QString &name) { return listModel(name); }

QString RoonController::shelfKey(const QString &service, const QString &method, const QVariantMap &args)
{
    QString key = service + QLatin1Char('/') + method;
    const QString path = args.value(QStringLiteral("path")).toString();
    if (!path.isEmpty())
        key += QLatin1Char('/') + path;
    // nugs shelves differ by their argument (GetArtistsByYear year, GetSongReleases song, GetShowsByVenue venues); a
    // caller-given `path` already names the shelf, so keys that have one stay as they were.
    if (!path.isEmpty())
        return key;
    if (args.contains(QStringLiteral("year")))
        key += QStringLiteral("/year=") + args.value(QStringLiteral("year")).toString();
    if (args.contains(QStringLiteral("song")))
        key += QStringLiteral("/song=") + args.value(QStringLiteral("song")).toString();
    if (args.contains(QStringLiteral("venues")))
        key += QStringLiteral("/venues=") + args.value(QStringLiteral("venues")).toStringList().join(QLatin1Char(','));
    else if (args.contains(QStringLiteral("venue")))
        key += QStringLiteral("/venues=") + args.value(QStringLiteral("venue")).toString();
    return key;
}

RowModel *RoonController::shelfModel(const QString &key)
{
    RowModel *&m = m_shelves[key];
    if (!m) {
        m = new RowModel({QStringLiteral("key"), QStringLiteral("oid"), QStringLiteral("kind"), QStringLiteral("title"), QStringLiteral("artist"),
                          QStringLiteral("image"), QStringLiteral("format"), QStringLiteral("subtitle"), QStringLiteral("name"),
                          QStringLiteral("path"), QStringLiteral("date"), QStringLiteral("explicit"), QStringLiteral("tidal"),
                          QStringLiteral("inLibrary"), QStringLiteral("length"), QStringLiteral("album"), QStringLiteral("albumKey"),
                          QStringLiteral("artistKey"), QStringLiteral("compilation")}, this);
        emit modelCreated(QStringLiteral("shelf:") + key, m);
    }
    return m;
}

ListModelBase *RoonController::shelf(const QString &service, const QString &method, const QVariantMap &args)
{
    const QString key = shelfKey(service, method, args);
    const bool fresh = !m_shelves.contains(key);
    const bool stale = m_staleShelves.remove(key);
    RowModel *m = shelfModel(key);
    if (fresh && m_mock) {
        // Mock: every shelf shows the mock albums, rotated so they differ, in the shelf's kind.
        QVariantList rows;
        const int n = m_albums.count();
        const int shift = int(qHash(key) % quint32(qMax(1, n)));
        const bool lists = method == QLatin1String("GetGenres") || method == QLatin1String("GetMoods");
        const QString kind = lists ? (method == QLatin1String("GetGenres") ? QStringLiteral("genre") : QStringLiteral("mood"))
            : method.contains(QLatin1String("Playlists")) || method.contains(QLatin1String("Mixes")) ? QStringLiteral("playlist")
            : method.contains(QLatin1String("Tracks")) ? QStringLiteral("track")
            : method.contains(QLatin1String("Artists")) ? QStringLiteral("artist") : QStringLiteral("album");
        for (int i = 0; i < (lists ? qMin(n, 12) : n); ++i) {
            QVariantMap a = m_albums.get((i + shift) % n);
            a.insert(QStringLiteral("kind"), kind);
            if (lists) {
                a.insert(QStringLiteral("title"), a.value(QStringLiteral("artist")));
                a.insert(QStringLiteral("name"), a.value(QStringLiteral("artist")));
                a.insert(QStringLiteral("path"), a.value(QStringLiteral("artist")));
            } else if (kind == QLatin1String("track")) {
                a.insert(QStringLiteral("album"), a.value(QStringLiteral("title")));
                a.insert(QStringLiteral("length"), QStringLiteral("3:%1").arg(10 + i % 50));
            } else if (kind == QLatin1String("artist")) {
                a.insert(QStringLiteral("title"), a.value(QStringLiteral("artist")));
            } else if (kind == QLatin1String("playlist")) {
                a.insert(QStringLiteral("subtitle"), a.value(QStringLiteral("artist")));
            }
            a.insert(QStringLiteral("tidal"), true);
            rows.append(a);
        }
        m->setRows(rows);
    } else if ((fresh || stale) && !m_mock) {
        QVariantMap a = args;
        a.insert(QStringLiteral("service"), service);
        a.insert(QStringLiteral("method"), method);
        a.insert(QStringLiteral("key"), key);
        emit commandRequested(QStringLiteral("shelf"), a);
    }
    return m;
}

void RoonController::shelfMore(const QString &service, const QString &method, const QVariantMap &args)
{
    const QString key = shelfKey(service, method, args);
    RowModel *m = m_shelves.value(key);
    if (!m || m_mock || m->count() >= m->total())
        return;
    // The source knows how many items it has fetched (rows wait for their objects).
    QVariantMap a = args;
    a.insert(QStringLiteral("service"), service);
    a.insert(QStringLiteral("method"), method);
    a.insert(QStringLiteral("key"), key);
    a.insert(QStringLiteral("more"), true);
    emit commandRequested(QStringLiteral("shelf"), a);
}

void RoonController::setArtBase(const QString &base)
{
    m_artBase = base;
    emit artBaseChanged();
}

void RoonController::setAlbum(const QVariantMap &album)
{
    m_album = album;
    emit albumChanged();
}

// Commands go to whichever source is attached; the mock just updates itself.
void RoonController::playPause()
{
    if (m_mock) {
        for (QVariant &z : m_zones) {
            QVariantMap m = z.toMap();
            if (m.value(QStringLiteral("id")).toString() == m_currentZoneId) {
                const bool playing = m.value(QStringLiteral("state")).toString() == QLatin1String("playing");
                m.insert(QStringLiteral("state"), playing ? QStringLiteral("paused") : QStringLiteral("playing"));
                z = m;
                setPlayback(position(), !playing);
            }
        }
        emit zonesChanged();
        emit currentZoneChanged();
        return;
    }
    emit commandRequested(QStringLiteral("playpause"), {});
}
void RoonController::next() { emit commandRequested(QStringLiteral("next"), {}); }
void RoonController::previous() { emit commandRequested(QStringLiteral("previous"), {}); }
void RoonController::stop() { emit commandRequested(QStringLiteral("stop"), {}); }
void RoonController::seek(int seconds)
{
    m_posAnchor = seconds;
    m_posClock.start();
    m_lyrics.seekTo(qint64(seconds) * 1000);
    emit positionChanged();
    if (m_mock)
        return;
    emit commandRequested(QStringLiteral("seek"), {{QStringLiteral("seconds"), double(seconds)}});
}
void RoonController::seekMs(qint64 ms)
{
    const qint64 clamped = qMax<qint64>(0, ms);
    const double seconds = clamped / 1000.0;
    m_posAnchor = seconds;
    m_posClock.start();
    m_lyrics.seekTo(clamped, clamped);
    emit positionChanged();
    if (m_mock)
        return;
    emit commandRequested(QStringLiteral("seek"), {{QStringLiteral("seconds"), seconds}});
}
void RoonController::setVolume(const QString &outputId, int value)
{
    emit commandRequested(QStringLiteral("volume"), {{QStringLiteral("output"), outputId}, {QStringLiteral("value"), value}});
}
void RoonController::toggleMute(const QString &outputId) { emit commandRequested(QStringLiteral("mute"), {{QStringLiteral("output"), outputId}}); }
// The mock answers like a Core would: the zone changes and every view follows it.
void RoonController::mockZoneField(const QString &field, const QVariant &value)
{
    for (QVariant &z : m_zones) {
        QVariantMap m = z.toMap();
        if (m.value(QStringLiteral("id")).toString() == m_currentZoneId) {
            m.insert(field, value);
            z = m;
        }
    }
    emit zonesChanged();
    emit currentZoneChanged();
}
void RoonController::setLoop(const QString &mode)
{
    if (m_mock)
        return mockZoneField(QStringLiteral("loop"), mode);
    emit commandRequested(QStringLiteral("loop"), {{QStringLiteral("mode"), mode}});
}
void RoonController::setShuffle(bool on)
{
    if (m_mock)
        return mockZoneField(QStringLiteral("shuffle"), on);
    emit commandRequested(QStringLiteral("shuffle"), {{QStringLiteral("on"), on}});
}
void RoonController::setRadio(bool on)
{
    if (m_mock)
        return mockZoneField(QStringLiteral("radio"), on);
    emit commandRequested(QStringLiteral("radio"), {{QStringLiteral("on"), on}});
}
void RoonController::zoneSetting(const QString &key, const QVariant &value)
{
    if (m_mock) {
        // As the Core answers: the zone's settings change and the dialog follows them.
        QVariantMap zs = m_zoneSettings;
        if (key == QLatin1String("sleep")) {
            const int minutes = value.toInt();
            zs.insert(QStringLiteral("sleepOn"), minutes > 0);
            zs.insert(QStringLiteral("sleepMinutes"), minutes);
            zs.insert(QStringLiteral("sleepUntil"), QDateTime::currentDateTime().addSecs(minutes * 60));
        } else {
            zs.insert(key, value);
        }
        setZoneSettings(zs);
        return;
    }
    emit commandRequested(QStringLiteral("zoneSetting"), {{QStringLiteral("key"), key}, {QStringLiteral("value"), value}});
}
void RoonController::removeQueueItem(const QString &id)
{
    if (m_mock) {
        QVariantList rows;
        for (int i = 0; i < m_queue.count(); ++i)
            if (m_queue.get(i).value(QStringLiteral("id")).toString() != id)
                rows.append(m_queue.get(i));
        m_queue.setRows(rows);
        return;
    }
    emit commandRequested(QStringLiteral("removeQueueItem"), {{QStringLiteral("id"), id}});
}
void RoonController::playAlbum(const QString &key, const QString &how)
{
    emit commandRequested(QStringLiteral("playAlbum"), {{QStringLiteral("key"), key}, {QStringLiteral("how"), how}});
}
// --- ⋯ menus ---
void RoonController::itemMenu(const QString &kind, const QString &oid, const QVariantMap &hint)
{
    QVariantMap m = hint;
    m.insert(QStringLiteral("kind"), kind);
    m.insert(QStringLiteral("oid"), oid);
    if (m_mock) {
        // Mock rows are library items: every entry shows, nothing goes anywhere.
        m.insert(QStringLiteral("inLibrary"), !hint.value(QStringLiteral("service")).toString().size());
        m.insert(QStringLiteral("hasLyrics"), true);
        m.insert(QStringLiteral("editable"), true);
        m.insert(QStringLiteral("deletable"), true);
        if (kind == QLatin1String("queue"))
            for (int i = 0; i < m_queue.count(); ++i)
                if (m_queue.get(i).value(QStringLiteral("id")).toString() == oid)
                    m.insert(QStringLiteral("current"), m_queue.get(i).value(QStringLiteral("current")));
        if (kind == QLatin1String("queueAll")) {
            int at = 0;
            for (int i = 0; i < m_queue.count(); ++i)
                if (m_queue.get(i).value(QStringLiteral("current")).toBool())
                    at = i;
            m.insert(QStringLiteral("title"), QStringLiteral("Queue"));
            m.insert(QStringLiteral("previous"), at);
            m.insert(QStringLiteral("upcoming"), m_queue.count() - at - 1);
        }
        setTrackMenu(m);
        return;
    }
    setTrackMenu(m);
    emit commandRequested(QStringLiteral("itemMenu"), {{QStringLiteral("kind"), kind}, {QStringLiteral("oid"), oid}, {QStringLiteral("hint"), hint}});
}

void RoonController::itemAction(const QString &kind, const QString &oid, const QString &action, const QVariantMap &args)
{
    if (m_mock) {
        if (kind == QLatin1String("queue") && action == QLatin1String("remove")) {
            QVariantList rows;
            for (int i = 0; i < m_queue.count(); ++i)
                if (m_queue.get(i).value(QStringLiteral("id")).toString() != oid)
                    rows.append(m_queue.get(i));
            m_queue.setRows(rows);
            return;
        }
        emit message(QStringLiteral("Mock data: %1 isn't sent anywhere.").arg(action));
        return;
    }
    emit commandRequested(QStringLiteral("itemAction"),
                          {{QStringLiteral("kind"), kind}, {QStringLiteral("oid"), oid}, {QStringLiteral("action"), action}, {QStringLiteral("args"), args}});
}

void RoonController::movePlaylistItem(const QString &item, const QString &onItem)
{
    if (item.isEmpty() || onItem.isEmpty() || item == onItem)
        return;
    emit commandRequested(QStringLiteral("movePlaylistItem"), {{QStringLiteral("item"), item}, {QStringLiteral("on"), onItem}});
}

void RoonController::removeListenLater(const QString &itemOid, const QString &kind, const QString &oid, const QString &title)
{
    emit commandRequested(QStringLiteral("removeListenLater"),
                          {{QStringLiteral("itemOid"), itemOid}, {QStringLiteral("kind"), kind}, {QStringLiteral("oid"), oid}, {QStringLiteral("title"), title}});
}

void RoonController::addRadioStation(const QString &name, const QString &url, const QString &description)
{
    if (url.trimmed().isEmpty())
        return;
    emit commandRequested(QStringLiteral("addRadioStation"),
                          {{QStringLiteral("name"), name.trimmed()}, {QStringLiteral("url"), url.trimmed()}, {QStringLiteral("description"), description.trimmed()}});
}

void RoonController::moveQueueItem(const QString &id, const QString &onId)
{
    if (!m_mock) {
        emit commandRequested(QStringLiteral("moveQueueItem"), {{QStringLiteral("id"), id}, {QStringLiteral("on"), onId}});
        return;
    }
    // Mock: the same plan the live queue uses, applied to the rows.
    QVariantList rows;
    int from = -1, to = -1, current = -1;
    for (int i = 0; i < m_queue.count(); ++i) {
        const QVariantMap r = m_queue.get(i);
        rows.append(r);
        if (r.value(QStringLiteral("id")).toString() == id)
            from = i;
        if (r.value(QStringLiteral("id")).toString() == onId)
            to = i;
        if (r.value(QStringLiteral("current")).toBool())
            current = i;
    }
    if (from < 0 || to < 0 || from == to || from == current)
        return;
    rows.move(from, to);
    for (int i = 0; i < rows.size(); ++i) {
        QVariantMap r = rows[i].toMap();
        if (r.value(QStringLiteral("current")).toBool())
            current = i;
    }
    for (int i = 0; i < rows.size(); ++i) {   // played = above the playing row, as the live queue computes it
        QVariantMap r = rows[i].toMap();
        r.insert(QStringLiteral("played"), i < current);
        rows[i] = r;
    }
    m_queue.setRows(rows);
}

void RoonController::playQueueFrom(const QString &id) { emit commandRequested(QStringLiteral("queueFrom"), {{QStringLiteral("id"), id}}); }

void RoonController::openAlbum(const QString &key, const QString &performer)
{
    if (!m_mock) {
        QVariantMap args{{QStringLiteral("key"), key}};
        if (!performer.isEmpty())
            args.insert(QStringLiteral("performer"), performer);
        emit commandRequested(QStringLiteral("openAlbum"), args);
        return;
    }
    for (int i = 0; i < m_albums.count(); ++i) {
        QVariantMap a = m_albums.get(i);
        if (a.value(QStringLiteral("key")).toString() != key)
            continue;
        QVariantList tracks;
        const QStringList names = {a.value(QStringLiteral("title")).toString(),
                                   a.value(QStringLiteral("title")).toString() + QStringLiteral(" (Instrumental)")};
        for (int t = 0; t < names.size(); ++t)
            tracks.append(QVariantMap{{QStringLiteral("number"), t + 1}, {QStringLiteral("title"), names[t]},
                                      {QStringLiteral("artist"), a.value(QStringLiteral("artist"))},
                                      {QStringLiteral("length"), 200 + t * 17}});
        // Track tag links ("Tags: …" under a track): the mock tags that hold this album.
        QVariantList trackTags;
        for (const QVariant &tv : std::as_const(m_mockTags)) {
            const QVariantMap tg = tv.toMap();
            for (const QVariant &iv : tg.value(QStringLiteral("items")).toList())
                if (iv.toMap().value(QStringLiteral("kind")) == QLatin1String("album") && iv.toMap().value(QStringLiteral("key")) == key)
                    trackTags.append(QVariantMap{{QStringLiteral("key"), tg.value(QStringLiteral("id"))}, {QStringLiteral("name"), tg.value(QStringLiteral("name"))}});
        }
        for (QVariant &tv : tracks) {
            QVariantMap tr = tv.toMap();
            tr.insert(QStringLiteral("tags"), trackTags);
            tv = tr;
        }
        a.insert(QStringLiteral("tracks"), tracks);
        a.insert(QStringLiteral("year"), 2024);
        setAlbum(a);
        return;
    }
}

void RoonController::search(const QString &terms)
{
    if (!m_mock) {
        emit commandRequested(QStringLiteral("search"), {{QStringLiteral("terms"), terms}});
        return;
    }
    // Mock: the mock albums and their artists, shaped like the live results page.
    if (terms.trimmed().isEmpty()) {
        setSearchView({});
        return;
    }
    QVariantList albums, artists;
    QSet<QString> seen;
    for (int i = 0; i < m_albums.count(); ++i) {
        const QVariantMap a = m_albums.get(i);
        const QString artist = a.value(QStringLiteral("artist")).toString();
        if (a.value(QStringLiteral("title")).toString().contains(terms, Qt::CaseInsensitive) || artist.contains(terms, Qt::CaseInsensitive)) {
            QVariantMap h = a;
            h.insert(QStringLiteral("kind"), QStringLiteral("album"));
            h.insert(QStringLiteral("subtitle"), artist);
            h.insert(QStringLiteral("lib"), true);
            h.insert(QStringLiteral("sources"), QStringList{QStringLiteral("library")});
            albums.append(h);
        }
        if (artist.contains(terms, Qt::CaseInsensitive) && !seen.contains(artist)) {
            seen.insert(artist);
            artists.append(QVariantMap{{QStringLiteral("kind"), QStringLiteral("artist")}, {QStringLiteral("key"), artist},
                                       {QStringLiteral("title"), artist}, {QStringLiteral("image"), a.value(QStringLiteral("image"))},
                                       {QStringLiteral("lib"), true}});
        }
    }
    QVariantMap top = !artists.isEmpty() ? artists.first().toMap() : !albums.isEmpty() ? albums.first().toMap() : QVariantMap();
    if (!top.isEmpty())
        top.insert(QStringLiteral("label"), artists.isEmpty() ? QStringLiteral("Album") : QStringLiteral("Artist"));
    setSearchView({{QStringLiteral("terms"), terms}, {QStringLiteral("state"), QStringLiteral("done")}, {QStringLiteral("top"), top},
                   {QStringLiteral("libTop"), top}, {QStringLiteral("artists"), artists}, {QStringLiteral("albums"), albums}});
}

// Recent searches. Live: the Core's list (LiveSource). Mock: an in-memory list, so ✕ and
// Clear can be exercised without touching a real Core.
void RoonController::loadRecentSearches()
{
    if (!m_mock)
        emit commandRequested(QStringLiteral("loadRecentSearches"), {});
}

void RoonController::addRecentSearch(const QVariantMap &item)
{
    if (!m_mock) {
        emit commandRequested(QStringLiteral("addRecentSearch"), item);
        return;
    }
    QVariantMap r = item;
    if (r.value(QStringLiteral("kind")).toString() == QLatin1String("query"))
        r = {{QStringLiteral("kind"), QStringLiteral("query")}, {QStringLiteral("title"), item.value(QStringLiteral("title")).toString().trimmed()}};
    // Roon's list holds each query / object once, newest first.
    QVariantList list{r};
    for (const QVariant &v : m_recentSearches) {
        const QVariantMap o = v.toMap();
        if (o.value(QStringLiteral("kind")) == r.value(QStringLiteral("kind")) && o.value(QStringLiteral("title")) == r.value(QStringLiteral("title"))
            && o.value(QStringLiteral("key")) == r.value(QStringLiteral("key")))
            continue;
        list.append(o);
    }
    static int next = 100;
    QVariantMap first = list.first().toMap();
    first.insert(QStringLiteral("id"), QStringLiteral("m%1").arg(next++));
    if (first.value(QStringLiteral("kind")) != QLatin1String("query") && first.value(QStringLiteral("label")).toString().isEmpty())
        first.insert(QStringLiteral("label"), first.value(QStringLiteral("kind")).toString() == QLatin1String("artist") ? QStringLiteral("Artist") : QStringLiteral("Album"));
    list.first() = first;
    setRecentSearches(list);
}

void RoonController::removeRecentSearch(const QString &id)
{
    if (!m_mock) {
        emit commandRequested(QStringLiteral("removeRecentSearch"), {{QStringLiteral("id"), id}});
        return;
    }
    QVariantList list;
    for (const QVariant &v : m_recentSearches)
        if (v.toMap().value(QStringLiteral("id")).toString() != id)
            list.append(v);
    setRecentSearches(list);
}

void RoonController::clearRecentSearches()
{
    if (!m_mock) {
        emit commandRequested(QStringLiteral("clearRecentSearches"), {});
        return;
    }
    setRecentSearches({});
}

// --- folders ---------------------------------------------------------------------------

namespace {
// Roon's folder table defaults (her Roon: #, Name, Length, Album Artist, Album, Format, Date Added, Size).
const QStringList kFolderDefaultColumns{QStringLiteral("TrackNumber"), QStringLiteral("Name"), QStringLiteral("TrackLength"),
                                        QStringLiteral("AlbumPerformedBy"), QStringLiteral("AlbumTitle"), QStringLiteral("Format"),
                                        QStringLiteral("DateAdded"), QStringLiteral("Size")};
}

QVariantMap RoonController::folderView() const
{
    const QVariant r = remoteSetting("folderView");
    if (r.isValid()) {
        QVariantMap m = r.toMap();
        m.insert(QStringLiteral("columns"), m.value(QStringLiteral("columns")).toStringList());
        m.insert(QStringLiteral("defaultColumns"), kFolderDefaultColumns);
        return m;
    }
    QSettings s;
    QStringList columns = s.value(QStringLiteral("ui/folderColumns")).toStringList();
    if (columns.isEmpty())
        columns = kFolderDefaultColumns;
    return {{QStringLiteral("columns"), columns},
            {QStringLiteral("defaultColumns"), kFolderDefaultColumns},
            {QStringLiteral("sort"), s.value(QStringLiteral("ui/folderSort"), 1).toInt()},           // Name
            {QStringLiteral("direction"), s.value(QStringLiteral("ui/folderDirection"), 1).toInt()}}; // Ascending
}

void RoonController::setFolderView(const QVariantMap &v)
{
    if (m_remoteMode && m_remoteLive) {
        // A patch: loomd merges it, stores it and reruns the rows when the order changes.
        QVariantMap merged = folderView();
        for (const QString &k : {QStringLiteral("columns"), QStringLiteral("sort"), QStringLiteral("direction")})
            if (v.contains(k))
                merged.insert(k, v.value(k));
        forwardSetting(QStringLiteral("folderView"), v, merged);
        return;
    }
    QSettings s;
    const QVariantMap old = folderView();
    if (v.contains(QStringLiteral("columns")))
        s.setValue(QStringLiteral("ui/folderColumns"), v.value(QStringLiteral("columns")).toStringList());
    if (v.contains(QStringLiteral("sort")))
        s.setValue(QStringLiteral("ui/folderSort"), qBound(0, v.value(QStringLiteral("sort")).toInt(), 13));
    if (v.contains(QStringLiteral("direction")))
        s.setValue(QStringLiteral("ui/folderDirection"), qBound(0, v.value(QStringLiteral("direction")).toInt(), 2));
    emit folderViewChanged();
    const QVariantMap now = folderView();
    // Only a new order needs the rows again; hiding a column is the page's business.
    if (now.value(QStringLiteral("sort")) == old.value(QStringLiteral("sort")) && now.value(QStringLiteral("direction")) == old.value(QStringLiteral("direction")))
        return;
    if (m_mock)
        mockShowFolder();
    else
        emit commandRequested(QStringLiteral("folderView"), now);
}

void RoonController::openFolder(const QString &location, const QString &path, const QString &filter)
{
    if (!m_mock) {
        emit commandRequested(QStringLiteral("openFolder"), {{QStringLiteral("location"), location}, {QStringLiteral("path"), path},
                                                            {QStringLiteral("filter"), filter}});
        return;
    }
    m_folderInfo = {{QStringLiteral("location"), location}, {QStringLiteral("path"), path}, {QStringLiteral("filter"), filter}};
    mockShowFolder();
}

void RoonController::playFolder(const QString &how)
{
    emit commandRequested(QStringLiteral("playFolder"), {{QStringLiteral("how"), how}});
}

void RoonController::favoriteFolder(bool on)
{
    if (!m_mock) {
        emit commandRequested(QStringLiteral("favoriteFolder"), {{QStringLiteral("on"), on}});
        return;
    }
    const QString path = m_folderInfo.value(QStringLiteral("path")).toString();
    if (on)
        m_mockFavoriteFolders.insert(path);
    else
        m_mockFavoriteFolders.remove(path);
    m_folderInfo.insert(QStringLiteral("favorite"), on);
    emit folderInfoChanged();
    mockFolderToplevel();
}

// Mock storage "Music": <album artist>/<album>/<two tracks, a cover scan, a skipped file>.
namespace {
const QString kMockLocation = QStringLiteral("6d6f636b6d75736963000000000000ff");
QString mockSize(qint64 bytes) { return QStringLiteral("%1 MB").arg(QString::number(double(bytes) / 1e6, 'f', 1)); }
QString mockDate(int daysAgo) { return QLocale().toString(QDate(2026, 11, 20).addDays(-daysAgo), QLocale::ShortFormat); }
}

QVariantList RoonController::mockFolderChildren(const QString &path) const
{
    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QVariantList out;
    QStringList artists;
    for (int i = 0; i < m_albums.count(); ++i) {
        const QString a = m_albums.get(i).value(QStringLiteral("artist")).toString();
        if (!a.isEmpty() && !artists.contains(a))
            artists << a;
    }
    auto albumsOf = [this](const QString &artist) {
        QList<QVariantMap> out;
        for (int i = 0; i < m_albums.count(); ++i)
            if (m_albums.get(i).value(QStringLiteral("artist")).toString() == artist)
                out << m_albums.get(i);
        return out;
    };
    auto folder = [](const QString &name, const QString &path, int tracks, qint64 bytes, const QString &image, int age) {
        return QVariantMap{{QStringLiteral("key"), path}, {QStringLiteral("kind"), QStringLiteral("folder")}, {QStringLiteral("title"), name},
                           {QStringLiteral("name"), name}, {QStringLiteral("subtitle"), tracks == 1 ? QStringLiteral("1 track") : QStringLiteral("%1 tracks").arg(tracks)},
                           {QStringLiteral("trailing"), mockSize(bytes)}, {QStringLiteral("size"), mockSize(bytes)}, {QStringLiteral("_bytes"), bytes},
                           {QStringLiteral("added"), mockDate(age)}, {QStringLiteral("modified"), mockDate(age)}, {QStringLiteral("_age"), age},
                           {QStringLiteral("image"), image}, {QStringLiteral("location"), kMockLocation}, {QStringLiteral("path"), path}};
    };
    if (parts.isEmpty()) {
        for (int i = 0; i < artists.size(); ++i) {
            const auto albums = albumsOf(artists[i]);
            out.append(folder(artists[i], artists[i], int(albums.size()) * 2, qint64(albums.size()) * 61'400'000, QString(), 30 + i * 11));
        }
        return out;
    }
    if (!artists.contains(parts[0]))
        return {};
    const auto albums = albumsOf(parts[0]);
    if (parts.size() == 1) {
        for (int i = 0; i < albums.size(); ++i) {
            const QString t = albums[i].value(QStringLiteral("title")).toString();
            out.append(folder(t, parts[0] + QLatin1Char('/') + t, 2, 61'400'000, albums[i].value(QStringLiteral("image")).toString(), 30 + i * 7));
        }
        return out;
    }
    for (const QVariantMap &a : albums) {
        const QString title = a.value(QStringLiteral("title")).toString();
        if (parts.size() != 2 || title != parts[1])
            continue;
        const QString dir = parts[0] + QLatin1Char('/') + title;
        const QStringList names{title, title + QStringLiteral(" (Instrumental)")};
        for (int t = 0; t < names.size(); ++t) {
            const QString file = QStringLiteral("%1 %2.flac").arg(t + 1, 2, 10, QLatin1Char('0')).arg(names[t]);
            const qint64 bytes = 30'100'000 + t * 1'200'000;
            out.append(QVariantMap{{QStringLiteral("key"), dir + QLatin1Char('/') + file}, {QStringLiteral("kind"), QStringLiteral("track")},
                                   {QStringLiteral("title"), names[t]}, {QStringLiteral("name"), file}, {QStringLiteral("number"), QString::number(t + 1)},
                                   {QStringLiteral("length"), QStringLiteral("3:%1").arg(20 + t * 17)}, {QStringLiteral("_length"), 200 + t * 17},
                                   {QStringLiteral("albumArtist"), parts[0]}, {QStringLiteral("artist"), parts[0]}, {QStringLiteral("album"), title},
                                   {QStringLiteral("format"), a.value(QStringLiteral("format"), QStringLiteral("FLAC 44.1kHz 16bit"))},
                                   {QStringLiteral("date"), QStringLiteral("2024")}, {QStringLiteral("added"), mockDate(30)}, {QStringLiteral("modified"), mockDate(30)},
                                   {QStringLiteral("_age"), 30}, {QStringLiteral("size"), mockSize(bytes)}, {QStringLiteral("_bytes"), bytes},
                                   {QStringLiteral("plays"), t == 0 ? QStringLiteral("3") : QString()}, {QStringLiteral("lastPlayed"), t == 0 ? mockDate(2) : QString()},
                                   {QStringLiteral("trailing"), QStringLiteral("3:%1").arg(20 + t * 17)}, {QStringLiteral("location"), kMockLocation},
                                   {QStringLiteral("path"), dir + QLatin1Char('/') + file}});
        }
        // An AuxFile (scan) and a SkippedFileFolderItem: listed, nothing to open or play.
        out.append(QVariantMap{{QStringLiteral("key"), dir + QStringLiteral("/scan.pdf")}, {QStringLiteral("kind"), QStringLiteral("file")},
                               {QStringLiteral("title"), QStringLiteral("scan.pdf")}, {QStringLiteral("name"), QStringLiteral("scan.pdf")},
                               {QStringLiteral("size"), mockSize(4'200'000)}, {QStringLiteral("_bytes"), 4'200'000}, {QStringLiteral("added"), mockDate(30)},
                               {QStringLiteral("modified"), mockDate(30)}, {QStringLiteral("_age"), 30}, {QStringLiteral("location"), kMockLocation},
                               {QStringLiteral("path"), dir + QStringLiteral("/scan.pdf")}});
        out.append(QVariantMap{{QStringLiteral("key"), dir + QStringLiteral("/desktop.ini")}, {QStringLiteral("kind"), QStringLiteral("skipped")},
                               {QStringLiteral("title"), QStringLiteral("desktop.ini")}, {QStringLiteral("name"), QStringLiteral("desktop.ini")},
                               {QStringLiteral("subtitle"), QStringLiteral("Not imported: Not an audio file")},
                               {QStringLiteral("size"), QStringLiteral("1 KB")}, {QStringLiteral("_bytes"), 1000}, {QStringLiteral("added"), mockDate(30)},
                               {QStringLiteral("modified"), mockDate(30)}, {QStringLiteral("_age"), 30}, {QStringLiteral("location"), kMockLocation},
                               {QStringLiteral("path"), dir + QStringLiteral("/desktop.ini")}});
        return out;
    }
    return {};
}

void RoonController::mockFolderToplevel()
{
    int tracks = 0;
    for (const QVariant &v : mockFolderChildren(QString()))
        tracks += v.toMap().value(QStringLiteral("subtitle")).toString().section(QLatin1Char(' '), 0, 0).toInt();
    const QString core = m_cores.isEmpty() ? QStringLiteral("Roon Core") : m_cores.first().toMap().value(QStringLiteral("name")).toString();
    listModel(QStringLiteral("folderRoots"))->setRows({QVariantMap{
        {QStringLiteral("key"), kMockLocation}, {QStringLiteral("kind"), QStringLiteral("folder")}, {QStringLiteral("title"), QStringLiteral("Music")},
        {QStringLiteral("subtitle"), core + QStringLiteral(" › / › Music")}, {QStringLiteral("trailing"), QStringLiteral("%1 tracks").arg(tracks)},
        {QStringLiteral("location"), kMockLocation}, {QStringLiteral("path"), QString()}}});
    QVariantList favs;
    for (const QString &path : m_mockFavoriteFolders) {
        // A hearted storage root is listed as itself (it isn't anyone's child).
        if (path.isEmpty()) {
            QVariantMap r = listModel(QStringLiteral("folderRoots"))->get(0);
            r.insert(QStringLiteral("key"), kMockLocation + QStringLiteral("/"));
            favs.append(r);
            continue;
        }
        const QString parent = path.section(QLatin1Char('/'), 0, -2);
        for (const QVariant &v : mockFolderChildren(path.contains(QLatin1Char('/')) ? parent : QString())) {
            QVariantMap r = v.toMap();
            if (r.value(QStringLiteral("path")).toString() != path)
                continue;
            r.insert(QStringLiteral("subtitle"), core + QStringLiteral(" › / › Music › ") + QString(path).replace(QLatin1Char('/'), QStringLiteral(" › ")));
            r.insert(QStringLiteral("trailing"), r.value(QStringLiteral("subtitle")).toString().isEmpty() ? QString() : r.value(QStringLiteral("trailing")));
            favs.append(r);
        }
    }
    listModel(QStringLiteral("folderFavorites"))->setRows(favs);
    setFoldersStatus(QStringLiteral("ready"));
}

void RoonController::mockShowFolder()
{
    const QString location = m_folderInfo.value(QStringLiteral("location")).toString();
    const QString path = m_folderInfo.value(QStringLiteral("path")).toString();
    const QString filter = m_folderInfo.value(QStringLiteral("filter")).toString().trimmed();
    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QVariantList crumbs{QVariantMap{{QStringLiteral("name"), QStringLiteral("Music")}, {QStringLiteral("path"), QString()}}};
    for (int i = 0; i < parts.size(); ++i)
        crumbs.append(QVariantMap{{QStringLiteral("name"), parts[i]}, {QStringLiteral("path"), parts.mid(0, i + 1).join(QLatin1Char('/'))}});
    QVariantMap info{{QStringLiteral("location"), location}, {QStringLiteral("path"), path}, {QStringLiteral("filter"), filter},
                     {QStringLiteral("crumbs"), crumbs}, {QStringLiteral("title"), parts.isEmpty() ? QStringLiteral("Music") : parts.last()}};
    QVariantList rows = location == kMockLocation ? mockFolderChildren(path) : QVariantList();
    if (rows.isEmpty()) {
        info.insert(QStringLiteral("error"), QStringLiteral("This folder is no longer available."));
        m_folderInfo = info;
        emit folderInfoChanged();
        m_mockFolderItems->setRows({});
        return;
    }
    int tracks = 0;
    qint64 bytes = 0;
    QString image;
    for (const QVariant &v : rows) {
        const QVariantMap r = v.toMap();
        bytes += r.value(QStringLiteral("_bytes")).toLongLong();
        tracks += r.value(QStringLiteral("kind")) == QLatin1String("track") ? 1 : r.value(QStringLiteral("subtitle")).toString().section(QLatin1Char(' '), 0, 0).toInt();
    }
    if (parts.size() == 2)
        for (int i = 0; i < m_albums.count(); ++i)
            if (m_albums.get(i).value(QStringLiteral("title")).toString() == parts[1])
                image = m_albums.get(i).value(QStringLiteral("image")).toString();
    info.insert(QStringLiteral("subtitle"), QStringLiteral("%1 tracks · %2").arg(tracks).arg(mockSize(bytes)));
    info.insert(QStringLiteral("image"), image);
    info.insert(QStringLiteral("favorite"), m_mockFavoriteFolders.contains(path));
    m_folderInfo = info;
    emit folderInfoChanged();

    if (!filter.isEmpty()) {
        QVariantList kept;
        for (const QVariant &v : rows)
            if (v.toMap().value(QStringLiteral("name")).toString().contains(filter, Qt::CaseInsensitive))
                kept.append(v);
        rows = kept;
    }
    // The Core's comparers (ComparerFactory.CreateFolderItemComparer), client-side for the mock.
    const QVariantMap view = folderView();
    const int sort = view.value(QStringLiteral("sort")).toInt();
    const int dir = view.value(QStringLiteral("direction")).toInt();
    const bool descByDefault = sort == 9 || sort == 10 || sort == 12 || sort == 13;
    const bool asc = dir == 1 || (dir == 0 && !descByDefault);
    static const QHash<int, QString> keys{{0, QStringLiteral("number")}, {1, QStringLiteral("name")}, {2, QStringLiteral("_length")},
                                          {3, QStringLiteral("albumArtist")}, {4, QStringLiteral("artist")}, {5, QStringLiteral("composer")},
                                          {6, QStringLiteral("album")}, {7, QStringLiteral("format")}, {8, QStringLiteral("date")},
                                          {9, QStringLiteral("_age")}, {10, QStringLiteral("_age")}, {11, QStringLiteral("_bytes")},
                                          {12, QStringLiteral("plays")}, {13, QStringLiteral("lastPlayed")}};
    const QString key = keys.value(sort, QStringLiteral("name"));
    QCollator coll;
    coll.setNumericMode(true);
    std::stable_sort(rows.begin(), rows.end(), [&](const QVariant &a, const QVariant &b) {
        const QVariant x = a.toMap().value(key), y = b.toMap().value(key);
        int c;
        if (key == QLatin1String("_age"))
            c = y.toInt() - x.toInt();   // older first when ascending
        else if (x.typeId() == QMetaType::QString || y.typeId() == QMetaType::QString)
            c = coll.compare(x.toString(), y.toString());
        else
            c = x.toLongLong() < y.toLongLong() ? -1 : x.toLongLong() > y.toLongLong() ? 1 : 0;
        return asc ? c < 0 : c > 0;
    });
    m_mockFolderItems->setRows(rows);
}

// --- mock -----------------------------------------------------------------------------

void RoonController::loadMock()
{
    m_mock = true;
    m_mockFolderItems = new RowModel({QStringLiteral("key"), QStringLiteral("oid"), QStringLiteral("kind"), QStringLiteral("title"),
                                      QStringLiteral("subtitle"), QStringLiteral("image"), QStringLiteral("trailing"), QStringLiteral("location"),
                                      QStringLiteral("path"), QStringLiteral("number"), QStringLiteral("name"), QStringLiteral("length"),
                                      QStringLiteral("albumArtist"), QStringLiteral("artist"), QStringLiteral("composer"), QStringLiteral("album"),
                                      QStringLiteral("format"), QStringLiteral("date"), QStringLiteral("added"), QStringLiteral("modified"),
                                      QStringLiteral("size"), QStringLiteral("plays"), QStringLiteral("lastPlayed"), QStringLiteral("trackKey")}, this);
    setLibraryModel(QStringLiteral("folderItems"), m_mockFolderItems);
    QVariantList albums;
    QString mockPath = qEnvironmentVariable("LOOM_MOCK");
    if (mockPath.isEmpty())
        mockPath = qEnvironmentVariable("DUXROON_MOCK");
    QFile f(mockPath);
    int total = 0;
    QJsonObject root;
    if (f.open(QIODevice::ReadOnly)) {
        root = QJsonDocument::fromJson(f.readAll()).object();
        total = root.value(QStringLiteral("total")).toInt();
        for (const QJsonValue &v : root.value(QStringLiteral("albums")).toArray())
            albums.append(v.toObject().toVariantMap());
    }
    if (albums.isEmpty()) {
        // Shipped placeholder: no real titles in the repo.
        for (int i = 1; i <= 24; ++i)
            albums.append(QVariantMap{{QStringLiteral("key"), QString::number(i)},
                                      {QStringLiteral("title"), QStringLiteral("Album %1").arg(i)},
                                      {QStringLiteral("artist"), QStringLiteral("Artist %1").arg((i % 7) + 1)},
                                      {QStringLiteral("format"), QStringLiteral("FLAC 44/16")}});
        total = 24;
    }
    m_albums.setRows(albums);
    m_albums.setTotal(total);
    m_recent.setRows(albums.mid(0, 12));
    // RECENT on the empty search page: two queries and an opened album, newest first.
    if (!albums.isEmpty()) {
        const QVariantMap a = albums.first().toMap();
        m_recentSearches = {QVariantMap{{QStringLiteral("id"), QStringLiteral("m1")}, {QStringLiteral("kind"), QStringLiteral("query")},
                                        {QStringLiteral("title"), a.value(QStringLiteral("artist"))}},
                            QVariantMap{{QStringLiteral("id"), QStringLiteral("m2")}, {QStringLiteral("kind"), QStringLiteral("album")},
                                        {QStringLiteral("key"), a.value(QStringLiteral("key"))}, {QStringLiteral("title"), a.value(QStringLiteral("title"))},
                                        {QStringLiteral("subtitle"), a.value(QStringLiteral("artist"))}, {QStringLiteral("label"), QStringLiteral("Album")},
                                        {QStringLiteral("image"), a.value(QStringLiteral("image"))}},
                            QVariantMap{{QStringLiteral("id"), QStringLiteral("m3")}, {QStringLiteral("kind"), QStringLiteral("query")},
                                        {QStringLiteral("title"), QStringLiteral("kessoku band")}}};
        emit recentSearchesChanged();
    }

    QVariantList picks;
    for (int i = 0; i + 4 <= albums.size() && picks.size() < 4; i += 4) {
        QVariantList images;
        for (int j = i; j < i + 4; ++j)
            images.append(albums[j].toMap().value(QStringLiteral("image")));
        picks.append(QVariantMap{{QStringLiteral("key"), QString::number(i)},
                                 {QStringLiteral("reason"), QStringLiteral("Because you played %1").arg(albums[i].toMap().value(QStringLiteral("artist")).toString())},
                                 {QStringLiteral("title"), albums[i + 1].toMap().value(QStringLiteral("artist"))},
                                 {QStringLiteral("images"), images}});
    }
    m_dailyPicks.setRows(picks);

    QVariantList artists;
    QSet<QString> seen;
    for (const QVariant &v : albums) {
        const QVariantMap a = v.toMap();
        const QString name = a.value(QStringLiteral("artist")).toString();
        if (seen.contains(name))
            continue;
        seen.insert(name);
        artists.append(QVariantMap{{QStringLiteral("key"), name}, {QStringLiteral("name"), name},
                                   {QStringLiteral("image"), a.value(QStringLiteral("image"))}});
    }
    m_artists.setRows(artists);

    QVariantList queue;
    for (int i = 0; i < qMin<qsizetype>(albums.size(), 10); ++i) {
        const QVariantMap a = albums[i].toMap();
        queue.append(QVariantMap{{QStringLiteral("id"), QString::number(i)}, {QStringLiteral("title"), a.value(QStringLiteral("title"))},
                                 {QStringLiteral("artist"), a.value(QStringLiteral("artist"))}, {QStringLiteral("image"), a.value(QStringLiteral("image"))},
                                 {QStringLiteral("length"), 180 + i * 23}, {QStringLiteral("played"), i < 2},
                                 {QStringLiteral("current"), i == 2}, {QStringLiteral("fromRadio"), i >= 7},
                                 {QStringLiteral("trackOid"), QString::number(i)},
                                 {QStringLiteral("addedBy"), i >= 7 ? QString() : QStringLiteral("Noa Himesaka")}});
    }
    m_queue.setRows(queue);

    // Mock playlists differ in every sort field, so each sort gives a different order:
    // name, track count, length (seconds) and days since modified.
    QVariantList playlists;
    struct MockPl { const char *name; bool smart; int tracks, length, daysAgo; };
    const MockPl pl[] = {{"Late night", false, 12, 2950, 3}, {"Hi-res only", true, 48, 9100, 30},
                         {"Vocaloid", false, 181, 40363, 1}, {"Unplayed this year", true, 7, 41000, 12},
                         {"ドライブ用", false, 64, 15300, 60}};
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (const MockPl &p : pl) {
        const QString oid = QString::number(++m_mockPlaylistOid);
        const QString name = QString::fromUtf8(p.name);
        playlists.append(QVariantMap{{QStringLiteral("key"), oid}, {QStringLiteral("oid"), oid}, {QStringLiteral("title"), name},
                                     {QStringLiteral("sortKey"), name.toLower()}, {QStringLiteral("smart"), p.smart}, {QStringLiteral("image"), QString()},
                                     {QStringLiteral("tracks"), p.tracks}, {QStringLiteral("length"), p.length},
                                     {QStringLiteral("modified"), now - qint64(p.daysAgo) * 86400000},
                                     {QStringLiteral("subtitle"), playlistSubtitle(p.tracks, p.length)},
                                     {QStringLiteral("deletable"), true}, {QStringLiteral("editable"), !p.smart}});
    }
    setPlaylistRows(playlists);
    setPlaylistFolders({
        QVariantMap{{QStringLiteral("id"), QStringLiteral("tidal")}, {QStringLiteral("name"), QStringLiteral("TIDAL")},
                    {QStringLiteral("folderType"), 5}, {QStringLiteral("count"), 0}, {QStringLiteral("parentId"), QString()},
                    {QStringLiteral("custom"), false}, {QStringLiteral("tidal"), true}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("favs")}, {QStringLiteral("name"), QStringLiteral("Anime & Game")},
                    {QStringLiteral("folderType"), 0}, {QStringLiteral("count"), 2}, {QStringLiteral("parentId"), QString()},
                    {QStringLiteral("custom"), true}, {QStringLiteral("tidal"), false}},
    });
    setPlaylistInfo({
        {QStringLiteral("oid"), QStringLiteral("1003")},
        {QStringLiteral("title"), QStringLiteral("Vocaloid")},
        {QStringLiteral("subtitle"), QStringLiteral("181 tracks, 12 hours")},
        {QStringLiteral("tracks"), 181},
        {QStringLiteral("length"), 40363},
        {QStringLiteral("editable"), true},
        {QStringLiteral("smart"), false},
    });

    QVariantMap np = albums.size() > 2 ? albums[2].toMap() : QVariantMap();
    const QVariantMap mockNp = root.value(QStringLiteral("nowPlaying")).toObject().toVariantMap();
    if (!mockNp.isEmpty())
        np = mockNp;
    // Zone and Core names come from the mock file when it has them (local only).
    const QJsonArray zoneNames = root.value(QStringLiteral("zones")).toArray();
    const QString zone1 = zoneNames.size() > 0 ? zoneNames[0].toString() : QStringLiteral("Living Room");
    const QString zone2 = zoneNames.size() > 1 ? zoneNames[1].toString() : QStringLiteral("This Computer");
    m_artBase = root.value(QStringLiteral("artBase")).toString();
    emit artBaseChanged();
    setListenLaterPrefs({{QStringLiteral("loaded"), true}, {QStringLiteral("duration"), 1800}, {QStringLiteral("percent"), 0.25}});
    setDisplays({
        QVariantMap{{QStringLiteral("oid"), QStringLiteral("d1")}, {QStringLiteral("name"), QStringLiteral("Dux Modular Shell")},
                    {QStringLiteral("type"), QStringLiteral("Web display")}, {QStringLiteral("enabled"), true},
                    {QStringLiteral("activeOnCurrent"), true}, {QStringLiteral("activeZoneName"), zone1}},
        QVariantMap{{QStringLiteral("oid"), QStringLiteral("d2")}, {QStringLiteral("name"), QStringLiteral("Living Room TV")},
                    {QStringLiteral("type"), QStringLiteral("Chromecast")}, {QStringLiteral("enabled"), true},
                    {QStringLiteral("activeOnCurrent"), false}, {QStringLiteral("activeZoneName"), QString()}},
    });
    setExtensions({
        QVariantMap{{QStringLiteral("oid"), QStringLiteral("ext1")}, {QStringLiteral("extensionId"), QStringLiteral("codes.noa.loom")},
                    {QStringLiteral("name"), QStringLiteral("Loom")}, {QStringLiteral("version"), QStringLiteral("0.1.0")},
                    {QStringLiteral("publisher"), QStringLiteral("noas-slopware")}, {QStringLiteral("status"), QStringLiteral("Connected")},
                    {QStringLiteral("statusIsError"), false}, {QStringLiteral("isEnabled"), true}, {QStringLiteral("isIncompatible"), false},
                    {QStringLiteral("needsPairing"), false}, {QStringLiteral("needsAuthorization"), false}, {QStringLiteral("ipAddress"), QStringLiteral("192.168.0.10")}},
        QVariantMap{{QStringLiteral("oid"), QStringLiteral("ext2")}, {QStringLiteral("extensionId"), QStringLiteral("codes.noa.dms-roon")},
                    {QStringLiteral("name"), QStringLiteral("DMS Roon")}, {QStringLiteral("version"), QStringLiteral("1.0.0")},
                    {QStringLiteral("publisher"), QStringLiteral("Noa Himesaka")}, {QStringLiteral("status"), QString()},
                    {QStringLiteral("statusIsError"), false}, {QStringLiteral("isEnabled"), false}, {QStringLiteral("isIncompatible"), false},
                    {QStringLiteral("needsPairing"), false}, {QStringLiteral("needsAuthorization"), true}, {QStringLiteral("ipAddress"), QStringLiteral("192.168.0.10")}},
    });
    setExtensionAuthorizations({
        QVariantMap{{QStringLiteral("oid"), QStringLiteral("auth1")}, {QStringLiteral("extensionId"), QStringLiteral("codes.noa.loom")},
                    {QStringLiteral("name"), QStringLiteral("Loom")}, {QStringLiteral("version"), QStringLiteral("0.1.0")},
                    {QStringLiteral("publisher"), QStringLiteral("noas-slopware")}, {QStringLiteral("lastIp"), QStringLiteral("192.168.0.10")},
                    {QStringLiteral("connected"), true}},
        QVariantMap{{QStringLiteral("oid"), QStringLiteral("auth2")}, {QStringLiteral("extensionId"), QStringLiteral("codes.noa.dms-roon")},
                    {QStringLiteral("name"), QStringLiteral("DMS Roon")}, {QStringLiteral("version"), QStringLiteral("1.0.0")},
                    {QStringLiteral("publisher"), QStringLiteral("Noa Himesaka")}, {QStringLiteral("lastIp"), QStringLiteral("192.168.0.10")},
                    {QStringLiteral("connected"), false}},
    });
    setRaatEndpoint({
        {QStringLiteral("compiled"), true},
        {QStringLiteral("hasPipeWire"), true},
        {QStringLiteral("hasRaatflector"), true},
        {QStringLiteral("enabled"), false},
        {QStringLiteral("running"), false},
        {QStringLiteral("backend"), QStringLiteral("pipewire")},
        {QStringLiteral("name"), QString()},
        {QStringLiteral("effectiveName"), QStringLiteral("Loom (mock)")},
        {QStringLiteral("raatflectorServer"), QString()},
        {QStringLiteral("raatflectorToken"), QString()},
        {QStringLiteral("managerPort"), 0},
        {QStringLiteral("soodPort"), 0},
        {QStringLiteral("uniqueId"), QString()},
        {QStringLiteral("error"), QString()},
    });
    setAudioDevices({
        QVariantMap{
            {QStringLiteral("host"), QStringLiteral("Gustard-R26")},
            {QStringLiteral("ip"), QStringLiteral("192.168.0.138")},
            {QStringLiteral("version"), QStringLiteral("1.1.38")},
            {QStringLiteral("devices"), QVariantList{
                QVariantMap{{QStringLiteral("oid"), QStringLiteral("dev1")}, {QStringLiteral("deviceType"), QStringLiteral("RaatServerAudioDevice")},
                            {QStringLiteral("name"), QStringLiteral("Gustard USB Audio 2.0")}, {QStringLiteral("kind"), QStringLiteral("alsa")},
                            {QStringLiteral("status"), QStringLiteral("Enabled")}, {QStringLiteral("enabled"), true}, {QStringLiteral("hasZone"), true},
                            {QStringLiteral("zoneName"), zone1}, {QStringLiteral("zoneId"), QStringLiteral("z1")}, {QStringLiteral("zoneOid"), QStringLiteral("zo1")}},
            }},
        },
        QVariantMap{
            {QStringLiteral("host"), QStringLiteral("Oomuro-ke")},
            {QStringLiteral("ip"), QStringLiteral("192.168.0.128")},
            {QStringLiteral("version"), QStringLiteral("1.1.38")},
            {QStringLiteral("devices"), QVariantList{
                QVariantMap{{QStringLiteral("oid"), QStringLiteral("dev2")}, {QStringLiteral("deviceType"), QStringLiteral("RaatServerAudioDevice")},
                            {QStringLiteral("name"), QStringLiteral("HD-Audio Generic")}, {QStringLiteral("kind"), QStringLiteral("alsa")},
                            {QStringLiteral("status"), QStringLiteral("Disabled")}, {QStringLiteral("enabled"), false}, {QStringLiteral("hasZone"), false},
                            {QStringLiteral("zoneName"), QString()}, {QStringLiteral("zoneId"), QString()}, {QStringLiteral("zoneOid"), QString()}},
            }},
        },
    });
    setZoneDsp({
        {QStringLiteral("supported"), true}, {QStringLiteral("loading"), false}, {QStringLiteral("enabled"), true},
        {QStringLiteral("activePreset"), QStringLiteral("Headphones")},
        {QStringLiteral("presets"), QVariantList{
            QVariantMap{{QStringLiteral("oid"), QStringLiteral("p1")}, {QStringLiteral("name"), QStringLiteral("Headphones")}},
            QVariantMap{{QStringLiteral("oid"), QStringLiteral("p2")}, {QStringLiteral("name"), QStringLiteral("Flat")}},
        }},
        {QStringLiteral("items"), QVariantList{
            QVariantMap{{QStringLiteral("oid"), QStringLiteral("i1")}, {QStringLiteral("name"), QStringLiteral("Headroom management")}, {QStringLiteral("enabled"), true}, {QStringLiteral("canToggle"), true}},
            QVariantMap{{QStringLiteral("oid"), QStringLiteral("i2")}, {QStringLiteral("name"), QStringLiteral("Parametric EQ")}, {QStringLiteral("enabled"), true}, {QStringLiteral("canToggle"), true}},
            QVariantMap{{QStringLiteral("oid"), QStringLiteral("i3")}, {QStringLiteral("name"), QStringLiteral("Sample rate conversion")}, {QStringLiteral("enabled"), false}, {QStringLiteral("canToggle"), true}},
        }},
        {QStringLiteral("signalPath"), QVariantMap{
            {QStringLiteral("quality"), QStringLiteral("Enhanced")},
            {QStringLiteral("processingSpeed"), 48.2},
            {QStringLiteral("steps"), QVariantList{
                QVariantMap{{QStringLiteral("title"), QStringLiteral("Source")}, {QStringLiteral("detail"), QStringLiteral("FLAC 48kHz 24bit 2ch")}, {QStringLiteral("quality"), QStringLiteral("Lossless")}},
                QVariantMap{{QStringLiteral("title"), QStringLiteral("Bit depth conversion")}, {QStringLiteral("detail"), QStringLiteral("24bit to 64bit Float")}, {QStringLiteral("quality"), QStringLiteral("Enhanced")}},
                QVariantMap{{QStringLiteral("title"), QStringLiteral("Parametric EQ")}, {QStringLiteral("detail"), QStringLiteral("4 bands active")}, {QStringLiteral("quality"), QStringLiteral("Enhanced")}},
                QVariantMap{{QStringLiteral("title"), QStringLiteral("RAAT")}, {QStringLiteral("detail"), zone1}, {QStringLiteral("quality"), QStringLiteral("Lossless")}},
            }},
        }},
    });
    setServices({QVariantMap{{QStringLiteral("id"), QStringLiteral("tidal")}, {QStringLiteral("name"), QStringLiteral("TIDAL")}}});
    setZones({
        QVariantMap{{QStringLiteral("id"), QStringLiteral("z1")}, {QStringLiteral("name"), zone1},
                    {QStringLiteral("state"), QStringLiteral("playing")}, {QStringLiteral("device"), QStringLiteral("speaker")},
                    {QStringLiteral("loop"), QStringLiteral("disabled")}, {QStringLiteral("shuffle"), false}, {QStringLiteral("radio"), true},
                    {QStringLiteral("outputs"), QVariantList{QVariantMap{{QStringLiteral("id"), QStringLiteral("o1")},
                                                                       {QStringLiteral("name"), zone1},
                                                                       {QStringLiteral("hasVolume"), false},   // a DAC on fixed volume
                                                                       {QStringLiteral("min"), 0}, {QStringLiteral("max"), 100},
                                                                       {QStringLiteral("muted"), false}}}},
                    {QStringLiteral("nowPlaying"), QVariantMap{{QStringLiteral("title"), np.value(QStringLiteral("title"))},
                                                               {QStringLiteral("artist"), np.value(QStringLiteral("artist"))},
                                                               {QStringLiteral("album"), np.value(QStringLiteral("album"), np.value(QStringLiteral("title")))},
                                                               {QStringLiteral("image"), np.value(QStringLiteral("image"))},
                                                               {QStringLiteral("format"), np.value(QStringLiteral("format"))},
                                                               {QStringLiteral("length"), np.value(QStringLiteral("length"), 226)},
                                                               {QStringLiteral("position"), 81}}}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("z2")}, {QStringLiteral("name"), zone2},
                    {QStringLiteral("state"), QStringLiteral("stopped")}, {QStringLiteral("device"), QStringLiteral("computer")},
                    {QStringLiteral("outputs"), QVariantList{QVariantMap{{QStringLiteral("id"), QStringLiteral("o2")},
                                                                       {QStringLiteral("name"), zone2},
                                                                       {QStringLiteral("hasVolume"), true}, {QStringLiteral("volumeType"), QStringLiteral("number")},
                                                                       {QStringLiteral("volume"), 64}, {QStringLiteral("min"), 0},
                                                                       {QStringLiteral("max"), 100}, {QStringLiteral("muted"), false}}}}},
    });
    setPlayback(np.value(QStringLiteral("position"), 81).toDouble(), true);
    setCores({QVariantMap{{QStringLiteral("id"), QStringLiteral("mock")}, {QStringLiteral("name"), root.value(QStringLiteral("core")).toString(QStringLiteral("Roon Core"))},
                          {QStringLiteral("version"), QStringLiteral("2.75 (build 1726) earlyaccess")}, {QStringLiteral("host"), QStringLiteral("192.0.2.10")}}},
             QStringLiteral("mock"), QStringLiteral("2.75 (build 1726) earlyaccess"));
    setProfiles({QVariantMap{{QStringLiteral("id"), QStringLiteral("p1")}, {QStringLiteral("name"), root.value(QStringLiteral("profile")).toString(QStringLiteral("Me"))},
                             {QStringLiteral("image"), root.value(QStringLiteral("profileImage")).toString()}}},
                QStringLiteral("p1"));
    if (!np.value(QStringLiteral("title")).toString().isEmpty()) {
        const QString lrc = np.value(QStringLiteral("lrc")).toString();
        const QString text = np.value(QStringLiteral("text")).toString();
        requestLyrics({np.value(QStringLiteral("title")).toString(), np.value(QStringLiteral("artist")).toString(),
                       np.value(QStringLiteral("album")).toString(), np.value(QStringLiteral("length")).toInt()},
                      [this, lrc, text] {
                          if (lrc.isEmpty() && text.isEmpty())
                              m_lyrics.clear();
                          else
                              m_lyrics.set(lrc, text, QStringLiteral("Roon"));
                      });
    }
    // Now Playing's links and pages: whatever the mock file has (credits [{key,name}], favorite,
    // review [{source,author,text}], composition {title,texts}, artistInfo = the artist head).
    {
        QVariantMap info;
        for (const char *k : {"oid", "performedBy", "composedBy", "lyricsBy", "arrangedBy", "favorite", "review", "composition"})
            if (np.contains(QLatin1String(k)))
                info.insert(QLatin1String(k), np.value(QLatin1String(k)));
        info.insert(QStringLiteral("albumKey"), np.value(QStringLiteral("albumKey"), np.value(QStringLiteral("key"))));
        info.insert(QStringLiteral("albumTitle"), np.value(QStringLiteral("album"), np.value(QStringLiteral("title"))));
        setNowPlayingInfo(info);
        QVariantMap artist = np.value(QStringLiteral("artistInfo")).toMap();
        if (!artist.isEmpty())
            artist.insert(QStringLiteral("bio"), artist.value(QStringLiteral("bioSources")).toList().value(0));
        setNowPlayingArtist(artist);
    }
    setConnection(root.value(QStringLiteral("core")).toString(QStringLiteral("Roon Core")), QStringLiteral("connected"), QStringLiteral("connected"));
    // Mock tags, built from the mock albums (no titles in the source): explicit tags holding
    // albums, tracks and artists, a shared one, an empty one and a smart one.
    auto albumItem = [&](int i) {
        const QVariantMap a = albums.value(i % qMax<qsizetype>(1, albums.size())).toMap();
        return QVariantMap{{QStringLiteral("kind"), QStringLiteral("album")}, {QStringLiteral("key"), a.value(QStringLiteral("key"))},
                           {QStringLiteral("title"), a.value(QStringLiteral("title"))}, {QStringLiteral("subtitle"), a.value(QStringLiteral("artist"))},
                           {QStringLiteral("detail"), a.value(QStringLiteral("format"))}, {QStringLiteral("image"), a.value(QStringLiteral("image"))}};
    };
    auto trackItem = [&](int i) {
        const QVariantMap a = albums.value(i % qMax<qsizetype>(1, albums.size())).toMap();
        return QVariantMap{{QStringLiteral("kind"), QStringLiteral("track")}, {QStringLiteral("key"), QStringLiteral("t%1").arg(i)},
                           {QStringLiteral("oid"), QStringLiteral("t%1").arg(i)}, {QStringLiteral("title"), a.value(QStringLiteral("title"))},
                           {QStringLiteral("subtitle"), a.value(QStringLiteral("artist"))}, {QStringLiteral("detail"), a.value(QStringLiteral("title"))},
                           {QStringLiteral("image"), a.value(QStringLiteral("image"))}, {QStringLiteral("trailing"), QStringLiteral("3:%1").arg(10 + i * 7 % 50)},
                           {QStringLiteral("albumKey"), a.value(QStringLiteral("key"))}};
    };
    auto artistItem = [&](int i) {
        const QVariantMap a = artists.value(i % qMax<qsizetype>(1, artists.size())).toMap();
        return QVariantMap{{QStringLiteral("kind"), QStringLiteral("artist")}, {QStringLiteral("key"), a.value(QStringLiteral("key"))},
                           {QStringLiteral("title"), a.value(QStringLiteral("name"))}, {QStringLiteral("image"), a.value(QStringLiteral("image"))}};
    };
    const QDateTime base = QDateTime(QDate(2026, 3, 1), QTime(12, 0));
    auto tag = [&](const QString &id, const QString &name, bool smart, bool shared, int createdDay, int modifiedDay, const QVariantList &items) {
        return QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("name"), name}, {QStringLiteral("smart"), smart}, {QStringLiteral("shared"), shared},
                           {QStringLiteral("created"), base.addDays(createdDay)}, {QStringLiteral("modified"), base.addDays(modifiedDay)},
                           {QStringLiteral("items"), items}};
    };
    m_mockTags = {
        tag(QStringLiteral("a1"), QStringLiteral("Late night"), false, false, 0, 40,
            {albumItem(0), albumItem(3), albumItem(5), albumItem(8), albumItem(11), trackItem(2), trackItem(6), trackItem(9), artistItem(1), artistItem(4)}),
        tag(QStringLiteral("a2"), QStringLiteral("Road trip"), false, true, 12, 13, {albumItem(1), albumItem(2), albumItem(7)}),
        tag(QStringLiteral("a3"), QStringLiteral("Artists to look into"), false, false, 30, 31,
            {artistItem(0), artistItem(2), artistItem(3), artistItem(5),
             QVariantMap{{QStringLiteral("kind"), QStringLiteral("tag")}, {QStringLiteral("key"), QStringLiteral("a1")}, {QStringLiteral("title"), QStringLiteral("Late night")}}}),
        tag(QStringLiteral("a4"), QStringLiteral("Rainy day"), false, false, 50, 50, {}),
        tag(QStringLiteral("a5"), QStringLiteral("Hi-res only"), true, true, 5, 60, {}),
    };
    if (!albums.isEmpty())
        openAlbum(albums.first().toMap().value(QStringLiteral("key")).toString());
    // LOOM_MOCK_PROPS=<json>: prop snapshots ({"zoneDsp": {...}, "signalPath": {...}, ...}) captured
    // from a real loomd, for building and rendering frontends without a Core.
    if (QFile pf(qEnvironmentVariable("LOOM_MOCK_PROPS")); !pf.fileName().isEmpty() && pf.open(QIODevice::ReadOnly)) {
        const QJsonObject props = QJsonDocument::fromJson(pf.readAll()).object();
        for (auto it = props.begin(); it != props.end(); ++it)
            applyRemoteProperty(it.key(), it.value().toVariant());
    }
}

// --- tags ----------------------------------------------------------------------------

QVariantMap RoonController::tagsView() const
{
    QSettings s;
    return {{QStringLiteral("sort"), s.value(QStringLiteral("ui/tagsSort"), QStringLiteral("name"))},
            {QStringLiteral("shared"), s.value(QStringLiteral("ui/tagsShared"), true)},
            {QStringLiteral("profile"), m_tagsProfile},
            {QStringLiteral("filter"), m_tagsFilter},
            {QStringLiteral("ready"), m_tagsReady}};
}

void RoonController::setTagsView(const QVariantMap &v)
{
    QSettings s;
    if (v.contains(QStringLiteral("sort")))
        s.setValue(QStringLiteral("ui/tagsSort"), v.value(QStringLiteral("sort")).toString());
    if (v.contains(QStringLiteral("shared")))
        s.setValue(QStringLiteral("ui/tagsShared"), v.value(QStringLiteral("shared")).toBool());
    if (v.contains(QStringLiteral("profile")))
        m_tagsProfile = v.value(QStringLiteral("profile")).toString();
    if (v.contains(QStringLiteral("filter")))
        m_tagsFilter = v.value(QStringLiteral("filter")).toString();
    emit tagsViewChanged();
    loadList(QStringLiteral("tags"), tagsView());
}

namespace {
QVariantMap tagCounts(const QVariantList &items)
{
    QVariantMap counts;
    for (const QVariant &v : items) {
        const QString kind = v.toMap().value(QStringLiteral("kind")).toString();
        counts.insert(kind, counts.value(kind).toInt() + 1);
    }
    return counts;
}
} // namespace

void RoonController::mockTagList()
{
    const QVariantMap view = tagsView();
    const QString sort = view.value(QStringLiteral("sort")).toString();
    const QString filter = view.value(QStringLiteral("filter")).toString().trimmed();
    const bool shared = view.value(QStringLiteral("shared")).toBool();
    QList<QVariantMap> tags;
    for (const QVariant &v : std::as_const(m_mockTags)) {
        const QVariantMap t = v.toMap();
        if (t.value(QStringLiteral("shared")).toBool() && !shared)
            continue;
        if (!filter.isEmpty() && !t.value(QStringLiteral("name")).toString().contains(filter, Qt::CaseInsensitive))
            continue;
        tags.append(t);
    }
    std::sort(tags.begin(), tags.end(), [&](const QVariantMap &a, const QVariantMap &b) {
        if (sort == QLatin1String("created"))
            return a.value(QStringLiteral("created")).toDateTime() > b.value(QStringLiteral("created")).toDateTime();
        if (sort == QLatin1String("modified"))
            return a.value(QStringLiteral("modified")).toDateTime() > b.value(QStringLiteral("modified")).toDateTime();
        return a.value(QStringLiteral("name")).toString().localeAwareCompare(b.value(QStringLiteral("name")).toString()) < 0;
    });
    QVariantList rows;
    for (const QVariantMap &t : tags)
        rows.append(tagListRow(t.value(QStringLiteral("id")).toString(), t.value(QStringLiteral("name")).toString(),
                               t.value(QStringLiteral("smart")).toBool(), t.value(QStringLiteral("shared")).toBool(),
                               t.value(QStringLiteral("smart")).toBool() ? -1 : int(t.value(QStringLiteral("items")).toList().size())));
    listModel(QStringLiteral("tags"))->setRows(rows);
    setTagsReady(true);
}

QVariantMap RoonController::tagListRow(const QString &id, const QString &name, bool smart, bool shared, int count)
{
    QStringList sub;
    if (smart)
        sub << QStringLiteral("Smart tag");
    if (shared)
        sub << QStringLiteral("Shared");
    return {{QStringLiteral("key"), id}, {QStringLiteral("kind"), QStringLiteral("tag")}, {QStringLiteral("title"), name},
            {QStringLiteral("subtitle"), sub.join(QStringLiteral(" · "))},
            {QStringLiteral("trailing"), count < 0 ? QString() : count == 1 ? QStringLiteral("1 item") : QStringLiteral("%1 items").arg(count)}};
}

void RoonController::openTag(const QString &id)
{
    if (!m_mock) {
        setTagInfo({{QStringLiteral("id"), id}, {QStringLiteral("state"), QStringLiteral("loading")}});
        listModel(QStringLiteral("tagItems"))->setRows({});
        emit commandRequested(QStringLiteral("openTag"), {{QStringLiteral("id"), id}});
        return;
    }
    for (const QVariant &v : std::as_const(m_mockTags)) {
        const QVariantMap t = v.toMap();
        if (t.value(QStringLiteral("id")).toString() != id)
            continue;
        const QVariantList items = t.value(QStringLiteral("items")).toList();
        setTagInfo({{QStringLiteral("id"), id}, {QStringLiteral("name"), t.value(QStringLiteral("name"))},
                    {QStringLiteral("smart"), t.value(QStringLiteral("smart"))}, {QStringLiteral("shared"), t.value(QStringLiteral("shared"))},
                    {QStringLiteral("count"), items.size()}, {QStringLiteral("counts"), tagCounts(items)},
                    {QStringLiteral("state"), QStringLiteral("ready")}});
        listModel(QStringLiteral("tagItems"))->setRows(items);
        return;
    }
    setTagInfo({{QStringLiteral("id"), id}, {QStringLiteral("state"), QStringLiteral("notfound")}});
    listModel(QStringLiteral("tagItems"))->setRows({});
}

void RoonController::playTag(const QString &how)
{
    if (m_mock) {
        notify(QStringLiteral("Mock: would play %1 (%2).").arg(m_tagInfo.value(QStringLiteral("name")).toString(), how));
        return;
    }
    emit commandRequested(QStringLiteral("playTag"), {{QStringLiteral("id"), m_tagInfo.value(QStringLiteral("id"))}, {QStringLiteral("how"), how}});
}

void RoonController::createTag(const QString &name)
{
    const QString n = name.trimmed();
    if (n.isEmpty())
        return;
    if (!m_mock) {
        emit commandRequested(QStringLiteral("createTag"), {{QStringLiteral("name"), n}, {QStringLiteral("forAlbum"), false}});
        return;
    }
    for (const QVariant &v : std::as_const(m_mockTags))
        if (v.toMap().value(QStringLiteral("name")).toString().compare(n, Qt::CaseInsensitive) == 0) {
            notify(QStringLiteral("There is already a tag called \u201c%1\u201d.").arg(n));
            return;
        }
    const QDateTime now = QDateTime::currentDateTime();
    m_mockTags.append(QVariantMap{{QStringLiteral("id"), QStringLiteral("n%1").arg(m_mockTags.size())}, {QStringLiteral("name"), n},
                                  {QStringLiteral("smart"), false}, {QStringLiteral("shared"), false},
                                  {QStringLiteral("created"), now}, {QStringLiteral("modified"), now}, {QStringLiteral("items"), QVariantList{}}});
    mockTagList();
    notify(QStringLiteral("Created tag \u201c%1\u201d.").arg(n));
}

} // namespace loom
