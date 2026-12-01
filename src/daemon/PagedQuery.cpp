#include "PagedQuery.h"

#include "intern/Session.h"

#include <QPointer>
#include <QTimer>

#include <algorithm>

namespace loom {

using namespace intern;

PagedQuery::PagedQuery(const QString &kind, const QStringList &roles, RowMapper mapper, QObject *parent)
    : ListModelBase(roles, parent)
    , m_kind(kind)
    , m_mapper(std::move(mapper))
{
}

PagedQuery::~PagedQuery()
{
    clear();
}

void PagedQuery::setLoading(bool on)
{
    if (m_loading == on)
        return;
    m_loading = on;
    emit loadingChanged();
}

void PagedQuery::clear()
{
    if (m_session && m_queryOid && m_session->state() == Session::State::Ready) {
        const QString liteType = this->liteType();
        for (int page : std::as_const(m_retained)) {
            // ReleasePage only answers NotFound (VirtualQuery`4 in Roon.Broker.Core): no rid.
            m_session->callNoReply(m_queryOid, liteType, QStringLiteral("ReleasePage"),
                                   {QStringLiteral("int"), QStringLiteral("ResultCallback")}, Args().integer(page).data());
        }
        m_session->callNoReply(m_queryOid, liteType, QStringLiteral("Dispose"), {}, {});
        for (const auto &oids : std::as_const(m_pageElements))
            for (quint64 oid : oids)
                m_session->release(oid);
        m_session->release(m_queryOid);
    }
    disconnect(m_eventConn);
    disconnect(m_closedConn);
    disconnect(m_flushConn);
    m_dirtyPages.clear();
    m_lastUse.clear();
    m_pageElements.clear();
    m_retained.clear();
    m_wanted.clear();
    m_queryOid = 0;
    m_session = nullptr;
    beginResetModel();
    m_rows.clear();
    m_total = 0;
    endResetModel();
    emit countChanged();
    emit totalChanged();
}

void PagedQuery::start(Session *session, const QList<std::pair<QString, QVariant>> &criteria)
{
    clear();
    m_session = session;
    setLoading(true);
    m_closedConn = connect(session, &Session::closed, this, [this] {
        // The session is gone with everything it held; just drop our view of it.
        disconnect(m_eventConn);
        m_session = nullptr;
        m_queryOid = 0;
        m_pageElements.clear();
        m_retained.clear();
        setLoading(false);
    });

    QList<std::pair<QString, QVariant>> c = criteria;
    if (m_criteriaType.isEmpty())
        c.prepend({QStringLiteral("UiLanguage"), QStringLiteral("en")});
    Remoting &rem = session->remoting();
    const QString critType = m_criteriaType.isEmpty() ? QStringLiteral("%1QueryCriteria").arg(m_kind) : m_criteriaType;
    const QByteArray crit = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.") + critType, c);
    const QByteArray params = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.VirtualQueryParameters"),
                                          {{QStringLiteral("PageSize"), kPageSize}});
    Args args;
    args.sooid(session->profileId());
    QStringList types{QStringLiteral("Sooid")};
    if (!m_subjectType.isEmpty()) {
        args.ref(m_subjectOid);
        types.append(m_subjectType);
    }
    args.raw(crit).raw(params);
    types << critType << QStringLiteral("VirtualQueryParameters") << QStringLiteral("ResultCallback<%1>").arg(liteType());
    QPointer<PagedQuery> self(this);
    const quint64 generation = ++m_generation;
    session->call(session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"),
                  m_method.isEmpty() ? QStringLiteral("Virtual%1Query").arg(m_kind) : m_method, types,
                  args.data(), [self, session, generation](const CallResult &r) {
        if (!self || self->m_session != session)
            return;
        if (generation != self->m_generation) {
            if (r.success) {
                BinaryReader rd(r.payload);
                const quint64 stale = rd.flexLong();
                if (stale)
                    session->callNoReply(stale, self->liteType(), QStringLiteral("Dispose"), {}, {});
            }
            return;
        }
        self->setLoading(false);
        if (!r.success) {
            qWarning("loom: Virtual%sQuery failed: %s", qPrintable(self->m_kind), qPrintable(r.status));
            return;
        }
        BinaryReader rd(r.payload);
        self->m_queryOid = rd.flexLong();
        session->retain(self->m_queryOid);
        const RoonObject *q = session->graph().object(self->m_queryOid);
        const int total = q ? q->field(QStringLiteral("Count")).toInt() : 0;
        self->m_eventConn = connect(&session->graph(), &ObjectGraph::eventReceived, self.data(), &PagedQuery::onEvent);
        self->m_flushConn = connect(&session->graph(), &ObjectGraph::flushed, self.data(), [self] {
            const QSet<int> dirty = std::exchange(self->m_dirtyPages, {});
            for (int page : dirty)
                self->remap(page);
        });
        self->beginResetModel();
        self->m_total = total;
        self->m_rows = QList<QVariantMap>(total);
        self->endResetModel();
        emit self->countChanged();
        emit self->totalChanged();
    }, 30000);
}

int PagedQuery::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant PagedQuery::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    // Reading never asks the Core for a page: loomd serialises rows to clients (also right after a
    // page was released), and a read that re-requested would evict another client's page in turn.
    // Clients ask with fetchRows -> ensureRange.
    return m_rows.at(index.row()).value(roleName(role), QString());
}

QVariantMap PagedQuery::get(int row) const
{
    return row >= 0 && row < m_rows.size() ? m_rows.at(row) : QVariantMap();
}

void PagedQuery::ensureRange(int start, int count) const
{
    if (count <= 0 || m_rows.isEmpty())
        return;
    const int firstPage = qMax(0, start) / kPageSize;
    const int lastPage = qMin(int(m_rows.size()) - 1, start + count - 1) / kPageSize;
    for (int p = firstPage; p <= lastPage; ++p)
        requestPage(p);
}

void PagedQuery::requestPage(int page) const
{
    m_lastUse.insert(page, ++m_useTick);
    if (m_retained.contains(page) || m_wanted.contains(page))
        return;
    const bool first = m_wanted.isEmpty();
    m_wanted.insert(page);
    if (first)   // batch every page the view asks for during this frame
        QTimer::singleShot(0, const_cast<PagedQuery *>(this), &PagedQuery::flushRequests);
}

void PagedQuery::flushRequests()
{
    if (!m_session || !m_queryOid) {
        m_wanted.clear();
        return;
    }
    const QString liteType = this->liteType();
    const QSet<int> wanted = std::exchange(m_wanted, {});
    for (int page : wanted) {
        m_retained.insert(page);
        setLoading(true);
        QPointer<PagedQuery> self(this);
        m_session->call(m_queryOid, liteType, QStringLiteral("RetainPage"),
                        {QStringLiteral("int"), QStringLiteral("ResultCallback")}, Args().integer(page).data(),
                        [self](const CallResult &) {
            if (self)
                self->setLoading(false);
        });
    }
    // Over the cap: let go of the least recently asked-for pages, never one asked for just now.
    if (m_retained.size() > kMaxPages) {
        QList<int> byAge = m_retained.values();
        std::sort(byAge.begin(), byAge.end(), [this](int a, int b) { return m_lastUse.value(a) < m_lastUse.value(b); });
        for (int page : std::as_const(byAge)) {
            if (m_retained.size() <= kMaxPages)
                break;
            if (!wanted.contains(page))
                releasePage(page);
        }
    }
}

void PagedQuery::releasePage(int page)
{
    if (!m_retained.remove(page))
        return;
    m_lastUse.remove(page);
    m_session->callNoReply(m_queryOid, liteType(), QStringLiteral("ReleasePage"),
                           {QStringLiteral("int"), QStringLiteral("ResultCallback")}, Args().integer(page).data());
    for (quint64 oid : m_pageElements.take(page))
        m_session->release(oid);
    const int first = page * kPageSize;
    const int last = qMin(first + kPageSize, int(m_rows.size())) - 1;
    for (int i = first; i <= last; ++i)
        m_rows[i].clear();
    if (last >= first)
        emit dataChanged(index(first), index(last));
}

void PagedQuery::onEvent(quint64 oid, const QString &name, const QByteArray &argsBytes)
{
    if (oid != m_queryOid || !name.endsWith(QLatin1String("::Page")))
        return;
    BinaryReader r(argsBytes);
    const int page = r.integer();
    r.flexInt();   // collection body length
    const quint32 n = r.flexInt();
    QList<quint64> elements;
    for (quint32 i = 0; i < n && r.ok(); ++i)
        elements.append(r.flexLong());
    if (!r.ok() || !m_retained.contains(page))
        return;

    for (quint64 e : std::as_const(elements))
        m_session->retain(e);
    for (quint64 e : m_pageElements.value(page))
        m_session->release(e);
    m_pageElements.insert(page, elements);

    remap(page);
}

void PagedQuery::remap(int page)
{
    if (!m_session)
        return;
    const QList<quint64> elements = m_pageElements.value(page);
    const ObjectGraph &g = m_session->graph();
    const int first = page * kPageSize;
    bool complete = true;
    for (int i = 0; i < elements.size(); ++i) {
        const int row = first + i;
        if (row >= m_rows.size())
            break;
        const RoonObject *el = g.object(elements.at(i));
        const RoonObject *data = m_directElements ? el : el ? g.object(el->ref(QStringLiteral("Data"))) : nullptr;
        if (data && data->loaded) {
            QVariantMap mapped = m_mapper(g, *data);
            if (mapped.take(QStringLiteral("_incomplete")).toBool())
                complete = false;
            m_rows[row] = mapped;
        } else {
            complete = false;
        }
    }
    if (!complete)
        m_dirtyPages.insert(page);
    if (!elements.isEmpty())
        emit dataChanged(index(first), index(qMin(first + int(elements.size()), int(m_rows.size())) - 1));
}

} // namespace loom
