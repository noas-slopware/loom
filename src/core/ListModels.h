// List models frontends bind to (pure Qt6::Core, zero QML/GUI/Roon-protocol deps).
//  - RowModel: a plain list of QVariantMap rows (mock data, small live lists).
//  - RemotePagedModel: a virtual paged model backed by loomd over IPC.
#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QSet>
#include <QVariantMap>

namespace loom {

class ListModelBase : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int total READ total NOTIFY totalChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
public:
    explicit ListModelBase(const QStringList &roles, QObject *parent = nullptr);

    QHash<int, QByteArray> roleNames() const override { return m_roles; }
    QStringList roleNameList() const;
    virtual int count() const { return rowCount(); }
    virtual int total() const { return count(); }
    virtual bool loading() const { return false; }
    virtual void ensureRange(int /*start*/, int /*count*/) const {}
    Q_INVOKABLE virtual QVariantMap get(int row) const = 0;

signals:
    void countChanged();
    void totalChanged();
    void loadingChanged();

protected:
    QString roleName(int role) const { return QString::fromUtf8(m_roles.value(role)); }
    QHash<int, QByteArray> m_roles;
};

class RowModel : public ListModelBase {
    Q_OBJECT
public:
    explicit RowModel(const QStringList &roles, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    int total() const override { return m_total < 0 ? count() : m_total; }
    QVariantMap get(int row) const override;
    // Loading while a request is out (streaming shelves) or before the first rows arrive,
    // so an empty page can tell "nothing yet" from "nothing there".
    bool loading() const override { return m_loading || !m_filled; }

    void setRows(const QVariantList &rows);
    void setTotal(int total);
    void setLoading(bool on)
    {
        const bool was = loading();
        m_loading = on;
        if (!on)
            m_filled = true;
        if (loading() != was)
            emit loadingChanged();
    }
    const QList<QVariantMap> &rows() const { return m_rows; }

private:
    QList<QVariantMap> m_rows;
    int m_total = -1;
    bool m_loading = false;
    bool m_filled = false;
};

// Client-side virtual paged model driven by loomd's modelMeta / modelRows IPC events.
class RemotePagedModel : public ListModelBase {
    Q_OBJECT
public:
    static constexpr int kPageSize = 100;

    explicit RemotePagedModel(const QString &modelId, const QStringList &roles, QObject *parent = nullptr);

    QString modelId() const { return m_id; }
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    int total() const override { return m_total; }
    bool loading() const override { return m_loading; }
    QVariantMap get(int row) const override;
    void ensureRange(int start, int count) const override;

    void setRoles(const QStringList &roles);
    void applyMeta(int total, bool loading, bool reset = false);
    void applyReset(int total, bool loading, const QVariantList &rows);
    void applyRows(int start, const QVariantList &rows);

signals:
    void rangeRequested(const QString &modelId, int start, int count);

private:
    void requestPage(int page) const;
    void flushRequests();

    QString m_id;
    int m_total = 0;
    bool m_loading = false;
    QList<QVariantMap> m_rows;
    mutable QSet<int> m_requested;
    mutable QSet<int> m_pending;
};

} // namespace loom
