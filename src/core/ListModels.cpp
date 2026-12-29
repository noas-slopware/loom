#include "ListModels.h"

#include <QTimer>

namespace loom {

ListModelBase::ListModelBase(const QStringList &roles, QObject *parent)
    : QAbstractListModel(parent)
{
    int r = Qt::UserRole + 1;
    for (const QString &name : roles)
        m_roles.insert(r++, name.toUtf8());
}

QStringList ListModelBase::roleNameList() const
{
    QStringList out;
    out.reserve(m_roles.size());
    for (auto it = m_roles.cbegin(); it != m_roles.cend(); ++it)
        out.append(QString::fromUtf8(it.value()));
    return out;
}

// --- RowModel ---------------------------------------------------------------------

RowModel::RowModel(const QStringList &roles, QObject *parent)
    : ListModelBase(roles, parent)
{
}

int RowModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant RowModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    return m_rows.at(index.row()).value(roleName(role), QString());
}

// Rows are matched by identity ("id", else "key", else the whole row): a refresh that only
// changes some rows updates them in place, and added/removed rows are inserted/removed, so a
// ListView keeps its scroll position and delegates (a model reset jumped the queue every second).
void RowModel::setRows(const QVariantList &rows)
{
    QList<QVariantMap> next;
    next.reserve(rows.size());
    for (const QVariant &v : rows)
        next.append(v.toMap());
    if (!m_filled) {
        m_filled = true;
        emit loadingChanged();
    }
    if (next == m_rows)
        return;
    auto ident = [](const QVariantMap &m) -> QVariant {
        if (m.contains(QStringLiteral("id")))
            return m.value(QStringLiteral("id"));
        if (m.contains(QStringLiteral("key")))
            return m.value(QStringLiteral("key"));
        return m;
    };
    const qsizetype oldN = m_rows.size(), newN = next.size();
    qsizetype pre = 0;
    while (pre < oldN && pre < newN && ident(m_rows.at(pre)) == ident(next.at(pre)))
        ++pre;
    qsizetype suf = 0;
    while (suf < oldN - pre && suf < newN - pre && ident(m_rows.at(oldN - 1 - suf)) == ident(next.at(newN - 1 - suf)))
        ++suf;
    // Middle block [pre, n - suf): remove the old one, insert the new one.
    if (oldN - pre - suf > 0) {
        beginRemoveRows({}, int(pre), int(oldN - suf - 1));
        m_rows.remove(pre, oldN - pre - suf);
        endRemoveRows();
    }
    if (newN - pre - suf > 0) {
        beginInsertRows({}, int(pre), int(newN - suf - 1));
        for (qsizetype i = pre; i < newN - suf; ++i)
            m_rows.insert(i, next.at(i));
        endInsertRows();
    }
    // Kept rows whose contents changed (current/played flags, titles landing ...).
    for (qsizetype i = 0; i < newN; ++i)
        if (m_rows.at(i) != next.at(i)) {
            m_rows[i] = next.at(i);
            emit dataChanged(index(int(i)), index(int(i)));
        }
    if (oldN != newN)
        emit countChanged();
    emit totalChanged();
}

void RowModel::setTotal(int total)
{
    if (m_total == total)
        return;
    m_total = total;
    emit totalChanged();
}

QVariantMap RowModel::get(int row) const
{
    return row >= 0 && row < m_rows.size() ? m_rows.at(row) : QVariantMap();
}

// --- RemotePagedModel -------------------------------------------------------------

RemotePagedModel::RemotePagedModel(const QString &modelId, const QStringList &roles, QObject *parent)
    : ListModelBase(roles, parent)
    , m_id(modelId)
{
}

void RemotePagedModel::setRoles(const QStringList &roles)
{
    if (roles.isEmpty())
        return;
    QHash<int, QByteArray> next;
    int r = Qt::UserRole + 1;
    for (const QString &name : roles)
        next.insert(r++, name.toUtf8());
    if (next == m_roles)
        return;
    beginResetModel();
    m_roles = next;
    endResetModel();
}

int RemotePagedModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant RemotePagedModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const QVariantMap &row = m_rows.at(index.row());
    if (row.isEmpty())
        requestPage(index.row() / kPageSize);
    return row.value(roleName(role), QString());
}

QVariantMap RemotePagedModel::get(int row) const
{
    if (row < 0 || row >= m_rows.size())
        return {};
    if (m_rows.at(row).isEmpty())
        requestPage(row / kPageSize);
    return m_rows.at(row);
}

void RemotePagedModel::ensureRange(int start, int count) const
{
    if (count <= 0 || m_rows.isEmpty())
        return;
    const int firstPage = qMax(0, start) / kPageSize;
    const int lastPage = qMin(int(m_rows.size()) - 1, start + count - 1) / kPageSize;
    for (int p = firstPage; p <= lastPage; ++p)
        requestPage(p);
}

void RemotePagedModel::requestPage(int page) const
{
    if (page < 0 || page * kPageSize >= m_rows.size())
        return;
    if (m_requested.contains(page) || m_pending.contains(page))
        return;
    const bool first = m_pending.isEmpty();
    m_pending.insert(page);
    if (first)
        QTimer::singleShot(0, const_cast<RemotePagedModel *>(this), &RemotePagedModel::flushRequests);
}

void RemotePagedModel::flushRequests()
{
    const QSet<int> pages = std::exchange(m_pending, {});
    for (int page : pages) {
        m_requested.insert(page);
        const int start = page * kPageSize;
        const int count = qMin(kPageSize, int(m_rows.size()) - start);
        if (count > 0)
            emit rangeRequested(m_id, start, count);
    }
}

void RemotePagedModel::applyMeta(int total, bool loading, bool reset)
{
    const bool loadChanged = (m_loading != loading);
    m_loading = loading;
    if (!reset && total != int(m_rows.size()) && total > 0 && !m_rows.isEmpty()) {
        // The list got longer or shorter while it was open (something was played or imported): what is here stays, and with it
        // the place the view is at. loomd sends the rows that are others now.
        const int was = int(m_rows.size());
        if (total > was) {
            beginInsertRows({}, was, total - 1);
            m_rows.resize(total);
            m_total = total;
            endInsertRows();
            m_requested.remove(was / kPageSize);   // its rows past the old end were never sent
        } else {
            beginRemoveRows({}, total, was - 1);
            m_rows.resize(total);
            m_total = total;
            endRemoveRows();
            m_requested.removeIf([total](int page) { return page * kPageSize >= total; });
        }
        emit countChanged();
        emit totalChanged();
    } else if (reset || total != int(m_rows.size())) {
        m_requested.clear();
        m_pending.clear();
        beginResetModel();
        m_total = qMax(0, total);
        m_rows = QList<QVariantMap>(m_total);
        endResetModel();
        emit countChanged();
        emit totalChanged();
    }
    if (loadChanged)
        emit loadingChanged();
}

void RemotePagedModel::applyReset(int total, bool loading, const QVariantList &rows)
{
    const bool loadChanged = (m_loading != loading);
    m_loading = loading;
    m_requested.clear();
    m_pending.clear();
    beginResetModel();
    m_total = qMax(total, int(rows.size()));
    m_rows = QList<QVariantMap>(m_total);
    for (int i = 0; i < rows.size(); ++i)
        m_rows[i] = rows.at(i).toMap();
    if (!rows.isEmpty()) {
        const int pages = (int(rows.size()) + kPageSize - 1) / kPageSize;
        for (int p = 0; p < pages; ++p)
            m_requested.insert(p);
    }
    endResetModel();
    emit countChanged();
    emit totalChanged();
    if (loadChanged)
        emit loadingChanged();
}

void RemotePagedModel::applyRows(int start, const QVariantList &rows)
{
    if (start < 0 || rows.isEmpty())
        return;
    const int end = qMin(start + int(rows.size()), int(m_rows.size()));
    if (end <= start)
        return;
    for (int i = start; i < end; ++i)
        m_rows[i] = rows.at(i - start).toMap();
    emit dataChanged(index(start), index(end - 1));
}

} // namespace loom
