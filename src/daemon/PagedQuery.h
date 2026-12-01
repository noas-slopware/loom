// PagedQuery: a Roon virtual query (VirtualAlbumQuery, VirtualPerformerQuery...)
// whose rows arrive page by page. Lives in loomd (depends on loom_roon).
#pragma once

#include "ListModels.h"

#include <QHash>
#include <QPointer>
#include <QSet>
#include <functional>

namespace loom {

namespace intern { class Session; struct RoonObject; class ObjectGraph; }

class PagedQuery : public ListModelBase {
    Q_OBJECT
public:
    using RowMapper = std::function<QVariantMap(const intern::ObjectGraph &, const intern::RoonObject &)>;

    // kind: "Album", "Performer", ... -> Library::Virtual<kind>Query / Virtual<kind>LiteQuery.
    PagedQuery(const QString &kind, const QStringList &roles, RowMapper mapper, QObject *parent = nullptr);
    ~PagedQuery() override;

    // Runs the query; criteria are short member names of <kind>QueryCriteria.
    void start(intern::Session *session, const QList<std::pair<QString, QVariant>> &criteria);
    // History pages differently: Library::VirtualHistoryQuery -> VirtualHistoryPlayQuery,
    // HistoryQueryCriteria, and its pages list HistoryPlay objects themselves (no Data).
    void setNames(const QString &method, const QString &liteType, const QString &criteriaType, bool directElements)
    {
        m_method = method;
        m_liteType = liteType;
        m_criteriaType = criteriaType;
        m_directElements = directElements;
    }
    // Queries about one object take it right after the Sooid, e.g.
    // Library::VirtualFolderItemQuery(Sooid, Folder, FolderItemQueryCriteria, ...).
    void setSubject(const QString &type, quint64 oid)
    {
        m_subjectType = type;
        m_subjectOid = oid;
    }
    void clear();

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    int total() const override { return m_total; }
    bool loading() const override { return m_loading; }
    QVariantMap get(int row) const override;
    void ensureRange(int start, int count) const override;

    static constexpr int kPageSize = 100;
    // Pages kept retained at the Core: the least recently asked-for ones go first. Every client
    // (several GUIs, the CLI, the TUI) shares one query, so this is LRU, not "near the last page".
    static constexpr int kMaxPages = 16;

private:
    void requestPage(int page) const;
    void flushRequests();
    void onEvent(quint64 oid, const QString &name, const QByteArray &args);
    void releasePage(int page);
    void setLoading(bool on);

    QString m_kind;
    QString m_method, m_liteType, m_criteriaType;
    bool m_directElements = false;
    QString m_subjectType;
    quint64 m_subjectOid = 0;
    QString liteType() const { return m_liteType.isEmpty() ? QStringLiteral("Virtual%1LiteQuery").arg(m_kind) : m_liteType; }
    RowMapper m_mapper;
    QPointer<intern::Session> m_session;   // the session dies on reconnect and quit
    quint64 m_queryOid = 0;
    quint64 m_generation = 0;   // bumped by every start(): answers to an earlier start are stale
    int m_total = 0;
    bool m_loading = false;
    QList<QVariantMap> m_rows;                 // m_total entries; empty map = not loaded
    QHash<int, QList<quint64>> m_pageElements; // retained element oids per page
    mutable QSet<int> m_wanted;                // asked for by data(), not yet sent
    QSet<int> m_retained;
    QSet<int> m_dirtyPages;                    // mapped before all rows' objects arrived
    void remap(int page);
    mutable QHash<int, quint64> m_lastUse;     // page -> m_useTick when last asked for
    mutable quint64 m_useTick = 0;
    QMetaObject::Connection m_eventConn;
    QMetaObject::Connection m_closedConn;
    QMetaObject::Connection m_flushConn;
};

} // namespace loom
