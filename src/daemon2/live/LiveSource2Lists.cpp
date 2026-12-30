// LiveSource.cpp lines 2303-3450 without Qt: the Work page (open, recordings browser), the artist's
// COMPOSITIONS and composer sections, the live queue, tags and the plain lists (loadList / fillList).
// Same Core calls, rows and props as the Qt code, function for function.
#include "LiveSource2.h"
#include "LiveRows2.h"

#include "daemon2/Ipc.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/TagCalls.h"

#include "base/Bytes.h"
#include "base/Log.h"
#include "base/Strings.h"
#include "base/Unicode.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <memory>
#include <unordered_map>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jboolOr;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jstr;
using loom::base::parseInt64;
using loom::base::parseUInt64;

namespace {
// RadioBrowseCriteria.Category is a remote RadioCategory: Roon's client puts the object it holds (PutObject of its proxy
// writes the oid). The Core never answers a criteria carrying an inline RadioCategory (checked on a 2.75 Core: every
// category list timed out), so pass the category object the client already has (the categories list or GetCategory).
uint64_t radioCategoryRef(const ObjectGraph &g, const Bytes &categoryId)
{
    if (categoryId.empty())
        return 0;
    for (const RoonObject *o : g.byType("RadioCategory"))
        if (o->field("CategoryId").toByteArray() == categoryId)
            return o->oid;
    return 0;
}
} // namespace


namespace {

// The merge lambdas' `artist().value("key") != key`: an artist without a key never matches.
bool sameKey(const Json &obj, const std::string &key)
{
    return jhas(obj, "key") && jstr(obj, "key") == key;
}

// connect(&graph, &ObjectGraph::flushed, this, ...) of a step that drops its own connection once it
// reports done. The slot goes with the graph (the session) or stops acting once the owner is gone.
void untilFlushDone(ObjectGraph &graph, loom::base::Guard life, std::function<bool()> step)
{
    auto conn = std::make_shared<loom::base::ScopedConnection>();
    *conn = graph.flushed.scoped([conn, life, step = std::move(step)] {
        if (!life)
            return;
        if (step())
            conn->disconnect();
    });
}

// General category Mn (QRegularExpression "\\p{Mn}"), Unicode 16.0 (generated from Python's unicodedata,
// the same version as base/UnicodeData.inc).
struct CodeRange {
    char32_t first, last;
};
constexpr CodeRange kNonspacingMarks[] = {
    {0x300, 0x36F}, {0x483, 0x487}, {0x591, 0x5BD}, {0x5BF, 0x5BF}, {0x5C1, 0x5C2}, {0x5C4, 0x5C5},
    {0x5C7, 0x5C7}, {0x610, 0x61A}, {0x64B, 0x65F}, {0x670, 0x670}, {0x6D6, 0x6DC}, {0x6DF, 0x6E4},
    {0x6E7, 0x6E8}, {0x6EA, 0x6ED}, {0x711, 0x711}, {0x730, 0x74A}, {0x7A6, 0x7B0}, {0x7EB, 0x7F3},
    {0x7FD, 0x7FD}, {0x816, 0x819}, {0x81B, 0x823}, {0x825, 0x827}, {0x829, 0x82D}, {0x859, 0x85B},
    {0x897, 0x89F}, {0x8CA, 0x8E1}, {0x8E3, 0x902}, {0x93A, 0x93A}, {0x93C, 0x93C}, {0x941, 0x948},
    {0x94D, 0x94D}, {0x951, 0x957}, {0x962, 0x963}, {0x981, 0x981}, {0x9BC, 0x9BC}, {0x9C1, 0x9C4},
    {0x9CD, 0x9CD}, {0x9E2, 0x9E3}, {0x9FE, 0x9FE}, {0xA01, 0xA02}, {0xA3C, 0xA3C}, {0xA41, 0xA42},
    {0xA47, 0xA48}, {0xA4B, 0xA4D}, {0xA51, 0xA51}, {0xA70, 0xA71}, {0xA75, 0xA75}, {0xA81, 0xA82},
    {0xABC, 0xABC}, {0xAC1, 0xAC5}, {0xAC7, 0xAC8}, {0xACD, 0xACD}, {0xAE2, 0xAE3}, {0xAFA, 0xAFF},
    {0xB01, 0xB01}, {0xB3C, 0xB3C}, {0xB3F, 0xB3F}, {0xB41, 0xB44}, {0xB4D, 0xB4D}, {0xB55, 0xB56},
    {0xB62, 0xB63}, {0xB82, 0xB82}, {0xBC0, 0xBC0}, {0xBCD, 0xBCD}, {0xC00, 0xC00}, {0xC04, 0xC04},
    {0xC3C, 0xC3C}, {0xC3E, 0xC40}, {0xC46, 0xC48}, {0xC4A, 0xC4D}, {0xC55, 0xC56}, {0xC62, 0xC63},
    {0xC81, 0xC81}, {0xCBC, 0xCBC}, {0xCBF, 0xCBF}, {0xCC6, 0xCC6}, {0xCCC, 0xCCD}, {0xCE2, 0xCE3},
    {0xD00, 0xD01}, {0xD3B, 0xD3C}, {0xD41, 0xD44}, {0xD4D, 0xD4D}, {0xD62, 0xD63}, {0xD81, 0xD81},
    {0xDCA, 0xDCA}, {0xDD2, 0xDD4}, {0xDD6, 0xDD6}, {0xE31, 0xE31}, {0xE34, 0xE3A}, {0xE47, 0xE4E},
    {0xEB1, 0xEB1}, {0xEB4, 0xEBC}, {0xEC8, 0xECE}, {0xF18, 0xF19}, {0xF35, 0xF35}, {0xF37, 0xF37},
    {0xF39, 0xF39}, {0xF71, 0xF7E}, {0xF80, 0xF84}, {0xF86, 0xF87}, {0xF8D, 0xF97}, {0xF99, 0xFBC},
    {0xFC6, 0xFC6}, {0x102D, 0x1030}, {0x1032, 0x1037}, {0x1039, 0x103A}, {0x103D, 0x103E}, {0x1058, 0x1059},
    {0x105E, 0x1060}, {0x1071, 0x1074}, {0x1082, 0x1082}, {0x1085, 0x1086}, {0x108D, 0x108D},
    {0x109D, 0x109D}, {0x135D, 0x135F}, {0x1712, 0x1714}, {0x1732, 0x1733}, {0x1752, 0x1753},
    {0x1772, 0x1773}, {0x17B4, 0x17B5}, {0x17B7, 0x17BD}, {0x17C6, 0x17C6}, {0x17C9, 0x17D3},
    {0x17DD, 0x17DD}, {0x180B, 0x180D}, {0x180F, 0x180F}, {0x1885, 0x1886}, {0x18A9, 0x18A9},
    {0x1920, 0x1922}, {0x1927, 0x1928}, {0x1932, 0x1932}, {0x1939, 0x193B}, {0x1A17, 0x1A18},
    {0x1A1B, 0x1A1B}, {0x1A56, 0x1A56}, {0x1A58, 0x1A5E}, {0x1A60, 0x1A60}, {0x1A62, 0x1A62},
    {0x1A65, 0x1A6C}, {0x1A73, 0x1A7C}, {0x1A7F, 0x1A7F}, {0x1AB0, 0x1ABD}, {0x1ABF, 0x1ACE},
    {0x1B00, 0x1B03}, {0x1B34, 0x1B34}, {0x1B36, 0x1B3A}, {0x1B3C, 0x1B3C}, {0x1B42, 0x1B42},
    {0x1B6B, 0x1B73}, {0x1B80, 0x1B81}, {0x1BA2, 0x1BA5}, {0x1BA8, 0x1BA9}, {0x1BAB, 0x1BAD},
    {0x1BE6, 0x1BE6}, {0x1BE8, 0x1BE9}, {0x1BED, 0x1BED}, {0x1BEF, 0x1BF1}, {0x1C2C, 0x1C33},
    {0x1C36, 0x1C37}, {0x1CD0, 0x1CD2}, {0x1CD4, 0x1CE0}, {0x1CE2, 0x1CE8}, {0x1CED, 0x1CED},
    {0x1CF4, 0x1CF4}, {0x1CF8, 0x1CF9}, {0x1DC0, 0x1DFF}, {0x20D0, 0x20DC}, {0x20E1, 0x20E1},
    {0x20E5, 0x20F0}, {0x2CEF, 0x2CF1}, {0x2D7F, 0x2D7F}, {0x2DE0, 0x2DFF}, {0x302A, 0x302D},
    {0x3099, 0x309A}, {0xA66F, 0xA66F}, {0xA674, 0xA67D}, {0xA69E, 0xA69F}, {0xA6F0, 0xA6F1},
    {0xA802, 0xA802}, {0xA806, 0xA806}, {0xA80B, 0xA80B}, {0xA825, 0xA826}, {0xA82C, 0xA82C},
    {0xA8C4, 0xA8C5}, {0xA8E0, 0xA8F1}, {0xA8FF, 0xA8FF}, {0xA926, 0xA92D}, {0xA947, 0xA951},
    {0xA980, 0xA982}, {0xA9B3, 0xA9B3}, {0xA9B6, 0xA9B9}, {0xA9BC, 0xA9BD}, {0xA9E5, 0xA9E5},
    {0xAA29, 0xAA2E}, {0xAA31, 0xAA32}, {0xAA35, 0xAA36}, {0xAA43, 0xAA43}, {0xAA4C, 0xAA4C},
    {0xAA7C, 0xAA7C}, {0xAAB0, 0xAAB0}, {0xAAB2, 0xAAB4}, {0xAAB7, 0xAAB8}, {0xAABE, 0xAABF},
    {0xAAC1, 0xAAC1}, {0xAAEC, 0xAAED}, {0xAAF6, 0xAAF6}, {0xABE5, 0xABE5}, {0xABE8, 0xABE8},
    {0xABED, 0xABED}, {0xFB1E, 0xFB1E}, {0xFE00, 0xFE0F}, {0xFE20, 0xFE2F}, {0x101FD, 0x101FD},
    {0x102E0, 0x102E0}, {0x10376, 0x1037A}, {0x10A01, 0x10A03}, {0x10A05, 0x10A06}, {0x10A0C, 0x10A0F},
    {0x10A38, 0x10A3A}, {0x10A3F, 0x10A3F}, {0x10AE5, 0x10AE6}, {0x10D24, 0x10D27}, {0x10D69, 0x10D6D},
    {0x10EAB, 0x10EAC}, {0x10EFC, 0x10EFF}, {0x10F46, 0x10F50}, {0x10F82, 0x10F85}, {0x11001, 0x11001},
    {0x11038, 0x11046}, {0x11070, 0x11070}, {0x11073, 0x11074}, {0x1107F, 0x11081}, {0x110B3, 0x110B6},
    {0x110B9, 0x110BA}, {0x110C2, 0x110C2}, {0x11100, 0x11102}, {0x11127, 0x1112B}, {0x1112D, 0x11134},
    {0x11173, 0x11173}, {0x11180, 0x11181}, {0x111B6, 0x111BE}, {0x111C9, 0x111CC}, {0x111CF, 0x111CF},
    {0x1122F, 0x11231}, {0x11234, 0x11234}, {0x11236, 0x11237}, {0x1123E, 0x1123E}, {0x11241, 0x11241},
    {0x112DF, 0x112DF}, {0x112E3, 0x112EA}, {0x11300, 0x11301}, {0x1133B, 0x1133C}, {0x11340, 0x11340},
    {0x11366, 0x1136C}, {0x11370, 0x11374}, {0x113BB, 0x113C0}, {0x113CE, 0x113CE}, {0x113D0, 0x113D0},
    {0x113D2, 0x113D2}, {0x113E1, 0x113E2}, {0x11438, 0x1143F}, {0x11442, 0x11444}, {0x11446, 0x11446},
    {0x1145E, 0x1145E}, {0x114B3, 0x114B8}, {0x114BA, 0x114BA}, {0x114BF, 0x114C0}, {0x114C2, 0x114C3},
    {0x115B2, 0x115B5}, {0x115BC, 0x115BD}, {0x115BF, 0x115C0}, {0x115DC, 0x115DD}, {0x11633, 0x1163A},
    {0x1163D, 0x1163D}, {0x1163F, 0x11640}, {0x116AB, 0x116AB}, {0x116AD, 0x116AD}, {0x116B0, 0x116B5},
    {0x116B7, 0x116B7}, {0x1171D, 0x1171D}, {0x1171F, 0x1171F}, {0x11722, 0x11725}, {0x11727, 0x1172B},
    {0x1182F, 0x11837}, {0x11839, 0x1183A}, {0x1193B, 0x1193C}, {0x1193E, 0x1193E}, {0x11943, 0x11943},
    {0x119D4, 0x119D7}, {0x119DA, 0x119DB}, {0x119E0, 0x119E0}, {0x11A01, 0x11A0A}, {0x11A33, 0x11A38},
    {0x11A3B, 0x11A3E}, {0x11A47, 0x11A47}, {0x11A51, 0x11A56}, {0x11A59, 0x11A5B}, {0x11A8A, 0x11A96},
    {0x11A98, 0x11A99}, {0x11C30, 0x11C36}, {0x11C38, 0x11C3D}, {0x11C3F, 0x11C3F}, {0x11C92, 0x11CA7},
    {0x11CAA, 0x11CB0}, {0x11CB2, 0x11CB3}, {0x11CB5, 0x11CB6}, {0x11D31, 0x11D36}, {0x11D3A, 0x11D3A},
    {0x11D3C, 0x11D3D}, {0x11D3F, 0x11D45}, {0x11D47, 0x11D47}, {0x11D90, 0x11D91}, {0x11D95, 0x11D95},
    {0x11D97, 0x11D97}, {0x11EF3, 0x11EF4}, {0x11F00, 0x11F01}, {0x11F36, 0x11F3A}, {0x11F40, 0x11F40},
    {0x11F42, 0x11F42}, {0x11F5A, 0x11F5A}, {0x13440, 0x13440}, {0x13447, 0x13455}, {0x1611E, 0x16129},
    {0x1612D, 0x1612F}, {0x16AF0, 0x16AF4}, {0x16B30, 0x16B36}, {0x16F4F, 0x16F4F}, {0x16F8F, 0x16F92},
    {0x16FE4, 0x16FE4}, {0x1BC9D, 0x1BC9E}, {0x1CF00, 0x1CF2D}, {0x1CF30, 0x1CF46}, {0x1D167, 0x1D169},
    {0x1D17B, 0x1D182}, {0x1D185, 0x1D18B}, {0x1D1AA, 0x1D1AD}, {0x1D242, 0x1D244}, {0x1DA00, 0x1DA36},
    {0x1DA3B, 0x1DA6C}, {0x1DA75, 0x1DA75}, {0x1DA84, 0x1DA84}, {0x1DA9B, 0x1DA9F}, {0x1DAA1, 0x1DAAF},
    {0x1E000, 0x1E006}, {0x1E008, 0x1E018}, {0x1E01B, 0x1E021}, {0x1E023, 0x1E024}, {0x1E026, 0x1E02A},
    {0x1E08F, 0x1E08F}, {0x1E130, 0x1E136}, {0x1E2AE, 0x1E2AE}, {0x1E2EC, 0x1E2EF}, {0x1E4EC, 0x1E4EF},
    {0x1E5EE, 0x1E5EF}, {0x1E8D0, 0x1E8D6}, {0x1E944, 0x1E94A}, {0xE0100, 0xE01EF},
};

bool isNonspacingMark(char32_t cp)
{
    if (cp < 0x300)
        return false;
    const auto it = std::upper_bound(std::begin(kNonspacingMarks), std::end(kNonspacingMarks), cp,
                                     [](char32_t c, const CodeRange &r) { return c < r.first; });
    return it != std::begin(kNonspacingMarks) && cp <= (it - 1)->last;
}

// The Genres page filter's fold (GenreBrowser._TransformList): NFD, lower case, nonspacing marks removed,
// so accents are ignored. Works on code points (the regex did too).
std::string foldGenre(const std::string &x)
{
    const std::string d = loom::base::toLowerUnicode(loom::base::normalizeNfd(x));
    std::string out;
    for (size_t i = 0; i < d.size();) {
        const size_t start = i;
        const char32_t cp = loom::base::utf8Next(d, i);
        if (!isNonspacingMark(cp))
            out.append(d, start, i - start);
    }
    return out;
}

// RoonController::tagListRow (src/core/RoonController.cpp), not part of the port's Controller.
Json tagListRow(const std::string &id, const std::string &name, bool smart, bool shared, int count, uint64_t oid = 0)
{
    std::vector<std::string> sub;
    if (smart)
        sub.push_back("Smart tag");
    if (shared)
        sub.push_back("Shared");
    Json row{{"key", id}, {"kind", "tag"}, {"title", name},
             {"subtitle", loom::base::join(sub, " · ")},
             {"trailing", count < 0 ? std::string() : count == 1 ? std::string("1 item") : std::format("{} items", count)}};
    if (oid)
        row["oid"] = std::to_string(oid);   // loomd2: the Tag object (itemMenu, deleteTag, renameTag, loadTagsFor)
    return row;
}

} // namespace

void LiveSource2::mergeWork(int seq, Json add)
{
    if (seq != m_workSeq)
        return;
    m_roon.props().merge("work", std::move(add));
}

void LiveSource2::openWork(const std::string &key)
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        // Opened before the Core answered (a bookmark at startup): onReady asks again.
        m_roon.setWork(Json{{"key", key}, {"loading", true}});
        return;
    }
    for (uint64_t o : {m_workOid, m_workFull, m_workBrowser})
        if (o)
            m_session->release(o);
    m_workOid = m_workFull = m_workBrowser = 0;
    m_workCounted = false;
    const int seq = ++m_workSeq;
    // Roon's defaults: Recordings view, by popularity, only complete recordings.
    m_roon.setWork(withLoadStatus("work", Json{{"key", key},
                                               {"view", Json{{"view", "recordings"}, {"ordering", "Popularity"}, {"complete", true}}},
                                               {"loading", true}}, "InProgress", 0));   // "Loading composition..."
    const auto life = m_life.guard();
    const uint64_t library = m_session->serviceOid("Library");
    // Library::GetWorkLite(long, ResultCallback<WorkLite>): library and streaming WorkIds both answer
    // (probed: 1724334 library, 789116 streaming-only).
    m_session->call(library, "Library", "GetWorkLite",
                    {"long", "ResultCallback<WorkLite>"}, Args().int64(uint64_t(parseInt64(key).value_or(0))).data(),
                    [this, life, seq, key, library](const CallResult &r) {
        if (!life || seq != m_workSeq)
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!v.isRef()) {
            Json failed = withLoadStatus("work", Json::object(), r.success ? std::string("NotFound") : r.status, 0);
            failed["loading"] = false;
            failed["error"] = "Roon doesn't know this composition.";
            mergeWork(seq, failed);
            return;
        }
        const uint64_t lite = v.refOid();
        m_workOid = lite;
        m_session->retain(lite);
        // Header: year, title, composers, meta (period, form, length), heart.
        untilComplete([this, life, seq, lite] {
            if (!life || seq != m_workSeq)
                return true;
            const ObjectGraph &g = m_session->graph();
            const RoonObject *w = g.object(lite);
            if (!w || w->str("Title").empty())
                return false;
            const Json card = workCard(g, *w);
            bool complete = true;
            if (const RoonObject *cl = g.object(w->ref("Composers"))) {
                const Json &composers = jget(card, "composers");
                complete = (composers.is_array() ? composers.size() : size_t(0)) >= cl->items.size();
            }
            const int length = w->field("LengthSeconds").toInt();
            // brooexposure_BROKERWorkLite.property_get_composition_dates: "<start year>", "<start> - <end>" (either may be
            // missing: "1910 - " / " - 1917"), "" when neither is set.
            const Value cs = w->field("CompositionStartDate"), ce = w->field("CompositionEndDate");
            const std::string ys = cs.isValid() && !cs.toByteArray().empty() ? std::to_string(ymdOf(cs).y) : std::string();
            const std::string ye = ce.isValid() && !ce.toByteArray().empty() ? std::to_string(ymdOf(ce).y) : std::string();
            const bool hasS = cs.isValid() && !cs.toByteArray().empty(), hasE = ce.isValid() && !ce.toByteArray().empty();
            const std::string dates = !hasS && !hasE ? std::string() : hasS && hasE && ys == ye ? ys : ys + " - " + ye;
            mergeWork(seq, Json{{"title", jget(card, "title")},
                                {"oid", std::to_string(lite)},
                                {"compositionDates", dates},
                                {"year", jget(card, "years")},
                                {"composers", jget(card, "composers")},
                                {"period", jget(card, "period")},
                                {"form", jget(card, "form")},
                                {"minutes", length > 0 ? std::max(1, int(length / 60.0 + 0.5)) : 0},
                                {"image", jget(card, "image")},
                                {"blurb", jget(card, "description")},
                                {"favorite", profileFlag(w->field("IsFavorite"), m_session->profileId())},
                                {"status", "Loaded"}, {"statusText", ""}});
            return complete;
        });
        // Description: GetWork(WorkBase) carries ExternalWorkId for GetLocalizedEntityText(..., "description", ...)
        // with the composition sources in her order (Wikipedia:*, Rovi-compositions:*; deep-roon's work recipe).
        m_session->call(library, "Library", "GetWork",
                        {"WorkBase", "ResultCallback<Work>"}, Args().ref(lite).data(),
                        [this, life, seq, key](const CallResult &r2) {
            if (!life || seq != m_workSeq || !r2.success)
                return;
            const Value fv = m_session->graph().decodeReturnValue(r2.payload);
            if (!fv.isRef())
                return;
            const uint64_t full = fv.refOid();
            m_workFull = full;
            m_session->retain(full);
            std::vector<std::string> sources;
            for (const std::string &src : m_roon.editorialSources())
                if (src.starts_with("Wikipedia:") || src.starts_with("Rovi-compositions:"))
                    sources.push_back(src);
            untilComplete([this, life, seq, key, full, sources] {
                if (!life || seq != m_workSeq)
                    return true;
                const RoonObject *w = m_session->graph().object(full);
                const Bytes external = w ? w->field("ExternalWorkId").toByteArray() : Bytes();
                if (external.empty())
                    return false;
                entityText(external, parseUInt64(key).value_or(0), "description", sources, [this, life, seq](const Json &texts) {
                    if (life)
                        mergeWork(seq, Json{{"texts", texts}});
                });
                return true;
            }, 10);
        }, 15000);
        // Work OneBoxes (Library::GetOneBoxWork*(WorkLite, Sooid, ...), probed on Je te veux):
        // Top performers, and "Popular <form>s by <composer>" (GetOneBoxWorkMoreForm -> OneBox_WorksByForm).
        auto apply = [this, life, seq](const Json &add) {
            if (life)
                mergeWork(seq, add);
        };
        oneBox("GetOneBoxWorkTopPerformers", "WorkLite", lite,
               "ResultCallback<DataList<PerformerWithExtras>>",
               [](const ObjectGraph &g, const Value &v, bool *complete) {
            return Json{{"topPerformers", peopleIn(g, v.refOid(), complete)}};
        }, apply);
        oneBox("GetOneBoxWorkMoreForm", "WorkLite", lite, "ResultCallback<OneBox_WorksByForm>",
               [key](const ObjectGraph &g, const Value &v, bool *complete) {
            Json works = Json::array();
            for (const RoonObject *w : g.resolveItems(g.object(v.get("Works").refOid()))) {
                if (w->str("Title").empty()) {
                    *complete = false;
                    continue;
                }
                Json card = workCard(g, *w);
                if (jstr(card, "key") != key)
                    works.push_back(card);
            }
            return Json{{"moreForm", Json{{"form", v.get("Form").toJson()}, {"works", works}}}};
        }, apply);
        loadWorkBrowser();
        loadWorkMore(seq, lite);   // conductors, ensembles, parts, tags (LiveDetail2.cpp)
    }, 15000);
}

// All recordings. Recordings view: BrowseWorkTracks(Profile, WorkLite, TrackBrowserSpec) -> WorkTracksBrowser
// {Groups: [WorkTracksGroup {IsCompletePerformance, Items: [TrackBrowserItem {Track}]}], FilterInfo};
// Albums view: BrowseWorkAlbums(Profile, WorkLite, AlbumBrowserSpec) -> WorkAlbumsBrowser {Items: [AlbumBrowserItem {Album}]}.
// Orderings from the Core's TrackOrderingFactory (Popularity, Date, ReleaseDate, AlbumTitle) and
// AlbumOrderingFactory (Popularity, ReleaseDate, Title); null ascending = the Core's default direction.
void LiveSource2::loadWorkBrowser()
{
    if (!m_session || !m_workOid)
        return;
    if (m_workBrowser)
        m_session->release(m_workBrowser);
    m_workBrowser = 0;
    m_workLoaded = 0;
    const int seq = m_workSeq;
    const int bseq = ++m_workBrowserSeq;
    const Json &work = m_roon.work();
    const Json view = asObject(jget(work, "view"));
    const bool albums = jstr(view, "view") == "albums";
    mergeWork(seq, Json{{"rows", Json::array()}, {"albums", Json::array()},
                        {"total", -1}, {"loading", true}});
    Remoting &rem = m_session->remoting();
    Fields filter;
    if (!jstr(view, "text").empty())
        filter.emplace_back("TextFilter", Value(jstr(view, "text")));
    if (jbool(view, "library"))
        filter.emplace_back("RequireInLibrary", Value(true));
    if (jbool(view, "favorites"))
        filter.emplace_back("RequireIsFavorite", Value(true));
    Fields spec{{"UiLanguage", Value("en")},
                {"Ordering", jhas(view, "ordering") ? Value::fromJson(jget(view, "ordering")) : Value("Popularity")}};
    if (jhas(view, "ascending") && !jget(view, "ascending").is_null())
        spec.emplace_back("OrderingIsAscending", Value(jbool(view, "ascending")));
    std::string method, specType, ret;
    for (auto &fv : detailFocusFields(albums ? "workAlbums" : "workRecordings", view))   // the Focus values (LiveDiscography2.cpp)
        filter.push_back(std::move(fv));
    if (albums) {
        spec.emplace_back("DiscographyVersion", Value(1));
        spec.emplace_back("Filter", Value(buildStruct(rem, "Sooloos.Broker.Api.AlbumBrowserFilter", filter)));
        method = "BrowseWorkAlbums";
        specType = "AlbumBrowserSpec";
        ret = "ResultCallback<WorkAlbumsBrowser>";
    } else {
        if (jboolOr(view, "complete", true))
            filter.emplace_back("RequireIsCompletePerformance", Value(true));
        spec.emplace_back("Filter", Value(buildStruct(rem, "Sooloos.Broker.Api.TrackBrowserFilter", filter)));
        method = "BrowseWorkTracks";
        specType = "TrackBrowserSpec";
        ret = "ResultCallback<WorkTracksBrowser>";
    }
    const Bytes specBytes = buildStruct(rem, "Sooloos.Broker.Api." + specType, spec);
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), "Library", method,
                    {"Profile", "WorkLite", specType, ret},
                    Args().ref(profileObjectOid()).ref(m_workOid).raw(specBytes).data(), [this, life, seq, bseq, albums](const CallResult &r) {
        if (!life || seq != m_workSeq || bseq != m_workBrowserSeq)
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!v.isRef()) {
            mergeWork(seq, Json{{"loading", false}, {"total", 0}});
            return;
        }
        const uint64_t browser = v.refOid();
        m_workBrowser = browser;
        m_session->retain(browser);
        detailFocusInto(albums ? "workAlbums" : "workRecordings", browser,
                        [this, life, seq, bseq] { return life && seq == m_workSeq && bseq == m_workBrowserSeq; },
                        [this, seq](Json cols, Json counts) {
            Json add = Json::object();
            add["focus"] = std::move(cols);
            add["focusCounts"] = std::move(counts);
            mergeWork(seq, std::move(add));
        });
        untilComplete([this, life, seq, bseq, browser, albums] {
            if (!life || seq != m_workSeq || bseq != m_workBrowserSeq)
                return true;
            const ObjectGraph &g = m_session->graph();
            const RoonObject *b = g.object(browser);
            const RoonObject *list = b ? g.object(b->ref(albums ? "Items" : "Groups")) : nullptr;
            if (!list)
                return false;
            Json add{{"total", int(list->items.size())}};
            if (!albums && !m_workCounted) {
                // Roon's header "66 recordings" = this default browser's groups (probed: 66 on Je te veux),
                // and its one instrumentation ("Mixed Duet") is the TrackBrowserFilterInfo histogram's.
                m_workCounted = true;
                add["recordings"] = int(list->items.size());
                if (const RoonObject *fi = g.object(b->ref("FilterInfo")))
                    if (const RoonObject *ins = g.object(fi->ref("Instrumentations")))
                        if (ins->items.size() == 1)
                            add["instrumentation"] = ins->items.front().get("Value").toJson();
            }
            mergeWork(seq, add);
            moreWork();
            return true;
        });
    }, 20000);
}

// The next window of All recordings: WorkTracksGroup::Load(int, int, ResultCallback) per group
// (the client loads each group's tracks the same way), WorkAlbumsBrowser::Load(int, int, ResultCallback).
void LiveSource2::moreWork()
{
    if (!m_session || !m_workBrowser)
        return;
    const int seq = m_workSeq, bseq = m_workBrowserSeq;
    const uint64_t browser = m_workBrowser;
    const Json &work = m_roon.work();
    const bool albums = jstr(asObject(jget(work, "view")), "view") == "albums";
    const ObjectGraph &g = m_session->graph();
    const RoonObject *b = g.object(browser);
    const RoonObject *list = b ? g.object(b->ref(albums ? "Items" : "Groups")) : nullptr;
    if (!list)
        return;
    const int total = int(list->items.size());
    const int from = m_workLoaded;
    const int to = std::min(total, from + (albums ? 40 : 24));
    if (from >= to) {
        mergeWork(seq, Json{{"loading", false}});
        return;
    }
    m_workLoaded = to;
    if (albums) {
        m_session->call(browser, "WorkAlbumsBrowser", "Load",
                        {"int", "int", "ResultCallback"},
                        Args().integer(from).integer(to - from).data(), [](const CallResult &) {}, 20000);
    } else {
        const std::vector<const RoonObject *> groups = g.resolveItems(list);
        for (int i = from; i < to && i < int(groups.size()); ++i) {
            const RoonObject *il = g.object(groups[i]->ref("Items"));
            m_session->call(groups[i]->oid, "WorkTracksGroup", "Load",
                            {"int", "int", "ResultCallback"},
                            Args().integer(0).integer(il ? std::max<int>(int(il->items.size()), 1) : 50).data(), [](const CallResult &) {}, 20000);
        }
    }
    const auto life = m_life.guard();
    untilComplete([this, life, seq, bseq, browser, albums] {
        if (!life || seq != m_workSeq || bseq != m_workBrowserSeq)
            return true;
        const ObjectGraph &g = m_session->graph();
        const RoonObject *b = g.object(browser);
        const RoonObject *list = b ? g.object(b->ref(albums ? "Items" : "Groups")) : nullptr;
        if (!list)
            return false;
        const std::vector<const RoonObject *> items = g.resolveItems(list);
        const Json &workNow = m_roon.work();
        const std::string workTitle = jstr(workNow, "title");
        bool complete = true;
        Json rows = Json::array();
        for (int i = 0; i < m_workLoaded && i < int(items.size()); ++i) {
            if (albums) {
                const RoonObject *al = g.object(items[i]->ref("Album"));
                if (!al || al->str("Title").empty()) {
                    complete = false;
                    break;   // keep Roon's order: show rows up to the first one still loading
                }
                Json row = albumRow(g, *al);
                const Ymd rd = ymdOf(al->field("OriginalReleaseDate"));
                const Ymd rr = rd.y > 0 ? rd : ymdOf(al->field("ReleaseDate"));
                row["year"] = rr.y > 0 ? std::to_string(rr.y) : std::string();
                rows.push_back(row);
            } else {
                Json row = recordingRow(g, *b, *items[i], workTitle, &complete);
                if (!complete)
                    break;
                // work_detail.open_performance.performance draws the same lines as the artist's recording row: "Conducted
                // by", "Featuring", "Performed at" / "Performed", "Composed by" (artistRecordingRow, LiveDiscography2.cpp).
                const Json more = artistRecordingRow(g, *b, *items[i], jstr(jget(workNow, "view"), "ordering"), &complete);
                if (!complete)
                    break;
                for (const char *k : {"performedByPeople", "composedBy", "conductedBy", "featuring", "ensembles", "mainPerformers",
                                      "performedLabel", "performedText", "recordingDate", "releaseDate", "dateText", "appearsOn"})
                    if (more.contains(k))
                        row[k] = more[k];
                row["index"] = i;
                rows.push_back(row);
            }
        }
        mergeWork(seq, Json{{albums ? "albums" : "rows", rows},
                            {"loading", !complete},
                            {"more", m_workLoaded < int(items.size())}});
        return complete;
    }, 40);
}

// COMPOSITIONS tab: BrowsePerformerWorks(Profile, PerformerLite, WorkBrowserSpec) -> PerformerWorksBrowser
// {Items: [WorkBrowserItem {Work}], FilterInfo {CatalogNumberingSystems, IsInLibraryCount, ...}}
// (probed on Satie: 160 works, 3 in the library). Orderings from the Core's WorkOrderingFactory:
// Popularity, CompositionDate, Title, CatalogNumber (+ CatalogNumberingSystem).
void LiveSource2::loadArtistWorks()
{
    if (!m_session || !m_artistOid)
        return;
    if (m_artistWorksBrowser)
        m_session->release(m_artistWorksBrowser);
    m_artistWorksBrowser = 0;
    m_artistWorksLoaded = 0;
    const int seq = ++m_artistWorksSeq;
    const Json &artistNow = m_roon.artist();
    const std::string key = jstr(artistNow, "key");
    const Json view = asObject(jget(artistNow, "worksView"));
    Remoting &rem = m_session->remoting();
    Fields filter;
    if (!jstr(view, "text").empty())
        filter.emplace_back("TextFilter", Value(jstr(view, "text")));
    if (jbool(view, "library"))
        filter.emplace_back("RequireInLibrary", Value(true));
    if (jbool(view, "favorites"))
        filter.emplace_back("RequireIsFavorite", Value(true));
    for (auto &fv : detailFocusFields("compositions", view))   // the Focus values (LiveDiscography2.cpp)
        filter.push_back(std::move(fv));
    Fields spec{{"Ordering", jhas(view, "ordering") ? Value::fromJson(jget(view, "ordering")) : Value("Popularity")},
                {"Filter", Value(buildStruct(rem, "Sooloos.Broker.Api.WorkBrowserFilter", filter))}};
    if (!jstr(view, "catalog").empty())
        spec.emplace_back("CatalogNumberingSystem", Value(jstr(view, "catalog")));
    if (jhas(view, "ascending") && !jget(view, "ascending").is_null())
        spec.emplace_back("OrderingIsAscending", Value(jbool(view, "ascending")));
    const auto life = m_life.guard();
    auto merge = [this, life, key](Json add) {
        if (life)
            mergeArtist(key, std::move(add));
    };
    merge(Json{{"worksLoading", true}});
    m_session->call(m_session->serviceOid("Library"), "Library", "BrowsePerformerWorks",
                    {"Profile", "PerformerLite", "WorkBrowserSpec", "ResultCallback<PerformerWorksBrowser>"},
                    Args().ref(profileObjectOid()).ref(m_artistOid).raw(buildStruct(rem, "Sooloos.Broker.Api.WorkBrowserSpec", spec)).data(),
                    [this, life, seq, merge](const CallResult &r) {
        if (!life || seq != m_artistWorksSeq)
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!v.isRef()) {
            merge(Json{{"worksLoading", false}, {"works", Json::array()}, {"worksTotal", 0}});
            return;
        }
        const uint64_t browser = v.refOid();
        m_artistWorksBrowser = browser;
        m_session->retain(browser);
        detailFocusInto("compositions", browser, [this, life, seq] { return life && seq == m_artistWorksSeq; },
                        [merge](Json cols, Json counts) {
            Json add = Json::object();
            add["worksFocus"] = std::move(cols);
            add["worksFocusCounts"] = std::move(counts);
            merge(std::move(add));
        });
        untilComplete([this, life, seq, browser, merge] {
            if (!life || seq != m_artistWorksSeq)
                return true;
            const ObjectGraph &g = m_session->graph();
            const RoonObject *b = g.object(browser);
            const RoonObject *items = b ? g.object(b->ref("Items")) : nullptr;
            if (!items)
                return false;
            Json add{{"worksTotal", int(items->items.size())}, {"works", Json::array()}};
            // The tab exists once the performer has works at all (Roon: COMPOSITIONS next to DISCOGRAPHY).
            if (!items->items.empty())
                add["hasWorks"] = true;
            if (const RoonObject *fi = g.object(b->ref("FilterInfo"))) {
                Json systems = Json::array();
                if (const RoonObject *cs = g.object(fi->ref("CatalogNumberingSystems")))
                    for (const Value &h : cs->items)
                        if (!h.get("Value").toString().empty())
                            systems.push_back(h.get("Value").toString());
                add["catalogSystems"] = systems;
            }
            merge(add);
            moreArtistWorks();
            return true;
        });
    }, 20000);
}

// PerformerWorksBrowser::Load(int, int, ResultCallback), 40 works at a time.
void LiveSource2::moreArtistWorks()
{
    if (!m_session || !m_artistWorksBrowser)
        return;
    const uint64_t browser = m_artistWorksBrowser;
    const int seq = m_artistWorksSeq;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *b = g.object(browser);
    const RoonObject *items = b ? g.object(b->ref("Items")) : nullptr;
    if (!items)
        return;
    const int from = m_artistWorksLoaded, to = std::min(int(items->items.size()), from + 40);
    const std::string key = jstr(m_roon.artist(), "key");
    const auto life = m_life.guard();
    auto merge = [this, life, key](Json add) {
        if (life)
            mergeArtist(key, std::move(add));
    };
    if (from >= to) {
        merge(Json{{"worksLoading", false}, {"worksMore", false}});
        return;
    }
    m_artistWorksLoaded = to;
    m_session->call(browser, "PerformerWorksBrowser", "Load",
                    {"int", "int", "ResultCallback"},
                    Args().integer(from).integer(to - from).data(), [](const CallResult &) {}, 20000);
    RowFill fill;
    fill.inOrder = true;
    fill.wanted = [this, life, seq] { return life && seq == m_artistWorksSeq; };
    fill.list = [this, browser](std::vector<uint64_t> &ids) {
        const ObjectGraph &g = m_session->graph();
        const RoonObject *b = g.object(browser);
        const std::vector<const RoonObject *> items = g.resolveItems(b ? g.object(b->ref("Items")) : nullptr);
        for (int i = 0; i < m_artistWorksLoaded && i < int(items.size()); ++i)
            ids.push_back(items[size_t(i)]->oid);
        return b != nullptr;
    };
    fill.row = [this](size_t, uint64_t id) -> std::optional<Json> {
        const ObjectGraph &g = m_session->graph();
        const RoonObject *item = g.object(id);
        const RoonObject *w = item ? g.object(item->ref("Work")) : nullptr;
        return w && !w->str("Title").empty() ? std::optional<Json>(workCard(g, *w)) : std::nullopt;
    };
    fill.show = [this, merge, total = int(items->items.size())](std::vector<Json> rows, bool complete) {
        Json works = Json::array();
        for (Json &row : rows)
            if (!row.is_null())
                works.push_back(std::move(row));
        Json add{{"worksLoading", !complete}, {"worksMore", m_artistWorksLoaded < total}};
        add["works"] = std::move(works);
        merge(std::move(add));
    };
    fillRows(std::move(fill));
}

// Composer overview (Roon's composer page, survey [N1]): Compositions in my library
// (BrowsePerformerWorks RequireInLibrary), Notable compositions (GetOneBoxComposerWorksByForm),
// Similar composers, Top conductors, Top performers (GetOneBox*(PerformerLite, Sooid), probed on Satie).
void LiveSource2::loadComposerSections(const std::string &key, uint64_t lite)
{
    const auto life = m_life.guard();
    auto merge = [this, life, key](Json add) {
        if (life)
            mergeArtist(key, std::move(add));
    };
    merge(Json{{"isComposer", true}});
    // Composer "From my library" arrives via performerAlbums(..., "libraryGroups", true, true)
    // (BrowsePerformerAlbums returns the ComposedBy group for composers).
    oneBox("GetOneBoxComposerWorksByForm", "PerformerLite", lite,
           "ResultCallback<DataList<OneBox_WorksByForm>>", [](const ObjectGraph &g, const Value &v, bool *complete) {
        Json forms = Json::array();
        const RoonObject *l = g.object(v.refOid());
        const ValueList none;
        for (const Value &f : l ? l->items : none) {
            Json works = Json::array();
            for (const RoonObject *w : g.resolveItems(g.object(f.get("Works").refOid()))) {
                if (w->str("Title").empty()) {
                    *complete = false;
                    continue;
                }
                works.push_back(workCard(g, *w));
            }
            if (!works.empty())
                forms.push_back(Json{{"form", f.get("Form").toJson()}, {"works", works}});
        }
        return Json{{"worksByForm", forms}};
    }, merge);
    const std::vector<std::pair<std::string, std::string>> people{{"GetOneBoxSimilarComposers", "similarComposers"},
                                                                  {"GetOneBoxComposerTopConductors", "topConductors"},
                                                                  {"GetOneBoxComposerTopEnsembles", "topEnsembles"},
                                                                  {"GetOneBoxComposerTopPerformers", "topPerformers"}};
    for (const auto &entry : people) {
        const std::string method = entry.first;
        const std::string field = entry.second;
        oneBox(method, "PerformerLite", lite, "ResultCallback<DataList<PerformerWithExtras>>",
               [field](const ObjectGraph &g, const Value &v, bool *complete) {
            Json out = Json::object();
            out[field] = peopleIn(g, v.refOid(), complete);
            return out;
        }, merge);
    }
    // Compositions in my library: a second, library-only works browser, all of it.
    if (m_artistLibraryWorks)
        m_session->release(m_artistLibraryWorks);
    m_artistLibraryWorks = 0;
    Remoting &rem = m_session->remoting();
    const Bytes spec = buildStruct(rem, "Sooloos.Broker.Api.WorkBrowserSpec",
        {{"Ordering", Value("Popularity")},
         {"Filter", Value(buildStruct(rem, "Sooloos.Broker.Api.WorkBrowserFilter", {{"RequireInLibrary", Value(true)}}))}});
    m_session->call(m_session->serviceOid("Library"), "Library", "BrowsePerformerWorks",
                    {"Profile", "PerformerLite", "WorkBrowserSpec", "ResultCallback<PerformerWorksBrowser>"},
                    Args().ref(profileObjectOid()).ref(lite).raw(spec).data(), [this, life, key, merge](const CallResult &r) {
        if (!life || !r.success || !sameKey(m_roon.artist(), key))
            return;
        const Value v = m_session->graph().decodeReturnValue(r.payload);
        if (!v.isRef())
            return;
        const uint64_t browser = v.refOid();
        m_artistLibraryWorks = browser;
        m_session->retain(browser);
        RowFill fill;
        fill.wanted = [this, life, key] { return life && sameKey(m_roon.artist(), key); };
        fill.list = [this, browser, loaded = false](std::vector<uint64_t> &ids) mutable {
            const ObjectGraph &g = m_session->graph();
            const RoonObject *b = g.object(browser);
            const RoonObject *il = b ? g.object(b->ref("Items")) : nullptr;
            if (!il)
                return false;
            if (!std::exchange(loaded, true) && !il->items.empty())
                m_session->call(browser, "PerformerWorksBrowser", "Load",
                                {"int", "int", "ResultCallback"},
                                Args().integer(0).integer(int(il->items.size())).data(), [](const CallResult &) {}, 20000);
            for (const RoonObject *item : g.resolveItems(il))
                ids.push_back(item->oid);
            return true;
        };
        fill.row = [this](size_t, uint64_t id) -> std::optional<Json> {
            const ObjectGraph &g = m_session->graph();
            const RoonObject *item = g.object(id);
            const RoonObject *w = item ? g.object(item->ref("Work")) : nullptr;
            return w && !w->str("Title").empty() ? std::optional<Json>(workCard(g, *w)) : std::nullopt;
        };
        fill.show = [merge](std::vector<Json> rows, bool) {
            Json works = Json::array();
            for (Json &row : rows)
                if (!row.is_null())
                    works.push_back(std::move(row));
            Json add = Json::object();
            add["libraryWorks"] = std::move(works);
            merge(std::move(add));
        };
        fillRows(std::move(fill));
    }, 20000);
}

void LiveSource2::loadQueue()
{
    const RoonObject *zone = internalZone();
    const uint64_t q = zone ? zone->ref("Queue") : 0;
    if (q != m_queueOid) {
        for (uint64_t o : std::exchange(m_queueItems, std::vector<uint64_t>{}))
            m_session->release(o);
        m_queueOid = q;
        m_roon.rowQueue()->setRows(Json::array());
        m_queuePass.reset();
        m_queueRows.clear();
    }
    if (!q)
        return;
    const auto life = m_life.guard();
    m_session->call(q, "Queue", "GetItems", {"ResultCallback<IList<TransportItem>>"}, Bytes(),
                    [this, life, q](const CallResult &r) {
        if (!life || m_queueOid != q || !r.success)
            return;
        std::vector<uint64_t> items;
        if (r.payload.size() >= 2) {
            BinaryReader rd(r.payload);
            rd.integer();
            const uint32_t n = rd.flexInt();
            for (uint32_t i = 0; i < n && rd.ok(); ++i)
                items.push_back(rd.flexLong());
        }
        if (items != m_queueItems) {
            for (uint64_t o : items)
                m_session->retain(o);
            for (uint64_t o : std::exchange(m_queueItems, items))
                m_session->release(o);
        }
        m_queueFillTries = 0;
        m_queuePass.reset();
        m_queueFill.start(0);   // in a turn of its own
    }, 15000);
}

// Row `row` of the queue model.
Json LiveSource2::queueRow(size_t row) const
{
    if (row >= m_queueRows.size() || !m_session)
        return Json::object();
    const uint64_t itemOid = m_queueRows[row].item;
    const int index = m_queueRows[row].index, current = m_queueCurrent;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *item = g.object(itemOid);
    const auto tracks = g.resolveItems(item ? g.object(item->ref("Tracks")) : nullptr);
    const RoonObject *t = tracks.empty() ? nullptr : g.object(tracks.front()->ref("Track"));
    if (!t)
        return Json::object();
    const RoonObject *album = g.object(t->ref("Album"));
    std::string image = album ? imageKeyOf(g, *album) : std::string();
    if (image.empty())
        image = imageKeyOf(g, *t);
    const Bytes trackProfId = tracks.front()->field("ProfileId").toByteArray();
    // Roon's QueueItemBrowser: before the current item, "played" when any track has LastPlayed,
    // otherwise "skipped" (shown grouped); the current one "now"; after it "upcoming".
    bool anyPlayed = false;
    for (const RoonObject *tt : tracks)
        if (tt->field("LastPlayed").isValid())
            anyPlayed = true;
    const std::string kind = current < 0 ? "played"
                           : index == current ? "now"
                           : index > current ? "upcoming"
                           : anyPlayed ? "played" : "skipped";
    // Roon's "View parts..." (menu_queue_row): a recording of an interesting work queued as one item of several tracks.
    const QueueParts parts = queueParts(g, *item);
    std::string addedBy;
    if (!trackProfId.empty()) {
        const auto pn = m_queueProfiles.find(trackProfId);
        if (pn != m_queueProfiles.end())
            addedBy = pn->second;
    }
    const TrackArtists artists = trackArtists(g, *t);
    Json out{
        {"id", std::to_string(itemOid)},
        {"trackOid", std::to_string(t->oid)},
        {"title", t->str("Title")},
        {"artist", artists.text},
        {"album", album ? albumTitle(*album) : std::string()},
        {"image", image},
        {"length", t->field("LengthSeconds").toInt()},
        {"played", current < 0 || index < current},
        {"current", index == current},
        {"fromRadio", item->field("IsFromSwim").toBool()},
        {"addedBy", addedBy},
        {"kind", kind},
        {"thumbsUp", item->field("IsThumbsUp").toBool()},
        {"partCount", parts.count},
        {"viewParts", parts.viewParts},
    };
    // queue_row (queue.broo): "Played <percent> by <profile> <when>", "Unavailable" / "Corrupt" after the title, the heart,
    // "View lyrics" and the artist line's links. loomd2 only.
    const RoonObject *tt0 = tracks.front();
    const int length = t->field("LengthSeconds").toInt();
    const int secondsPlayed = tt0->field("SecondsPlayed").toInt();
    out["secondsPlayed"] = secondsPlayed;
    out["playedPercent"] = length > 0 ? std::min(100, int(std::lround(100.0 * secondsPlayed / length))) : 0;
    const Value lastPlayed = tt0->field("LastPlayed");
    out["lastPlayed"] = lastPlayed.isValid() && lastPlayed.toLongLong() ? loom::base::dateTimeToJsonString(fromTicks(lastPlayed.toLongLong()))
                                                                        : std::string();
    out["playedBy"] = addedBy;
    out["available"] = !t->field("IsAvailable").isValid() || t->field("IsAvailable").toBool();
    out["corrupt"] = t->field("IsCorrupt").toBool();
    out["favorite"] = profileFlag(t->field("IsFavorite"), m_session->profileId());
    out["banned"] = profileFlag(t->field("IsBanned"), m_session->profileId());   // the heart's ban state (TrackBase.IsBanned)
    out["hasLyrics"] = t->field("HasLyrics").toBool() || t->field("HasLRC").toBool();
    out["artists"] = artists.links;   // the artist line's links, in order
    // fullscreen_now_playing.work_parts "Part <x> of <y>": the playing track of a multi-track item (1-based, 0 = none).
    int currentPart = 0;
    for (size_t k = 0; k < tracks.size(); ++k)
        if (tracks[k]->field("IsCurrent").toBool())
            currentPart = int(k) + 1;
    out["currentPart"] = currentPart;
    return out;
}

namespace {

// The revisions of every object queueRow() reads for an item, and `where` it is in the queue, as one number.
// `there`: the row can be shown. `complete`: nothing in it is still on its way. `before`: the state it was complete in the
// last time, 0 when it wasn't: what is the same is still complete, without going through its people again.
uint64_t queueRowState(const ObjectGraph &g, uint64_t itemOid, uint64_t where, uint64_t before, bool *there, bool *complete)
{
    *there = *complete = false;
    uint64_t state = where;
    const auto mix = [&](uint64_t v) { state = (state ^ v) * 0x9e3779b97f4a7c15ull, state ^= state >> 29; };
    const auto use = [&](uint64_t oid) {
        const RoonObject *o = g.object(oid);
        mix(o ? o->revision : 0);
        return o;
    };
    const RoonObject *item = use(itemOid);
    const RoonObject *tracks = item ? use(item->ref("Tracks")) : nullptr;
    if (!tracks)
        return state;
    const RoonObject *first = nullptr;
    for (const Value &v : tracks->items)
        if (const RoonObject *tt = use(v.refOid()); tt && !first)
            first = tt;
    const RoonObject *t = first ? use(first->ref("Track")) : nullptr;
    if (!t)
        return state;
    use(t->ref("Image"));
    if (const RoonObject *album = use(t->ref("Album"))) {
        use(album->ref("Image"));
        if (const RoonObject *people = use(album->ref("MainPerformers")))
            for (const Value &v : people->items)
                use(v.refOid());
    }
    if (const RoonObject *credits = use(t->ref("Credits")))
        for (const Value &c : credits->items)
            use(c.get("Performer").refOid());
    if (const RoonObject *performance = use(t->ref("Performance")))
        use(performance->ref("Work"));
    if (before && state == before) {
        *there = *complete = true;
        return state;
    }
    *there = !t->field("Title").toString().empty();
    bool people = true;
    trackArtists(g, *t, &people);
    *complete = *there && people && queueParts(g, *item).complete;
    return state;
}

} // namespace

void LiveSource2::fillQueue()
{
    const ObjectGraph &g = m_session->graph();
    const RoonObject *q = g.object(m_queueOid);
    // CurrentItemIndex is int?: absent when nothing is current (Roon's "Z" end-of-queue state).
    const Value curV = q ? q->field("CurrentItemIndex") : Value();
    const int current = curV.isValid() ? curV.toInt() : (q && q->fields.contains("Count") ? -1 : 0);
    // Profile names by ProfileId, looked up once: scanning the whole graph per row made a
    // queue of thousands of tracks take minutes and pinned the event loop.
    std::unordered_map<std::string, std::string> profileNames;
    for (const RoonObject *p : g.byType("Profile"))
        profileNames[p->field("ProfileId").toByteArray()] = p->str("Name");
    QueuePass &pass = m_queuePass.emplace();
    uint64_t &common = pass.common;
    const auto add = [&](std::string_view text) { common = common * 31 + std::hash<std::string_view>{}(text) + 1; };
    std::map<std::string_view, std::string_view> sorted(profileNames.begin(), profileNames.end());
    for (const auto &[id, name] : sorted) {
        add(id);
        add(name);
    }
    add(m_session->profileId());
    for (const std::string &language : g_nameLanguages)
        add(language);

    pass.current = current;
    pass.profiles = std::move(profileNames);
    pass.rows.reserve(m_queueItems.size());
    goOnWithQueue();
}

void LiveSource2::goOnWithQueue()
{
    const ObjectGraph &g = m_session->graph();
    QueuePass &pass = *m_queuePass;
    const int current = pass.current;
    const auto before = [&](uint64_t item) -> uint64_t {   // mostly the row after the last that was found
        if (pass.old >= m_queueRows.size() || m_queueRows[pass.old].item != item) {
            if (pass.places.empty())
                for (size_t k = 0; k < m_queueRows.size(); ++k)
                    pass.places.emplace(m_queueRows[k].item, k);
            const auto it = pass.places.find(item);
            if (it == pass.places.end())
                return 0;
            pass.old = it->second;
        }
        const QueueRow &row = m_queueRows[pass.old++];
        return row.complete ? row.state : 0;
    };
    const auto enough = std::chrono::steady_clock::now() + std::chrono::milliseconds(30);
    while (pass.at < m_queueItems.size()) {
        const int i = int(pass.at++);
        const uint64_t place = current < 0 ? 0 : i < current ? 1 : i == current ? 2 : 3;
        QueueRow row{m_queueItems[size_t(i)], 0, i};
        bool there = false;
        row.state = queueRowState(g, row.item, pass.common * 4 + place, before(row.item), &there, &row.complete);
        pass.complete = pass.complete && row.complete;
        if (there)
            pass.rows.push_back(row);
        if (pass.at % 16 == 0 && pass.at < m_queueItems.size() && std::chrono::steady_clock::now() >= enough) {
            m_queueFill.start(0);
            return;
        }
    }

    // The model makes a row when somebody asks for it, and only rows made from something that changed since the last
    // time are made again: a queue can have thousands, a frontend shows a few, and a track change touches two.
    RowModel *model = m_roon.rowQueue();
    model->setMaker([this](size_t row) { return queueRow(row); });
    const std::vector<QueueRow> old = std::exchange(m_queueRows, std::move(pass.rows));
    m_queueCurrent = current;
    m_queueProfiles = std::move(pass.profiles);
    const bool complete = pass.complete;
    m_queuePass.reset();
    const std::vector<QueueRow> &now = m_queueRows;
    const size_t oldN = old.size() == size_t(model->count()) ? old.size() : 0;   // 0: somebody else filled it
    size_t pre = 0, suf = 0;
    while (pre < oldN && pre < now.size() && old[pre].item == now[pre].item)
        ++pre;
    while (suf < oldN - pre && suf < now.size() - pre && old[oldN - 1 - suf].item == now[now.size() - 1 - suf].item)
        ++suf;
    std::vector<std::pair<size_t, Json>> changed;
    for (size_t i = 0; i < pre; ++i)
        if (old[i].state != now[i].state)
            changed.emplace_back(i, Json());
    for (size_t i = now.size() - suf; i < now.size(); ++i)
        if (old[oldN - now.size() + i].state != now[i].state)
            changed.emplace_back(i, Json());
    model->update(pre, size_t(model->count()) - pre - suf, std::vector<Json>(now.size() - pre - suf), std::move(changed));
    publishRadio();   // the Clear label depends on the rows
    // An open "View parts..." dialog follows the queue (the playing part, the item leaving the queue).
    if (const std::string open = jstr(m_roon.queueParts(), "id"); !open.empty() && !jbool(m_roon.queueParts(), "gone"))
        loadQueueParts(loom::base::parseUInt64(open).value_or(0));
    // Tracks land a batch later: fill again once they have, backing off; a row that never
    // resolves must not keep the queue refetching forever.
    if (!complete && m_queueFillTries < 8) {
        m_queueFill.start(250 * (1 << std::min(m_queueFillTries, 4)));
        ++m_queueFillTries;
    }
}

// The Profile object of the profile in use (Library calls that take a Profile ref).
uint64_t LiveSource2::profileObjectOid() const
{
    const Bytes id = m_session->profileId();
    uint64_t fallback = 0;
    for (const RoonObject *p : m_session->graph().byType("Profile")) {
        if (p->field("ProfileId").toByteArray() == id)
            return p->oid;
        if (!fallback)
            fallback = p->oid;
    }
    return fallback;
}

// Library::GetAllTagLites(Profile) -> DataList<TagLite> (deep-roon tags.ts). Explicit tags
// are editable; smart tags fill themselves. "checked" = the open album carries the tag.
void LiveSource2::loadTags(std::function<void()> then)
{
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), "Library", "GetAllTagLites",
                    {"Profile", "ResultCallback<DataList<TagLite>>"}, Args().ref(profileObjectOid()).data(),
                    [this, life, then](const CallResult &r) {
        if (!life || !r.success)
            return;
        const Value v = m_session->graph().decodeReturnValue(r.payload);
        if (!v.isRef())
            return;
        const uint64_t listOid = v.refOid();
        m_session->retain(listOid);
        for (uint64_t o : std::exchange(m_tagOids, std::vector<uint64_t>{listOid}))
            m_session->release(o);
        auto fill = [this, listOid]() -> bool {
            const ObjectGraph &g = m_session->graph();
            // Checked: the tags the target has (Album.Tags / GenreLite.Tags / Track.Tags / ...).
            std::set<std::string> albumTags;
            std::map<std::string, int> tagTargetCount;   // several targets (the queue's "Add to tag"): how many of them carry each tag
            const uint64_t target = m_tagTarget ? m_tagTarget : m_albumOid;
            if (!m_tagTargets.empty()) {
                for (uint64_t o : m_tagTargets)
                    if (const RoonObject *tr = g.object(o))
                        for (const RoonObject *t : g.resolveItems(g.object(tr->ref("Tags"))))
                            ++tagTargetCount[t->str("Name")];
            } else if (const RoonObject *al = target ? g.object(target) : nullptr) {
                // A performer keeps two lists (PerformerLite.PerformerTags / ComposerTags): the one Add to tag fills.
                const char *field = !m_tagTarget ? "Tags"
                                    : m_tagTargetKind == "artist" ? "PerformerTags"
                                    : m_tagTargetKind == "composer" ? "ComposerTags" : "Tags";
                for (const RoonObject *t : g.resolveItems(g.object(al->ref(field))))
                    albumTags.insert(t->str("Name"));
            }
            const int targetCount = int(m_tagTargets.size());
            auto countOf = [&](const std::string &name) {
                const auto it = tagTargetCount.find(name);
                return it == tagTargetCount.end() ? 0 : it->second;
            };
            std::vector<Json> rows;
            bool complete = true;
            for (const RoonObject *t : g.resolveItems(g.object(listOid))) {
                if (t->str("Name").empty()) {
                    complete = false;
                    continue;
                }
                const bool explicitTag = t->typeName.ends_with("ExplicitTag") || t->typeName.ends_with("ExplicitTagLite");
                // popup_tag_picker's profile drop-down ("My Tags" / a profile's name) and "Shared Tags" switch: TagLite.Profile,
                // the owner (none = shared).
                const RoonObject *owner = g.object(t->ref("Profile"));
                const std::string ownerId = owner ? loom::base::toHex(owner->field("ProfileId").toByteArray()) : std::string();
                rows.push_back(Json{{"oid", std::to_string(t->oid)},
                                    {"profile", ownerId},
                                    {"profileName", owner ? owner->str("Name") : std::string()},
                                    {"shared", !t->ref("Profile")},
                                    {"mine", owner && owner->field("ProfileId").toByteArray() == m_session->profileId()},
                                    {"name", t->str("Name")},
                                    {"count", t->field("ItemCount").toInt()},
                                    {"created", t->field("CreatedTime").toLongLong() & ((int64_t(1) << 62) - 1)},
                                    {"modified", t->field("ModifiedTime").toLongLong() & ((int64_t(1) << 62) - 1)},
                                    {"editable", explicitTag && !t->field("IsReadOnly").toBool()},
                                    {"checked", targetCount ? countOf(t->str("Name")) == targetCount
                                                            : albumTags.contains(t->str("Name"))},
                                    {"partial", targetCount && countOf(t->str("Name")) > 0
                                                                   && countOf(t->str("Name")) < targetCount}});
            }
            std::sort(rows.begin(), rows.end(), [](const Json &a, const Json &b) {
                return loom::base::localeAwareCompare(jstr(a, "name"), jstr(b, "name")) < 0;
            });
            m_roon.setTags(Json(rows));
            return complete;
        };
        if (!fill())
            untilFlushDone(m_session->graph(), life, fill);
        if (then)
            then();
    }, 15000);
}

namespace live {

// One row of a tag's page from a TagItem (exactly one of its refs is set).
Json tagItemRow(const ObjectGraph &g, const RoonObject &item, bool *complete)
{
    auto pending = [complete] {
        *complete = false;
        return Json::object();
    };
    if (const RoonObject *al = g.object(item.ref("Album"))) {
        if (albumTitle(*al).empty())
            return pending();
        Json row = albumRow(g, *al);
        row["kind"] = "album";
        const Json artist = jget(row, "artist");
        row["subtitle"] = artist;
        const Json format = jget(row, "format");
        row["detail"] = format;
        return row;
    }
    if (const RoonObject *t = g.object(item.ref("Track"))) {
        if (t->str("Title").empty())
            return pending();
        Json row = trackRow(g, *t);
        const bool incomplete = jbool(row, "_incomplete");
        row.erase("_incomplete");
        if (incomplete)
            *complete = false;
        return row;
    }
    for (const char *field : {"Performer", "Composer"}) {
        if (const RoonObject *p = g.object(item.ref(field))) {
            if (p->str("Name").empty())
                return pending();
            Json row = artistRow(g, *p);
            row["kind"] = std::string(field) == "Performer" ? "artist" : "composer";
            const Json name = jget(row, "name");
            row["title"] = name;
            return row;
        }
    }
    if (const RoonObject *w = g.object(item.ref("Work"))) {
        if (w->str("Title").empty())
            return pending();
        return Json{{"kind", "work"}, {"key", std::to_string(w->field("WorkId").toULongLong())},
                    {"oid", std::to_string(w->oid)}, {"title", w->str("Title")},
                    {"subtitle", loom::base::join(namesIn(g, *w, "Composers"), ", ")}};
    }
    if (const RoonObject *pl = g.object(item.ref("Playlist"))) {
        if (pl->str("Name").empty())
            return pending();
        return Json{{"kind", "playlist"}, {"key", std::to_string(pl->oid)},
                    {"oid", std::to_string(pl->oid)}, {"title", loom::base::trimmed(pl->str("Name"))},
                    {"image", imageKeyOf(g, *pl)}};
    }
    if (const RoonObject *gen = g.object(item.ref("Genre"))) {
        if (gen->str("Name").empty())
            return pending();
        return Json{{"kind", "genre"}, {"key", gen->str("Name")}, {"oid", std::to_string(gen->oid)},
                    {"title", gen->str("Name")}};
    }
    if (const RoonObject *tg = g.object(item.ref("Tag"))) {
        if (tg->str("Name").empty())
            return pending();
        return Json{{"kind", "tag"}, {"key", loom::base::toHex(tg->field("TagId").toByteArray())},
                    {"oid", std::to_string(tg->oid)}, {"title", tg->str("Name")}};
    }
    return pending();   // refs not pushed yet
}

} // namespace live

// A tag's page (Roon's tag details): Library::GetTag(Profile, Sooid) -> Tag; an ExplicitTag's
// items come from ExplicitTag::GetItems(TagItemQueryCriteria) -> Query<TagItem>.
void LiveSource2::openTag(const std::string &idHex)
{
    ++m_listGen["tagItems"];   // the previous tag's items stop refilling now
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_pendingTag = idHex;
        return;
    }
    const int seq = ++m_tagSeq;
    const TagCall c = getTagCall(profileObjectOid(), loom::base::fromHex(idHex));
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.paramTypes, c.args,
                    [this, life, idHex, seq](const CallResult &r) {
        if (!life || seq != m_tagSeq)
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        const uint64_t tagOid = v.isRef() ? v.refOid() : 0;
        if (!tagOid) {
            m_roon.setTagInfo(Json{{"id", idHex},
                                   {"state", r.status == "NotFound" ? "notfound" : "error"},
                                   {"status", r.status}});
            return;
        }
        m_session->retain(tagOid);
        if (const uint64_t old = std::exchange(m_tagOid, tagOid))
            m_session->release(old);
        const RoonObject *tg = m_session->graph().object(tagOid);
        const bool smart = tg && tg->typeName.find("SmartTag") != std::string::npos;
        auto info = [this, idHex, tagOid, smart](const Json &counts, int count) {
            const RoonObject *t = m_session->graph().object(tagOid);
            // The header (tag_detail): up to four covers of Tag.SampleImages and the non-zero counts in Roon's order
            // (label__n_albums, n_artists, n_composers, n_tracks, n_compositions, n_genres, n_tags, n_playlists).
            Json samples = Json::array();
            if (t)
                for (const Value &im : m_session->graph().object(t->ref("SampleImages")) ? m_session->graph().object(t->ref("SampleImages"))->items
                                                                                         : ValueList()) {
                    const RoonObject *io = m_session->graph().object(im.refOid());
                    const std::string url = io ? io->str("Url") : std::string();
                    const size_t dot = url.find('.', 16);
                    if (url.starts_with("broker:///image/") && dot != std::string::npos && samples.size() < 4)
                        samples.push_back(url.substr(16, dot - 16));
                }
            std::vector<std::string> parts;
            const std::pair<const char *, std::pair<const char *, const char *>> nouns[] = {
                {"album", {"album", "albums"}}, {"artist", {"artist", "artists"}}, {"composer", {"composer", "composers"}},
                {"track", {"track", "tracks"}}, {"work", {"composition", "compositions"}}, {"genre", {"genre", "genres"}},
                {"tag", {"tag", "tags"}}, {"playlist", {"playlist", "playlists"}}};
            for (const auto &[kind, noun] : nouns)
                if (const int n = jint(counts, kind); n > 0)
                    parts.push_back(std::format("{} {}", n, n == 1 ? noun.first : noun.second));
            m_roon.setTagInfo(Json{{"id", idHex}, {"oid", std::to_string(tagOid)},
                                   {"name", t ? t->str("Name") : std::string()},
                                   {"smart", smart}, {"shared", t && !t->ref("Profile")},
                                   {"count", count}, {"counts", counts},
                                   {"sampleImages", samples}, {"countsText", loom::base::join(parts, ", ")},
                                   {"state", "ready"}});
        };
        if (smart) {
            info(Json::object(), -1);   // Roon fills it from its rules; it has no item list to read
            m_roon.listModel("tagItems")->setRows(Json::array());
            return;
        }
        info(Json::object(), tg ? tg->field("ItemCount").toInt() : 0);
        const TagCall items = tagItemsCall(m_session->remoting(), m_roon.enabledNameLanguages(), std::string());
        m_session->call(tagOid, items.service, items.method, items.paramTypes, items.args, [this, life, seq, info](const CallResult &ir) {
            if (!life || seq != m_tagSeq)
                return;
            const Value q = ir.success ? m_session->graph().decodeReturnValue(ir.payload) : Value();
            if (!q.isRef()) {
                m_roon.notify(std::format("Roon didn't list what this tag holds ({}).", ir.status));
                return;
            }
            const uint64_t qOid = q.refOid();
            fillItems("tagItems", qOid,
                      [](const ObjectGraph &g, const RoonObject &item, size_t, bool *complete) { return tagItemRow(g, item, complete); },
                      [info](const Json &rows) {
                Json counts = Json::object();
                for (const Json &row : rows) {
                    const std::string kind = jstr(row, "kind");
                    counts[kind] = jint(counts, kind) + 1;
                }
                info(counts, int(rows.size()));
            });
        }, 15000);
    }, 15000);
}

int LiveSource2::newList(const std::string &name, uint64_t retainRoot)
{
    if (retainRoot)
        m_session->retain(retainRoot);
    if (const uint64_t old = std::exchange(m_listRoots[name], retainRoot))
        m_session->release(old);
    // A newer fill of the same list (or openTag for tagItems) retires this one's refills.
    return ++m_listGen[name];
}

void LiveSource2::fillList(const std::string &name, uint64_t retainRoot, std::function<Json(const ObjectGraph &, bool *)> rows)
{
    const int gen = newList(name, retainRoot);
    const auto life = m_life.guard();
    untilComplete([this, life, name, rows, gen, tries = 0]() mutable {
        if (!life || m_listGen[name] != gen)
            return true;   // stop refilling
        bool complete = true;
        m_roon.listModel(name)->setRows(rows(m_session->graph(), &complete));
        if (!complete && ++tries > 20)   // rows whose objects never arrived stay out of the list
            loom::base::logWarning("loomd: list {} still incomplete after 20 batches", name);
        return complete;
    }, 20);
}

void LiveSource2::fillItems(const std::string &name, uint64_t root,
                            std::function<Json(const ObjectGraph &, const RoonObject &item, size_t at, bool *complete)> row,
                            std::function<void(const Json &rows)> shown)
{
    const int gen = newList(name, root);
    const auto life = m_life.guard();
    const auto partial = std::make_shared<std::map<uint64_t, Json>>();   // rows that lack something, as they are now
    RowFill fill;
    fill.wanted = [this, life, name, gen] { return life && m_listGen[name] == gen; };
    fill.list = [this, root](std::vector<uint64_t> &ids) {
        const RoonObject *o = m_session->graph().object(root);
        for (const Value &v : o ? o->items : ValueList{})
            if (v.isRef())
                ids.push_back(v.refOid());
        return o != nullptr;
    };
    fill.row = [this, row, partial](size_t at, uint64_t id) -> std::optional<Json> {
        const ObjectGraph &g = m_session->graph();
        const RoonObject *item = g.object(id);
        if (!item)
            return std::nullopt;
        bool complete = true;
        Json r = row(g, *item, at, &complete);
        if (r.empty())
            r = Json();
        if (complete) {
            partial->erase(id);
            return r;
        }
        (*partial)[id] = std::move(r);
        return std::nullopt;
    };
    fill.show = [this, root, name, partial, shown](std::vector<Json> rows, bool) {
        const RoonObject *o = m_session->graph().object(root);
        Json out = Json::array();
        size_t at = 0;
        for (const Value &v : o ? o->items : ValueList{}) {
            if (!v.isRef() || at >= rows.size())
                continue;
            Json &r = rows[at++];
            if (r.is_null())
                if (const auto it = partial->find(v.refOid()); it != partial->end())
                    r = it->second;
            if (!r.is_null())
                out.push_back(std::move(r));
        }
        if (shown)
            shown(out);
        m_roon.listModel(name)->setRows(std::move(out));
    };
    fillRows(std::move(fill));
}

namespace live {

std::vector<ListenLaterEntry> listenLaterEntries(const ObjectGraph &g, const RoonObject *list)
{
    std::vector<ListenLaterEntry> out;
    if (!list)
        return out;
    static const Value none;
    for (const Value &v : list->items) {
        // Inline by-value items (what the Core sends), or a reference (an older Core, the fake Core).
        const RoonObject *obj = v.isRef() ? g.object(v.refOid()) : nullptr;
        if (!obj && !v.isMap())
            continue;
        auto get = [&](const char *name) -> const Value & {
            if (obj)
                return obj->field(name);
            const ValueMap &m = v.mapRef();
            const auto it = m.find(name);
            return it == m.end() ? none : it->second;
        };
        ListenLaterEntry e;
        e.state = get("State").toInt();
        e.ticks = get("Timestamp").toLongLong() & ((int64_t(1) << 62) - 1);
        for (const auto &[field, base] : {std::pair{"Album", "AlbumBase"}, std::pair{"Track", "TrackBase"}, std::pair{"Performer", "PerformerBase"}})
            if (const uint64_t t = get(field).refOid()) {
                e.target = t;
                e.field = field;
                e.base = base;
                break;
            }
        out.push_back(e);
    }
    return out;
}

// A station row (deep-roon radio.ts stationRow).
Json stationRow(const ObjectGraph &g, const RoonObject &c)
{
    return Json{{"key", loom::base::toHex(c.field("ChannelId").toByteArray())},
                {"oid", std::to_string(c.oid)},
                {"kind", "station"},
                {"title", c.str("Name")},
                {"subtitle", c.str("Location")},
                {"detail", c.str("Frequency")},
                {"image", imageKeyOf(g, c)}};
}

// IList<string> as a struct member (propType 23): int(bodyLen) + flexInt(n) + strings.
Bytes stringListMember(const std::vector<std::string> &xs)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(xs.size()));
    for (const std::string &x : xs)
        inner.string(x);
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}

std::string relativeDay(const loom::base::DateTime &at)
{
    const int64_t days = at.daysTo(loom::base::DateTime::currentDateTime());
    return days <= 0 ? std::string("Today") : days == 1 ? std::string("Yesterday")
         : days < 30 ? std::format("{} days ago", days) : loom::base::localeDateShort(at.date);
}

} // namespace live

void LiveSource2::loadList(const std::string &name, const Json &args)
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_pendingLists[name] = args;   // a page opened before the Core answered: ask once ready
        return;
    }
    if (loadDiscoverList(name, args))   // localradio / recentradio (LiveDiscover.cpp)
        return;
    const uint64_t library = m_session->serviceOid("Library");
    const uint64_t radio = m_session->serviceOid("Radio");
    const auto life = m_life.guard();
    auto refOf = [this, life](const CallResult &r) -> uint64_t {
        if (!life || !r.success)
            return 0;
        const Value v = m_session->graph().decodeReturnValue(r.payload);
        return v.isRef() ? v.refOid() : 0;
    };

    if (name == "folders") {
        loadFolderToplevel();
        return;
    }
    if (name == "listenlater") {
        // GetListenLater(Profile, IList<string> languageSettings) -> DataList<ListenLaterItem>
        m_session->call(library, "Library", "GetListenLater",
                        {"Profile", "IList<string>", "ResultCallback<DataList<ListenLaterItem>>"},
                        Args().ref(profileObjectOid()).collection({Args().str("en").data()}).data(),
                        [this, life, refOf, name](const CallResult &r) {
            const uint64_t list = refOf(r);
            if (!list) {
                // Was silent: the page just stayed at "No items" (issue #9). Say why, where the page can show it.
                if (life) {
                    const std::string status = r.success ? std::string("NoList") : r.status;
                    loom::base::logWarning("loomd: GetListenLater failed: {}", status);
                    setModelStatus("list:" + name, status, "");
                }
                return;
            }
            clearModelStatus("list:" + name);
            fillList(name, list, [list](const ObjectGraph &g, bool *complete) {
                std::vector<std::pair<int64_t, Json>> rows;
                for (const ListenLaterEntry &e : listenLaterEntries(g, g.object(list))) {
                    if (e.state != 1 && e.state != 2)
                        continue;
                    const loom::base::DateTime at = loom::base::DateTime::fromMSecsSinceEpoch((e.ticks - 621355968000000000LL) / 10000);
                    const RoonObject *o = e.target ? g.object(e.target) : nullptr;
                    Json row;
                    if (!o) {
                        *complete = false;
                        continue;
                    }
                    if (std::string(e.field) == "Album") {
                        if (o->str("Title").empty()) { *complete = false; continue; }
                        row = albumRow(g, *o);
                        row["kind"] = "album";
                        const Json artist = jget(row, "artist");
                        row["subtitle"] = artist;
                        row["detail"] = "Album";
                    } else if (std::string(e.field) == "Track") {
                        if (o->str("Title").empty()) { *complete = false; continue; }
                        row = trackRow(g, *o);
                        row.erase("_incomplete");
                        row["detail"] = "Track";
                    } else {
                        if (o->str("Name").empty()) { *complete = false; continue; }
                        row = artistRow(g, *o);
                        row["kind"] = "artist";
                        const Json name = jget(row, "name");
                        row["title"] = name;
                        row["detail"] = "Artist";
                    }
                    // The row's Listen Later id: the album / track / artist it points at (by-value items have no oid of
                    // their own); removeListenLater and listenLaterSetState take it.
                    row["listenLaterOid"] = std::to_string(e.target);
                    row["trailing"] = "Added " + relativeDay(at);
                    row["played"] = e.state == 2;
                    rows.emplace_back(e.ticks, row);
                }
                // Roon: waiting items first (newest first), then "N played items".
                std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
                    const bool pa = jbool(a.second, "played");
                    const bool pb = jbool(b.second, "played");
                    return pa != pb ? !pa : a.first > b.first;
                });
                size_t played = 0;
                for (const auto &r : rows)
                    played += jbool(r.second, "played") ? 1 : 0;
                const std::string playedSection = played == 1 ? std::string("1 played item")
                                                              : std::format("{} played items", played);
                Json out = Json::array();
                for (auto &entry : rows) {
                    Json &row = entry.second;
                    row["section"] = jbool(row, "played") ? playedSection : std::string();
                    out.push_back(row);
                }
                return out;
            });
        }, 15000);
        return;
    }
    if (name == "tags") {
        // Roon's TagBrowser: Library::TagQuery(Sooid profile, TagQueryCriteria{Ordering, TextFilter,
        // IncludeTagsWithNoProfile ("Shared Tags"), RequireProfiles [the profile shown]}) -> Query<Tag>.
        const Json view = m_roon.tagsView();
        const std::string sort = jstr(view, "sort");
        const int ordering = sort == "created" ? 1 : sort == "modified" ? 2 : 0;   // TagOrdering
        Bytes profile = loom::base::fromHex(jstr(view, "profile"));
        if (profile.empty())
            profile = m_session->profileId();
        const TagCall c = tagQueryCall(m_session->remoting(), m_session->profileId(), ordering, ordering == 0 ? 1 : 2, profile,
                                       jbool(view, "shared"), jstr(view, "filter"));
        const int seq = ++m_tagsSeq;
        m_session->call(library, c.service, c.method, c.paramTypes, c.args, [this, life, refOf, name, seq](const CallResult &r) {
            if (!life || seq != m_tagsSeq)
                return;   // a newer sort/filter is on its way
            const uint64_t q = refOf(r);
            m_roon.setTagsReady(true);
            if (!q) {
                m_roon.notify(std::format("Roon didn't list the tags ({}).", r.status));
                return;
            }
            fillList(name, q, [q](const ObjectGraph &g, bool *complete) {
                Json out = Json::array();
                for (const RoonObject *tg : g.resolveItems(g.object(q))) {
                    if (tg->str("Name").empty()) { *complete = false; continue; }
                    const bool smart = tg->typeName.find("SmartTag") != std::string::npos;
                    const Value n = tg->field("ItemCount");   // ExplicitTag only
                    out.push_back(tagListRow(loom::base::toHex(tg->field("TagId").toByteArray()),
                                             tg->str("Name"), smart, !tg->ref("Profile"),
                                             n.isValid() ? n.toInt() : -1, tg->oid));
                }
                return out;
            });
        }, 15000);
        return;
    }
    if (name == "myliveradio") {
        // Radio::ChannelQuery(Sooid, ChannelQueryCriteria{RequireInLibrary}) -> Query<Channel>
        const Bytes crit = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.ChannelQueryCriteria",
                                       {{"RequireInLibrary", Value(true)}});
        m_session->call(radio, "Radio", "ChannelQuery",
                        {"Sooid", "ChannelQueryCriteria", "ResultCallback<Query<Channel>>"},
                        Args().sooid(m_session->profileId()).data() + crit, [this, life, refOf, name](const CallResult &r) {
            const uint64_t q = refOf(r);
            if (!q) {
                if (life && !r.success)
                    setModelStatus("list:" + name, r.status, "");   // docs "Streaming catalogs and Live Radio pages"
                return;
            }
            clearModelStatus("list:" + name);
            fillList(name, q, [q](const ObjectGraph &g, bool *complete) {
                Json out = Json::array();
                for (const RoonObject *c : g.resolveItems(g.object(q))) {
                    if (c->str("Name").empty()) { *complete = false; continue; }
                    out.push_back(stationRow(g, *c));
                }
                return out;
            });
        }, 15000);
        return;
    }
    if (name == "radiocategories" || name == "radiocategorychildren") {
        // {category?}: a category page's child categories ("Locations" lists its places this way): RadioBrowseCriteria.Category.
        Fields cm;
        if (const std::string parent = jstr(args, "category"); !parent.empty()) {
            const uint64_t cat = radioCategoryRef(m_session->graph(), loom::base::fromHex(parent));
            if (!cat) {
                setModelStatus("list:" + name, "NotFound", "");
                return;
            }
            cm.emplace_back("Category", Value(cat));
        }
        // {languages?}: the page's language pick (popup_radio_language_region_picker) filters every list of the page.
        if (const auto langs = loom::base::jstringList(jget(args, "languages")); !langs.empty())
            cm.emplace_back("RequireLanguages", Value(stringListMember(langs)));
        const Bytes crit = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.RadioBrowseCriteria", cm);
        m_session->call(radio, "Radio", "BrowseCategories",
                        {"Sooid", "RadioBrowseCriteria", "ResultCallback<DataList<RadioCategory>>"},
                        Args().sooid(m_session->profileId()).data() + crit, [this, life, refOf, name](const CallResult &r) {
            const uint64_t list = refOf(r);
            if (!list) {
                if (life && !r.success)
                    setModelStatus("list:" + name, r.status, "");
                return;
            }
            clearModelStatus("list:" + name);
            fillList(name, list, [list](const ObjectGraph &g, bool *complete) {
                Json out = Json::array();
                const RoonObject *lo = g.object(list);
                const ValueList none;
                for (const Value &v : lo ? lo->items : none) {
                    Value c = v;   // RadioCategory is a value struct
                    if (v.isRef()) {
                        const RoonObject *o = g.object(v.refOid());
                        if (!o) { *complete = false; continue; }
                        c = Value(ValueMap{{"CategoryId", o->field("CategoryId")}, {"Name", Value(o->str("Name"))}});
                    }
                    Json row{{"key", loom::base::toHex(c.get("CategoryId").toByteArray())},
                             {"kind", "category"}, {"title", c.get("Name").toJson()}};
                    if (v.isRef())
                        if (const RoonObject *o = g.object(v.refOid())) {
                            row["image"] = imageKeyOf(g, *o);
                            row["description"] = o->str("Description");
                        }
                    out.push_back(row);
                }
                return out;
            });
        }, 15000);
        return;
    }
    // The category page's two station sections are their own lists (radiocategorystations, radiocategorylocal).
    if (name == "liveradio" || name == "radiocategorystations" || name == "radiocategorylocal") {
        // BrowseChannels(Sooid, RadioBrowseCriteria{Category?}, int? count) -> DataList<Channel>
        // {category?, ordering?: "popular" | "location"}: the category page's sections (RadioBrowseOrdering Popular 0, Location 1).
        Fields m;
        const std::string category = jstr(args, "category");
        if (jstr(args, "ordering") == "location")
            m.emplace_back("Ordering", Value(1));
        if (!category.empty()) {
            const uint64_t cat = radioCategoryRef(m_session->graph(), loom::base::fromHex(category));
            if (!cat) {
                setModelStatus("list:" + name, "NotFound", "");
                return;
            }
            m.emplace_back("Category", Value(cat));
        }
        if (const auto langs = loom::base::jstringList(jget(args, "languages")); !langs.empty())
            m.emplace_back("RequireLanguages", Value(stringListMember(langs)));
        const Bytes crit = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.RadioBrowseCriteria", m);
        m_session->call(radio, "Radio", "BrowseChannels",
                        {"Sooid", "RadioBrowseCriteria", "int?", "ResultCallback<DataList<Channel>>"},
                        Args().sooid(m_session->profileId()).data() + crit + Args().boolean(true).integer(100).data(),
                        [this, life, refOf, name](const CallResult &r) {
            const uint64_t list = refOf(r);
            if (!list) {
                if (life && !r.success)
                    setModelStatus("list:" + name, r.status, "");
                return;
            }
            clearModelStatus("list:" + name);
            fillList(name, list, [list](const ObjectGraph &g, bool *complete) {
                Json out = Json::array();
                for (const RoonObject *c : g.resolveItems(g.object(list))) {
                    if (c->str("Name").empty()) { *complete = false; continue; }
                    out.push_back(stationRow(g, *c));
                }
                return out;
            });
        }, 15000);
        return;
    }
    if (name == "genres") {
        // GetToplevelGenres(GetGenreParameters{IncludeHidden}) -> ToplevelGenres{Genres: DataList<BrowserGenre>}
        const Bytes params = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.GetGenreParameters",
                                         {{"IncludeHidden", Value(showHidden())}});
        m_session->call(library, "Library", "GetToplevelGenres",
                        {"GetGenreParameters", "ResultCallback<ToplevelGenres>"}, params,
                        [this, life, refOf, name](const CallResult &r) {
            if (life && !r.success)
                m_roon.notify(std::format("Roon didn't send genres ({}).", r.status));
            const uint64_t top = refOf(r);
            if (!top)
                return;
            fillList(name, top, [this, life, top](const ObjectGraph &g, bool *complete) {
                Json out = Json::array();
                const RoonObject *t = g.object(top);
                for (const RoonObject *gen : g.resolveItems(t ? g.object(t->ref("Genres")) : nullptr)) {
                    if (gen->str("Name").empty()) { *complete = false; continue; }
                    const int albums = gen->field("AlbumCount").toInt();
                    out.push_back(Json{{"key", gen->str("Name")}, {"oid", std::to_string(gen->oid)},
                                       {"albums", albums},
                                       {"kind", "genre"}, {"title", gen->str("Name")},
                                       {"image", imageKeyOf(g, *gen)},
                                       {"trailing", albums == 1 ? std::string("1 album") : std::format("{} albums", albums)}});
                }
                if (t && !t->ref("Genres"))
                    *complete = false;
                if (life) {
                    // The Genres page's filter box is Roon's own client-side one (GenreBrowser._TransformList): every word of the
                    // text has to be in the genre's name, ignoring case and accents.
                    const std::string filter = loom::base::trimmed(jstr(m_roon.browserView("genres"), "filter"));
                    if (!filter.empty()) {
                        const std::vector<std::string> words = loom::base::split(foldGenre(filter), ' ', true);
                        Json kept = Json::array();
                        for (const Json &v : out) {
                            const std::string title = foldGenre(jstr(v, "title"));
                            if (std::ranges::all_of(words, [&](const std::string &w) { return title.find(w) != std::string::npos; }))
                                kept.push_back(v);
                        }
                        out = kept;
                    }
                }
                return life ? sortedRows("genres", out) : out;
            });
        }, 15000);
        return;
    }
}

} // namespace loom::daemon2
