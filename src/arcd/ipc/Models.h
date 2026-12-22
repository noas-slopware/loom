// List models as arcd serves them over IPC (from the owner's Loom daemon):
// a model has role names, rows (JSON objects; {} = not loaded yet), a total and a loading flag,
// and notifies what DaemonServer watched: reset / rows inserted / rows removed (a full resync),
// loading / total changes (meta only), and data changes of a row range (rows pushed at once).
//
//  - RowModel: a plain list of rows, sent inline (modelReset with rows) up to 200 rows.
//  - Paged models (phase 2b's PagedQuery) derive from Model, return inlineRows() false and load
//    rows on ensureRange().
#pragma once

#include "base/Json.h"
#include "base/Signal.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace arc::ipc {

using loom::base::Json;

class Model {
public:
    explicit Model(std::vector<std::string> roles);
    virtual ~Model();
    Model(const Model &) = delete;
    Model &operator=(const Model &) = delete;

    // Declared order (Qt sent them in QHash order, which changed from run to run).
    const std::vector<std::string> &roles() const { return m_roles; }
    void setRoles(std::vector<std::string> roles) { m_roles = std::move(roles); }

    virtual int count() const = 0;                  // rowCount()
    virtual int total() const { return count(); }
    virtual bool loading() const { return false; }
    virtual Json get(int row) const = 0;            // {} when out of range or not loaded
    virtual void ensureRange(int /*start*/, int /*count*/) {}
    // RowModel: rows go inline in snapshots and resets (qobject_cast<RowModel *> in DaemonServer).
    virtual bool inlineRows() const { return false; }

    loom::base::Signal<> modelReset;
    loom::base::Signal<> rowsInserted;
    loom::base::Signal<> rowsRemoved;
    loom::base::Signal<> loadingChanged;
    loom::base::Signal<> totalChanged;
    loom::base::Signal<> countChanged;
    loom::base::Signal<int, int> dataChanged;   // first, last (inclusive)
    loom::base::Signal<> destroyed;

private:
    std::vector<std::string> m_roles;
};

class RowModel : public Model {
public:
    explicit RowModel(std::vector<std::string> roles);

    int count() const override { return int(m_rows.size()); }
    int total() const override { return m_total < 0 ? count() : m_total; }
    // Loading while a request is out, or before the first rows arrive.
    bool loading() const override { return m_loading || !m_filled; }
    Json get(int row) const override;
    bool inlineRows() const override { return m_rows.size() <= 200; }

    // Rows matched by identity ("id", else "key", else the whole row): changed rows are updated in
    // place (dataChanged), the differing middle block is removed and inserted. Exactly RowModel::setRows.
    void setRows(const Json &rows);
    void setTotal(int total);
    void setLoading(bool on);
    const std::vector<Json> &rows() const { return m_rows; }

private:
    std::vector<Json> m_rows;
    int m_total = -1;
    bool m_loading = false;
    bool m_filled = false;
};

// Models by id, owned by the store. rows(id, roles) creates one on first use.
class ModelStore {
public:
    ModelStore() = default;
    ModelStore(const ModelStore &) = delete;
    ModelStore &operator=(const ModelStore &) = delete;

    Model *model(const std::string &id) const;
    std::vector<std::pair<std::string, Model *>> all() const;
    RowModel *rows(const std::string &id, const std::vector<std::string> &roles);
    RowModel *find(const std::string &id) const;

    // A model appeared under an id.
    loom::base::Signal<const std::string &, Model *> modelSet;

private:
    std::map<std::string, std::unique_ptr<RowModel>> m_models;
};

} // namespace arc::ipc
