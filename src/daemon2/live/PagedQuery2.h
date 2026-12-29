// PagedQuery without Qt (src/daemon/PagedQuery.{h,cpp}): a Roon virtual query (VirtualAlbumQuery,
// VirtualPerformerQuery, ...) whose rows arrive page by page, as a ModelStore model. Same calls, same
// retain / release bookkeeping, same rows: pages mapped before their objects arrived are mapped again
// at the next FLUSH (the "dirty page" rule), pages far from the last one asked for are released.
// Added by the port: a loaded row is mapped again when the Core updates its object (UPDATEOBJ of the
// AlbumLite after a rating or pick edit), so rows follow edits without a new query.
#pragma once

#include "daemon2/LateFree.h"
#include "daemon2/Models.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/ObjectGraph.h"

#include "base/Loop.h"
#include "base/Signal.h"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace loom::intern2 {
class Session;
}

namespace loom::daemon2 {

class PagedQuery2 : public Model {
public:
    using RowMapper = std::function<Json(const intern2::ObjectGraph &, const intern2::RoonObject &)>;

    // kind: "Album", "Performer", ... -> Library::Virtual<kind>Query / Virtual<kind>LiteQuery.
    PagedQuery2(std::string kind, std::vector<std::string> roles, RowMapper mapper,
                loom::base::Loop &loop = loom::base::Loop::instance());
    ~PagedQuery2() override;

    // Runs the query; criteria are short member names of <kind>QueryCriteria.
    void start(intern2::Session *session, const intern2::Fields &criteria);
    // History pages differently: Library::VirtualHistoryQuery -> VirtualHistoryPlayQuery,
    // HistoryQueryCriteria, and its pages list HistoryPlay objects themselves (no Data).
    void setNames(std::string method, std::string liteType, std::string criteriaType, bool directElements)
    {
        m_method = std::move(method);
        m_liteType = std::move(liteType);
        m_criteriaType = std::move(criteriaType);
        m_directElements = directElements;
    }
    // Queries about one object take it right after the Sooid, e.g.
    // Library::VirtualFolderItemQuery(Sooid, Folder, FolderItemQueryCriteria, ...).
    void setSubject(std::string type, uint64_t oid)
    {
        m_subjectType = std::move(type);
        m_subjectOid = oid;
    }
    void clear();
    // Roon's "Select all" on a paged browser: the selection lives on the Core's query (VirtualBrowser.AllSelected ->
    // VirtualQuery::SelectAll; get_selected_items -> VirtualQuery::GetSelected). loomd selects everything, reads the
    // selection (the query's API_BASE links, in the query's order) and selects nothing again, so the Core's selection never
    // outlives the request. cb gets the objects ({} when the query isn't running or the Core refused).
    void selectAll(std::function<void(std::vector<uint64_t>)> cb);
    // The folder browser's selection with folders in it (VirtualFolderItemBrowser.method_get_selected_tracks_recursive):
    // VirtualQuery::Select on the rows' VirtualQueryElements, VirtualFolderItemQuery::GetSelectedTracksRecursive, then
    // SelectNone. cb gets the TrackBase refs ({} when a row's element is not loaded or the Core refused).
    void selectRecursiveTracks(const std::vector<uint64_t> &dataOids, std::function<void(std::vector<uint64_t>)> cb);

    // The running query (0 before the Core answered) and its type, for the calls Roon makes on it besides the pages
    // (AlphaNavNextChars, AlphaIndexOf, ...: LiveBrowse2.cpp).
    uint64_t queryOid() const { return m_queryOid; }
    std::string queryType() const { return liteType(); }

    int count() const override { return int(m_rows.size()); }
    int total() const override { return m_total; }
    bool loading() const override { return m_loading; }
    // {} when out of range or not loaded yet. Reading never asks the Core for a page: loomd
    // serialises rows to clients (also right after a page was released), and a read that
    // re-requested would evict another client's page in turn. Clients ask with fetchRows -> ensureRange.
    Json get(int row) const override;
    void ensureRange(int start, int count) override;

    static constexpr int kPageSize = 100;
    // Pages kept retained at the Core: the least recently asked-for ones go first. Every client
    // (several GUIs, the CLI, the TUI) shares one query, so this is LRU, not "near the last page".
    static constexpr int kMaxPages = 16;

private:
    void requestPage(int page);
    void flushRequests();
    // The Core keeps the query up to date: something was played, imported or deleted, or an edit moved it in or out. It sends
    // the pages we hold again and the new Count; rows that aren't affected stay as they are.
    void followCount();
    void placeRows(int page, int from);   // the elements of a page into its rows, from this row on
    void onEvent(uint64_t oid, const std::string &name, const loom::base::Bytes &args);
    void releasePage(int page);
    void resolveLinks(const std::string &kind, const loom::base::Bytes &payload, std::function<void(std::vector<uint64_t>)> done);
    void collectPages(std::function<void(std::vector<uint64_t>)> cb);
    void collectPage();
    void endCollecting(bool whole);
    void setLoading(bool on);
    // A row is mapped when somebody first reads it. An object a mapped row was made from changed (UPDATEOBJ, e.g. a rating
    // or pick edit), or one it needs has come: that row is mapped again at the batch's FLUSH and sent when it differs.
    void refreshRow(int row);
    Json mapRow(int row) const;
    void forgetRows(int first, int last);
    bool sessionAlive() const { return m_session && m_sessionAlive; }
    std::string liteType() const { return m_liteType.empty() ? "Virtual" + m_kind + "LiteQuery" : m_liteType; }

    loom::base::Loop &m_loop;
    std::string m_kind;
    std::string m_method, m_liteType, m_criteriaType;
    bool m_directElements = false;
    std::string m_subjectType;
    uint64_t m_subjectOid = 0;
    RowMapper m_mapper;
    intern2::Session *m_session = nullptr;   // QPointer: valid while m_sessionAlive
    loom::base::Guard m_sessionAlive;
    uint64_t m_queryOid = 0;
    uint64_t m_generation = 0;   // bumped by every start(): answers to an earlier start are stale
    int m_total = 0;
    bool m_loading = false;
    mutable std::vector<Json> m_rows;                   // m_total entries; false = not loaded, null = nobody has read it
    std::map<int, std::vector<uint64_t>> m_pageElements;   // retained element oids per page
    mutable std::set<int> m_wanted;                     // asked for, not yet sent
    std::set<int> m_retained;
    mutable std::map<uint64_t, int> m_rowOf;            // element and Data oids of loaded rows -> row
    mutable std::set<int> m_changedRows;                // rows whose objects changed or weren't all here, mapped again at FLUSH
    mutable std::map<int, uint64_t> m_lastUse;   // page -> m_useTick when last asked for
    mutable uint64_t m_useTick = 0;
    loom::base::ScopedConnection m_eventConn;
    loom::base::ScopedConnection m_closedConn;
    loom::base::ScopedConnection m_flushConn;
    loom::base::ScopedConnection m_changeConn;
    struct Collecting {   // Select all of the play history
        std::function<void(std::vector<uint64_t>)> done;
        std::vector<uint64_t> oids;
        int page = 0, total = 0;
    };
    Collecting m_collect;
    loom::base::Timer m_collectTimer;
    LateFree m_free;
    loom::base::Lifetime m_life;
};

} // namespace loom::daemon2
