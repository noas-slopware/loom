// LiveSource2: Roon's sorts (each page's <kind>QueryOrdering, or the order of a list we hold)
// and the My Albums Focus panel (Library::GetAlbumQueryInfo, AlbumQueryInfo::Get*, Create Smart
// Playlist). Everything here reads, except createSmartPlaylist, which only runs on the user's click.
// Port of src/daemon/LiveFocus.cpp.
#include "LiveSource2.h"
#include "LiveRows2.h"
#include "RowExtras2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/AlbumFocus.h"
#include "roon2/intern/Args.h"
#include "roon2/intern/BrowserFocus.h"
#include "roon2/intern/MoreCalls.h"
#include "roon2/intern/Session.h"

#include "base/Strings.h"

#include <algorithm>
#include <format>
#include <map>
#include <memory>
#include <utility>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Bytes;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jboolOr;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jint64;
using loom::base::jstr;
using loom::base::jstrOr;

namespace {
// Enum values from the client's Roon.Broker.Api (AlbumOrdering, PerformerOrdering, TrackOrdering,
// WorkOrdering); the same numbers as deep-roon's ALBUM_ORDER / ARTIST_ORDER / TRACK_ORDER / WORK_ORDER.
using OrderTable = std::map<std::string, std::pair<std::string, std::map<std::string, int>>>;
const OrderTable &orderings()
{
    static const OrderTable t = {
        {"albums", {"AlbumQueryOrdering",
                    {{"artist", 0}, {"added", 1}, {"date", 2}, {"most_played", 3}, {"title", 4}, {"random", 7}}}},
        {"artists", {"PerformerQueryOrdering",
                     {{"name", 0}, {"albums", 2}, {"most_played", 4}}}},
        {"composers", {"PerformerQueryOrdering",
                       {{"name", 0}, {"works", 3}, {"most_played", 5}}}},
        {"tracks", {"TrackQueryOrdering",
                    {{"title", 0}, {"date", 1}, {"album_artist", 4}, {"album", 5}, {"length", 6},
                     {"plays", 2}, {"last_played", 3}, {"added", 7}, {"path", 8},
                     {"dynamic_range", 9}, {"artist", 10}, {"composer", 11}, {"track_number", 13}, {"format", 15},
                     {"random", 16}}}},
        {"works", {"WorkQueryOrdering",
                   {{"title", 0}, {"composer", 1}, {"instrumentation", 2}, {"date", 3}, {"period", 4}, {"form", 8},
                    {"recordings", 5}}}},
    };
    return t;
}

// Qt's QList::prepend({"UiLanguage", "en"}).
void prependUiLanguage(Fields &c)
{
    c.insert(c.begin(), std::pair<std::string, Value>("UiLanguage", Value(std::string("en"))));
}
} // namespace

Value LiveSource2::ordering(const std::string &page) const
{
    static const std::pair<std::string, std::map<std::string, int>> none;
    const OrderTable &table = orderings();
    const auto found = table.find(page);
    const auto &t = found == table.end() ? none : found->second;
    const Json s = m_roon.sortFor(page);
    const auto key = t.second.find(jstr(s, "key"));
    Fields o{{"Ordering", Value(key == t.second.end() ? 0 : key->second)},
             // Always 1 or 2: "Default" would let the Core pick and the arrow lie.
             {"Direction", Value(jboolOr(s, "asc", true) ? 1 : 2)}};
    if (jhas(s, "seed"))
        o.emplace_back("RandomSeed", Value(jint(s, "seed")));
    Fields more;
    if (page == "albums")
        more = albumOrderingFields(m_browse);
    else if (page == "artists")
        more = performerOrderingFields(m_browse);
    else if (page == "composers")
        more = composerListOrderingFields(m_browse);
    else if (page == "tracks")
        more = trackOrderingFields(m_browse);
    else if (page == "works")
        more = workOrderingFields(m_browse);
    o.insert(o.end(), more.begin(), more.end());
    return Value(buildStruct(m_session->remoting(), "Sooloos.Broker.Api." + t.first, o));
}

// Lists the Core hands over whole (genres, tags, playlists): Roon sorts them in the client.
Json LiveSource2::sortedRows(const std::string &page, Json rows) const
{
    const Json s = m_roon.sortFor(page);
    const std::string key = jstr(s, "key");
    const bool asc = jboolOr(s, "asc", true);
    const std::string field = key == "albums" ? "albums" : key == "name" ? "title" : key;
    if (!rows.is_array())
        return rows;
    auto &v = rows.get_ref<Json::array_t &>();
    std::stable_sort(v.begin(), v.end(), [&](const Json &a, const Json &b) {
        const Json &x = jget(a, field), &y = jget(b, field);
        int c;
        if (field == "title")
            c = loom::base::localeAwareCompare(jstr(x), jstr(y));
        else
            c = jint64(x) < jint64(y) ? -1 : jint64(x) > jint64(y) ? 1 : 0;
        if (c == 0)   // ties by name, always A to Z
            return loom::base::localeAwareCompare(jstr(a, "title"), jstr(b, "title")) < 0;
        return asc ? c < 0 : c > 0;
    });
    return rows;
}

bool LiveSource2::handleFocusCommand(const std::string &command, const Json &args)
{
    if (command == "watchFocus") {
        // Remembered while the link is down: restartLibrary() asks again once it's up. `page` picks the browser (My Albums
        // when it is missing); the panel of the page left behind is disposed with its own QueryInfo type.
        m_focusWatched = jbool(args, "on");
        const std::string page = jstrOr(args, "page", "albums");
        static const std::map<std::string, std::string> kinds = {{"albums", "Album"}, {"tracks", "Track"},
                                                                 {"artists", "Performer"}, {"composers", "Performer"},
                                                                 {"works", "Work"}};
        if (m_focusWatched && !kinds.contains(page)) {
            m_roon.notify("Roon has no Focus panel on that page.");
            m_focusWatched = false;
            return true;
        }
        if (m_focusWatched && page != m_focusPage && m_session && m_focusInfo)
            releaseFocus();
        if (m_focusWatched) {
            if (page != m_focusPage)
                m_roon.setFocusColumns(Json::array());   // the old page's columns must not show under the new page's title
            m_focusPage = page;
            m_focusKind = kinds.at(page);
            m_roon.setFocusPage(page);
        }
        if (m_focusWatched && m_session && m_session->state() == Session::State::Ready)
            queryFocus();
        return true;
    }
    if (!m_session || m_session->state() != Session::State::Ready)
        return false;
    if (command == "albumsView") {
        // Hold what the applied values point at (performers, storage locations) while they're in use.
        const std::vector<uint64_t> held = focusFilterOids(asArray(jget(args, "focus")));
        for (uint64_t o : held)
            m_session->retain(o);
        for (uint64_t o : std::exchange(m_focusHeld, held))
            m_session->release(o);
        return false;   // the albums query itself reruns in handleCommand
    }
    if (command == "sort") {
        const std::string page = jstr(args, "page");
        if (page == "albums")
            m_albums->start(m_session.get(), albumsCriteria());
        else if (page == "artists" || page == "composers" || page == "tracks" || page == "works")
            startBrowser(page);
        else if (page == "playlists")
            publishPlaylists();
        else if (page == "genres" || page == "tags")
            loadList(page, Json::object());
        return true;
    }
    if (command == "focusMore") {
        // menu_focus_tags' whose-tags drop-down: `tagProfile` (a profile id: "My Tags" or another profile's) and
        // `sharedTags` (include the tags with no profile). QueryInfo::GetTags(textfilter) has no profile argument, so the
        // rows carry their owner and loomd keeps the chosen ones; neither given = every tag, `sharedTags` alone = one's own.
        m_focusTagProfile = jstr(args, "tagProfile");
        if (m_focusTagProfile.empty() && jhas(args, "sharedTags") && m_session)
            m_focusTagProfile = loom::base::toHex(m_session->profileId());
        m_focusSharedTags = jhas(args, "sharedTags") ? std::optional<bool>(jbool(args, "sharedTags")) : std::nullopt;
        loadFocusMore(jstr(args, "column"), jstr(args, "filter"));
        return true;
    }
    if (command == "createSmartPlaylist") {
        const RoonObject *playlists = m_session->graph().first("Playlists");
        const std::string name = loom::base::trimmed(jstr(args, "name"));
        if (!playlists || name.empty())
            return true;
        // PlaylistParameters carries AlbumCriteria or TrackCriteria: the Tracks page makes a track smart playlist from its view.
        const bool tracks = jstr(args, "page") == "tracks";
        Fields c = tracks ? browserCriteria("tracks") : albumsCriteria();
        prependUiLanguage(c);
        const auto alive = m_life.guard();
        m_session->call(playlists->oid, "Playlists", "CreatePlaylistFromParameters", smartPlaylistParamTypes(),
                        tracks ? trackSmartPlaylistArgs(m_session->remoting(), profileObjectOid(), name, c)
                               : smartPlaylistArgs(m_session->remoting(), profileObjectOid(), name, c), [this, alive, name](const CallResult &r) {
            if (!alive)
                return;
            // popup_create_playlist_smart's banner: "Enter a valid name" (InvalidName), else "There was an Unexpected
            // error: <status>" (prop callResult, as dialog_new_folder_or_rename).
            Json prop;
            publishCallResult(prop, "createSmartPlaylist", r.success, r.success ? std::string() : r.status,
                              r.success ? std::string() : r.status == "InvalidName" ? std::string("Enter a valid name")
                                                                                    : "There was an Unexpected error: " + r.status);
            m_roon.props().set("callResult", prop);
            m_roon.notify(r.success ? "Created the smart playlist \xE2\x80\x9C" + name + "\xE2\x80\x9D."
                                    : std::format("Roon didn't create the smart playlist ({}).", r.status));
            if (r.success)
                publishPlaylists();
        }, 30000);
        return true;
    }
    return false;
}

// Another browser's panel is opening: give the old QueryInfo back to the Core (with its own type's Dispose) and forget it.
void LiveSource2::releaseFocus()
{
    // m_focusHeld belongs to the Albums view's applied values, not to the panel: it stays. Only the panel's own info and its
    // View more list go.
    if (m_focusInfo && m_session && m_session->state() == Session::State::Ready) {
        const Call c = calls::disposeQueryInfo(m_focusInfoKind);
        m_session->callNoReply(m_focusInfo, c.service, c.method, c.types, c.args);
        m_session->release(m_focusInfo);
        for (uint64_t o : std::exchange(m_focusMoreHeld, {}))
            m_session->release(o);
    }
    m_focusInfo = 0;
    m_focusMoreHeld.clear();
    ++m_focusSeq;   // an answer still in flight belongs to the page we left
}

// The session went away with its objects: just forget them.
void LiveSource2::dropFocus()
{
    m_focusInfo = 0;
    m_focusHeld.clear();
    m_focusMoreHeld.clear();
}

void LiveSource2::queryFocus()
{
    const int seq = ++m_focusSeq;
    const std::string page = m_focusPage;
    const std::string kind = m_focusKind;   // Album | Track | Performer | Work
    Fields c = browserCriteria(page);
    prependUiLanguage(c);
    const auto alive = m_life.guard();
    SessionPtr session(m_session.get());
    const Call info = calls::getQueryInfo(kind, m_session->profileId(),
                                          buildStruct(m_session->remoting(), "Sooloos.Broker.Api." + kind + "QueryCriteria", c));
    m_session->call(m_session->serviceOid("Library"), info.service, info.method, info.types, info.args,
                    [this, alive, session, seq, page, kind](const CallResult &r) {
        if (!alive || !session || session.get() != m_session.get())
            return;
        const Value v = r.success ? session->graph().decodeReturnValue(r.payload) : Value();
        const uint64_t oid = v.refOid();
        if (!oid) {
            if (!r.success)
                m_roon.notify(std::format("Roon didn't send the Focus panel ({}).", r.status));
            return;
        }
        auto dispose = [session, kind](uint64_t o) {
            session->callNoReply(o, kind + "QueryInfo", "Dispose", {}, Bytes());
        };
        if (seq != m_focusSeq) {   // a newer view asked already
            dispose(oid);
            return;
        }
        session->retain(oid);
        if (const uint64_t old = std::exchange(m_focusInfo, oid)) {
            session->callNoReply(old, m_focusInfoKind + "QueryInfo", "Dispose", {}, Bytes());
            session->release(old);
        }
        m_focusInfoKind = kind;
        untilComplete([this, session, oid, page] {
            if (!session || oid != m_focusInfo)
                return true;   // replaced by a newer view
            const RoonObject *info = session->graph().object(oid);
            if (!info || !info->loaded)
                return false;   // the object's push may follow the reply
            bool complete = true;
            const Json applied = asArray(jget(page == "albums" ? m_roon.albumsView() : m_roon.browserView(page), "focus"));
            const ObjectGraph &g = session->graph();
            Json cols;
            if (page == "tracks")
                cols = trackFocusColumns(g, *info, applied, &LiveSource2::displayName, &complete);
            else if (page == "artists" || page == "composers")
                cols = performerFocusColumns(page == "composers", g, *info, applied, &LiveSource2::displayName, &complete);
            else if (page == "works")
                cols = workFocusColumns(g, *info, applied, &LiveSource2::displayName, &complete);
            else
                cols = focusColumns(g, *info, applied, &LiveSource2::displayName, &complete);
            m_roon.setFocusPage(page);
            m_roon.setFocusColumns(cols);
            return complete;
        }, 20);
    }, 30000);
}

void LiveSource2::loadFocusMore(const std::string &column, const std::string &filter)
{
    // The open panel's page picks the QueryInfo method (Track: the Album ones; Performer, Work: BrowserFocus.h).
    const FocusMore m = m_focusPage == "artists" || m_focusPage == "composers"
                            ? performerFocusMoreMethod(m_focusPage == "composers", column)
                        : m_focusPage == "works" ? workFocusMoreMethod(column) : focusMoreMethod(column);
    if (!m_focusInfo || m.method.empty())
        return;
    const int seq = ++m_focusMoreSeq;
    const auto alive = m_life.guard();
    SessionPtr session(m_session.get());
    m_roon.setFocusMore(Json{{"column", column}, {"loading", true}, {"rows", Json::array()}});
    m_session->call(m_focusInfo, m_focusInfoKind + "QueryInfo", m.method,
                    std::vector<std::string>{"string", "ResultCallback<IList<HistogramItem<" + m.valueType + ">>>"},
                    Args().str(filter).data(), [this, alive, session, seq, column](const CallResult &r) {
        if (!alive || !session || seq != m_focusMoreSeq)
            return;
        if (!r.success) {
            m_roon.setFocusMore(Json{{"column", column}, {"rows", Json::array()}});
            m_roon.notify(std::format("Roon didn't send the list ({}).", r.status));
            return;
        }
        // IList<HistogramItem<T>>: flexInt(bodyLen) + flexInt(n) + inline items (seen on the wire, 2026-11-26).
        const auto items = std::make_shared<const ValueList>(session->graph().decodeListReturn(r.payload));
        std::vector<uint64_t> held;
        for (const Value &it : *items) {
            const Value &val = it.get("Value");
            if (val.isRef())
                held.push_back(val.refOid());
        }
        for (uint64_t o : held)
            session->retain(o);
        for (uint64_t o : std::exchange(m_focusMoreHeld, held))
            session->release(o);
        const auto reads = std::make_shared<std::vector<ObjectGraph::Read>>();   // what the rows were made from
        auto fill = [this, session, seq, column, items, reads] {
            if (!session || seq != m_focusMoreSeq)
                return true;
            bool complete = true;
            const ObjectGraph::ReadLog log(session->graph(), reads.get());
            Json rows = focusMoreRows(session->graph(), column, *items, &LiveSource2::displayName, &complete);
            if (column == "tags" && rows.is_array()) {
                // The TagLite's owner (TagLite.Profile; none = a shared tag), and the drop-down's choice.
                Json kept = Json::array();
                for (Json &row : rows) {
                    const RoonObject *tg = session->graph().object(loom::base::parseUInt64(jstr(row, "id")).value_or(0));
                    const RoonObject *owner = tg ? session->graph().object(tg->ref("Profile")) : nullptr;
                    const std::string ownerId = owner ? loom::base::toHex(owner->field("ProfileId").toByteArray()) : std::string();
                    row["profile"] = ownerId;
                    row["profileName"] = owner ? owner->str("Name") : std::string();
                    row["shared"] = tg && !tg->ref("Profile");
                    const bool shared = jbool(row, "shared");
                    const bool wantProfile = m_focusTagProfile.empty() || ownerId == m_focusTagProfile;
                    const bool keep = shared ? m_focusSharedTags.value_or(true) : wantProfile;
                    if (keep)
                        kept.push_back(std::move(row));
                }
                rows = std::move(kept);
            }
            Json more{{"column", column}, {"loading", !complete}};
            more["rows"] = std::move(rows);
            m_roon.setFocusMore(std::move(more));
            return complete;
        };
        // A turn of its own: reading the answer was work enough.
        m_loop.invokeLater([this, alive, session, fill = std::move(fill), reads, column, seq] {
            if (fill())
                return;
            auto conn = std::make_shared<loom::base::ScopedConnection>();
            auto tries = std::make_shared<int>(0);
            *conn = session->graph().flushed.scoped([this, alive, session, fill, reads, conn, tries, column, seq] {
                if (!alive || !session || (!session->graph().current(*reads) && fill()) || ++*tries > 20) {
                    conn->disconnect();
                    if (alive && seq == m_focusMoreSeq) {   // stop the spinner even if some names never came
                        Json m = asObject(m_roon.focusMore());
                        m["loading"] = false;
                        m_roon.setFocusMore(std::move(m));
                    }
                }
            });
        }, alive);
    }, 30000);
}

} // namespace loom::daemon2
