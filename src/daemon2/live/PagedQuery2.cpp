#include "PagedQuery2.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/Session.h"

#include "base/Log.h"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <vector>

namespace loom::daemon2 {

using namespace loom::intern2;
using loom::base::Bytes;

PagedQuery2::PagedQuery2(std::string kind, std::vector<std::string> roles, RowMapper mapper, loom::base::Loop &loop)
    : Model(std::move(roles))
    , m_loop(loop)
    , m_collectTimer(loop)
    , m_kind(std::move(kind))
    , m_mapper(std::move(mapper))
    , m_free(loop)
{
}

PagedQuery2::~PagedQuery2()
{
    clear();
    m_life.reset();
}

void PagedQuery2::setLoading(bool on)
{
    if (m_loading == on)
        return;
    m_loading = on;
    loadingChanged.emit();
}

void PagedQuery2::selectAll(std::function<void(std::vector<uint64_t>)> cb)
{
    if (!sessionAlive() || !m_queryOid) {
        cb({});
        return;
    }
    // VirtualQuery<API_LITE, API_BASE>: GetSelected answers IList<API_BASE> (TypeDirectory: VirtualAlbumLiteQuery ->
    // AlbumBase, VirtualPerformerLiteQuery -> PerformerBase, VirtualTrackLiteQuery -> TrackBase, VirtualWorkLiteQuery ->
    // WorkBase).
    const std::string type = liteType();
    if (m_kind == "HistoryPlay" || type == "VirtualHistoryPlayQuery") {
        collectPages(std::move(cb));   // a HistoryPlayLink can't be looked up by its id
        return;
    }
    const uint64_t query = m_queryOid;
    const uint64_t generation = m_generation;
    const loom::base::Guard self = m_life.guard();
    auto done = std::make_shared<std::function<void(std::vector<uint64_t>)>>(std::move(cb));
    m_session->call(query, type, "SelectAll", {"ResultCallback"}, {}, [this, self, query, generation, type, done](const CallResult &r) {
        if (!self || !sessionAlive() || generation != m_generation || !r.success) {
            loom::base::logWarning("loom: {}.SelectAll failed: {}", type, r.success ? "the list was asked for again meanwhile" : r.status);
            (*done)({});
            return;
        }
        m_session->call(query, type, "GetSelected", {"ResultCallback<IList<" + m_kind + "Base>>"}, {},
                        [this, self, query, generation, type, done](const CallResult &got) {
            if (self && sessionAlive() && generation == m_generation)
                m_session->call(query, type, "SelectNone", {"ResultCallback"}, {}, [](const CallResult &) {});
            if (!self || !sessionAlive() || !got.success) {
                loom::base::logWarning("loom: {}.GetSelected failed: {}", type, got.status);
                (*done)({});
                return;
            }
            resolveLinks(m_kind, got.payload, std::move(*done));
        }, 30000);
    }, 15000);
}

// The Core answers a selection as links ({AlbumId, Broker}, {TrackId, Broker}, ...), not object refs; Library.Get<Kind>Lites(
// IEnumerable<long>) gives the objects the rest of loomd (menus, play, editors) works with. All of them or none: a selection
// is never acted on in part.
void PagedQuery2::resolveLinks(const std::string &kind, const Bytes &payload, std::function<void(std::vector<uint64_t>)> done)
{
    std::vector<uint64_t> refs, ids;
    for (const Value &v : m_session->graph().decodeListReturn(payload)) {
        if (v.isRef() && v.refOid())
            refs.push_back(v.refOid());
        else if (v.isMap())
            if (const auto it = v.mapRef().find(kind + "Id"); it != v.mapRef().end() && it->second.toLongLong())
                ids.push_back(uint64_t(it->second.toLongLong()));
    }
    if (ids.empty()) {
        done(std::move(refs));
        return;
    }
    // IEnumerable<long>: length-prefixed integer(count) + one long each, the refCollection layout.
    const loom::base::Guard self = m_life.guard();
    const std::string method = "Get" + kind + "Lites";
    m_session->call(m_session->serviceOid("Library"), "Library", method, {"IEnumerable<long>", "ResultCallback<IList<" + kind + "Lite>>"},
                    Args().refCollection(ids).data(), [this, self, method, asked = ids.size(), refs, done](const CallResult &lites) mutable {
        const size_t want = refs.size() + asked;
        if (self && sessionAlive() && lites.success)
            for (const Value &v : m_session->graph().decodeListReturn(lites.payload))
                if (v.isRef() && v.refOid())
                    refs.push_back(v.refOid());
        if (refs.size() != want) {
            loom::base::logWarning("loom: Library.{}: {}, {} of {} came", method, lites.status, refs.size(), want);
            refs.clear();
        }
        done(std::move(refs));
    }, 30000);
}

// Every object of the list, page by page.
void PagedQuery2::collectPages(std::function<void(std::vector<uint64_t>)> cb)
{
    endCollecting(false);
    if (!m_total) {
        cb({});
        return;
    }
    m_collect = {std::move(cb), {}, 0, m_total};
    m_collectTimer.setSingleShot(true);
    m_collectTimer.setInterval(15000);   // for each page
    m_collectTimer.setCallback([this] { endCollecting(false); });
    collectPage();
}

void PagedQuery2::collectPage()
{
    while (m_collect.done) {
        if (m_total != m_collect.total) {   // something was played or deleted meanwhile: not the list that was on the screen
            endCollecting(false);
            return;
        }
        const auto it = m_pageElements.find(m_collect.page);
        if (it == m_pageElements.end()) {
            m_collectTimer.start();
            requestPage(m_collect.page);
            return;
        }
        const ObjectGraph &g = m_session->graph();
        for (const uint64_t e : it->second) {
            const RoonObject *el = m_directElements ? nullptr : g.object(e);
            const uint64_t data = m_directElements ? e : el ? el->ref("Data") : 0;
            if (!data || !g.object(data))
                return;   // its object comes in the same batch: at the FLUSH
        }
        for (const uint64_t e : it->second) {
            const uint64_t data = m_directElements ? e : g.object(e)->ref("Data");
            m_session->retain(data);   // the page may be let go of before the last one is here
            m_collect.oids.push_back(data);
        }
        ++m_collect.page;
        if (int(m_collect.oids.size()) >= m_collect.total || it->second.empty()) {
            endCollecting(int(m_collect.oids.size()) == m_collect.total);
            return;
        }
    }
}

void PagedQuery2::endCollecting(bool whole)
{
    if (!m_collect.done)
        return;
    m_collectTimer.stop();
    const Collecting c = std::exchange(m_collect, {});
    if (!whole)
        loom::base::logWarning("loom: {}: {} of {} rows came", liteType(), c.oids.size(), c.total);
    c.done(whole ? c.oids : std::vector<uint64_t>());
    if (sessionAlive())
        for (const uint64_t o : c.oids)
            m_session->release(o);
}

void PagedQuery2::selectRecursiveTracks(const std::vector<uint64_t> &dataOids, std::function<void(std::vector<uint64_t>)> cb)
{
    if (!sessionAlive() || !m_queryOid || dataOids.empty()) {
        cb({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const std::set<uint64_t> wanted(dataOids.begin(), dataOids.end());
    std::vector<uint64_t> elements;
    for (const auto &[page, els] : m_pageElements)
        for (uint64_t e : els) {
            const RoonObject *el = g.object(e);
            const uint64_t data = m_directElements ? e : (el ? el->ref("Data") : 0);
            if (wanted.contains(data))
                elements.push_back(e);
        }
    if (elements.size() < wanted.size()) {
        loom::base::logDebug("loom: folder selection: {} of {} rows are on a retained page", elements.size(), wanted.size());
        cb({});
        return;
    }
    // Select(IEnumerable<VirtualQueryElement<FolderItem>>): the length-prefixed collection of object refs.
    const Bytes args = Args().refCollection(elements).data();
    const std::string type = liteType();
    const std::string lite = m_kind;
    const uint64_t query = m_queryOid;
    const uint64_t generation = m_generation;
    const loom::base::Guard self = m_life.guard();
    auto done = std::make_shared<std::function<void(std::vector<uint64_t>)>>(std::move(cb));
    m_session->call(query, type, "Select", {"IEnumerable<VirtualQueryElement<" + lite + ">>", "ResultCallback"}, args,
                    [this, self, query, generation, type, done](const CallResult &r) {
        if (!self || !sessionAlive() || generation != m_generation || !r.success) {
            loom::base::logWarning("loom: {}.Select failed: {}", type, r.status);
            (*done)({});
            return;
        }
        m_session->call(query, type, "GetSelectedTracksRecursive", {"ResultCallback<IList<TrackBase>>"}, {},
                        [this, self, query, generation, type, done](const CallResult &got) {
            if (self && sessionAlive() && generation == m_generation)
                m_session->call(query, type, "SelectNone", {"ResultCallback"}, {}, [](const CallResult &) {});
            if (!self || !sessionAlive() || !got.success) {
                if (!got.success)
                    loom::base::logWarning("loom: {}.GetSelectedTracksRecursive failed: {}", type, got.status);
                (*done)({});
                return;
            }
            resolveLinks("Track", got.payload, std::move(*done));
        }, 30000);
    }, 15000);
}

void PagedQuery2::clear()
{
    endCollecting(false);
    if (sessionAlive() && m_queryOid && m_session->state() == Session::State::Ready) {
        const std::string liteType = this->liteType();
        for (int page : m_retained) {
            // ReleasePage only answers NotFound (VirtualQuery`4 in Roon.Broker.Core): no rid.
            m_session->callNoReply(m_queryOid, liteType, "ReleasePage", {"int", "ResultCallback"}, Args().integer(page).data());
        }
        m_session->callNoReply(m_queryOid, liteType, "Dispose", {}, {});
        for (const auto &[page, oids] : m_pageElements)
            for (uint64_t oid : oids)
                m_session->release(oid);
        m_session->release(m_queryOid);
    }
    m_eventConn.disconnect();
    m_closedConn.disconnect();
    m_flushConn.disconnect();
    m_changeConn.disconnect();
    m_rowOf.clear();
    m_changedRows.clear();
    m_lastUse.clear();
    m_pageElements.clear();
    m_retained.clear();
    m_wanted.clear();
    m_queryOid = 0;
    m_session = nullptr;
    m_sessionAlive = {};
    m_free.later(Json(std::exchange(m_rows, {})));
    m_total = 0;
    modelReset.emit();
    countChanged.emit();
    totalChanged.emit();
}

void PagedQuery2::start(Session *session, const Fields &criteria)
{
    clear();
    m_session = session;
    m_sessionAlive = session->lifeGuard();
    setLoading(true);
    m_closedConn = session->closed.scoped([this](const std::string &) {
        // The session is gone with everything it held; just drop our view of it.
        m_session = nullptr;
        m_sessionAlive = {};
        endCollecting(false);
        m_eventConn.disconnect();
        m_changeConn.disconnect();
        m_rowOf.clear();
        m_changedRows.clear();
        m_queryOid = 0;
        m_pageElements.clear();
        m_retained.clear();
        setLoading(false);
    });

    Fields c = criteria;
    if (m_criteriaType.empty())
        c.insert(c.begin(), {"UiLanguage", Value("en")});
    Remoting &rem = session->remoting();
    const std::string critType = m_criteriaType.empty() ? m_kind + "QueryCriteria" : m_criteriaType;
    const Bytes crit = buildStruct(rem, "Sooloos.Broker.Api." + critType, c);
    const Bytes params = buildStruct(rem, "Sooloos.Broker.Api.VirtualQueryParameters", {{"PageSize", Value(kPageSize)}});
    Args args;
    args.sooid(session->profileId());
    std::vector<std::string> types{"Sooid"};
    if (!m_subjectType.empty()) {
        args.ref(m_subjectOid);
        types.push_back(m_subjectType);
    }
    args.raw(crit).raw(params);
    types.push_back(critType);
    types.push_back("VirtualQueryParameters");
    types.push_back("ResultCallback<" + liteType() + ">");
    const loom::base::Guard self = m_life.guard();
    const loom::base::Guard sessionAlive = session->lifeGuard();
    const uint64_t generation = ++m_generation;
    session->call(session->serviceOid("Library"), "Library", m_method.empty() ? "Virtual" + m_kind + "Query" : m_method, types,
                  args.data(), [this, self, sessionAlive, session, generation](const CallResult &r) {
        if (!self || !sessionAlive || m_session != session || !m_sessionAlive)
            return;
        if (generation != m_generation) {
            if (r.success) {
                BinaryReader rd(r.payload);
                const uint64_t stale = rd.flexLong();
                if (stale)
                    session->callNoReply(stale, liteType(), "Dispose", {}, {});
            }
            return;
        }
        setLoading(false);
        if (!r.success) {
            loom::base::logWarning("loom: Virtual{}Query failed: {}", m_kind, r.status);
            return;
        }
        BinaryReader rd(r.payload);
        m_queryOid = rd.flexLong();
        session->retain(m_queryOid);
        const RoonObject *q = session->graph().object(m_queryOid);
        const int total = q ? q->field("Count").toInt() : 0;
        m_eventConn = session->graph().eventReceived.scoped([this](uint64_t oid, const std::string &name, const Bytes &a) {
            onEvent(oid, name, a);
        });
        m_flushConn = session->graph().flushed.scoped([this] {
            followCount();
            // At the end of the batch, so objects an update points at (a new Image, AlbumFormat) are in.
            for (int row : std::exchange(m_changedRows, {}))
                refreshRow(row);
            collectPage();
        });
        m_changeConn = session->graph().objectChanged.scoped([this](uint64_t oid, const std::string &, bool created) {
            if (created)
                return;   // a new object is never one a mapped row was made from
            if (const auto it = m_rowOf.find(oid); it != m_rowOf.end())
                m_changedRows.insert(it->second);
        });
        m_total = total;
        m_rows.assign(size_t(std::max(0, total)), Json(false));
        modelReset.emit();
        countChanged.emit();
        totalChanged.emit();
    }, 30000);
}

Json PagedQuery2::get(int row) const
{
    if (row < 0 || row >= int(m_rows.size()))
        return Json::object();
    Json &r = m_rows[size_t(row)];
    if (r.is_null())
        r = mapRow(row);
    return r.is_object() ? r : Json::object();
}

// false while its object isn't here. A row that lacks something is looked at again at the next FLUSH.
Json PagedQuery2::mapRow(int row) const
{
    const int page = row / kPageSize;
    const auto it = m_pageElements.find(page);
    const size_t at = size_t(row - page * kPageSize);
    if (!sessionAlive() || it == m_pageElements.end() || at >= it->second.size())
        return false;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *el = g.object(it->second[at]);
    const RoonObject *data = m_directElements ? el : el ? g.object(el->ref("Data")) : nullptr;
    if (data)
        m_rowOf[data->oid] = row;   // the element may point at another object than before
    if (!data || !data->loaded) {
        m_changedRows.insert(row);
        return false;
    }
    Json mapped = m_mapper(g, *data);
    if (mapped.is_object() && mapped.contains("_incomplete")) {
        if (loom::base::jbool(mapped["_incomplete"]))
            m_changedRows.insert(row);
        mapped.erase("_incomplete");
    }
    return mapped;
}

void PagedQuery2::ensureRange(int start, int count)
{
    if (count <= 0 || m_rows.empty())
        return;
    const int firstPage = std::max(0, start) / kPageSize;
    const int lastPage = std::min(int(m_rows.size()) - 1, start + count - 1) / kPageSize;
    for (int p = firstPage; p <= lastPage; ++p)
        requestPage(p);
}

void PagedQuery2::requestPage(int page)
{
    m_lastUse[page] = ++m_useTick;
    if (m_retained.contains(page) || m_wanted.contains(page))
        return;
    const bool first = m_wanted.empty();
    m_wanted.insert(page);
    if (first)   // batch every page the views ask for during this turn of the loop
        loom::base::Timer::singleShot(0, [this] { flushRequests(); }, m_life.guard(), m_loop);
}

void PagedQuery2::flushRequests()
{
    if (!sessionAlive() || !m_queryOid) {
        m_wanted.clear();
        return;
    }
    const std::string liteType = this->liteType();
    const std::set<int> wanted = std::exchange(m_wanted, {});
    for (int page : wanted) {
        m_retained.insert(page);
        setLoading(true);
        const loom::base::Guard self = m_life.guard();
        m_session->call(m_queryOid, liteType, "RetainPage", {"int", "ResultCallback"}, Args().integer(page).data(),
                        [this, self](const CallResult &) {
            if (self)
                setLoading(false);
        });
    }
    // Over the cap: let go of the least recently asked-for pages, never one asked for just now.
    if (int(m_retained.size()) > kMaxPages) {
        std::vector<int> byAge(m_retained.begin(), m_retained.end());
        auto lastUse = [this](int p) {
            const auto it = m_lastUse.find(p);
            return it == m_lastUse.end() ? uint64_t(0) : it->second;
        };
        std::sort(byAge.begin(), byAge.end(), [&](int a, int b) { return lastUse(a) < lastUse(b); });
        for (int page : byAge) {
            if (int(m_retained.size()) <= kMaxPages)
                break;
            if (!wanted.contains(page))
                releasePage(page);
        }
    }
}

void PagedQuery2::releasePage(int page)
{
    if (!m_retained.erase(page))
        return;
    m_lastUse.erase(page);
    m_session->callNoReply(m_queryOid, liteType(), "ReleasePage", {"int", "ResultCallback"}, Args().integer(page).data());
    const auto it = m_pageElements.find(page);
    if (it != m_pageElements.end()) {
        for (uint64_t oid : it->second)
            m_session->release(oid);
        m_pageElements.erase(it);
    }
    const int first = page * kPageSize;
    const int last = std::min(first + kPageSize, int(m_rows.size())) - 1;
    for (int i = first; i <= last; ++i)
        m_rows[size_t(i)] = false;
    forgetRows(first, last);
    if (last >= first)
        dataChanged.emit(first, last);
}

void PagedQuery2::forgetRows(int first, int last)
{
    for (auto it = m_rowOf.begin(); it != m_rowOf.end();)
        it = it->second >= first && it->second <= last ? m_rowOf.erase(it) : std::next(it);
}

void PagedQuery2::refreshRow(int row)
{
    if (!sessionAlive() || row < 0 || row >= int(m_rows.size()) || m_rows[size_t(row)].is_null() || !m_pageElements.contains(row / kPageSize))
        return;
    Json mapped = mapRow(row);
    if (!mapped.is_object())
        return;   // keep what there is until its object is here
    if (mapped == m_rows[size_t(row)])
        return;
    m_rows[size_t(row)] = std::move(mapped);
    dataChanged.emit(row, row);
}

void PagedQuery2::onEvent(uint64_t oid, const std::string &name, const Bytes &argsBytes)
{
    if (oid != m_queryOid || !name.ends_with("::Page"))
        return;
    BinaryReader r(argsBytes);
    const int page = r.integer();
    r.flexInt();   // collection body length
    const uint32_t n = r.flexInt();
    std::vector<uint64_t> elements;
    for (uint32_t i = 0; i < n && r.ok(); ++i)
        elements.push_back(r.flexLong());
    if (!r.ok() || !m_retained.contains(page) || !sessionAlive())
        return;

    for (uint64_t e : elements)
        m_session->retain(e);
    if (const auto it = m_pageElements.find(page); it != m_pageElements.end())
        for (uint64_t e : it->second)
            m_session->release(e);
    m_pageElements[page] = std::move(elements);
    forgetRows(page * kPageSize, page * kPageSize + kPageSize - 1);
    placeRows(page, page * kPageSize);   // rows past the old Count follow with the new one
}

void PagedQuery2::placeRows(int page, int from)
{
    const std::vector<uint64_t> &elements = m_pageElements[page];
    const int first = page * kPageSize, end = std::min(first + int(elements.size()), int(m_rows.size()));
    const ObjectGraph &g = m_session->graph();
    for (int row = from; row < end; ++row) {
        const uint64_t element = elements[size_t(row - first)];
        m_rowOf[element] = row;
        const RoonObject *el = m_directElements ? nullptr : g.object(element);
        if (const uint64_t data = el ? el->ref("Data") : 0)
            m_rowOf[data] = row;
        m_rows[size_t(row)] = nullptr;
    }
    if (end > from)
        dataChanged.emit(from, end - 1);
}

void PagedQuery2::followCount()
{
    const RoonObject *q = sessionAlive() && m_queryOid ? m_session->graph().object(m_queryOid) : nullptr;
    const int was = m_total, now = q && q->loaded ? std::max(0, q->field("Count").toInt()) : was;
    if (now == was)
        return;
    if (now < was) {
        const std::set<int> held = m_retained;
        for (int page : held)
            if (page * kPageSize >= now)
                releasePage(page);
        forgetRows(now, was - 1);
        m_changedRows.erase(m_changedRows.lower_bound(now), m_changedRows.end());
    }
    m_total = now;
    m_rows.resize(size_t(now), Json(false));
    countChanged.emit();
    totalChanged.emit();
    for (auto it = m_pageElements.lower_bound(was / kPageSize); it != m_pageElements.end() && now > was; ++it)
        placeRows(it->first, std::max(was, it->first * kPageSize));
}

} // namespace loom::daemon2
