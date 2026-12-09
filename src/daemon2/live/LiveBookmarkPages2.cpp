// LiveSource2: bookmarkOpen / bookmarkAddPage (SH-45), the Core side of Roon's bookmark data (LiveBookmarks2.h):
// RootBase.get_album_by_bookmark_id / get_performer_by_bookmark_id / get_work_by_bookmark_id (Library::GetAlbumLite /
// GetPerformerLite / GetWork on the decoded PersistentXId) and brooexposure_BROKER<X>Base.generate_bookmark_id
// (Base64(Library::GetPersistent<X>Id(o).ToBinary())). See docs/ipc-protocol.md "Bookmarks on the Core".
#include "LiveBookmarks2.h"
#include "LiveRows2.h"
#include "LiveSource2.h"

#include "roon2/intern/AlbumFocus.h"
#include "roon2/intern/Args.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Log.h"
#include "base/Strings.h"

#include <format>
#include <map>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jget;
using loom::base::jstr;

namespace {
const char *persistentStruct(int type) { return type == 2 ? "PersistentAlbumId" : type == 1 ? "PersistentPerformerId" : "PersistentWorkId"; }
const char *persistentMember(int type) { return type == 2 ? "Album" : type == 1 ? "Performer" : "Work"; }
} // namespace

// The remoting struct of a persistent id (Roon_Broker_Api_PersistentAlbumId_Adapter.Serialize): BrokerId, Library<X>Id,
// External<X>Ids as a length-prefixed (count, sooids).
Bytes persistentStructArg(loom::intern2::Remoting &rem, const Json &id)
{
    const int type = loom::base::jint(jget(id, "type"));
    const std::string m = persistentMember(type);
    Fields f;
    const Bytes broker = loom::base::fromHex(jstr(jget(id, "brokerId")));
    if (broker.size() == 16)
        f.push_back({"BrokerId", Value(broker)});
    const Bytes lib = loom::base::fromHex(jstr(jget(id, "libraryId")));
    if (!lib.empty())
        f.push_back({"Library" + m + "Id", Value(lib)});
    BinaryWriter body;
    const Json &ext = jget(id, "externalIds");
    body.integer(int64_t(ext.is_array() ? ext.size() : 0));
    for (const Json &e : ext.is_array() ? ext : Json::array())
        body.sooid(loom::base::fromHex(jstr(e)));
    f.push_back({"External" + m + "Ids", Value(BinaryWriter().integer(int64_t(body.size())).raw(body.data()).data())});
    return buildStruct(rem, std::string("Sooloos.Broker.Api.") + persistentStruct(type), f);
}

// A returned persistent id (the adapter's Deserialize) as the JSON parsePersistentId gives.
Json persistentFromValue(int type, const loom::intern2::Value &v)
{
    const std::string m = persistentMember(type);
    Json out{{"type", type}};
    const Bytes broker = v.get("BrokerId").toByteArray();
    if (broker.size() == 16)
        out["brokerId"] = loom::base::toHex(broker);
    const Bytes lib = v.get("Library" + m + "Id").toByteArray();
    if (!lib.empty())
        out["libraryId"] = loom::base::toHex(lib);
    Json ext = Json::array();
    const Bytes raw = v.get("External" + m + "Ids").toByteArray();
    for (int skipLength = 0; skipLength < 2 && ext.empty(); ++skipLength) {
        BinaryReader r(raw);
        if (skipLength)
            r.integer();
        const int32_t n = r.integer();
        Json got = Json::array();
        for (int32_t i = 0; i < n && r.ok(); ++i)
            got.push_back(loom::base::toHex(r.sooid()));
        if (r.ok() && r.atEnd())
            ext = got;
    }
    out["externalIds"] = ext;
    return out;
}

bool LiveSource2::handleBookmarkPageCommand(const std::string &command, const Json &args)
{
    if (command != "bookmarkOpen" && command != "bookmarkAddPage")
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const ObjectGraph &g = m_session->graph();
    const uint64_t library = m_session->serviceOid("Library");
    const auto alive = m_life.guard();

    // The object whose id field holds this Sooid (playlists, mixes, tags the Core already sent).
    auto findBySooid = [&g](const std::string &page, const Bytes &sooid) -> uint64_t {
        const char *field = page == "playlist" ? "PlaylistId" : page == "mix" ? "MixId" : "TagId";
        const std::vector<std::string> types = page == "playlist" ? std::vector<std::string>{"Playlist"}
                                             : page == "mix"      ? std::vector<std::string>{"Mix"}
                                                                  : std::vector<std::string>{"Tag", "TagLite"};
        for (const std::string &t : types)
            for (const RoonObject *o : g.objectsOfType(t))
                if (o->field(field).toByteArray() == sooid)
                    return o->oid;
        return 0;
    };

    // bookmarkOpen answers each call: opening the same bookmark again (or the one an earlier session opened last) gives an
    // answer equal to the prop's value, which PropStore would not send, and the frontend waited on "Loading..." forever.
    auto answerBookmarkOpen = [this](const Json &target) {
        m_roon.props().set("bookmarkOpen", target);
        m_roon.props().resend("bookmarkOpen");
    };
    if (command == "bookmarkOpen") {
        const std::string id = jstr(jget(args, "id"));
        Json target;
        for (const Json &b : coreBookmarkItems())
            if (jstr(jget(b, "id")) == id)
                target = bookmarkTarget(jstr(jget(b, "type")), jget(b, "data"));
        if (target.is_null())
            return true;
        target["id"] = id;
        const std::string page = jstr(jget(target, "page"));
        if ((page == "album" || page == "artist" || page == "work") && target.contains("persistentId")) {
            const int type = loom::base::jint(jget(target["persistentId"], "type"));
            const std::string method = page == "album" ? "GetAlbumLite" : page == "artist" ? "GetPerformerLite" : "GetWork";
            const std::string ret = page == "album" ? "AlbumLite" : page == "artist" ? "PerformerLite" : "Work";
            m_session->call(library, "Library", method, {persistentStruct(type), "ResultCallback<" + ret + ">"},
                            Args().raw(persistentStructArg(m_session->remoting(), target["persistentId"])).data(),
                            [this, alive, target, page, answerBookmarkOpen](const CallResult &r) mutable {
                                if (!alive || !m_session)
                                    return;
                                const ObjectGraph &g = m_session->graph();
                                const Value v = r.success ? g.decodeReturnValue(r.payload) : Value();
                                const RoonObject *o = g.object(v.isRef() ? v.refOid() : 0);
                                if (!o) {
                                    target["failed"] = true;
                                    target["status"] = r.status;
                                } else {
                                    target["oid"] = std::to_string(o->oid);
                                    if (page == "album")
                                        target["key"] = jstr(jget(liveAlbumRow(g, *o), "key"));
                                    else if (page == "artist")   // what openArtist takes (PerformerId)
                                        target["key"] = std::to_string(o->field("PerformerId").toULongLong());
                                    else   // the work page opens by WorkId (openWork)
                                        target["key"] = std::to_string(o->field("WorkId").toULongLong());
                                    target["title"] = o->str(page == "artist" ? "Name" : "Title");
                                }
                                answerBookmarkOpen(target);
                            });
            return true;
        }
        // The album / track browser with its saved Focus (restore_from_bookmark: Library::Deserialize<X>Query): the view
        // gets the Focus values, modes, text filter and heart, then the frontend opens the page (issue #14).
        if ((page == "albums" || page == "tracks") && !jstr(jget(jget(target, "focus"), "focusdata")).empty()) {
            const bool track = page == "tracks";
            const auto bytes = bookmarkBase64Decode(jstr(jget(jget(target, "focus"), "focusdata")));
            if (!bytes) {
                answerBookmarkOpen(target);
                return true;
            }
            const std::string kind = track ? "Track" : "Album";
            m_session->call(library, "Library", "Deserialize" + kind + "Query", {"byte[]", "ResultCallback<" + kind + "QueryCriteria>"},
                            Args().bytes(*bytes).data(), [this, alive, target, track, answerBookmarkOpen](const CallResult &r) mutable {
                if (!alive || !m_session)
                    return;
                const Value criteria = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
                if (!criteria.isValid()) {
                    loom::base::logWarning("loomd: Deserialize{}Query failed: {}", track ? "Track" : "Album", r.status);
                    answerBookmarkOpen(target);   // the page without its Focus, as Roon's restore does (cb(null))
                    return;
                }
                bool complete = true;
                const Json restored = focusFromCriteria(track, criteria, m_session->graph(),
                                                        [this](const RoonObject &o) { return displayName(o); }, &complete);
                Json view = track ? m_roon.browserView("tracks") : m_roon.albumsView();
                if (!view.is_object())
                    view = Json::object();
                for (const char *k : {"focus", "modes", "filter", "favorites"})
                    view[k] = restored[k];
                if (track)
                    m_roon.setBrowserView("tracks", view);
                else
                    m_roon.setAlbumsView(view);
                target["focusApplied"] = true;
                answerBookmarkOpen(target);
            });
            return true;
        }
        if (target.contains("sooid"))
            if (const uint64_t oid = findBySooid(page, loom::base::fromHex(jstr(target["sooid"]))))
                target["oid"] = std::to_string(oid);
        answerBookmarkOpen(target);
        return true;
    }

    // bookmarkAddPage {name, page, oid | terms | genre}: Roon's type and data for a Loom page.
    const std::string name = jstr(jget(args, "name"));
    const std::string page = jstr(jget(args, "page"));
    auto add = [this](const std::string &name, const std::string &type, const Json &data) {
        handleShellCommand("bookmarkAdd", Json{{"name", name}, {"type", type}, {"data", data}});
    };
    static const std::map<std::string, std::string> plainBack{
        {"home", "home"}, {"explore", "explore"}, {"tidal", "tidal"}, {"qobuz", "qobuz"}, {"kkbox", "kkbox"}, {"nugs", "nugs"},
        {"queue", "queue"}, {"nowPlaying", "nowplaying"}, {"albums", "albumbrowser"}, {"artists", "artistbrowser"},
        {"composers", "composerbrowser"}, {"works", "workbrowser"}, {"tracks", "trackbrowser"}, {"tags", "tagbrowser"},
        {"history", "historybrowser"}, {"radio", "internetradiobrowser"}, {"radioLibrary", "internetradiolibrary"},
        {"folders", "folderbrowsertoplevel"}, {"genres", "genrebrowser"}, {"playlists", "playlistbrowser"}};
    if (page == "albums" || page == "tracks") {
        // Roon's album / track browser saves its Focus with the bookmark (AlbumFocus / TrackFocus.save_for_bookmark): the
        // focus criteria (Focus values, text filter, heart) through Library::Serialize<X>Query, Base64 in
        // {focus: {type, focusdata}}; bookmarkOpen gives it back (issue #14). A failed serialize keeps the plain bookmark.
        const bool track = page == "tracks";
        const Json v = track ? m_roon.browserView("tracks") : m_roon.albumsView();
        Fields c;
        if (const std::string f = loom::base::trimmed(jstr(jget(v, "filter"))); !f.empty())
            c.emplace_back("TextFilter", Value(f));
        if (loom::base::jbool(jget(v, "favorites")))
            c.emplace_back("RequireIsFavorite", Value(true));
        const Json focus = jget(v, "focus").is_array() ? jget(v, "focus") : Json::array();
        const Json modes = jget(v, "modes").is_object() ? jget(v, "modes") : Json::object();
        const Fields more = track ? trackFocusCriteria(focus, modes) : focusCriteria(focus, modes);
        c.insert(c.end(), more.begin(), more.end());
        const std::string kind = track ? "Track" : "Album";
        const std::string type = track ? "trackbrowser" : "albumbrowser";
        m_session->call(library, "Library", "Serialize" + kind + "Query", {kind + "QueryCriteria", "ResultCallback<byte[]>"},
                        Args().raw(buildStruct(m_session->remoting(), "Sooloos.Broker.Api." + kind + "QueryCriteria", c)).data(),
                        [this, alive, add, name, type, track](const CallResult &r) {
                            if (!alive || !m_session)
                                return;
                            // ResultCallback<byte[]>: the payload is the byte array itself.
                            Bytes bytes;
                            if (r.success) {
                                BinaryReader br(r.payload);
                                if (const auto b = br.byteArray(); b && br.ok() && br.atEnd())
                                    bytes = *b;
                            }
                            if (bytes.empty()) {
                                loom::base::logWarning("loomd: Serialize{}Query failed: {} ({})", track ? "Track" : "Album", r.status,
                                                       loom::base::toHex(r.payload).substr(0, 80));
                                add(name, type, Json::object());
                                return;
                            }
                            add(name, type, Json{{"focus", Json{{"type", track ? "track" : "album"}, {"focusdata", bookmarkBase64Encode(bytes)}}}});
                        });
        return true;
    }
    if (const auto it = plainBack.find(page); it != plainBack.end()) {
        Json data = Json::object();
        if (page == "playlists")   // playlistbrowser v2: filter '' (all), sortv2 'DateD' (its defaults)
            data = Json{{"filter", ""}, {"sortv2", "DateD"}};
        add(name, it->second, data);
        return true;
    }
    if (page == "search") {
        add(name, "unifiedsearch", Json{{"terms", jstr(jget(args, "terms"))}});
        return true;
    }
    if (page == "genre") {
        add(name, "genrebrowser", Json{{"genre", jstr(jget(args, "genre"))}});
        return true;
    }
    const auto oid = loom::base::parseUInt64(jstr(jget(args, "oid")));
    const RoonObject *o = g.object(oid.value_or(0));
    if (!o) {
        m_roon.notify("That isn't loaded any more; open it again.");
        return true;
    }
    if (page == "playlist" || page == "mix" || page == "tag") {
        const char *field = page == "playlist" ? "PlaylistId" : page == "mix" ? "MixId" : "TagId";
        const char *key = page == "playlist" ? "playlist_id" : page == "mix" ? "mix_id" : "tag_id";
        const char *type = page == "playlist" ? "playlistdetails" : page == "mix" ? "mixdetails" : "tagdetails";
        add(name, type, Json{{key, sooidText(o->field(field).toByteArray())}});
        return true;
    }
    if (page == "album" || page == "artist" || page == "work") {
        const int type = page == "album" ? 2 : page == "artist" ? 1 : 4;
        const std::string what = page == "album" ? "Album" : page == "artist" ? "Performer" : "Work";
        m_session->call(library, "Library", "GetPersistent" + what + "Id", {what + "Base", std::string("ResultCallback<") + persistentStruct(type) + ">"},
                        Args().ref(o->oid).data(), [this, alive, add, name, page, type](const CallResult &r) {
                            if (!alive || !m_session)
                                return;
                            if (!r.success) {
                                m_roon.notify(std::format("Roon couldn't make that bookmark ({}).", r.status));
                                return;
                            }
                            const Json id = persistentFromValue(type, m_session->graph().decodeReturnValue(r.payload));
                            const std::string b64 = bookmarkBase64Encode(persistentIdBinary(id));
                            if (page == "album")
                                add(name, "albumdetails", Json{{"album_id", b64}});
                            else if (page == "artist")
                                add(name, "artistdetails", Json{{"performer_id", b64}});
                            else
                                add(name, "workdetails", Json{{"work_id", b64}});
                        });
        return true;
    }
    m_roon.notify("Roon has no bookmark for this page.");
    return true;
}

} // namespace loom::daemon2
