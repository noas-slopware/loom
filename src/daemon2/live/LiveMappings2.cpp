// Settings > Library: the rows Roon shows by the Library service's Is*Supported flags, "Un-merge artists" /
// "Un-merge compositions" (component_unmerge_artist_settings / component_unmerge_composition_settings) and "Edit genre
// mappings" (component_edit_genre_mappings, dialog_edit_genre_mapping). brooexposure_BROKERLibrary
// get_*_mapping_edit_info / remove_*_mappings and RootBase.method_add_genre_mapping / remove_genre_mapping.
#include "LiveEditors2.h"
#include "LiveRows2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/Session.h"

#include "base/Json.h"
#include "base/Strings.h"

#include <optional>
#include <utility>
#include <string>
#include <vector>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jstr;
using loom::base::juint64;
namespace C = loom::intern2::calls;

namespace {

Json flags(const ObjectGraph &g, uint64_t library)
{
    const RoonObject *lib = g.object(library);
    auto f = [lib](const char *name) { return lib && lib->field(name).toBool(); };
    return Json{{"settings", f("IsSettingsSupported")}, {"performers", f("IsPerformerMappingSupported")},
                {"works", f("IsWorkMappingSupported")}, {"genres", f("IsGenreMappingSupported")},
                {"skippedFiles", f("IsSkippedFilesSupported")}};
}

Json performerSide(const ObjectGraph &g, uint64_t oid)
{
    const RoonObject *p = g.object(oid);
    if (!p)
        return nullptr;
    return Json{{"oid", std::to_string(oid)}, {"id", p->field("PerformerId").toString()}, {"name", performerName(*p)},
                {"image", imageKeyOf(g, *p, "Avatar")}};
}

Json workSide(const ObjectGraph &g, uint64_t oid)
{
    const RoonObject *w = g.object(oid);
    if (!w)
        return nullptr;
    return Json{{"oid", std::to_string(oid)}, {"id", w->field("WorkId").toString()}, {"title", w->str("Title")},
                {"image", workImage(g, *w)}};
}

Json genreSide(const ObjectGraph &g, uint64_t oid)
{
    const RoonObject *gen = oid ? g.object(oid) : nullptr;
    if (!gen)
        return nullptr;
    return Json{{"oid", std::to_string(oid)}, {"name", gen->str("Name")}, {"isDefault", gen->field("IsDefaultGenre").toBool()},
                {"level", gen->field("Level").toInt()}};
}

void collect(const Value &v, std::vector<uint64_t> &out)
{
    if (v.isRef() && v.refOid())
        out.push_back(v.refOid());
    else if (v.isMap())
        for (const auto &[k, x] : v.mapRef())
            collect(x, out);
}

} // namespace

void EditorsImpl::clearMappings(LiveSource2 &s)
{
    EditorsState &st = state(s);
    ++st.mappingsSeq;
    for (const auto &[what, oids] : st.mappingsHeld)
        for (uint64_t o : oids)
            if (s.m_session)
                s.m_session->release(o);
    st.mappingsHeld.clear();
    // Only the lists go: the settings page behind them still shows what the Core supports.
    const Json &supported = jget(s.m_roon.libraryMappings(), "supported");
    s.m_roon.setLibraryMappings(supported.is_object() ? Json{{"supported", supported}} : Json::object());
}

// libraryMappingsLoad {what?: "artists" | "works" | "genres"} -> prop libraryMappings {supported: {settings, performers,
// works, genres, skippedFiles}, loading?, artists?: [{source, target}], works?: [{source, target}],
// genres?: [{fileGenre, genre, hidden, edited}]}.
void EditorsImpl::loadMappings(LiveSource2 &s, const Json &args)
{
    if (!s.m_session || s.m_session->state() != Session::State::Ready)
        return;
    EditorsState &st = state(s);
    const uint64_t library = s.m_session->serviceOid("Library");
    Json out = s.m_roon.libraryMappings();
    if (!out.is_object())
        out = Json::object();
    out["supported"] = flags(s.m_session->graph(), library);
    const std::string what = jstr(args, "what");
    Call c;
    if (what == "artists")
        c = C::getPerformerMappingEditInfo();
    else if (what == "works")
        c = C::getWorkMappingEditInfo();
    else if (what == "genres")
        c = C::getGenreMappingEditInfo();
    if (c.method.empty()) {
        s.m_roon.setLibraryMappings(out);
        return;
    }
    out["loading"] = what;
    s.m_roon.setLibraryMappings(out);
    const int seq = ++st.mappingsSeq;
    const auto life = s.m_life.guard();
    LiveSource2 *self = &s;
    s.m_session->call(library, c.service, c.method, c.types, c.args, [self, life, seq, what](const CallResult &r) {
        if (!life || !self->m_session)
            return;
        LiveSource2 &s = *self;
        EditorsState &st = state(s);
        if (seq != st.mappingsSeq)
            return;
        const ObjectGraph &g = s.m_session->graph();
        Json out = s.m_roon.libraryMappings();
        if (!out.is_object())
            out = Json::object();
        out.erase("loading");
        const ValueMap info = r.success ? g.decodeReturnValue(r.payload).toMap() : ValueMap();
        if (!r.success) {
            out[what] = Json::array();
            out["failed"] = what;
            s.m_roon.setLibraryMappings(out);
            s.m_roon.notify(loom::base::replaceAll("Roon couldn't load the mappings (%1).", "%1", r.status));
            return;
        }
        out.erase("failed");
        const auto it = info.find("Mappings");
        const ValueList rows = it == info.end() ? ValueList() : g.decodeInlineList(it->second.toByteArray(), PropType::Object);
        std::vector<uint64_t> held;
        Json list = Json::array();
        for (const Value &row : rows) {
            collect(row, held);
            if (what == "artists")
                list.push_back(Json{{"source", performerSide(g, row.get("SourcePerformer").refOid())},
                                    {"target", performerSide(g, row.get("TargetPerformer").refOid())}});
            else if (what == "works")
                list.push_back(Json{{"source", workSide(g, row.get("SourceWork").refOid())},
                                    {"target", workSide(g, row.get("TargetWork").refOid())}});
            else {
                const Json local = genreSide(g, row.get("LocalGenre").refOid());
                const Json mapped = genreSide(g, row.get("Genre").refOid());
                list.push_back(Json{{"fileGenre", local.is_null() ? Json(nullptr) : jget(local, "name")},
                                    {"genre", mapped}, {"hidden", mapped.is_null()}, {"edited", row.get("IsEdited").toBool()}});
            }
        }
        for (uint64_t o : held)
            s.m_session->retain(o);
        for (uint64_t o : std::exchange(st.mappingsHeld[what], held))
            s.m_session->release(o);
        out[what] = list;
        s.m_roon.setLibraryMappings(out);
    }, 20000);
}

// unmerge {kind: "artist" | "work", sources: [source oid...]}: the "Unmerge" link of a row (remove_performer_mappings /
// remove_work_mappings: RemoveMappings = the rows' sources), then the list again.
void EditorsImpl::unmerge(LiveSource2 &s, const Json &args)
{
    if (!s.m_session || s.m_session->state() != Session::State::Ready)
        return;
    std::vector<uint64_t> sources;
    for (const Json &o : asArray(jget(args, "sources")))
        if (const uint64_t v = juint64(o))
            sources.push_back(v);
    if (sources.empty() && juint64(args, "source"))
        sources.push_back(juint64(args, "source"));
    if (sources.empty())
        return;
    const bool works = jstr(args, "kind") == "work";
    Remoting &rem = s.m_session->remoting();
    const Call c = works ? C::removeWorkMappings(rem, sources) : C::removePerformerMappings(rem, sources);
    const auto life = s.m_life.guard();
    LiveSource2 *self = &s;
    s.sendLibraryCalls({c}, "Roon couldn't unmerge that (%1).", [self, life, works] {
        if (life)
            EditorsImpl::loadMappings(*self, Json{{"what", works ? "works" : "artists"}});
    });
}

// genreMappingSet {fileGenre, genre} (Save: the genre picked in the tree), genreMappingHide {fileGenre} ("Hide": a mapping
// to no genre), genreMappingReset {fileGenre, genre} ("Set to default": the edited mapping removed), then the list again.
void EditorsImpl::genreMapping(LiveSource2 &s, const std::string &command, const Json &args)
{
    if (!s.m_session || s.m_session->state() != Session::State::Ready)
        return;
    const std::string file = jstr(args, "fileGenre");
    if (file.empty())
        return;
    std::optional<std::string> genre;
    if (jhas(args, "genre") && !jget(args, "genre").is_null() && !jstr(args, "genre").empty())
        genre = jstr(args, "genre");
    Remoting &rem = s.m_session->remoting();
    Call c;
    if (command == "genreMappingSet") {
        if (!genre)
            return;   // "Select genre above"
        c = C::addGenreMapping(rem, file, genre);
    } else if (command == "genreMappingHide") {
        c = C::addGenreMapping(rem, file, std::nullopt);
    } else {
        c = C::removeGenreMapping(rem, file, genre);
    }
    const auto life = s.m_life.guard();
    LiveSource2 *self = &s;
    s.sendLibraryCalls({c}, "Roon couldn't change the genre mapping (%1).", [self, life] {
        if (life)
            EditorsImpl::loadMappings(*self, Json{{"what", "genres"}});
    });
}

} // namespace loom::daemon2
