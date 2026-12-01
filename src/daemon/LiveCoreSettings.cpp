// LiveSource: the Core's own settings the way the official settings_* pages read them: the Roon Server card
// and account (read-only), the Setup tab, Roon ARC (read-only), Backups (list, back up now; never restore),
// the Library tab (maintenance, skipped files, analysis speed, import settings), service login state
// (read-only), zone settings (icon, auto standby, volume limits, device setup / identify) and
// pause all / mute all. See docs/ipc-protocol.md "Core settings" and "Zone settings".
#include "LiveSource.h"
#include "LiveRows.h"
#include "RoonController.h"

#include "intern/Args.h"
#include "intern/GapCalls.h"
#include "intern/Session.h"
#include "intern/Wire.h"

#include <QDateTime>
#include <QPointer>

namespace loom {

using namespace intern;

namespace {

// .NET DateTime.ToBinary to ms since epoch; 0 when absent.
qint64 ticksToMs(const QVariant &v)
{
    if (!v.isValid())
        return 0;
    const qint64 ticks = qint64(v.toULongLong() & 0x3FFFFFFFFFFFFFFFull);
    const qint64 epochTicks = 621355968000000000LL;
    return ticks > epochTicks ? (ticks - epochTicks) / 10000 : 0;
}

QString enumName(std::initializer_list<const char *> names, int v)
{
    int i = 0;
    for (const char *n : names)
        if (i++ == v)
            return QLatin1String(n);
    return QString::number(v);
}

QString loginStatusName(int v)
{
    return enumName({"NotSupported", "Disabled", "NoAccountConfigured", "AttemptingLogin", "LoginSucceeded", "LoginFailed",
                     "InvalidSubscription", "Suspended", "AttemptExpired"}, v);
}

// Roon's row texts for a service status (settings_services); empty for the states it shows no text for.
QString loginStatusText(int v)
{
    switch (v) {
    case 4: return QStringLiteral("Signed in");
    case 2: return QStringLiteral("Not configured");
    case 3: return QStringLiteral("Attempting login");
    case 5: return QStringLiteral("Failed to login");
    case 7: return QStringLiteral("Account suspended");
    case 8: return QStringLiteral("Account expired");
    case 6: return QStringLiteral("Premium account required or account is banned");
    default: return {};
    }
}

QVariantList intsOf(const ObjectGraph &g, quint64 oid)
{
    QVariantList out;
    if (const RoonObject *l = g.object(oid))
        for (const QVariant &v : l->items)
            if (v.metaType() != QMetaType::fromType<ObjRef>())
                out << v;
    return out;
}

QVariant nullableInt(const RoonObject *o, const char *f)
{
    const QVariant v = o ? o->field(QLatin1String(f)) : QVariant();
    return v.isValid() ? QVariant(v.toInt()) : QVariant();
}

QVariantMap statusMap(const ObjectGraph &g, quint64 oid)
{
    const RoonObject *s = g.object(oid);
    if (!s)
        return {};
    return {
        {QStringLiteral("state"), s->str(QStringLiteral("ProgressState"))},
        {QStringLiteral("percent"), nullableInt(s, "ProgressPercent")},
        {QStringLiteral("lastSuccessMs"), ticksToMs(s->field(QStringLiteral("LastSuccessfulBackupTimeUtc")))},
        {QStringLiteral("lastAutoSuccessMs"), ticksToMs(s->field(QStringLiteral("LastSuccessfulAutoBackupTimeUtc")))},
        {QStringLiteral("lastFailedMs"), ticksToMs(s->field(QStringLiteral("LastFailedBackupTimeUtc")))},
        {QStringLiteral("lastFailedError"), s->str(QStringLiteral("LastFailedBackupError"))},
        {QStringLiteral("retentionStalled"), s->field(QStringLiteral("RetentionStalled")).toBool()},
    };
}

QVariantMap productMap(const ObjectGraph &g, quint64 oid)
{
    const RoonObject *p = g.object(oid);
    if (!p)
        return {};
    const RoonObject *v = g.object(p->ref(QStringLiteral("Vendor")));
    return {
        {QStringLiteral("oid"), QString::number(oid)},
        {QStringLiteral("name"), p->str(QStringLiteral("FriendlyName"))},
        {QStringLiteral("model"), p->str(QStringLiteral("ModelName"))},
        {QStringLiteral("vendor"), v ? (v->str(QStringLiteral("FriendlyName")).isEmpty() ? v->str(QStringLiteral("Name")) : v->str(QStringLiteral("FriendlyName"))) : QString()},
        {QStringLiteral("roonReady"), p->field(QStringLiteral("IsRoonReady")).toBool()},
        {QStringLiteral("roonTested"), p->field(QStringLiteral("IsRoonTested")).toBool()},
    };
}

} // namespace

void LiveSource::publishServerSettings()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon->setServerSettings({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid(QStringLiteral("Broker")));
    const RoonObject *settings = broker ? g.object(broker->ref(QStringLiteral("Settings"))) : nullptr;
    const RoonObject *transport = broker ? g.object(broker->ref(QStringLiteral("Transport"))) : nullptr;
    const RoonObject *mobile = broker ? g.object(broker->ref(QStringLiteral("Mobile"))) : nullptr;
    const RoonObject *accounts = broker ? g.object(broker->ref(QStringLiteral("Accounts"))) : nullptr;
    const RoonObject *account = accounts ? g.object(accounts->ref(QStringLiteral("Account"))) : nullptr;
    auto b = [](const RoonObject *o, const char *f) { return o && o->field(QLatin1String(f)).toBool(); };
    auto s = [](const RoonObject *o, const char *f) { return o ? o->str(QLatin1String(f)) : QString(); };

    QVariantMap server;
    const QString base = s(settings, "MachineNameBase");
    server.insert(QStringLiteral("name"), base.isEmpty() ? s(settings, "MachineNameDefault") : base);
    server.insert(QStringLiteral("nameDefault"), s(settings, "MachineNameDefault"));
    server.insert(QStringLiteral("deviceClass"), enumName({"Phone", "Tablet", "PC", "Appliance", "Unknown"}, settings ? settings->field(QStringLiteral("DeviceClass")).toInt() : 4));
    server.insert(QStringLiteral("deviceType"), settings ? settings->field(QStringLiteral("DeviceType")).toInt() : 0);
    server.insert(QStringLiteral("hardwareVendor"), s(broker, "HardwareVendor"));
    server.insert(QStringLiteral("hardwareModel"), s(broker, "HardwareModel"));
    server.insert(QStringLiteral("platform"), s(broker, "Platform"));
    server.insert(QStringLiteral("roonOsVersion"), s(broker, "RoonOSDisplayVersion"));
    server.insert(QStringLiteral("firmwareVersion"), s(broker, "FirmwareDisplayVersion"));
    server.insert(QStringLiteral("coreName"), s(broker, "Name"));

    // Read-only: no token, no logout. Roon opens "View account info" in the browser; that link carries the token,
    // so it is not offered here.
    QVariantMap acc;
    acc.insert(QStringLiteral("status"), enumName({"NoAccountConfigured", "LoggedIn", "Unauthorized", "Banned", "TokenExpired", "PendingLogin"},
                                                  accounts ? accounts->field(QStringLiteral("AccountStatus")).toInt() : 0));
    acc.insert(QStringLiteral("machineStatus"), enumName({"Licensed", "NeedsAccount", "NeedsLicense", "LicenseExpired", "NeedsBump", "Indeterminate",
                                                         "Unauthorized", "Banned", "TokenExpired", "AccountIssue"},
                                                         accounts ? accounts->field(QStringLiteral("MachineStatus")).toInt() : 0));
    acc.insert(QStringLiteral("email"), s(account, "Email"));
    acc.insert(QStringLiteral("firstName"), s(account, "FirstName"));
    acc.insert(QStringLiteral("lastName"), s(account, "LastName"));
    acc.insert(QStringLiteral("country"), s(account, "Country2ISO"));

    QVariantMap setup;
    setup.insert(QStringLiteral("name"), server.value(QStringLiteral("name")));
    setup.insert(QStringLiteral("squeezebox"), QVariantMap{{QStringLiteral("supported"), b(settings, "EnableSqueezeboxSupported")},
                                                           {QStringLiteral("enabled"), b(settings, "EnableSqueezebox")},
                                                           {QStringLiteral("default"), b(settings, "EnableSqueezeboxDefault")},
                                                           {QStringLiteral("activity"), b(settings, "NetworkHasSqueezeboxActivity")}});
    setup.insert(QStringLiteral("remotes"), QVariantMap{{QStringLiteral("supported"), b(settings, "EnableServerSupported")},
                                                        {QStringLiteral("enabled"), b(settings, "EnableServer")},
                                                        {QStringLiteral("default"), b(settings, "EnableServerDefault")}});
    setup.insert(QStringLiteral("update"), QVariantMap{{QStringLiteral("supported"), b(settings, "UpdatesSupported")},
                                                       {QStringLiteral("mode"), enumName({"AutoCompatible", "AutoAlways", "AskAlways"}, settings ? settings->field(QStringLiteral("UpdateMode")).toInt() : 0)},
                                                       {QStringLiteral("default"), enumName({"AutoCompatible", "AutoAlways", "AskAlways"}, settings ? settings->field(QStringLiteral("UpdateModeDefault")).toInt() : 0)}});
    QStringList subnets;
    for (const QVariant &v : intsOf(g, transport ? transport->ref(QStringLiteral("SongcastDirectSubnets")) : 0))
        subnets << v.toString();
    setup.insert(QStringLiteral("songcast"), QVariantMap{{QStringLiteral("supported"), b(transport, "SupportsSongcastDirectSubnet")},
                                                         {QStringLiteral("subnet"), s(transport, "SongcastDirectSubnet")},
                                                         {QStringLiteral("subnets"), subnets}});
    setup.insert(QStringLiteral("hqplayer"), QVariantMap{{QStringLiteral("supported"), b(transport, "SupportsAddHQPlayerAudioDevice")}});

    // Roon ARC (Mobile): read-only. CurrentPort: null automatic, 0 remote access off, else the manual port.
    QVariantMap arc;
    arc.insert(QStringLiteral("supported"), b(mobile, "IsSupported"));
    const int tail = mobile ? mobile->field(QStringLiteral("TailscaleStatus")).toInt() : 0;
    const int ras = mobile ? mobile->field(QStringLiteral("RemoteAccessStatus")).toInt() : 0;
    arc.insert(QStringLiteral("status"), enumName({"Ready", "AutomaticConfigFailed", "ManualPortInUse", "MultipleNatDetected", "NotReady", "NoInternet"}, ras));
    arc.insert(QStringLiteral("ready"), ras == 0);
    arc.insert(QStringLiteral("portMode"), enumName({"Automatic", "Manual"}, mobile ? mobile->field(QStringLiteral("PortSelectMode")).toInt() : 0));
    arc.insert(QStringLiteral("port"), nullableInt(mobile, "CurrentPort"));
    arc.insert(QStringLiteral("localIp"), s(mobile, "LocalIPAddress"));
    arc.insert(QStringLiteral("mac"), s(mobile, "PhysicalAddress"));
    arc.insert(QStringLiteral("externalIp"), s(mobile, "ExternalIPAddress"));
    arc.insert(QStringLiteral("externalIpv6"), s(mobile, "ExternalIPv6Address"));
    arc.insert(QStringLiteral("routerExternalIp"), s(mobile, "RouterExternalIPAddress"));
    arc.insert(QStringLiteral("reason"), s(mobile, "ReasonForNotReady"));
    arc.insert(QStringLiteral("tailscale"), enumName({"Unknown", "Ok", "NeedsLogin", "Down", "Unhealthy"}, tail));
    arc.insert(QStringLiteral("tailscaleText"),
               tail == 2 ? QStringLiteral("Tailscale is not signed in, so remote access is unavailable through that method. Sign in from the Roon OS web configuration page on this device to connect to ARC using Tailscale.")
             : tail == 3 ? QStringLiteral("Tailscale appears to be offline, so remote access is currently unavailable.")
             : tail == 4 ? QStringLiteral("Tailscale is reporting a problem, so remote access may be impaired.") : QString());
    arc.insert(QStringLiteral("upnp"), b(mobile, "RouterSupportsUPnP"));
    arc.insert(QStringLiteral("natPmp"), b(mobile, "RouterSupportsNatPmp"));
    arc.insert(QStringLiteral("pcp"), b(mobile, "RouterSupportsPCP"));

    m_roon->setServerSettings({{QStringLiteral("server"), server}, {QStringLiteral("account"), acc}, {QStringLiteral("setup"), setup}, {QStringLiteral("arc"), arc}});
}

void LiveSource::publishServiceLogins()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon->setServiceLogins({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    QVariantList out;
    for (const auto &[type, name] : {std::pair{"Tidal", "TIDAL"}, std::pair{"Qobuz", "Qobuz"}, std::pair{"KKBox", "KKBOX"}, std::pair{"Nugs", "nugs"}}) {
        const RoonObject *o = g.first(QLatin1String(type));
        if (!o)
            continue;
        const int st = o->field(QStringLiteral("LoginStatus")).toInt();
        QVariantMap row{{QStringLiteral("id"), QString::fromLatin1(type).toLower()}, {QStringLiteral("name"), QLatin1String(name)},
                        {QStringLiteral("status"), loginStatusName(st)}, {QStringLiteral("statusText"), loginStatusText(st)},
                        {QStringLiteral("signedIn"), st == 4}, {QStringLiteral("username"), o->str(QStringLiteral("Username"))}};
        if (QLatin1String(type) == QLatin1String("Nugs")) {
            row.insert(QStringLiteral("streamingCapable"), o->field(QStringLiteral("IsStreamingCapable")).toBool());
            row.insert(QStringLiteral("validSubscription"), o->field(QStringLiteral("HasValidSubscription")).toBool());
        }
        out << row;
    }
    // Scrobbling: the selected profile's connection state. Tokens are never exported.
    if (const RoonObject *p = g.object(profileObjectOid())) {
        for (const auto &[id, name, status, user] : {std::tuple{"lastfm", "Last.fm", "LastFmLoginStatus", "LastFmUsername"},
                                                     std::tuple{"listenbrainz", "ListenBrainz", "ListenBrainzLoginStatus", "ListenBrainzUsername"}}) {
            const int st = p->field(QLatin1String(status)).toInt();
            out << QVariantMap{{QStringLiteral("id"), QLatin1String(id)}, {QStringLiteral("name"), QLatin1String(name)},
                               {QStringLiteral("status"), loginStatusName(st)}, {QStringLiteral("statusText"), loginStatusText(st)},
                               {QStringLiteral("signedIn"), st == 4}, {QStringLiteral("username"), p->str(QLatin1String(user))}};
        }
    }
    m_roon->setServiceLogins(out);
}

void LiveSource::publishBackups()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon->setBackups({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid(QStringLiteral("Broker")));
    const RoonObject *bk = broker ? g.object(broker->ref(QStringLiteral("Backups"))) : nullptr;
    QVariantList schedules;
    for (const RoonObject *d : g.resolveItems(bk ? g.object(bk->ref(QStringLiteral("AutomaticBackups"))) : nullptr)) {
        const RoonObject *loc = g.object(d->ref(QStringLiteral("Location")));
        schedules << QVariantMap{
            {QStringLiteral("oid"), QString::number(d->oid)},
            {QStringLiteral("secondsAfterMidnightLocal"), d->field(QStringLiteral("SecondsAfterMidnightLocal")).toInt()},
            {QStringLiteral("secondsAfterMidnightUtc"), d->field(QStringLiteral("SecondsAfterMidnightUtc")).toInt()},
            {QStringLiteral("secondsBetweenBackups"), d->field(QStringLiteral("SecondsBetweenBackups")).toInt()},
            {QStringLiteral("backupsKept"), d->field(QStringLiteral("NumberOfBackupsKept")).toInt()},
            {QStringLiteral("location"), QVariantMap{{QStringLiteral("oid"), QString::number(d->ref(QStringLiteral("Location")))},
                                                      {QStringLiteral("path"), loc ? loc->str(QStringLiteral("DisplayPath")) : QString()},
                                                      {QStringLiteral("name"), loc ? loc->str(QStringLiteral("Name")) : QString()}}},
            {QStringLiteral("status"), statusMap(g, d->ref(QStringLiteral("Status")))},
        };
    }
    QVariantMap immediate;
    if (const RoonObject *im = bk ? g.object(bk->ref(QStringLiteral("ImmediateBackup"))) : nullptr)
        immediate = statusMap(g, im->ref(QStringLiteral("Status")));
    QVariantMap restore;
    if (const RoonObject *rs = bk ? g.object(bk->ref(QStringLiteral("RestoreProgress"))) : nullptr)
        restore = {{QStringLiteral("state"), rs->str(QStringLiteral("ProgressState"))}, {QStringLiteral("result"), rs->str(QStringLiteral("ResultStatus"))},
                   {QStringLiteral("percent"), nullableInt(rs, "ProgressPercent")}};
    m_roon->setBackups({{QStringLiteral("schedules"), schedules}, {QStringLiteral("immediate"), immediate}, {QStringLiteral("restore"), restore},
                        {QStringLiteral("items"), m_backupItems}, {QStringLiteral("itemsFor"), QString::number(m_backupItemsFor)}});
}

void LiveSource::loadBackupItems(quint64 location)
{
    const RoonObject *loc = m_session->graph().object(location);
    if (!loc || !loc->typeName.endsWith(QLatin1String(".FileSystemEntry")))
        return;
    m_backupItemsFor = location;
    m_backupItems.clear();
    const Call c = calls::backupsGetRestoreItems(location);
    const quint64 backups = m_session->graph().object(m_session->serviceOid(QStringLiteral("Broker")))->ref(QStringLiteral("Backups"));
    QPointer<LiveSource> self(this);
    m_session->call(backups, c.service, c.method, c.types, c.args, [self, location](const CallResult &r) {
        if (!self || self->m_backupItemsFor != location)
            return;
        QVariantList rows;
        if (r.success)
            for (const QVariant &v : self->m_session->graph().decodeListReturn(r.payload)) {
                const QVariantMap m = v.toMap();
                rows << QVariantMap{{QStringLiteral("machineName"), m.value(QStringLiteral("MachineName"))}, {QStringLiteral("machineId"), m.value(QStringLiteral("MachineId"))},
                                    {QStringLiteral("backupName"), m.value(QStringLiteral("BackupName"))}, {QStringLiteral("dateMs"), ticksToMs(m.value(QStringLiteral("DateUtc")))},
                                    {QStringLiteral("description"), m.value(QStringLiteral("Description"))}};
            }
        else
            self->m_roon->notify(QStringLiteral("Roon couldn't list the backups (%1).").arg(r.status));
        self->m_backupItems = rows;
        self->publishBackups();
    }, 30000);
}

void LiveSource::publishLibraryMaintenance()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon->setLibraryMaintenance({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid(QStringLiteral("Broker")));
    const RoonObject *st = broker ? g.object(broker->ref(QStringLiteral("Settings"))) : nullptr;
    auto b = [&](const char *f) { return st && st->field(QLatin1String(f)).toBool(); };
    auto n = [&](const char *f) { return st ? st->field(QLatin1String(f)).toInt() : 0; };
    const QStringList speeds{QStringLiteral("Off"), QStringLiteral("Normal"), QStringLiteral("Fast"), QStringLiteral("Scheduled")};
    QVariantMap out = m_maintenance;
    out.insert(QStringLiteral("analysis"), QVariantMap{
        {QStringLiteral("supported"), b("AnalysisSupported")},
        {QStringLiteral("speed"), speeds.value(n("AnalysisSpeed"))},
        {QStringLiteral("speedDefault"), speeds.value(n("AnalysisSpeedDefault"))},
        {QStringLiteral("onDemandSupported"), b("OnDemandAnalysisSpeedSupported")},
        {QStringLiteral("onDemand"), speeds.value(n("OnDemandAnalysisSpeed"))},
        {QStringLiteral("onDemandDefault"), speeds.value(n("OnDemandAnalysisSpeedDefault"))},
        {QStringLiteral("parallelSupported"), b("ParallelAnalysisSupported")},
        {QStringLiteral("parallel"), n("ParallelAnalysis")},
        {QStringLiteral("parallelDefault"), n("ParallelAnalysisDefault")},
        {QStringLiteral("parallelMax"), n("ParallelAnalysisMaxValue")},
        {QStringLiteral("scheduleStart"), n("BackgroundWorkScheduledStartSecondsAfterMidnight")},
        {QStringLiteral("scheduleEnd"), n("BackgroundWorkScheduledEndSecondsAfterMidnight")},
        {QStringLiteral("scheduleDisabled"), b("BackgroundWorkSchedulingDisabled")},
    });
    m_roon->setLibraryMaintenance(out);
}

void LiveSource::loadMaintenance()
{
    const Call c = calls::libraryGetMaintenanceInfo();
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), c.service, c.method, c.types, c.args, [self](const CallResult &r) {
        if (!self || !r.success)
            return;
        const QVariantMap m = self->m_session->graph().decodeReturnValue(r.payload).toMap();
        self->m_maintenance.insert(QStringLiteral("counts"), QVariantMap{
            {QStringLiteral("available"), m.value(QStringLiteral("AvailableTrackCount")).toInt()},
            {QStringLiteral("total"), m.value(QStringLiteral("TotalTrackCount")).toInt()},
            {QStringLiteral("deleted"), m.value(QStringLiteral("DeletedTrackCount")).toInt()},
            {QStringLiteral("unconfigured"), m.value(QStringLiteral("UnconfiguredStorageTrackCount")).toInt()},
            {QStringLiteral("disabled"), m.value(QStringLiteral("DisabledStorageTrackCount")).toInt()}});
        self->publishLibraryMaintenance();
    }, 20000);
}

void LiveSource::loadSkippedFiles()
{
    const Call c = calls::libraryGetSkippedFiles();
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), c.service, c.method, c.types, c.args, [self](const CallResult &r) {
        if (!self)
            return;
        if (!r.success) {
            self->m_roon->notify(QStringLiteral("Roon couldn't list the skipped files (%1).").arg(r.status));
            return;
        }
        const ObjectGraph &g = self->m_session->graph();
        // Storage location names, by LocationId.
        QHash<QByteArray, QString> names;
        const RoonObject *broker = g.object(self->m_session->serviceOid(QStringLiteral("Broker")));
        const RoonObject *locs = broker ? g.object(broker->ref(QStringLiteral("Locations"))) : nullptr;
        for (const RoonObject *l : g.resolveItems(locs ? g.object(locs->ref(QStringLiteral("Locations"))) : nullptr))
            names.insert(l->field(QStringLiteral("LocationId")).toByteArray(),
                         l->str(QStringLiteral("DisplayName")).isEmpty() ? l->str(QStringLiteral("Name")) : l->str(QStringLiteral("DisplayName")));
        QVariantList rows;
        for (const QVariant &v : g.decodeListReturn(r.payload)) {
            const QVariantMap m = v.toMap();
            const QVariantMap cl = m.value(QStringLiteral("ContentLocation")).toMap();
            rows << QVariantMap{{QStringLiteral("storage"), names.value(cl.value(QStringLiteral("LocationId")).toByteArray())},
                                {QStringLiteral("path"), cl.value(QStringLiteral("RelativePath")).toString()},
                                {QStringLiteral("reason"), m.value(QStringLiteral("Reason")).toString()},
                                {QStringLiteral("size"), m.value(QStringLiteral("FileSize")).isValid() ? QVariant(m.value(QStringLiteral("FileSize")).toLongLong()) : QVariant()},
                                {QStringLiteral("createdMs"), ticksToMs(m.value(QStringLiteral("CreationTime")))},
                                {QStringLiteral("modifiedMs"), ticksToMs(m.value(QStringLiteral("ModificationTime")))}};
        }
        self->m_maintenance.insert(QStringLiteral("skipped"), rows);
        self->publishLibraryMaintenance();
    }, 60000);
}

void LiveSource::loadImportSettings()
{
    const Call c = calls::libraryGetSettingsInfo();
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), c.service, c.method, c.types, c.args, [self](const CallResult &r) {
        if (!self || !r.success)
            return;
        QVariantMap m = self->m_session->graph().decodeReturnValue(r.payload).toMap();
        m.remove(QStringLiteral("$type"));
        self->m_maintenance.insert(QStringLiteral("import"), m);
        self->publishLibraryMaintenance();
    }, 20000);
}

// ---- zone settings and device setup -----------------------------------------------------------------------

void LiveSource::publishZoneSetup()
{
    const RoonObject *zone = internalZone();
    if (!zone) {
        m_roon->setZoneSetup({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    QVariantList endpoints;
    for (const RoonObject *e : g.resolveItems(g.object(zone->ref(QStringLiteral("Endpoints"))))) {
        const RoonObject *dev = g.object(e->ref(QStringLiteral("Device")));
        endpoints << QVariantMap{
            {QStringLiteral("oid"), QString::number(e->oid)},
            {QStringLiteral("name"), e->str(QStringLiteral("Name"))},
            {QStringLiteral("available"), e->field(QStringLiteral("IsAvailable")).toBool()},
            {QStringLiteral("deviceOid"), QString::number(dev ? dev->oid : 0)},
            {QStringLiteral("deviceType"), dev ? dev->typeName.section(QLatin1Char('.'), -1) : QString()},
            {QStringLiteral("product"), productMap(g, e->ref(QStringLiteral("Product")))},
            {QStringLiteral("bridgeProduct"), productMap(g, e->ref(QStringLiteral("BridgeProduct")))},
            {QStringLiteral("productState"), dev ? dev->str(QStringLiteral("ProductState")) : QString()},
            {QStringLiteral("supportsAutoSleep"), e->field(QStringLiteral("SupportsAutoSleep")).toBool()},
            {QStringLiteral("autoSleepEnabled"), e->field(QStringLiteral("IsAutoSleepEnabled")).toBool()},
            {QStringLiteral("supportsStandby"), e->field(QStringLiteral("SupportsStandby")).toBool()},
            {QStringLiteral("isStandby"), e->field(QStringLiteral("IsStandby")).toBool()},
            {QStringLiteral("supportsVolumeLimits"), e->field(QStringLiteral("SupportsVolumeLimits")).toBool()},
            {QStringLiteral("volumeHardLimitMin"), e->field(QStringLiteral("VolumeHardLimitMin")).toDouble()},
            {QStringLiteral("volumeHardLimitMax"), e->field(QStringLiteral("VolumeHardLimitMax")).toDouble()},
            {QStringLiteral("volumeSoftLimit"), e->field(QStringLiteral("VolumeSoftLimit")).toDouble()},
            {QStringLiteral("minVolume"), e->field(QStringLiteral("MinVolumeDouble")).toDouble()},
            {QStringLiteral("maxVolume"), e->field(QStringLiteral("MaxVolumeDouble")).toDouble()},
        };
    }
    QVariantMap setup{{QStringLiteral("active"), m_setupOid != 0}, {QStringLiteral("kind"), m_setupKind},
                      {QStringLiteral("endpoint"), QString::number(m_setupEndpoint)}, {QStringLiteral("error"), m_setupError}};
    if (const RoonObject *s = m_setupOid ? g.object(m_setupOid) : nullptr) {
        auto b = [&](const char *f) { return s->field(QLatin1String(f)).toBool(); };
        setup.insert(QStringLiteral("loaded"), s->loaded);
        setup.insert(QStringLiteral("hasUnsavedChanges"), b("HasUnsavedChanges"));
        setup.insert(QStringLiteral("autoStandby"), QVariantMap{
            {QStringLiteral("supported"), b("SupportsAutoSleepSeconds")},
            {QStringLiteral("values"), intsOf(g, s->ref(QStringLiteral("SupportedAutoSleepSecondsValues")))},
            {QStringLiteral("seconds"), nullableInt(s, "AutoSleepSeconds")}});
        setup.insert(QStringLiteral("volumeLimits"), QVariantMap{
            {QStringLiteral("supported"), b("SupportsVolumeLimits")},
            {QStringLiteral("hardMin"), s->field(QStringLiteral("VolumeHardLimitMin")).toDouble()},
            {QStringLiteral("hardMax"), s->field(QStringLiteral("VolumeHardLimitMax")).toDouble()},
            {QStringLiteral("soft"), s->field(QStringLiteral("VolumeSoftLimit")).toDouble()}});
        setup.insert(QStringLiteral("device"), QVariantMap{
            {QStringLiteral("supportsProduct"), b("SupportsProduct")}, {QStringLiteral("product"), productMap(g, s->ref(QStringLiteral("Product")))},
            {QStringLiteral("supportsBridgedProduct"), b("SupportsBridgedProduct")}, {QStringLiteral("bridgedProduct"), productMap(g, s->ref(QStringLiteral("BridgedProduct")))},
            {QStringLiteral("supportsIsPrivate"), b("SupportsIsPrivate")}, {QStringLiteral("isPrivate"), b("IsPrivate")}});
    }
    // Zone::Name is empty while the zone keeps its default name; Roon then shows the name made from
    // its outputs, which is the selected zone's display name (zoneSetup follows the selected zone).
    QString zoneName = zone->str(QStringLiteral("Name"));
    if (zoneName.isEmpty())
        zoneName = m_roon->currentZone().value(QStringLiteral("name")).toString();
    m_roon->setZoneSetup({
        {QStringLiteral("zone"), QVariantMap{{QStringLiteral("oid"), QString::number(zone->oid)}, {QStringLiteral("name"), zoneName},
                                             {QStringLiteral("iconKey"), zone->str(QStringLiteral("IconKey"))}}},
        {QStringLiteral("endpoints"), endpoints}, {QStringLiteral("setup"), setup}, {QStringLiteral("products"), m_products}});
}

void LiveSource::beginZoneSetup(quint64 endpoint, const QString &kind)
{
    const ObjectGraph &g = m_session->graph();
    const RoonObject *e = g.object(endpoint);
    const RoonObject *dev = e && e->typeName.endsWith(QLatin1String(".Endpoint")) ? g.object(e->ref(QStringLiteral("Device"))) : nullptr;
    if (!dev || !(kind == QLatin1String("autoStandby") || kind == QLatin1String("volumeLimits") || kind == QLatin1String("device")))
        return;
    endZoneSetup(false);   // also invalidates a BeginSetup that is still on its way
    const int seq = m_setupSeq;
    m_setupEndpoint = endpoint;
    m_setupKind = kind;
    m_setupError.clear();
    // The device object's own type picks the BeginSetup overload ("RaatAudioDevice", "SonosAudioDevice", ...). The
    // Auto standby and Volume limits popups avoid disruption; the full Device Setup dialog does not.
    const Call c = calls::beginSetup(m_session->remoting(), dev->typeName.section(QLatin1Char('.'), -1), kind != QLatin1String("device"));
    QPointer<LiveSource> self(this);
    m_session->call(dev->oid, c.service, c.method, c.types, c.args, [self, seq](const CallResult &r) {
        if (!self || !self->m_session)
            return;
        const QVariant v = r.success ? self->m_session->graph().decodeReturnValue(r.payload) : QVariant();
        const quint64 oid = v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
        if (seq != self->m_setupSeq) {   // cancelled, or another zone / device picked meanwhile: close what the Core opened
            if (oid) {
                const Call ab = calls::setupAbort();
                self->m_session->call(oid, ab.service, ab.method, ab.types, ab.args, [](const CallResult &) {}, 20000);
            }
            return;
        }
        if (!oid) {
            self->m_setupError = r.status.isEmpty() ? QStringLiteral("Failed") : r.status;
            self->m_setupEndpoint = 0;
            self->m_setupKind.clear();
            self->m_roon->notify(QStringLiteral("Roon couldn't open the device settings (%1).").arg(r.status));
        } else {
            self->m_session->retain(oid);
            self->m_setupOid = oid;
        }
        self->publishZoneSetup();
    }, 20000);
    publishZoneSetup();
}

void LiveSource::endZoneSetup(bool commit)
{
    ++m_setupSeq;
    const quint64 oid = std::exchange(m_setupOid, 0);
    m_setupEndpoint = 0;
    m_setupKind.clear();
    if (!oid || !m_session)
        return;
    const Call c = commit ? calls::setupCommit() : calls::setupAbort();
    QPointer<LiveSource> self(this);
    m_session->call(oid, c.service, c.method, c.types, c.args, [self, oid, commit](const CallResult &r) {
        if (!self || !self->m_session)
            return;
        self->m_session->release(oid);
        if (!r.success)
            self->m_roon->notify(commit ? QStringLiteral("Roon couldn't save the device settings (%1).").arg(r.status)
                                        : QStringLiteral("Roon couldn't close the device settings (%1).").arg(r.status));
    }, 20000);
    publishZoneSetup();
}

void LiveSource::resetGapState()
{
    // These oids went with the session: never release or call them on the next one.
    m_editHeld.clear();
    m_editLayers.clear();
    m_editInfoRaw.clear();
    m_editOid = 0;
    m_editKind.clear();
    m_setupOid = 0;
    m_setupEndpoint = 0;
    m_setupKind.clear();
    m_productHeld.clear();
    m_products.clear();
    m_suggestHeld.clear();
    m_waveList = 0;
    m_waveCount = -1;
    m_extrasKey.clear();
    m_backupItems.clear();
    m_backupItemsFor = 0;
    m_maintenance.clear();
    m_stationHeld.clear();
    m_stationReceived.clear();
    m_liveRadio.clear();
    m_extras.clear();
    // Round 3 (LiveViews.cpp / LiveMore.cpp): everything held on the old session.
    m_viewHeld.clear();
    m_tagTargets.clear();
    m_alertToasts.clear();
    m_discoverOid = 0;
    m_statsMoreOid = 0;
    m_exportHeld.clear();
    ++m_discoverSeq;
    ++m_statsMoreSeq;
    ++m_exportSeq;
    m_focusInfoKind = QStringLiteral("Album");
    ++m_setupSeq;
    ++m_suggestSeq;
    ++m_editSeq;
    // What these props showed belonged to the old session.
    m_roon->setEditInfo({});
    m_roon->setServerSettings({});
    m_roon->setBackups({});
    m_roon->setLibraryMaintenance({});
    m_roon->setServiceLogins({});
    m_roon->setZoneSetup({});
    m_roon->setSearchSuggest({});
    m_roon->setWaveform({});
    m_roon->setArtistExtras({});
    m_roon->setLiveRadio({});
}

bool LiveSource::handleCoreSettingsCommand(const QString &command, const QVariantMap &args)
{
    static const QSet<QString> mine{
        QStringLiteral("coreLoad"), QStringLiteral("coreSetMachineName"), QStringLiteral("coreSetEnableSqueezebox"), QStringLiteral("coreSetEnableServer"),
        QStringLiteral("coreSetUpdateMode"), QStringLiteral("coreSetSongcastSubnet"), QStringLiteral("coreAddHqPlayer"),
        QStringLiteral("backupsFind"), QStringLiteral("backupNowAutomatic"), QStringLiteral("backupNowManual"),
        QStringLiteral("maintenanceLoad"), QStringLiteral("libraryCleanUp"), QStringLiteral("skippedFilesLoad"), QStringLiteral("analysisSet"),
        QStringLiteral("importSettingsLoad"), QStringLiteral("importSettingsSet"),
        QStringLiteral("zoneIcon"), QStringLiteral("zoneSetupLoad"), QStringLiteral("zoneSetupBegin"), QStringLiteral("zoneSetupAutoStandby"),
        QStringLiteral("zoneSetupVolumeLimits"), QStringLiteral("zoneSetupProducts"), QStringLiteral("zoneSetupIdentify"),
        QStringLiteral("zoneSetupSave"), QStringLiteral("zoneSetupCancel"), QStringLiteral("pauseAllZones"), QStringLiteral("muteAll"),
    };
    if (!mine.contains(command))
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid(QStringLiteral("Broker")));
    const quint64 settings = broker ? broker->ref(QStringLiteral("Settings")) : 0;
    const quint64 transport = broker ? broker->ref(QStringLiteral("Transport")) : 0;
    const quint64 backups = broker ? broker->ref(QStringLiteral("Backups")) : 0;
    const quint64 library = m_session->serviceOid(QStringLiteral("Library"));
    QPointer<LiveSource> self(this);
    // Send one call on `target`; failures become a message, success republishes.
    auto send = [&](quint64 target, const Call &c, const QString &failed, const QString &ok = QString()) {
        if (!target)
            return;
        if (!c.reply) {
            m_session->callNoReply(target, c.service, c.method, c.types, c.args);
            m_coreSettingsTimer.start();
            return;
        }
        m_session->call(target, c.service, c.method, c.types, c.args, [self, failed, ok](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(failed.arg(r.status));
            else if (!ok.isEmpty())
                self->m_roon->notify(ok);
            self->m_coreSettingsTimer.start();
        }, 30000);
    };
    auto settingsOf = [&](const char *f) { const RoonObject *s = g.object(settings); return s && s->field(QLatin1String(f)).toBool(); };

    if (command == QLatin1String("coreLoad")) {
        publishServerSettings();
        publishServiceLogins();
        publishBackups();
        loadMaintenance();
        publishLibraryMaintenance();
    } else if (command == QLatin1String("coreSetMachineName")) {
        const QString name = args.value(QStringLiteral("name")).toString().trimmed();
        if (!name.isEmpty())
            send(settings, calls::settingsSetMachineName(name), QStringLiteral("Roon couldn't rename the server (%1)."));
    } else if (command == QLatin1String("coreSetEnableSqueezebox")) {
        if (settingsOf("EnableSqueezeboxSupported"))
            send(settings, calls::settingsSetEnableSqueezebox(args.value(QStringLiteral("on")).toBool()), {});
    } else if (command == QLatin1String("coreSetEnableServer")) {
        // "Accept connections from remotes": turning it off can cut off the remote this daemon is, so frontends confirm first.
        if (settingsOf("EnableServerSupported"))
            send(settings, calls::settingsSetEnableServer(args.value(QStringLiteral("on")).toBool()), {});
    } else if (command == QLatin1String("coreSetUpdateMode")) {
        const QVariant v = args.value(QStringLiteral("mode"));
        const QStringList names{QStringLiteral("AutoCompatible"), QStringLiteral("AutoAlways"), QStringLiteral("AskAlways")};
        const int mode = names.contains(v.toString()) ? int(names.indexOf(v.toString())) : v.toInt();
        if (settingsOf("UpdatesSupported") && mode >= 0 && mode < 3)
            send(settings, calls::settingsSetUpdateMode(mode), QStringLiteral("Roon couldn't change the update setting (%1)."));
    } else if (command == QLatin1String("coreSetSongcastSubnet")) {
        send(transport, calls::transportSetSongcastSubnet(args.value(QStringLiteral("subnet")).toString().trimmed()),
             QStringLiteral("Roon couldn't set the subnet (%1)."));
    } else if (command == QLatin1String("coreAddHqPlayer")) {
        const QString host = args.value(QStringLiteral("host")).toString().trimmed();
        const RoonObject *t = g.object(transport);
        if (!host.isEmpty() && t && t->field(QStringLiteral("SupportsAddHQPlayerAudioDevice")).toBool())
            send(transport, calls::transportAddHQPlayer(host), QStringLiteral("Failed to add HQPlayer (%1)."), QStringLiteral("HQPlayer added!"));
    } else if (command == QLatin1String("backupsFind")) {
        loadBackupItems(args.value(QStringLiteral("location")).toULongLong());
    } else if (command == QLatin1String("backupNowAutomatic")) {
        // A scheduled backup's own destination.
        const RoonObject *d = g.object(args.value(QStringLiteral("oid")).toULongLong());
        if (d && d->typeName.endsWith(QLatin1String(".AutomaticBackupDestination")))
            send(backups, calls::backupsStartAutomaticNow(d->oid), {});
    } else if (command == QLatin1String("backupNowManual")) {
        // A folder from the storage picker (storageDrives / storageEntries): Roon's "Manual backup" > Start.
        const RoonObject *e = g.object(args.value(QStringLiteral("entry")).toULongLong());
        if (e && e->typeName.endsWith(QLatin1String(".FileSystemEntry")) && e->field(QStringLiteral("IsDirectory")).toBool())
            send(backups, calls::backupsStartImmediateNow(e->oid), {});
    } else if (command == QLatin1String("maintenanceLoad")) {
        loadMaintenance();
    } else if (command == QLatin1String("libraryCleanUp")) {
        const bool all = !args.contains(QStringLiteral("deleted")) && !args.contains(QStringLiteral("unconfigured")) && !args.contains(QStringLiteral("disabled"));
        const Call c = calls::libraryPerformMaintenance(m_session->remoting(), all || args.value(QStringLiteral("deleted")).toBool(),
                                                        all || args.value(QStringLiteral("unconfigured")).toBool(), all || args.value(QStringLiteral("disabled")).toBool());
        m_session->call(library, c.service, c.method, c.types, c.args, [self](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(QStringLiteral("Roon couldn't clean up the library (%1).").arg(r.status));
            self->loadMaintenance();
        }, 120000);
    } else if (command == QLatin1String("skippedFilesLoad")) {
        loadSkippedFiles();
    } else if (command == QLatin1String("analysisSet")) {
        const QStringList speeds{QStringLiteral("Off"), QStringLiteral("Normal"), QStringLiteral("Fast"), QStringLiteral("Scheduled")};
        auto speedOf = [&](const char *k) {
            const QVariant v = args.value(QLatin1String(k));
            return speeds.contains(v.toString()) ? int(speeds.indexOf(v.toString())) : v.toInt();
        };
        if (args.contains(QStringLiteral("speed")))
            send(settings, calls::settingsSetAnalysisSpeed(speedOf("speed")), {});
        if (args.contains(QStringLiteral("onDemand")))
            send(settings, calls::settingsSetOnDemandAnalysisSpeed(speedOf("onDemand")), {});
        if (args.contains(QStringLiteral("parallel")))
            send(settings, calls::settingsSetParallelAnalysis(qMax(1, args.value(QStringLiteral("parallel")).toInt())), {});
        if (args.contains(QStringLiteral("scheduleStart")) || args.contains(QStringLiteral("scheduleEnd"))) {
            const RoonObject *s = g.object(settings);
            send(settings, calls::settingsSetBackgroundWorkSchedule(
                     args.value(QStringLiteral("scheduleStart"), s ? s->field(QStringLiteral("BackgroundWorkScheduledStartSecondsAfterMidnight")) : 0).toInt(),
                     args.value(QStringLiteral("scheduleEnd"), s ? s->field(QStringLiteral("BackgroundWorkScheduledEndSecondsAfterMidnight")) : 0).toInt()), {});
        }
        if (args.contains(QStringLiteral("scheduleDisabled")))
            send(settings, calls::settingsSetBackgroundWorkSchedulingDisabled(args.value(QStringLiteral("scheduleDisabled")).toBool()), {});
    } else if (command == QLatin1String("importSettingsLoad")) {
        loadImportSettings();
    } else if (command == QLatin1String("importSettingsSet")) {
        const QVariantMap changes = args.value(QStringLiteral("changes")).toMap();
        if (changes.isEmpty())
            return true;
        const Call c = calls::libraryEditSettings(m_session->remoting(), changes);
        m_session->call(library, c.service, c.method, c.types, c.args, [self](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(QStringLiteral("Roon couldn't save the import settings (%1).").arg(r.status));
            self->loadImportSettings();
        }, 30000);
    } else if (command == QLatin1String("zoneIcon")) {
        if (const RoonObject *z = internalZone(); z && !args.value(QStringLiteral("key")).toString().isEmpty())
            send(z->oid, calls::zoneSetIconKey(args.value(QStringLiteral("key")).toString()), QStringLiteral("Roon couldn't change the zone icon (%1)."));
    } else if (command == QLatin1String("zoneSetupLoad")) {
        publishZoneSetup();
    } else if (command == QLatin1String("zoneSetupBegin")) {
        beginZoneSetup(args.value(QStringLiteral("endpoint")).toULongLong(), args.value(QStringLiteral("kind")).toString());
    } else if (command == QLatin1String("zoneSetupAutoStandby")) {
        // seconds from setup.autoStandby.values, null = "Never".
        if (m_setupOid) {
            std::optional<int> secs;
            if (args.value(QStringLiteral("seconds")).isValid() && !args.value(QStringLiteral("seconds")).isNull())
                secs = args.value(QStringLiteral("seconds")).toInt();
            send(m_setupOid, calls::setupSetAutoSleep(secs), QStringLiteral("Roon couldn't set auto standby (%1)."));
        }
    } else if (command == QLatin1String("zoneSetupVolumeLimits")) {
        if (m_setupOid) {
            auto opt = [&](const char *k) -> std::optional<double> {
                const QVariant v = args.value(QLatin1String(k));
                return v.isValid() && !v.isNull() ? std::optional<double>(v.toDouble()) : std::nullopt;
            };
            send(m_setupOid, calls::setupSetVolumeLimits(opt("hardMin"), opt("hardMax"), opt("soft")), QStringLiteral("Roon couldn't set the volume limits (%1)."));
        }
    } else if (command == QLatin1String("zoneSetupProducts")) {
        // Identify this device: DeviceDb::GetProducts, then zoneSetupIdentify {product} picks one.
        const RoonObject *t = g.object(transport);
        const quint64 deviceDb = t ? t->ref(QStringLiteral("DeviceDb")) : 0;
        if (!deviceDb)
            return true;
        const Call c = calls::deviceDbGetProducts(m_session->remoting(), args.value(QStringLiteral("filter")).toString().trimmed());
        m_session->call(deviceDb, c.service, c.method, c.types, c.args, [self](const CallResult &r) {
            if (!self)
                return;
            const QVariant v = r.success ? self->m_session->graph().decodeReturnValue(r.payload) : QVariant();
            const quint64 list = v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
            for (quint64 o : std::exchange(self->m_productHeld, {}))
                self->m_session->release(o);
            if (!list) {
                self->m_products.clear();
                self->publishZoneSetup();
                return;
            }
            self->m_session->retain(list);
            self->m_productHeld << list;
            self->untilComplete([self, list] {
                const ObjectGraph &g = self->m_session->graph();
                QVariantList rows;
                bool complete = g.object(list) != nullptr;
                for (const RoonObject *p : g.resolveItems(g.object(list))) {
                    if (p->str(QStringLiteral("FriendlyName")).isEmpty()) {
                        complete = false;
                        continue;
                    }
                    rows << productMap(g, p->oid);
                    if (rows.size() >= 200)
                        break;
                }
                self->m_products = rows;
                self->publishZoneSetup();
                return complete;
            }, 10);
        }, 20000);
    } else if (command == QLatin1String("zoneSetupIdentify")) {
        const RoonObject *p = g.object(args.value(QStringLiteral("product")).toULongLong());
        if (m_setupOid && m_setupKind == QLatin1String("device") && p && p->typeName.endsWith(QLatin1String(".Product")))
            send(m_setupOid, calls::setupSetProduct(p->oid), QStringLiteral("Roon couldn't identify the device (%1)."));
    } else if (command == QLatin1String("zoneSetupSave")) {
        endZoneSetup(true);
    } else if (command == QLatin1String("zoneSetupCancel")) {
        endZoneSetup(false);
    } else if (command == QLatin1String("pauseAllZones")) {
        // No broker call: Zone::Pause on every zone that can pause (Roon's zone picker footer, "Pause all").
        for (const RoonObject *z : liveZones())
            if (z->field(QStringLiteral("IsPauseAllowed")).toBool())
                m_session->callNoReply(z->oid, QStringLiteral("Zone"), QStringLiteral("Pause"), {}, {});
    } else if (command == QLatin1String("muteAll")) {
        // The volume popup's "Mute all" / "UnMute all": Endpoint::SetMute on each endpoint of the selected zone.
        const RoonObject *z = internalZone();
        const Call c = calls::endpointSetMute(args.value(QStringLiteral("on"), true).toBool());
        for (const RoonObject *e : z ? g.resolveItems(g.object(z->ref(QStringLiteral("Endpoints")))) : QList<const RoonObject *>{})
            m_session->callNoReply(e->oid, c.service, c.method, c.types, c.args);
    }
    return true;
}

} // namespace loom
