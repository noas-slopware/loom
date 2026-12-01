// LiveSource2: streaming catalogs, Live Radio and Search (backend batch 7 of docs/roon-parity.md): the load status of
// shelves and lists (modelStatus), the nugs pages the shelf table can't express (years grid, artists of a year, the
// releases of a song or a venue: nugs.broo, nugssongreleases.broo, nugsvenuereleases.broo), the Live Radio category
// page (Radio::GetCategory + its child categories and stations), the station page (Radio::GetChannel, streams,
// MakeStreamDefault) and the full station editor (AddChannelByUrl into the editor, location / frequency / band /
// languages / image, Roon's status texts). See docs/ipc-protocol.md "Streaming catalogs and Live Radio pages".
#include "LiveSource2.h"
#include "LiveRows2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/CatalogCalls.h"
#include "roon2/intern/EditCalls.h"
#include "roon2/intern/GapCalls.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Strings.h"
#include "base/System.h"

#include <format>
#include <fstream>
#include <iterator>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jstr;

namespace {

const Value &mget(const ValueMap &m, const std::string &key)
{
    static const Value none;
    const auto it = m.find(key);
    return it == m.end() ? none : it->second;
}

std::vector<std::string> inlineStrings(const ObjectGraph &g, const Value &blob)
{
    std::vector<std::string> out;
    for (const Value &s : g.decodeInlineList(blob.toByteArray(), PropType::String))
        if (!s.toString().empty())
            out.push_back(s.toString());
    return out;
}

// The objects of an IList<T> member of refs (Channel.Streams, Channel.Categories).
std::vector<const RoonObject *> inlineRefs(const ObjectGraph &g, const Value &blob, bool *complete)
{
    std::vector<const RoonObject *> out;
    for (const Value &v : g.decodeInlineList(blob.toByteArray(), PropType::Object)) {
        const RoonObject *o = v.isRef() ? g.object(v.refOid()) : nullptr;
        if (!o || !o->loaded) {
            if (complete)
                *complete = false;
            continue;
        }
        out.push_back(o);
    }
    return out;
}

} // namespace

namespace live {
std::string imageOfRef(const ObjectGraph &g, const Value &ref)
{
    const RoonObject *im = ref.isRef() ? g.object(ref.refOid()) : nullptr;
    if (!im)
        return {};
    const std::string url = im->str("Url");
    static const std::string prefix = "broker:///image/";
    if (url.starts_with(prefix)) {
        const size_t dot = url.find('.', prefix.size());
        return url.substr(prefix.size(), dot == std::string::npos ? std::string::npos : dot - prefix.size());
    }
    return url.starts_with("http://") || url.starts_with("https://") ? url : std::string();
}
} // namespace live

namespace {

bool networkStatus(const std::string &status)
{
    return status == "NetworkError" || status == "NetworkTimeout";
}

// Radio::AddChannelByUrl / CreateOrEdit failures with Roon's words (library.radio_channel_url_* and the editor's
// validation, SV-73 / SV-77). "<product name>" is Roon.
Json stationError(const std::string &status)
{
    std::string text;
    if (status == "NameMissing")
        text = "Please enter radio station name";
    else if (status == "NoMediaUrls")
        text = "Please enter a valid URL";
    else if (status == "InvalidUrl")
        text = "Please enter a valid HTTP or HTTPS URL";
    else if (status == "NetworkError")
        text = "Network error: Please check your internet connection.";
    else if (status == "NotFound")
        text = "Roon could not find a radio station at this URL";
    else
        text = "There was an Unexpected error: " + status;
    return Json{{"status", status}, {"text", text}};
}

} // namespace

// ---- modelStatus: a shelf's or list's last load failure -----------------------------------------------------------------

void LiveSource2::setModelStatus(const std::string &model, const std::string &status, const std::string &text)
{
    m_modelStatus[model] = Json{{"failed", true}, {"status", status}, {"network", networkStatus(status)}, {"text", text}};
    m_roon.props().set("modelStatus", m_modelStatus);
}

void LiveSource2::clearModelStatus(const std::string &model)
{
    if (!m_modelStatus.contains(model))
        return;
    m_modelStatus.erase(model);
    m_roon.props().set("modelStatus", m_modelStatus);
}

// ---- nugs pages --------------------------------------------------------------------------------------------------------

// shelf {service: "nugs", method, key, ...}: GetAllPerformanceYears (rows: decades with their years), GetArtistsByYear
// {year} (artist rows with the year's show count), GetSongReleases {song} and GetReleasesByVenues {venues: [ids]}
// (album rows, paged by `more` like the other shelves).
bool LiveSource2::loadCatalogShelf(const Json &a)
{
    const std::string method = jstr(a, "method");
    if (jstr(a, "service") != "nugs"
        || (method != "GetAllPerformanceYears" && method != "GetArtistsByYear" && method != "GetSongReleases" && method != "GetReleasesByVenues"))
        return false;
    const std::string key = jstr(a, "key");
    const RoonObject *svc = m_session->graph().first("Nugs");
    if (key.empty() || !svc)
        return true;
    const bool more = jbool(a, "more");
    const bool paged = method == "GetSongReleases" || method == "GetReleasesByVenues";
    if (more && (!paged || m_shelfLoading.contains(key)))
        return true;
    std::vector<uint64_t> &kept = m_shelfRetained[key];
    if (more && int(kept.size()) >= m_shelfTotal[key])
        return true;
    constexpr int kPage = 50;
    const int offset = more ? int(kept.size()) : 0;
    const int gen = more ? m_shelfGen[key] : ++m_shelfGen[key];
    Call c;
    if (method == "GetAllPerformanceYears") {
        c = calls::nugsAllPerformanceYears();
    } else if (method == "GetArtistsByYear") {
        c = calls::nugsArtistsByYear(jint(a, "year"));
    } else if (method == "GetSongReleases") {
        c = calls::nugsSongReleases(jstr(a, "song"), offset, kPage);
    } else {
        std::vector<int> venues;
        for (const Json &v : asArray(jget(a, "venues")))
            venues.push_back(v.is_string() ? int(loom::base::parseInt64(jstr(v)).value_or(0)) : jint(v));
        if (venues.empty() && jhas(a, "venue"))
            venues.push_back(jint(a, "venue"));
        c = calls::nugsReleasesByVenues(venues, offset, kPage);
    }
    m_shelfLoading.insert(key);
    m_roon.shelfModel(key)->setLoading(true);
    const auto life = m_life.guard();
    m_session->call(svc->oid, c.service, c.method, c.types, c.args, [this, life, key, method, gen, offset](const CallResult &r) {
        if (!life || !m_session || m_shelfGen[key] != gen)
            return;
        m_shelfLoading.erase(key);
        RowModel *model = m_roon.shelfModel(key);
        model->setLoading(false);
        if (!r.success) {
            setModelStatus("shelf:" + key, r.status, "Error loading content");
            if (offset == 0) {
                model->setRows(Json::array());
                model->setTotal(0);
            }
            return;
        }
        clearModelStatus("shelf:" + key);
        ObjectGraph &g = m_session->graph();
        if (method == "GetAllPerformanceYears") {
            // IList<NugsDecade{DecadeText, Years: IList<int>}>: one row per decade, years newest first as the Core sends them.
            Json rows = Json::array();
            for (const Value &d : g.decodeListReturn(r.payload)) {
                Json years = Json::array();
                for (const Value &y : g.decodeInlineList(d.get("Years").toByteArray(), PropType::Int))
                    years.push_back(y.toInt());
                const std::string text = d.get("DecadeText").toString();
                rows.push_back(Json{{"kind", "decade"}, {"key", text}, {"title", text}, {"years", years}});
            }
            model->setRows(rows);
            model->setTotal(int(rows.size()));
            return;
        }
        // PartialList<NugsArtist | AlbumLite>: Items (inline NugsArtist values, or refs), TotalCount.
        const Value v = g.decodeReturnValue(r.payload);
        ValueMap root = v.toMap();
        if (v.isRef())
            if (const RoonObject *o = g.object(v.refOid()))
                for (const auto &[f, fv] : o->fields)
                    root[f] = fv;
        std::vector<uint64_t> refs;
        const Value items = mget(root, "Items");
        if (method == "GetArtistsByYear") {
            for (const Value &e : g.decodeInlineList(items.toByteArray())) {
                const Value &ar = e["Artist"];
                if (ar.isRef() && ar.refOid()) {
                    refs.push_back(ar.refOid());
                    m_nugsShows[ar.refOid()] = {e["NumShows"].toInt(), e["NumAlbums"].toInt()};
                }
            }
        } else if (items.isRef()) {
            if (const RoonObject *list = g.object(items.refOid()))
                for (const RoonObject *o : g.resolveItems(list))
                    refs.push_back(o->oid);
        } else if (items.isBytes()) {
            BinaryReader rd(items.toByteArray());
            const uint32_t n = rd.flexInt();
            for (uint32_t i = 0; i < n && rd.ok(); ++i)
                refs.push_back(rd.flexLong());
        }
        for (uint64_t oid : refs)
            m_session->retain(oid);
        std::vector<uint64_t> &kept = m_shelfRetained[key];
        if (offset == 0) {
            for (uint64_t oid : kept)
                m_session->release(oid);
            kept = refs;
        } else {
            kept.insert(kept.end(), refs.begin(), refs.end());
        }
        const Value tc = mget(root, "TotalCount");
        int total = tc.isValid() ? tc.toInt() : int(kept.size());
        if (int(refs.size()) < 50)
            total = std::min(total, int(kept.size()));
        m_shelfTotal[key] = total;
        const bool artists = method == "GetArtistsByYear";
        untilComplete([this, life, key, gen, artists] {
            if (!life || !m_session || m_shelfGen[key] != gen)
                return true;
            const ObjectGraph &g = m_session->graph();
            bool complete = true;
            Json rows = Json::array();
            for (uint64_t oid : m_shelfRetained[key]) {
                const RoonObject *o = g.object(oid);
                if (!o || !o->loaded || !hasName(*o)) {
                    complete = false;
                    continue;
                }
                if (artists) {
                    Json row = artistRow(g, *o);
                    row["kind"] = "artist";
                    row["title"] = jget(row, "name");
                    if (const auto it = m_nugsShows.find(oid); it != m_nugsShows.end()) {
                        row["shows"] = it->second.first;
                        row["albums"] = it->second.second;
                        row["showsText"] = it->second.first == 1 ? std::string("1 show") : std::format("{} shows", it->second.first);
                    }
                    rows.push_back(row);
                } else {
                    const int source = o->field("ContentSource").toInt();
                    Json row = albumCard(g, *o);
                    row["explicit"] = o->field("ContainsExplicitContent").toBool();
                    row["inLibrary"] = bool(source & 0x01) || o->field("LibraryAlbumId").toULongLong() != 0;
                    rows.push_back(row);
                }
            }
            RowModel *model = m_roon.shelfModel(key);
            model->setRows(rows);
            model->setTotal(std::max(m_shelfTotal[key], int(rows.size())));
            return complete;
        });
    }, 20000);
    return true;
}

// ---- Live Radio: category page ------------------------------------------------------------------------------------------

void LiveSource2::openRadioCategory(const std::string &key)
{
    const int seq = ++m_radioPageSeq;
    if (m_radioCategoryOid)
        m_session->release(std::exchange(m_radioCategoryOid, 0));
    const Bytes id = loom::base::fromHex(key);
    m_roon.props().set("radioCategory", Json{{"key", key}, {"loading", true}});
    const uint64_t radio = m_session->serviceOid("Radio");
    if (id.empty() || !radio)
        return;
    const Call c = calls::radioGetCategory(id);
    const auto life = m_life.guard();
    m_session->call(radio, c.service, c.method, c.types, c.args, [this, life, key, seq](const CallResult &r) {
        if (!life || !m_session || seq != m_radioPageSeq)
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!v.isRef()) {
            // library.radio_category_load_failed: no visible text in the bytes beyond the analytics key.
            m_roon.props().set("radioCategory", Json{{"key", key}, {"loading", false}, {"failed", true}, {"status", r.status},
                                                     {"network", networkStatus(r.status)}});
            return;
        }
        m_radioCategoryOid = v.refOid();
        m_session->retain(m_radioCategoryOid);
        untilComplete([this, life, key, seq] {
            if (!life || !m_session || seq != m_radioPageSeq)
                return true;
            const ObjectGraph &g = m_session->graph();
            const RoonObject *cat = g.object(m_radioCategoryOid);
            if (!cat || !cat->loaded)
                return false;
            m_roon.props().set("radioCategory", Json{{"key", key}, {"oid", std::to_string(cat->oid)}, {"loading", false},
                                                     {"name", cat->str("Name")}, {"description", cat->str("Description")},
                                                     {"image", imageKeyOf(g, *cat)},
                                                     {"locations", cat->str("Name") == "Locations"},
                                                     {"stationsTitle", cat->str("Name") + " stations"}});
            return true;
        }, 10);
    }, 15000);
}

// ---- Live Radio: station page (component_internetradio_details) ---------------------------------------------------------

void LiveSource2::openRadioStation(const std::string &key)
{
    const int seq = ++m_radioPageSeq;
    m_radioStationConn.disconnect();
    if (m_radioStationOid)
        m_session->release(std::exchange(m_radioStationOid, 0));
    m_roon.props().set("radioStation", Json{{"key", key}, {"loading", true}});
    const Bytes id = loom::base::fromHex(key);
    const uint64_t radio = m_session->serviceOid("Radio");
    if (id.empty() || !radio)
        return;
    const Call c = calls::radioGetChannel(id);
    const auto life = m_life.guard();
    m_session->call(radio, c.service, c.method, c.types, c.args, [this, life, key, seq](const CallResult &r) {
        if (!life || !m_session || seq != m_radioPageSeq)
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!v.isRef()) {
            // SV-70: NetworkError / NetworkTimeout, NotFound, anything else.
            Json error = networkStatus(r.status) ? Json{{"title", "Station unavailable"}, {"text", "Please check your internet connection."}}
                       : r.status == "NotFound"   ? Json{{"title", "Station no longer exists"}}
                                                  : Json{{"title", "Error loading station"}};
            m_roon.props().set("radioStation", Json{{"key", key}, {"loading", false}, {"failed", true}, {"status", r.status}, {"error", error}});
            return;
        }
        m_radioStationOid = v.refOid();
        m_session->retain(m_radioStationOid);
        // The Channel and its streams update in place (MakeStreamDefault, an edit): republish on any of them.
        m_radioStationConn = m_session->graph().objectChanged.scoped([this](uint64_t, const std::string &type, bool) {
            if (type.ends_with(".Channel") || type.ends_with(".ChannelStream") || type.ends_with(".RadioCategory"))
                publishRadioStation();
        });
        publishRadioStation();
    }, 15000);
}

void LiveSource2::publishRadioStation()
{
    if (!m_session || !m_radioStationOid)
        return;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *ch = g.object(m_radioStationOid);
    if (!ch || !ch->loaded)
        return;
    bool complete = true;
    Json streams = Json::array();
    for (const RoonObject *s : inlineRefs(g, ch->field("Streams"), &complete)) {
        const bool available = s->field("IsAvailable").toBool();
        Json row{{"oid", std::to_string(s->oid)}, {"id", loom::base::toHex(s->field("StreamId").toByteArray())},
                 {"format", s->str("Format")}, {"url", s->str("Url")}, {"available", available}, {"default", s->field("IsDefault").toBool()}};
        row["label"] = s->field("IsDefault").toBool() ? "Default stream" : "Make default";
        if (!available)
            row["unavailableText"] = "This stream is unavailable in your country";
        streams.push_back(row);
    }
    Json categories = Json::array();
    for (const RoonObject *c : inlineRefs(g, ch->field("Categories"), &complete))
        categories.push_back(Json{{"key", loom::base::toHex(c->field("CategoryId").toByteArray())}, {"title", c->str("Name")},
                                  {"oid", std::to_string(c->oid)}});
    const Value ads = ch->field("HasAdvertising"), expl = ch->field("IsExplicit");
    Json out{{"key", loom::base::toHex(ch->field("ChannelId").toByteArray())}, {"oid", std::to_string(ch->oid)}, {"loading", false},
             {"name", ch->str("Name")}, {"image", imageKeyOf(g, *ch)}, {"type", ch->str("Type")},
             {"location", ch->str("Location")}, {"frequency", ch->str("Frequency")}, {"band", ch->str("Band")},
             {"description", ch->str("Description")}, {"website", ch->str("Website")},
             {"keywords", inlineStrings(g, ch->field("Keywords"))}, {"languages", inlineStrings(g, ch->field("Languages"))},
             {"explicit", expl.isValid() && expl.toBool()}, {"adFree", ads.isValid() && !ads.toBool()},
             {"hasAdvertising", ads.toJson()}, {"isExplicit", expl.toJson()},
             {"inLibrary", ch->field("IsInLibrary").toBool()}, {"editable", ch->field("IsEditable").toBool()},
             {"deletable", ch->field("IsDeletable").toBool()}, {"categories", categories}, {"streams", streams},
             {"complete", complete}};
    // "frequency band" and "location" under the name (atom_radio_station_details): the two as one line when both are there.
    std::string fb = ch->str("Frequency");
    if (!ch->str("Band").empty())
        fb += (fb.empty() ? "" : " ") + ch->str("Band");
    out["frequencyBand"] = fb;
    m_roon.props().set("radioStation", out);
}

// ---- Live Radio: Add station (AddChannelByUrl -> the editor in create mode) ------------------------------------------------

void LiveSource2::addStationByUrl(const std::string &urlIn)
{
    const std::string url = loom::base::trimmed(urlIn);
    const uint64_t radio = m_session->serviceOid("Radio");
    if (!radio)
        return;
    m_liveRadio.erase("addError");
    m_liveRadio["adding"] = true;
    m_roon.setLiveRadio(m_liveRadio);
    const Call c = calls::radioAddChannelByUrl(url);
    const auto life = m_life.guard();
    m_session->call(radio, c.service, c.method, c.types, c.args, [this, life, url](const CallResult &r) {
        if (!life || !m_session)
            return;
        m_liveRadio.erase("adding");
        ValueMap m = r.success ? m_session->graph().decodeReturnValue(r.payload).toMap() : ValueMap();
        if (!r.success || m.empty()) {
            // The dialog's closable banner: InvalidUrl, NetworkError, NotFound, anything else.
            m_liveRadio["addError"] = stationError(r.success ? std::string("UnexpectedError") : r.status);
            m_roon.setLiveRadio(m_liveRadio);
            return;
        }
        m.erase("$type");
        for (uint64_t o : std::exchange(m_stationHeld, {}))
            m_session->release(o);
        const Value img = mget(m, "Image");
        if (img.isRef() && img.refOid()) {
            m_session->retain(img.refOid());
            m_stationHeld.push_back(img.refOid());
        }
        m_stationReceived = m;
        const ObjectGraph &g = m_session->graph();
        // dialog_edit_channel in create mode: title "Add station", the save button "Add station".
        m_liveRadio["stationEdit"] = Json{
            {"mode", "create"}, {"title", "Add station"}, {"saveLabel", "Add station"},
            {"key", loom::base::toHex(mget(m, "ChannelId").toByteArray())}, {"url", url},
            {"name", mget(m, "Name").toString()}, {"description", mget(m, "Description").toString()},
            {"website", mget(m, "Website").toString()}, {"location", mget(m, "Location").toString()},
            {"frequency", mget(m, "Frequency").toString()}, {"band", mget(m, "Band").toString()},
            {"languages", inlineStrings(g, mget(m, "Languages"))}, {"urls", inlineStrings(g, mget(m, "MediaUrls"))},
            {"image", imageOfRef(g, img)}};
        m_roon.setLiveRadio(m_liveRadio);
    }, 20000);
}

// liveRadioStationSave {key, name, description, website, location, frequency, band, languages, urls, image?, removeImage?}:
// the received ChannelData with the fields the editor changed (Radio::CreateOrEdit). `image` is a local file the frontend
// picked: loomd reads it and hands it to Images::AddImage first. Errors land in liveRadio.stationEdit.error with Roon's words.
void LiveSource2::saveStation(const Json &args)
{
    if (m_stationReceived.empty() || loom::base::toHex(mget(m_stationReceived, "ChannelId").toByteArray()) != jstr(args, "key"))
        return;
    Json changes = Json::object();
    for (const auto &[arg, member] : {std::pair{"name", "Name"}, std::pair{"description", "Description"}, std::pair{"website", "Website"},
                                      std::pair{"location", "Location"}, std::pair{"frequency", "Frequency"}, std::pair{"band", "Band"}})
        if (jhas(args, arg))
            changes[member] = loom::base::trimmed(jstr(args, arg));
    if (jhas(args, "languages"))
        changes["Languages"] = loom::base::jstringList(jget(args, "languages"));
    if (jhas(args, "urls"))
        changes["MediaUrls"] = loom::base::jstringList(jget(args, "urls"));
    auto fail = [this](const std::string &status) {
        if (m_liveRadio.contains("stationEdit")) {
            m_liveRadio["stationEdit"]["error"] = stationError(status);
            m_liveRadio["stationEdit"]["saving"] = false;
            m_roon.setLiveRadio(m_liveRadio);
        }
    };
    // The editor's own checks before the Core's (same statuses): a name, at least one URL, http(s) only.
    const std::string name = loom::base::jstrOr(changes, "Name", mget(m_stationReceived, "Name").toString());
    if (loom::base::trimmed(name).empty())
        return fail("NameMissing");
    if (changes.contains("MediaUrls")) {
        const std::vector<std::string> urls = loom::base::jstringList(changes["MediaUrls"]);
        if (urls.empty())
            return fail("NoMediaUrls");
        for (const std::string &u : urls)
            if (!u.starts_with("http://") && !u.starts_with("https://"))
                return fail("InvalidUrl");
    }
    const std::string key = jstr(args, "key");
    const bool create = jstr(jget(m_liveRadio, "stationEdit"), "mode") == "create";
    const auto life = m_life.guard();
    auto commit = [this, life, changes, key, create, fail](std::optional<uint64_t> image) mutable {
        if (!life || !m_session)
            return;
        ValueMap received = m_stationReceived;
        if (image && *image)
            received["Image"] = Value(ObjRef{*image});
        else if (image)
            received.erase("Image");   // "Remove image"
        const Call c = calls::radioEditStation(m_session->remoting(), received, changes);
        m_session->call(m_session->serviceOid("Radio"), c.service, c.method, c.types, c.args, [this, life, key, create, fail](const CallResult &r) {
            if (!life)
                return;
            if (!r.success) {
                fail(r.status);
                return;
            }
            if (m_liveRadio.contains("stationEdit")) {
                m_liveRadio["stationEdit"].erase("error");
                m_liveRadio["stationEdit"]["saving"] = false;
                m_liveRadio["stationEdit"]["saved"] = true;
                m_roon.setLiveRadio(m_liveRadio);
            }
            m_roon.notify(create ? "Added to My Live Radio." : "Saved.");
            loadList("myliveradio", Json::object());
            if (m_radioStationOid && jstr(m_roon.props().get("radioStation"), "key") == key)
                openRadioStation(key);
        }, 20000);
    };
    if (m_liveRadio.contains("stationEdit")) {
        m_liveRadio["stationEdit"]["saving"] = true;
        m_liveRadio["stationEdit"].erase("error");
        m_roon.setLiveRadio(m_liveRadio);
    }
    if (jbool(args, "removeImage")) {
        commit(uint64_t(0));   // "Remove image": no Image in the ChannelData
        return;
    }
    const std::string path = jstr(args, "image");
    if (path.empty()) {
        commit(std::nullopt);
        return;
    }
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) {
        fail("NotFound");
        return;
    }
    const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const Call add = calls::imagesAddImage(Bytes(bytes));
    m_session->call(m_session->serviceOid("Images"), add.service, add.method, add.types, add.args, [this, life, commit, fail](const CallResult &r) mutable {
        if (!life || !m_session)
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!v.isRef()) {
            fail(r.success ? std::string("UnexpectedError") : r.status);
            return;
        }
        m_session->retain(v.refOid());
        m_stationHeld.push_back(v.refOid());
        commit(v.refOid());
    }, 30000);
}

// ---- commands -----------------------------------------------------------------------------------------------------------

bool LiveSource2::handleCatalogCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine{"radioCategoryOpen", "radioCategoryClose", "radioStationOpen", "radioStationClose",
                                            "radioStreamDefault", "radioStreamPlay", "liveRadioStationAdd", "liveRadioStationSave",
                                            "liveRadioAddErrorClear"};
    if (!mine.contains(command))
        return false;
    if (command == "radioCategoryClose" || command == "radioStationClose") {
        ++m_radioPageSeq;
        if (command == "radioStationClose") {
            m_radioStationConn.disconnect();
            if (m_radioStationOid && m_session)
                m_session->release(m_radioStationOid);
            m_radioStationOid = 0;
            m_roon.props().set("radioStation", Json::object());
        } else {
            if (m_radioCategoryOid && m_session)
                m_session->release(m_radioCategoryOid);
            m_radioCategoryOid = 0;
            m_roon.props().set("radioCategory", Json::object());
        }
        return true;
    }
    if (command == "liveRadioAddErrorClear") {
        m_liveRadio.erase("addError");
        m_roon.setLiveRadio(m_liveRadio);
        return true;
    }
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const ObjectGraph &g = m_session->graph();
    if (command == "radioCategoryOpen") {
        openRadioCategory(jstr(args, "key"));
    } else if (command == "radioStationOpen") {
        openRadioStation(jstr(args, "key"));
    } else if (command == "radioStreamDefault" || command == "radioStreamPlay") {
        const uint64_t stream = loom::base::juint64(args, "oid");
        if (!m_radioStationOid || !stream || !g.object(stream))
            return true;
        const auto life = m_life.guard();
        if (command == "radioStreamDefault") {
            const Call c = calls::radioMakeStreamDefault(m_radioStationOid, stream);
            m_session->call(m_session->serviceOid("Radio"), c.service, c.method, c.types, c.args, [this, life](const CallResult &r) {
                if (!life)
                    return;
                if (!r.success)
                    m_roon.notify(std::format("Roon couldn't make that the default stream ({}).", r.status));
                publishRadioStation();
            }, 15000);
        } else {
            const RoonObject *zone = internalZone();
            if (!zone) {
                m_roon.notify("No Audio device selected! Choose an output below, then try again.");
                return true;
            }
            const Call c = calls::playChannelStream(zone->oid, m_session->profileId(), m_radioStationOid, stream);
            m_session->call(m_session->serviceOid("Transport"), c.service, c.method, c.types, c.args, [this, life](const CallResult &r) {
                if (life && !r.success)
                    m_roon.notify(std::format("Roon couldn't play the station ({}).", r.status));
            }, 15000);
        }
    } else if (command == "liveRadioStationAdd") {
        addStationByUrl(jstr(args, "url"));
    } else if (command == "liveRadioStationSave") {
        saveStation(args);
    }
    return true;
}

} // namespace loom::daemon2
