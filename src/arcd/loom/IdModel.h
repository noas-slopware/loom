// A loomd model over a list of ids: the order is there at once, the objects behind the rows come from the Core when a
// frontend asks for them (fetchRows), 100 at a time.
#pragma once

#include "daemon2/Models.h"

#include "base/Loop.h"

#include <functional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace arc::loomapi {

using loom::base::Json;

class IdModel : public loom::daemon2::Model {
public:
    // fetch: the objects of ids, by id; an id the Core doesn't know is missing or null. map: an object as a row.
    using Fetch = std::function<void(const std::vector<std::string> &ids, std::function<void(bool ok, const Json &objects)> done)>;
    using Map = std::function<Json(const std::string &id, const Json &object)>;
    IdModel(std::vector<std::string> roles, Fetch fetch, Map map);

    int count() const override { return int(m_ids.size()); }
    bool loading() const override { return m_loading; }
    Json get(int row) const override;
    void ensureRange(int start, int count) override;

    const std::vector<std::string> &ids() const { return m_ids; }
    void setIds(std::vector<std::string> ids);   // rows already loaded are kept
    void setLoading(bool on);
    void forgetRows();                            // the objects changed: load them again when asked
    void updateRows(const std::function<void(Json &row)> &change);   // in place, e.g. a heart

private:
    void request(std::vector<std::string> ids);

    Fetch m_fetch;
    Map m_map;
    std::vector<std::string> m_ids;
    std::unordered_map<std::string, std::vector<int>> m_at;   // an id can be in the list twice: a composition is, once per composer
    std::unordered_map<std::string, Json> m_rows;
    std::set<std::string> m_asked;
    uint64_t m_generation = 0;   // an answer from before forgetRows() is dropped
    bool m_loading = true;       // until the first list
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
