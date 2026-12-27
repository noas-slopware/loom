// List models as loomd serves them over IPC (src/core/ListModels.h without QAbstractListModel):
// a model has role names, rows (JSON objects; {} = not loaded yet), a total and a loading flag,
// and notifies what DaemonServer watched: reset / rows inserted / rows removed (a full resync),
// loading / total changes (meta only), and data changes of a row range (rows pushed at once).
//
//  - RowModel: a plain list of rows, sent inline (modelReset with rows) up to 200 rows.
//  - Paged models (phase 2b's PagedQuery) derive from Model, return inlineRows() false and load
//    rows on ensureRange().
// ModelStore names them: queue, albums, artists, recent, dailyPicks, playlists, railPlaylists,
// library:<name>, list:<name>, shelf:<key> (RoonController::allModels / modelById).
#pragma once

#include "base/Json.h"
#include "base/Signal.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace loom::daemon2 {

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
    bool inlineRows() const override { return true; }

    // Rows matched by identity ("id", else "key", else the whole row): changed rows are updated in
    // place (dataChanged), the differing middle block is removed and inserted. Exactly RowModel::setRows.
    void setRows(Json rows);
    // The same for a caller that knows what changed: from `at`, `removed` rows go and `inserted` come, then the rows at
    // `changed` (positions after that, ascending) are replaced. Rows that turn out equal are left alone.
    // With a maker, an inserted row may be null: it is made when somebody first asks for it. A null changed row is made
    // again if it had been made; nobody has seen the others.
    void update(size_t at, size_t removed, std::vector<Json> inserted, std::vector<std::pair<size_t, Json>> changed);
    void setTotal(int total);
    void setLoading(bool on);
    const std::vector<Json> &rows() const;   // all of them, made
    // Makes row `i` for update()'s null rows; {} when it can't (then it is asked again).
    void setMaker(std::function<Json(size_t i)> make) { m_make = std::move(make); }

private:
    void filled();
    mutable std::vector<Json> m_rows;   // null: not made yet
    std::function<Json(size_t)> m_make;
    int m_total = -1;
    bool m_loading = false;
    bool m_filled = false;
};

class ModelStore {
public:
    // Empty: without loomd's fixed models (arcd's own store, next to loomd's).
    enum class Fixed { All, None };
    explicit ModelStore(Fixed fixed = Fixed::All);
    ~ModelStore();
    ModelStore(const ModelStore &) = delete;
    ModelStore &operator=(const ModelStore &) = delete;

    // nullptr when there is none.
    Model *model(const std::string &id) const;
    // Every model, by id (allModels()).
    std::vector<std::pair<std::string, Model *>> all() const;

    // Put a model under an id (setAlbumsModel, setLibraryModel ...). Not owned: it leaves the
    // store when destroyed. nullptr brings back the store's own row model for a fixed id.
    void setModel(const std::string &id, Model *m);
    // The store's own row models.
    RowModel *rows(const std::string &id) const;
    // The same, created with these roles on first use.
    RowModel *rows(const std::string &id, const std::vector<std::string> &roles);
    // list:<name> and shelf:<key>, created on first use (RoonController::listModel / shelfModel).
    RowModel *listModel(const std::string &name);
    RowModel *shelfModel(const std::string &key);

    // A model appeared under an id or replaced another (modelCreated / modelsChanged).
    loom::base::Signal<const std::string &, Model *> modelSet;

    static const std::vector<std::string> &fixedIds();

private:
    RowModel *ownRows(const std::string &id, const std::vector<std::string> &roles);

    std::map<std::string, Model *> m_models;
    std::map<std::string, std::unique_ptr<RowModel>> m_owned;
    std::map<std::string, uint64_t> m_destroyConn;
    loom::base::Lifetime m_life;
};

} // namespace loom::daemon2
