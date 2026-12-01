// LiveSource: Settings > Storage (watched folders) and the Core's folder browser, the way the
// official settings_storage page and dialog_filebrowser do it (Broker.Locations / Broker.FileBrowser).
// Paths are on the Core machine: folders are picked with Drive::GetEntries, never typed.
// See docs/ipc-protocol.md "Storage".
#include "LiveSource.h"
#include "RoonController.h"

#include "intern/Args.h"
#include "intern/Session.h"
#include "intern/Wire.h"

#include <QDateTime>
#include <QPointer>

namespace loom {

using namespace intern;

namespace {
QString typeName(int t)
{
    switch (t) {
    case 104: return QStringLiteral("WatchedFolder");
    case 105: return QStringLiteral("DefaultMusicFolder");
    case 106: return QStringLiteral("CIFSShare");
    default: return QString::number(t);
    }
}

// .NET DateTime.ToBinary (Kind in the top 2 bits, ticks since 0001-01-01) to ms since epoch.
qint64 dotnetBinaryToMs(quint64 v)
{
    const qint64 ticks = qint64(v & 0x3FFFFFFFFFFFFFFFull);
    const qint64 epochTicks = 621355968000000000LL;
    return ticks > epochTicks ? (ticks - epochTicks) / 10000 : 0;
}

QByteArray stringList(const QStringList &l)
{
    BinaryWriter inner;
    inner.flexInt(l.size());
    for (const QString &s : l)
        inner.string(s);
    BinaryWriter out;
    out.integer(inner.size()).raw(inner.data());
    return out.data();
}

// Roon's messages for the storage/share call statuses (settings_storage, dialog_add_share).
QString storageError(const QString &status)
{
    static const QHash<QString, QString> t{
        {QStringLiteral("AlreadyExists"), QStringLiteral("This folder has already been added.")},
        {QStringLiteral("InvalidPath"), QStringLiteral("Invalid path specified.")},
        {QStringLiteral("NetworkError"), QStringLiteral("Network error: please check your connection.")},
        {QStringLiteral("NetworkTimeout"), QStringLiteral("Network time out: please check your connection.")},
        {QStringLiteral("Unauthorized"), QStringLiteral("The username or password is wrong.")},
        {QStringLiteral("AccessDenied"), QStringLiteral("This account does not have access to it.")},
        {QStringLiteral("GuestBlocked"), QStringLiteral("This share doesn't allow guest access.")},
        {QStringLiteral("NotFound"), QStringLiteral("Invalid network path specified.")},
        {QStringLiteral("NotAvailable"), QStringLiteral("Host not found.")},
    };
    return t.value(status, QStringLiteral("Unexpected error (%1).").arg(status));
}
} // namespace

void LiveSource::publishStorage()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon->setStorage({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid(QStringLiteral("Broker")));
    const RoonObject *locs = broker ? g.object(broker->ref(QStringLiteral("Locations"))) : nullptr;
    QVariantList rows;
    for (const RoonObject *l : g.resolveItems(locs ? g.object(locs->ref(QStringLiteral("Locations"))) : nullptr)) {
        const int category = l->field(QStringLiteral("Category")).toInt();
        if (category != 100)   // WatchedFolder category: folders and shares (not services, Internet Media, ...)
            continue;
        const RoonObject *cfg = g.object(l->ref(QStringLiteral("Config")));
        const RoonObject *entry = cfg ? g.object(cfg->ref(QStringLiteral("Location"))) : nullptr;
        QStringList ignore;
        for (const QVariant &p : g.decodeInlineList(cfg ? cfg->field(QStringLiteral("IgnorePatterns")).toByteArray() : QByteArray(), PropType::String))
            ignore << p.toString();
        const quint64 last = l->field(QStringLiteral("LastScanTime")).toULongLong();
        rows.append(QVariantMap{
            {QStringLiteral("oid"), QString::number(l->oid)},
            {QStringLiteral("id"), QString::fromLatin1(l->field(QStringLiteral("LocationId")).toByteArray().toHex())},
            {QStringLiteral("name"), l->str(QStringLiteral("DisplayName")).isEmpty() ? l->str(QStringLiteral("Name")) : l->str(QStringLiteral("DisplayName"))},
            {QStringLiteral("type"), typeName(l->field(QStringLiteral("Type")).toInt())},
            {QStringLiteral("path"), entry ? entry->str(QStringLiteral("DisplayPath")) : QString()},
            {QStringLiteral("isOnline"), l->field(QStringLiteral("IsOnline")).toBool()},
            {QStringLiteral("isEnabled"), l->field(QStringLiteral("IsEnabled")).toBool()},
            {QStringLiteral("offlineReason"), l->str(QStringLiteral("OfflineReason"))},
            {QStringLiteral("isScanning"), l->field(QStringLiteral("IsScanning")).toBool()},
            {QStringLiteral("scannedFileCount"), l->field(QStringLiteral("ScannedFileCount")).toInt()},
            {QStringLiteral("musicFileCount"), l->field(QStringLiteral("MusicFileCount")).toInt()},
            {QStringLiteral("lastScanMs"), last ? dotnetBinaryToMs(last) : 0},
            {QStringLiteral("realTime"), l->field(QStringLiteral("SupportsRealTimeWatching")).toBool()},
            {QStringLiteral("canRemove"), l->field(QStringLiteral("SupportsRemove")).toBool()},
            {QStringLiteral("canEnableDisable"), l->field(QStringLiteral("SupportsEnableDisable")).toBool()},
            {QStringLiteral("canRescan"), l->field(QStringLiteral("SupportsForceScan")).toBool()},
            {QStringLiteral("canEditLocation"), l->field(QStringLiteral("SupportsLocationEdit")).toBool()},
            {QStringLiteral("canEditOptions"), l->field(QStringLiteral("SupportsOptionsEdit")).toBool()},
            {QStringLiteral("config"), QVariantMap{
                {QStringLiteral("ignorePatterns"), ignore},
                {QStringLiteral("ignoreItunes"), cfg && cfg->field(QStringLiteral("IgnoreItunes")).toBool()},
                {QStringLiteral("ignorePlaylists"), cfg && cfg->field(QStringLiteral("IgnorePlaylists")).toBool()},
                {QStringLiteral("rescanDelay"), cfg ? cfg->field(QStringLiteral("RescanDelay")).toInt() : 0},
                {QStringLiteral("schedule"), cfg && cfg->field(QStringLiteral("RespectBgWorkSchedule")).toBool()}}},
        });
    }
    QStringList defaults;
    if (locs)
        for (const QVariant &p : g.decodeInlineList(locs->field(QStringLiteral("DefaultIgnorePatterns")).toByteArray(), PropType::String))
            defaults << p.toString();
    m_roon->setStorage({{QStringLiteral("locations"), rows}, {QStringLiteral("defaultIgnorePatterns"), defaults}});
}

bool LiveSource::handleStorageCommand(const QString &command, const QVariantMap &args)
{
    if (!command.startsWith(QLatin1String("storage")))
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid(QStringLiteral("Broker")));
    const quint64 locs = broker ? broker->ref(QStringLiteral("Locations")) : 0;
    const quint64 browser = broker ? broker->ref(QStringLiteral("FileBrowser")) : 0;
    QPointer<LiveSource> self(this);
    const QString cb = QStringLiteral("ResultCallback");
    auto done = [self](const QString &ok) {
        return [self, ok](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(storageError(r.status));
            else if (!ok.isEmpty())
                self->m_roon->notify(ok);
            self->m_storageTimer.start();
        };
    };
    auto locationArg = [&]() -> quint64 {
        const quint64 oid = args.value(QStringLiteral("oid")).toString().toULongLong();
        const RoonObject *o = g.object(oid);
        return o && o->typeName.endsWith(QLatin1String(".Location")) ? oid : 0;
    };
    if (command == QLatin1String("storageRefresh")) {
        publishStorage();
    } else if (command == QLatin1String("storageRescan") || command == QLatin1String("storageEnable")
               || command == QLatin1String("storageDisable") || command == QLatin1String("storageRemove")) {
        const quint64 loc = locationArg();
        if (!loc || !locs)
            return true;
        const QString method = command == QLatin1String("storageRescan") ? QStringLiteral("ForceScan")
                             : command == QLatin1String("storageEnable") ? QStringLiteral("EnableStorage")
                             : command == QLatin1String("storageDisable") ? QStringLiteral("DisableStorage") : QStringLiteral("RemoveStorage");
        m_session->call(locs, QStringLiteral("Locations"), method, {QStringLiteral("Location"), cb}, Args().ref(loc).data(),
                        done(command == QLatin1String("storageRemove") ? QStringLiteral("Removed the folder from your library.") : QString()), 30000);
    } else if (command == QLatin1String("storageAdd") || command == QLatin1String("storageEdit")) {
        Remoting &rem = m_session->remoting();
        QList<std::pair<QString, QVariant>> f;
        const bool add = command == QLatin1String("storageAdd");
        const quint64 entry = args.value(QStringLiteral("entry")).toString().toULongLong();
        if (add) {
            if (!entry || !g.object(entry))
                return true;
            f.append({QStringLiteral("Location"), entry});
        } else {
            const RoonObject *l = g.object(locationArg());
            if (!l)
                return true;
            f.append({QStringLiteral("LocationId"), l->field(QStringLiteral("LocationId"))});
            if (entry && g.object(entry))
                f.append({QStringLiteral("Location"), entry});
        }
        if (args.contains(QStringLiteral("ignorePatterns")))
            f.append({QStringLiteral("IgnorePatterns"), stringList(args.value(QStringLiteral("ignorePatterns")).toStringList())});
        for (const auto &[key, member] : {std::pair{"ignoreItunes", "IgnoreItunes"}, std::pair{"ignorePlaylists", "IgnorePlaylists"},
                                          std::pair{"schedule", "RespectBgWorkSchedule"}})
            if (args.contains(QLatin1String(key)))
                f.append({QLatin1String(member), args.value(QLatin1String(key)).toBool()});
        if (args.contains(QStringLiteral("rescanDelay")))
            f.append({QStringLiteral("RescanDelay"), args.value(QStringLiteral("rescanDelay")).toInt()});
        const QByteArray spec = buildStruct(rem, add ? QStringLiteral("Sooloos.Broker.Api.StorageCreate") : QStringLiteral("Sooloos.Broker.Api.StorageEdit"), f);
        if (add)
            m_session->call(locs, QStringLiteral("Locations"), QStringLiteral("AddOrUpdateStorage"), {QStringLiteral("StorageCreate"), QStringLiteral("ResultCallback<Location>")},
                            Args().raw(spec).data(), done(QStringLiteral("Added the folder. Roon will scan it now.")), 30000);
        else
            m_session->call(locs, QStringLiteral("Locations"), QStringLiteral("EditStorage"), {QStringLiteral("StorageEdit"), cb},
                            Args().raw(spec).data(), done(QStringLiteral("Saved.")), 30000);
    } else if (command == QLatin1String("storageDrives")) {
        if (!browser)
            return true;
        const QByteArray opts = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.GetDrivesOptions"),
                                            {{QStringLiteral("EnableShares"), true}, {QStringLiteral("EnableAttached"), true}});
        m_session->call(browser, QStringLiteral("FileBrowser"), QStringLiteral("GetDrives"), {QStringLiteral("GetDrivesOptions"), QStringLiteral("ResultCallback<Drives>")},
                        Args().raw(opts).data(), [self](const CallResult &r) {
            if (!self)
                return;
            if (!r.success) {
                self->m_roon->notify(storageError(r.status));
                return;
            }
            const ObjectGraph &g = self->m_session->graph();
            const QVariant v = g.decodeReturnValue(r.payload);
            const quint64 drivesOid = v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
            if (drivesOid)
                self->m_session->retain(drivesOid);
            for (quint64 o : std::exchange(self->m_storageHeld, {drivesOid}))
                if (o)
                    self->m_session->release(o);
            const RoonObject *drives = g.object(drivesOid);
            QVariantList list;
            for (const RoonObject *d : g.resolveItems(drives ? g.object(drives->ref(QStringLiteral("DriveList"))) : nullptr))
                list.append(QVariantMap{{QStringLiteral("oid"), QString::number(d->oid)}, {QStringLiteral("title"), d->str(QStringLiteral("Title"))},
                                        {QStringLiteral("subtitle"), d->str(QStringLiteral("Subtitle"))}, {QStringLiteral("type"), d->field(QStringLiteral("Type")).toInt()},
                                        {QStringLiteral("error"), d->str(QStringLiteral("Error"))},
                                        {QStringLiteral("root"), QString::number(d->ref(QStringLiteral("Root")))},
                                        {QStringLiteral("default"), QString::number(d->ref(QStringLiteral("Default")))}});
            self->m_roon->setStorageBrowse({{QStringLiteral("drives"), list}});
        }, 20000);
    } else if (command == QLatin1String("storageEntries") || command == QLatin1String("storageNewFolder")) {
        const quint64 drive = args.value(QStringLiteral("drive")).toString().toULongLong();
        const quint64 entry = args.value(QStringLiteral("entry")).toString().toULongLong();
        if (!g.object(drive) || !g.object(entry))
            return true;
        auto list = [self, drive, entry]() {
            const QByteArray opts = buildStruct(self->m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.GetEntriesOptions"), {});
            self->m_session->call(drive, QStringLiteral("Drive"), QStringLiteral("GetEntries"),
                                  {QStringLiteral("GetEntriesOptions"), QStringLiteral("FileSystemEntry"), QStringLiteral("ResultCallback<IList<FileSystemEntry>>")},
                                  Args().raw(opts).ref(entry).data(), [self, drive, entry](const CallResult &r) {
                if (!self)
                    return;
                QVariantMap b = self->m_roon->storageBrowse();
                if (!r.success) {
                    b.insert(QStringLiteral("error"), QStringLiteral("Error loading folder"));
                    self->m_roon->setStorageBrowse(b);
                    return;
                }
                const ObjectGraph &g = self->m_session->graph();
                QVariantList entries;
                for (const QVariant &v : g.decodeListReturn(r.payload)) {
                    const RoonObject *e = v.metaType() == QMetaType::fromType<ObjRef>() ? g.object(v.value<ObjRef>().oid) : nullptr;
                    if (!e || !e->field(QStringLiteral("IsDirectory")).toBool() || e->field(QStringLiteral("IsHidden")).toBool())
                        continue;
                    self->m_session->retain(e->oid);
                    self->m_storageHeld.append(e->oid);
                    entries.append(QVariantMap{{QStringLiteral("oid"), QString::number(e->oid)}, {QStringLiteral("name"), e->str(QStringLiteral("Name"))},
                                               {QStringLiteral("path"), e->str(QStringLiteral("DisplayPath"))},
                                               {QStringLiteral("restricted"), e->field(QStringLiteral("IsRestrictedAccess")).toBool()},
                                               {QStringLiteral("readOnly"), e->field(QStringLiteral("IsReadOnly")).toBool()}});
                }
                std::sort(entries.begin(), entries.end(), [](const QVariant &a, const QVariant &b) {
                    return a.toMap().value(QStringLiteral("name")).toString().compare(b.toMap().value(QStringLiteral("name")).toString(), Qt::CaseInsensitive) < 0;
                });
                const RoonObject *cur = g.object(entry);
                b.insert(QStringLiteral("drive"), QString::number(drive));
                b.insert(QStringLiteral("entry"), QString::number(entry));
                b.insert(QStringLiteral("path"), cur ? cur->str(QStringLiteral("DisplayPath")) : QString());
                b.insert(QStringLiteral("isRoot"), cur && cur->field(QStringLiteral("IsRoot")).toBool());
                b.insert(QStringLiteral("parent"), QString());
                b.insert(QStringLiteral("entries"), entries);
                b.remove(QStringLiteral("error"));
                self->m_roon->setStorageBrowse(b);
            }, 20000);
        };
        if (command == QLatin1String("storageNewFolder")) {
            const QString name = args.value(QStringLiteral("name")).toString().trimmed();
            if (name.isEmpty())
                return true;
            m_session->call(drive, QStringLiteral("Drive"), QStringLiteral("NewFolder"),
                            {QStringLiteral("string"), QStringLiteral("FileSystemEntry"), QStringLiteral("ResultCallback<FileSystemEntry>")},
                            Args().str(name).ref(entry).data(), [self, list](const CallResult &r) {
                if (!self)
                    return;
                if (!r.success)
                    self->m_roon->notify(storageError(r.status));
                list();
            }, 20000);
        } else {
            list();
        }
    } else if (command == QLatin1String("storageAddShare")) {
        if (!browser)
            return true;
        const QByteArray cfg = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.CIFSConfig"), {
            {QStringLiteral("NetworkPath"), args.value(QStringLiteral("path")).toString()},
            {QStringLiteral("Username"), args.value(QStringLiteral("username")).toString()},
            {QStringLiteral("Password"), args.value(QStringLiteral("password")).toString()},
            {QStringLiteral("Workgroup"), args.value(QStringLiteral("workgroup")).toString()}});
        m_session->call(browser, QStringLiteral("FileBrowser"), QStringLiteral("AddShareDrive"), {QStringLiteral("CIFSConfig"), QStringLiteral("ResultCallback<Drive>")},
                        Args().raw(cfg).data(), [self](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(storageError(r.status));
            self->handleStorageCommand(QStringLiteral("storageDrives"), {});
        }, 30000);
    } else if (command == QLatin1String("storageRemoveShare")) {
        const quint64 drive = args.value(QStringLiteral("drive")).toString().toULongLong();
        if (browser && g.object(drive)) {
            m_session->callNoReply(browser, QStringLiteral("FileBrowser"), QStringLiteral("RemoveShareDrive"), {QStringLiteral("Drive")}, Args().ref(drive).data());
            handleStorageCommand(QStringLiteral("storageDrives"), {});
        }
    } else if (command == QLatin1String("storageCloseBrowse")) {
        for (quint64 o : std::exchange(m_storageHeld, {}))
            if (o)
                m_session->release(o);
        m_roon->setStorageBrowse({});
    }
    return true;
}

} // namespace loom
