// LiveSource2: the Core services behind Roon's shell (backend batch 11 of docs/roon-parity.md): bookmarks shared through
// ClientData (topbar.broo), Core messages for the notifications bell and the message hero (messages.broo, Messages.cs),
// the library load / database states (login.broo win_apploading, win_database_is_corrupt,
// win_database_storage_unavailable), the "No internet access" alert (alertbar.broo), opening a shared link
// (RootBase._ParseBackToAppUrl -> Sharing::TranslateShareLink), the streaming playlist sync and TIDAL favourites-limit
// toasts (alerts.broo) and the import location picker (import.broo). See docs/ipc-protocol.md "Shell services".
#include "LiveSource2.h"
#include "HttpFetch2.h"
#include "LiveBookmarks2.h"
#include "LiveRows2.h"
#include "RowExtras2.h"

#include "roon2/intern/CatalogCalls.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/IniSettings.h"
#include "base/ReleaseCheck.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <format>
#include <random>
#include <thread>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jstr;

namespace {

constexpr const char *kBookmarkOrderKey = "coreBookmarks/order";   // Roon keeps the order client-side (settings.bookmarks)

const Value &vget(const ValueMap &m, const std::string &key)
{
    static const Value none;
    const auto it = m.find(key);
    return it == m.end() ? none : it->second;
}

// Guid.NewGuid().ToString(): 8-4-4-4-12 lower-case hex, version 4.
std::string newGuid()
{
    static std::mt19937_64 rng{std::random_device{}()};
    uint8_t b[16];
    for (int i = 0; i < 16; i += 8) {
        const uint64_t r = rng();
        for (int j = 0; j < 8; ++j)
            b[i + j] = uint8_t(r >> (8 * j));
    }
    b[6] = uint8_t((b[6] & 0x0f) | 0x40);
    b[8] = uint8_t((b[8] & 0x3f) | 0x80);
    std::string out;
    for (int i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10)
            out += '-';
        out += std::format("{:02x}", b[i]);
    }
    return out;
}

// A .NET DateTime as the graph holds it (DateTime.ToBinary): ms since the epoch, 0 for none.
int64_t dateMs(const Value &v)
{
    if (!v.isValid())
        return 0;
    const int64_t ticks = int64_t(uint64_t(v.toULongLong()) & 0x3fffffffffffffffULL);
    return ticks <= 621355968000000000LL ? 0 : (ticks - 621355968000000000LL) / 10000;
}

// Broker.<member> (ClientData, Messaging, LoadStatus, NetworkStatus, Locations): the Broker's own ref, else the one object
// of that type (there is one per connection).
const RoonObject *brokerPart(const ObjectGraph &g, uint64_t brokerOid, const char *member)
{
    const RoonObject *broker = g.object(brokerOid);
    if (const RoonObject *o = broker ? g.object(broker->ref(member)) : nullptr)
        return o;
    return g.first(member);
}

// Messages.eval_rule: and / or over Rules, == / != on a client value, numeric ops on roonVersion only; anything else is false.
bool evalRule(const ObjectGraph &g, const ValueMap &rule, int version, const std::string &platform)
{
    if (rule.empty())
        return true;   // a null rule forces true
    auto at = [&](const char *k) {
        const auto it = rule.find(k);
        return it == rule.end() ? std::string() : it->second.toString();
    };
    const std::string op = at("Op");
    const std::string field = at("Field");
    const std::string value = at("Value");
    auto clientValue = [&]() -> std::string {
        if (field == "roonVersion")
            return std::to_string(version);
        if (field == "roonPlatform")
            return platform;
        if (field == "roonProduct")
            return "Roon";
        return newGuid();   // "unsupported Field ... returning new GUID to compare false"
    };
    if (op == "and" || op == "or") {
        const auto it = rule.find("Rules");
        const ValueList subs = it == rule.end() ? ValueList() : g.decodeInlineList(it->second.toByteArray());
        bool all = true, any = false;
        for (const Value &s : subs) {
            const bool r = evalRule(g, s.toMap(), version, platform);
            all = all && r;
            any = any || r;
        }
        return op == "and" ? all : any;
    }
    if (op == "==")
        return clientValue() == value;
    if (op == "!=")
        return clientValue() != value;
    if (op == "<" || op == "<=" || op == ">" || op == ">=") {
        if (field != "roonVersion")
            return false;
        const auto want = loom::base::parseInt64(value);
        if (!want)
            return false;
        return op == "<" ? version < *want : op == "<=" ? version <= *want : op == ">" ? version > *want : version >= *want;
    }
    return false;
}

std::string messageStatusName(int s)
{
    return s == 1 ? "Seen" : s == 2 ? "Engaged" : "Delivered";   // MessageStatus: Delivered 0, Seen 1, Engaged 2
}

} // namespace

// A replaced or closed session took its objects along: never release, Destroy or read these oids on the next one.
void LiveSource2::resetShellState()
{
    m_shellConn.disconnect();
    m_shellTimer.stop();
    m_messageOids.clear();
    m_nugsShows.clear();
    m_tidalLimitBump = -1;
    m_radioStationConn.disconnect();
    m_radioStationOid = 0;
    m_radioCategoryOid = 0;
    ++m_radioPageSeq;
    m_shareCardOid = 0;
    ++m_shareSeq;
    ++m_spreadsheetSeq;
    m_shareCard = Json::object();
    m_modelStatus = Json::object();
    for (const char *p : {"radioStation", "radioCategory", "shareCard", "modelStatus", "coreMessages", "libraryStatus", "importLocations"})
        if (const Json &v = m_roon.props().get(p); v.is_object() && !v.empty())
            m_roon.props().set(p, Json::object());
}

void LiveSource2::watchShell()
{
    m_shellConn.disconnect();
    m_nugsShows.clear();   // oids are per session (LiveCatalog2.cpp, loadShelf)
    m_modelStatus = Json::object();
    m_roon.props().set("modelStatus", m_modelStatus);
    m_tidalLimitBump = -1;
    if (!m_session)
        return;
    m_shellTimer.setSingleShot(true);
    m_shellTimer.setInterval(150);
    m_shellTimer.setCallback([this] {
        publishBookmarks();
        publishCoreMessages();
        publishLibraryStatus();
        publishImportLocations();
        publishAlerts();   // the "No internet access" row
        // The Core's switches for the export and share entries: Library.SupportsDumpToExcel2 (the Excel card; the client
        // answers NotSupported without it), Sharing.SupportsLinkSharing (ED-018: link sharing vs the image card).
        const RoonObject *lib = m_session ? m_session->graph().object(m_session->serviceOid("Library")) : nullptr;
        const RoonObject *sharing = m_session ? m_session->graph().first("Sharing") : nullptr;
        m_roon.props().set("shareSupport", Json{{"excel", lib && lib->field("SupportsDumpToExcel2").toBool()},
                                                {"soundiiz", lib != nullptr},
                                                {"linkSharing", sharing && sharing->field("SupportsLinkSharing").toBool()}});
    });
    m_shellConn = m_session->graph().objectChanged.scoped([this](uint64_t oid, const std::string &type, bool) {
        if (type.ends_with(".ClientData") || type.ends_with(".Sharing") || type.ends_with(".Messaging") || type.ends_with(".Message")
            || type.ends_with(".LoadStatus") || type.ends_with(".NetworkStatus") || type.ends_with(".Locations")
            || type.ends_with(".ImportLocationInfo") || loom::base::contains(type, "DataDictionary<string, string>")
            || loom::base::contains(type, "DataList<Sooloos.Broker.Api.Message>")
            || loom::base::contains(type, "DataList<Sooloos.Broker.Api.MessageTemplate>")
            || loom::base::contains(type, "DataList<Sooloos.Broker.Api.Location>") || std::ranges::contains(m_messageOids, oid)) {
            if (!m_shellTimer.isActive())
                m_shellTimer.start();
        }
        if (type.ends_with(".Tidal"))
            tidalFavoritesLimit();
    });
    // Messages.ev_broker_changed: GetMessages once per connection; the list arrives as Messaging.Messages updates.
    if (const uint64_t messaging = m_session->serviceOid("Messaging")) {
        const Call c = calls::messagingGetMessages();
        m_session->call(messaging, c.service, c.method, c.types, c.args, [](const CallResult &) {}, 15000);
    }
    tidalFavoritesLimit();
    m_shellTimer.start();
}

// ---- bookmarks (topbar.broo add_bookmark / get_bookmarks / rename_bookmark / remove_bookmark) -----------------------------

Json LiveSource2::coreBookmarkItems() const
{
    Json all = Json::array();
    if (!m_session)
        return all;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *cd = brokerPart(g, m_session->serviceOid("Broker"), "ClientData");
    const RoonObject *dict = cd ? g.object(cd->ref("Data")) : nullptr;
    std::map<std::string, Json> byId;
    std::vector<std::string> dictOrder;
    for (const Value &kv : dict ? dict->items : ValueList()) {
        const std::string key = kv.get("Key").toString();
        if (!key.starts_with("bookmark_"))
            continue;
        const Json m = loom::base::parseJson(kv.get("Value").toString());   // app.deserialize_map
        if (!m.is_object())
            continue;
        const std::string id = jstr(m, "mode");   // the bookmark's id rides in "mode" (add_bookmark)
        if (id.empty())
            continue;
        byId[id] = Json{{"id", id}, {"name", jstr(m, "name")}, {"type", jstr(m, "type")}, {"data", jget(m, "data")},
                        {"target", bookmarkTarget(jstr(m, "type"), jget(m, "data"))}};   // SH-45, LiveBookmarks2.cpp
        dictOrder.push_back(id);
    }
    // get_bookmarks: the saved order first, then whatever else the Core has.
    std::vector<std::string> order = loom::base::split(loom::base::IniSettings(m_state.settingsFile()).stringValue(kBookmarkOrderKey), ' ', true);
    for (const std::string &id : order)
        if (const auto it = byId.find(id); it != byId.end()) {
            all.push_back(it->second);
            byId.erase(it);
        }
    for (const std::string &id : dictOrder)
        if (const auto it = byId.find(id); it != byId.end()) {
            all.push_back(it->second);
            byId.erase(it);
        }
    return all;
}

void LiveSource2::publishBookmarks()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.props().set("bookmarks", Json{{"supported", false}, {"items", Json::array()}});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *cd = brokerPart(g, m_session->serviceOid("Broker"), "ClientData");
    const RoonObject *dict = cd ? g.object(cd->ref("Data")) : nullptr;
    m_roon.props().set("bookmarks", Json{{"supported", cd != nullptr}, {"loaded", dict && dict->loaded},
                                        {"items", coreBookmarkItems()}});
}

void LiveSource2::saveBookmarkOrder(const std::vector<std::string> &ids)
{
    loom::base::IniSettings s(m_state.settingsFile());
    s.setValue(kBookmarkOrderKey, loom::base::join(ids, " "));
}

// ---- Core messages (Messages.cs, messages.broo, topbar.broo popup_notifications) ----------------------------------------

void LiveSource2::publishCoreMessages()
{
    m_messageOids.clear();
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.props().set("coreMessages", Json{{"items", Json::array()}, {"hasMessages", false}, {"unread", false}});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const uint64_t brokerOid = m_session->serviceOid("Broker");
    const RoonObject *messaging = brokerPart(g, brokerOid, "Messaging");
    // The rule's client values: roonVersion is the client's own Version.MachineValue (a client and its Core run the same
    // build, so the Core's Updates.CurrentVersion stands in); roonPlatform is the client's AppEnvironment.Platform (the
    // Core's Broker.Platform stands in: Roon has no Linux client); roonProduct "Roon" (Debug.Product, RoonMobile -> Roon).
    const RoonObject *updates = brokerPart(g, brokerOid, "Updates");
    const int version = updates ? updates->field("CurrentVersion").get("MachineValue").toInt() : 0;
    const RoonObject *broker = g.object(brokerOid);
    const std::string platform = broker ? broker->str("Platform") : std::string();
    Json items = Json::array();
    bool hasNotification = false, unread = false;
    Json hero;
    for (const RoonObject *m : g.resolveItems(messaging ? g.object(messaging->ref("Messages")) : nullptr)) {
        m_messageOids.push_back(m->oid);
        if (!evalRule(g, m->field("Rule").toMap(), version, platform))
            continue;
        Json templates = Json::object();
        const RoonObject *tl = g.object(m->ref("Templates"));
        if (tl)
            m_messageOids.push_back(tl->oid);
        for (const Value &t : tl ? tl->items : ValueList()) {
            const Value tv = t.isRef() ? Value() : t;
            const std::string key = tv.get("Key").toString();
            if (key.empty())
                continue;
            Json data = loom::base::parseJson(tv.get("TemplateJson").toString());   // template_data
            if (!data.is_object())
                data = Json::object();
            templates[key] = data;
        }
        const int status = m->field("Status").toInt();
        Json row = Json{{"oid", std::to_string(m->oid)}, {"status", messageStatusName(status)}, {"isNew", status == 0},
                        {"createdMs", dateMs(m->field("CreatedAt"))}, {"expiresMs", dateMs(m->field("ExpiresAt"))},
                        {"templates", templates}};
        for (const char *k : {"notification", "hero"})
            if (templates.contains(k)) {
                const Json &d = templates[k];
                row[k] = Json{{"title", jstr(d, "title")}, {"body", jstr(d, "body")}, {"actionLabel", jstr(d, "actionLabel")},
                              {"actionUrl", jstr(d, "actionUrl")}};
            }
        if (templates.contains("notification")) {
            hasNotification = true;
            unread = unread || status == 0;
        }
        if (hero.is_null() && templates.contains("hero"))
            hero = row;
        items.push_back(row);
    }
    m_roon.props().set("coreMessages", Json{{"items", items}, {"hasMessages", hasNotification}, {"unread", unread},
                                           {"hero", hero.is_null() ? Json::object() : hero}});
}

// ---- library load / database states (login.broo win_apploading and the two database windows) ------------------------------

void LiveSource2::publishLibraryStatus()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.props().set("libraryStatus", Json::object());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const uint64_t brokerOid = m_session->serviceOid("Broker");
    const RoonObject *ls = brokerPart(g, brokerOid, "LoadStatus");
    const RoonObject *ns = brokerPart(g, brokerOid, "NetworkStatus");
    Json out = Json::object();
    // NetworkStatus.IsInternetConnected: alertbar no_internet (absent object = unknown, treated as connected).
    out["internetConnected"] = !ns || !ns->loaded || ns->field("IsInternetConnected").toBool();
    // Library.SupportsGlobalBans / SupportsListenLater (brooexposure_BROKERLibrary supports_global_bans /
    // supports_listen_later): Roon hides the ban and Listen Later switches and badges without them.
    refreshLibraryFlags(g, m_session->serviceOid("Library"));
    out["supportsGlobalBans"] = g_librarySupportsGlobalBans;
    out["supportsListenLater"] = g_librarySupportsListenLater;
    // The test of Roon's gift button (Library.SupportsYearInSound and an https YearInSoundUrl); Cores before build 1736
    // have neither field.
    const RoonObject *yorLib = g.object(m_session->serviceOid("Library"));
    out["yearOnRecord"] = yorLib && yorLib->field("SupportsYearInSound").toBool() && yorLib->str("YearInSoundUrl").starts_with("https://");
    // artistbrowser_title "N of M artists": M is library.main_performer_count_including_hidden with Show hidden on, else
    // main_performer_count (Library.MainPerformerCount / MainPerformerCountIncludingHidden); the hidden counts likewise.
    if (const RoonObject *lib = g.object(m_session->serviceOid("Library"))) {
        for (const char *f : {"MainPerformerCount", "MainPerformerCountIncludingHidden", "HiddenTrackCount", "HiddenAlbumCount",
                              "HiddenWorkCount"}) {
            std::string key = f;
            key[0] = char(std::tolower(static_cast<unsigned char>(key[0])));
            out[key] = lib->field(f).isValid() ? Json(lib->field(f).toInt()) : Json(nullptr);
        }
        // library.localized_names_enabled: the genre editor's "Localized genre names" switch shows only with it (ED-080).
        out["localizedNamesEnabled"] = lib->field("IsLocalizedNamesEnabled").toBool();
    }
    if (!ls) {
        out["state"] = "ready";
        m_roon.props().set("libraryStatus", out);
        return;
    }
    auto flag = [&](const char *f) { return ls->field(f).toBool(); };
    const int reason = ls->field("LibraryLoadIncompatibleReason").toInt();   // Unknown 0, NewerBuild 1, CannotOpen 2
    out["startup"] = flag("IsStartup");
    out["transportLoading"] = flag("IsTransportLoading");
    out["libraryLoading"] = flag("IsLibraryLoading");
    out["cleaningDatabase"] = flag("IsLibraryCleaningDatabase");
    out["upgradingDatabase"] = flag("IsLibraryUpgradingDatabase");
    out["loadFailed"] = flag("IsLibraryLoadFailed");
    out["loadIncompatible"] = flag("IsLibraryLoadIncompatible");
    out["incompatibleReason"] = reason == 1 ? "newerBuild" : reason == 2 ? "cannotOpen" : "unknown";
    out["backupInProgress"] = flag("IsBackupInProgress");
    out["databaseCorrupt"] = flag("IsDatabaseCorrupt");
    out["storageUnavailable"] = flag("IsDatabaseStorageUnavailable");
    if (const ValueMap offer = ls->field("SqliteMigrationOffer").toMap(); !offer.empty())
        out["sqliteMigration"] = Json{{"requiredBytes", vget(offer, "RequiredBytes").toJson()},
                                      {"availableBytes", vget(offer, "AvailableBytes").toJson()},
                                      {"spaceSufficient", vget(offer, "IsSpaceSufficient").toBool()}};
    // One screen at a time, with Roon's words. Which one wins when several flags are up is inferred (the windows are
    // separate globals); the hard failures go first.
    std::string state = "ready", title;
    Json lines = Json::array();
    if (flag("IsDatabaseCorrupt")) {
        state = "corrupt";
        title = "There was an issue loading your library";
        lines.push_back("To avoid data loss, restore a backup now.");
    } else if (flag("IsDatabaseStorageUnavailable")) {
        state = "storageUnavailable";
        title = "Roon Server is out of storage space";
        lines.push_back("Roon Server can't save changes because the disk that holds its database is full or can't be written to. Your "
                        "library is safe. Free up space on that disk, then restart Roon Server.");
    } else if (flag("IsLibraryLoadFailed")) {
        state = "failed";
        title = "There was an issue loading your library";
        
    } else if (flag("IsLibraryLoadIncompatible") && reason == 2) {
        state = "cannotOpen";
        title = "This version of Roon cannot open your database.";
        lines.push_back("Your database was not changed.");
    } else if (flag("IsLibraryLoadIncompatible")) {
        state = "incompatible";
        title = "This version of Roon is not compatible with your database.";
        lines.push_back("This usually indicates that Roon was downgraded after installing a version that changed the database format.");
    } else if (flag("IsLibraryUpgradingDatabase")) {
        state = "upgrading";
        title = "The new version of Roon you installed requires a database update.";
    } else if (flag("IsLibraryCleaningDatabase")) {
        state = "cleaning";
        title = "Optimizing your database.";
        lines.push_back("This improves performance but can take a while.");
        lines.push_back("Please be patient.");
    } else if (flag("IsStartup") || flag("IsLibraryLoading") || flag("IsTransportLoading")) {
        state = "loading";
    }
    out["state"] = state;
    out["title"] = title;
    out["lines"] = lines;
    out["switchCoreLabel"] = state == "ready" || state == "loading" ? std::string() : std::string("Select a different Roon Server");
    m_roon.props().set("libraryStatus", out);
}

// alertbar.broo no_internet: one more row in alerts.items while the Core has no internet.
void LiveSource2::appendShellAlerts(Json &items) const
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *ns = brokerPart(g, m_session->serviceOid("Broker"), "NetworkStatus");
    if (ns && ns->loaded && !ns->field("IsInternetConnected").toBool())
        items.push_back(Json{{"id", "no_internet"}, {"kind", "network"}, {"severity", "error"}, {"title", "No internet access"},
                             {"text", "For the best experience Roon needs access to the Internet. Please check your connection."},
                             {"complete", false}});
}

// ---- toasts: playlist sync (Playlists.UpdateSyncItem) and the TIDAL favourites limit ------------------------------------------

void LiveSource2::playlistSyncResult(const Call &c, const CallResult &r)
{
    if (!m_session || c.service != "Playlists" || !c.method.starts_with("Insert"))
        return;
    // The playlist is the first argument (InsertMedia / InsertAlbums / InsertPerformers) or the second (InsertPlaylists).
    BinaryReader rd(c.args);
    uint64_t pl = rd.flexLong();
    if (c.method == "InsertPlaylists")
        pl = rd.flexLong();
    const RoonObject *p = m_session->graph().object(pl);
    const int type = p ? p->field("Type").toInt() : 0;   // PlaylistType Tidal 10, Qobuz 12, KKBox 14
    const std::string service = type == 10 ? "TIDAL" : type == 12 ? "Qobuz" : type == 14 ? "KKBOX" : std::string();
    if (service.empty())
        return;
    std::string text, key;
    if (!r.success) {
        key = "playlist_sync_error";
        text = "There was a problem syncing your changes to " + service;
    } else {
        const Value res = m_session->graph().decodeReturnValue(r.payload);
        const int untranslated = res.get("UntranslatedTrackCount").toInt();
        if (untranslated <= 0)
            return;
        key = "playlist_sync_matching";
        text = std::format("{} tracks couldn't be matched to your streaming service", untranslated);
    }
    m_alertToasts.push_back(Json{{"id", newGuid()}, {"type", "error"}, {"sender", "playlists"}, {"name", service},
                                 {"textKey", key}, {"parameters", Json::object()}, {"text", text},
                                 {"atMs", loom::base::currentMSecsSinceEpoch()}, {"sticky", true}});
    while (m_alertToasts.size() > 20)
        m_alertToasts.erase(m_alertToasts.begin());
    publishAlerts();
}

void LiveSource2::tidalFavoritesLimit()
{
    if (!m_session)
        return;
    const RoonObject *t = m_session->graph().first("Tidal");
    if (!t)
        return;
    const int bump = t->field("FavoritesLimitBump").toInt();
    if (m_tidalLimitBump >= 0 && bump > m_tidalLimitBump) {
        const bool tracks = t->field("FavoritesLimitItemType").toInt() == 1;   // TidalFavoriteItemType Album 0, Track 1
        m_alertToasts.push_back(Json{{"id", newGuid()}, {"type", "error"}, {"sender", "tidal"}, {"name", "TIDAL"},
                                     {"textKey", "tidal_favorites_limit"}, {"parameters", Json::object()},
                                     {"text", tracks ? "Can't add more tracks to your TIDAL account" : "Can't add more albums to your TIDAL account"},
                                     {"atMs", loom::base::currentMSecsSinceEpoch()}});
        while (m_alertToasts.size() > 20)
            m_alertToasts.erase(m_alertToasts.begin());
        publishAlerts();
    }
    m_tidalLimitBump = bump;
}

// ---- import locations (import.broo importlocation_picker) -------------------------------------------------------------------

void LiveSource2::publishImportLocations()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.props().set("importLocations", Json::object());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *locs = brokerPart(g, m_session->serviceOid("Broker"), "Locations");
    if (!locs) {
        m_roon.props().set("importLocations", Json::object());
        return;
    }
    const uint64_t current = locs->ref("ImportLocation");
    Json items = Json::array();
    bool currentOnline = false;
    for (const RoonObject *l : g.resolveItems(g.object(locs->ref("ImportLocations")))) {
        const RoonObject *info = g.object(l->ref("ImportInfo"));
        const int freeMb = info ? info->field("FreeSpaceMb").toInt() : 0;
        const bool online = l->field("IsOnline").toBool();
        if (l->oid == current)
            currentOnline = online;
        Json row{{"oid", std::to_string(l->oid)}, {"id", locationHex(*l)}, {"name", l->str("DisplayName").empty() ? l->str("Name") : l->str("DisplayName")},
                 {"online", online}, {"offlineReason", l->str("OfflineReason")}, {"current", l->oid == current},
                 {"freeMb", info ? Json(freeMb) : Json()}, {"totalMb", info ? info->field("TotalSpaceMb").toJson() : Json()}};
        if (info)
            row["freeText"] = std::format("{} GB free", freeMb / 1024);
        items.push_back(row);
    }
    Json out{{"items", items}, {"current", current ? std::to_string(current) : std::string()}};
    if (current && !currentOnline)
        out["notice"] = "The current import location is not available. Please select another.";
    if (items.empty())
        out["empty"] = Json{{"title", "Import error"}, {"text", "No import locations are available. Please add or enable one before importing."}};
    m_roon.props().set("importLocations", out);
}

// ---- commands ----------------------------------------------------------------------------------------------------------------

bool LiveSource2::handleShellCommand(const std::string &command, const Json &args)
{
    // Settings > About in an AppImage: needs no server.
    if (command == "loomReleaseCheck") {
        const std::string current = jstr(args, "current");
        if (current.empty())
            return true;
        loom::base::Loop *loop = &m_loop;
        std::thread([this, alive = m_life.guard(), loop, current] {
            const auto r = net::httpFetch("GET", loom::base::kReleasesUrl, {{"User-Agent", "Loom"}, {"Accept", "application/vnd.github+json"}}, {}, 20000);
            if (!r || r->status != 200)
                return;
            loop->post([this, alive, news = loom::base::releaseNews(loom::base::parseJson(r->body), current)] {
                if (alive)
                    m_roon.props().set("loomRelease", news);
            });
        }).detach();
        return true;
    }
    static const std::set<std::string> mine{"bookmarkAdd", "bookmarkRename", "bookmarkDelete", "bookmarkMove", "messageSeen",
                                            "messageEngaged", "messageDismiss", "messagesSeen", "openShareLink",
                                            "importLocationSet", "shellRefresh"};
    if (!mine.contains(command))
        return false;
    if (!m_session || m_session->state() != Session::State::Ready) {
        if (command == "openShareLink")
            m_pendingShareLink = jstr(args, "url");   // RootBase retries until the broker is there
        return true;
    }
    const ObjectGraph &g = m_session->graph();
    const uint64_t brokerOid = m_session->serviceOid("Broker");
    auto send = [this](uint64_t target, const Call &c) {
        if (target)
            m_session->callNoReply(target, c.service, c.method, c.types, c.args);
    };
    if (command == "shellRefresh") {
        m_shellTimer.start();
    } else if (command == "bookmarkAdd" || command == "bookmarkRename") {
        const RoonObject *cd = brokerPart(g, brokerOid, "ClientData");
        const std::string name = loom::base::trimmed(jstr(args, "name"));
        if (!cd)
            return true;
        if (name.empty()) {
            m_roon.notify("Enter a name for your bookmark");   // app.bookmark_name_required / InvalidName
            return true;
        }
        if (command == "bookmarkAdd") {
            const std::string id = newGuid();
            const Json value{{"mode", id}, {"type", jstr(args, "type")}, {"name", name}, {"data", jget(args, "data")}};
            send(cd->oid, calls::clientDataPut("bookmark_" + id, loom::base::dumpJson(value)));
            std::vector<std::string> order;
            for (const Json &b : coreBookmarkItems())
                order.push_back(jstr(b, "id"));
            order.push_back(id);
            saveBookmarkOrder(order);
        } else {
            const std::string id = jstr(args, "id");
            for (const Json &b : coreBookmarkItems())
                if (jstr(b, "id") == id) {
                    const Json value{{"mode", id}, {"type", jstr(b, "type")}, {"name", name}, {"data", jget(b, "data")}};
                    send(cd->oid, calls::clientDataPut("bookmark_" + id, loom::base::dumpJson(value)));
                }
        }
        m_shellTimer.start();
    } else if (command == "bookmarkDelete") {
        const RoonObject *cd = brokerPart(g, brokerOid, "ClientData");
        std::vector<std::string> ids = loom::base::jstringList(jget(args, "ids"));
        if (!jstr(args, "id").empty())
            ids.push_back(jstr(args, "id"));
        if (!cd || ids.empty())
            return true;
        for (const std::string &id : ids)
            send(cd->oid, calls::clientDataDelete("bookmark_" + id));
        std::vector<std::string> order;
        for (const Json &b : coreBookmarkItems())
            if (!std::ranges::contains(ids, jstr(b, "id")))
                order.push_back(jstr(b, "id"));
        saveBookmarkOrder(order);
        m_shellTimer.start();
    } else if (command == "bookmarkMove") {
        saveBookmarkOrder(loom::base::jstringList(jget(args, "ids")));
        publishBookmarks();
    } else if (command == "messageSeen" || command == "messageEngaged" || command == "messageDismiss") {
        const uint64_t oid = loom::base::juint64(args, "oid");
        if (!oid || !g.object(oid))
            return true;
        send(oid, command == "messageSeen" ? calls::messageNotifySeen() : command == "messageEngaged" ? calls::messageNotifyEngaged()
                                                                                                    : calls::messageDismiss());
    } else if (command == "messagesSeen") {
        // popup_notifications: notify_seen on every message still Delivered when the popup closes.
        for (const Json &m : jget(m_roon.props().get("coreMessages"), "items"))
            if (jbool(m, "isNew") && m.contains("notification"))
                send(loom::base::juint64(m, "oid"), calls::messageNotifySeen());
    } else if (command == "importLocationSet") {
        const RoonObject *locs = brokerPart(g, brokerOid, "Locations");
        const uint64_t loc = loom::base::juint64(args, "oid");
        if (locs && loc && g.object(loc))
            send(locs->oid, calls::setImportLocation(loc));
    } else if (command == "openShareLink") {
        openShareLink(jstr(args, "url"));
    }
    return true;
}

// RootBase._ParseBackToAppUrl "open": everything after "://", split at '?' into path and query (OpenLink.TrySplit), then
// Sharing::TranslateShareLink; album / track / artist by the path's ending.
void LiveSource2::openShareLink(const std::string &urlIn)
{
    std::string url = urlIn;
    if (const size_t p = url.find("://"); p != std::string::npos)
        url = url.substr(p + 3);
    const size_t q = url.find('?');
    Json out{{"url", urlIn}, {"loading", true}};
    // "victrola": Roon opens Settings > Extensions (main.broo:2642-2650, app.victrola_opened).
    if (url.starts_with("victrola")) {
        m_roon.props().set("shareLinkOpen", Json{{"url", urlIn}, {"loading", false}, {"type", "extensions"}});
        m_state.requestOpen(Json{{"page", "settings/extensions"}, {"raise", true}});
        return;
    }
    // The other two links Roon's website ends at: "login" after a sign-in, "refreshaccount" after a change to the account.
    if (url.starts_with("login") || url.starts_with("refreshaccount")) {
        if (url.starts_with("login"))
            handleAccountCommand("accountSignInCode", Json{{"url", urlIn}});
        else
            handleAccountCommand("accountRefresh", Json::object());
        m_state.requestOpen(Json{{"raise", true}});
        return;
    }
    if (!url.starts_with("open") || q == std::string::npos) {
        out["loading"] = false;
        out["failed"] = true;
        out["status"] = "InvalidRequest";
        m_roon.props().set("shareLinkOpen", out);
        return;
    }
    const std::string path = url.substr(0, q);
    const std::string query = url.substr(q + 1);
    m_roon.props().set("shareLinkOpen", out);
    const uint64_t sharing = m_session->serviceOid("Sharing");
    if (!sharing)
        return;
    const Call c = calls::translateShareLink(m_session->profileId(), path, query);
    const auto life = m_life.guard();
    m_session->call(sharing, c.service, c.method, c.types, c.args, [this, life, urlIn, path](const CallResult &r) {
        if (!life || !m_session)
            return;
        Json out{{"url", urlIn}, {"loading", false}, {"status", r.status.empty() ? std::string("Success") : r.status}};
        const ValueMap v = r.success ? m_session->graph().decodeReturnValue(r.payload).toMap() : ValueMap();
        const Value album = vget(v, "AlbumId"), track = vget(v, "TrackId"), artist = vget(v, "ArtistId");
        const std::string resolve = vget(v, "ResolveStatus").toString();
        out["resolveStatus"] = resolve;
        if (vget(v, "ResolvePriority").isValid())
            out["resolvePriority"] = vget(v, "ResolvePriority").toInt();
        // dialog_share_error (socialshare.broo:163): the two states it has.
        if (resolve == "NotAvailableNoServices")
            out["error"] = Json{{"state", resolve}, {"title", "Can't Access this Content"},
                                {"text", "You don't have access to this content with your current library/streaming services"}};
        else if (resolve == "NotAvailablRegion")
            out["error"] = Json{{"state", resolve}, {"title", "Not available in your region"}};
        Json open = Json::object();
        if (path.ends_with("album") && album.isValid()) {
            out["type"] = "album";
            out["albumKey"] = std::to_string(album.toULongLong());
            open = Json{{"album", std::to_string(album.toULongLong())}};
        } else if (path.ends_with("track") && album.isValid() && track.isValid()) {
            out["type"] = "track";
            out["albumKey"] = std::to_string(album.toULongLong());
            out["trackKey"] = std::to_string(track.toULongLong());
            open = Json{{"album", std::to_string(album.toULongLong())}, {"highlightTrack", std::to_string(track.toULongLong())}};
        } else if (path.ends_with("artist") && artist.isValid()) {
            out["type"] = "artist";
            out["artistKey"] = std::to_string(artist.toULongLong());
            open = Json{{"artist", std::to_string(artist.toULongLong())}};
        } else {
            out["failed"] = true;
        }
        m_roon.props().set("shareLinkOpen", out);
        // win_main's sharelink trigger (main.broo:2665-2672) opens the page whatever the ResolveStatus is and hands the
        // status to it; the album page shows dialog_share_error's state when the album can't load (albumdetails.broo:3534).
        if (!open.empty() && !resolve.empty()) {
            open["shareLinkStatus"] = resolve;
            open["raise"] = true;
            m_state.requestOpen(open);   // the `open` event every UI client gets (DaemonServer2::handleOpen)
        }
    }, 15000);
}

} // namespace loom::daemon2
