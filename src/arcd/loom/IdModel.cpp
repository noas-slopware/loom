#include "IdModel.h"

#include <algorithm>

namespace arc::loomapi {

using namespace loom::base;

IdModel::IdModel(std::vector<std::string> roles, Fetch fetch, Map map) : Model(std::move(roles)), m_fetch(std::move(fetch)), m_map(std::move(map)) {}

Json IdModel::get(int row) const
{
    if (row < 0 || row >= count())
        return Json::object();
    const auto it = m_rows.find(m_ids[size_t(row)]);
    return it == m_rows.end() ? Json::object() : it->second;
}

void IdModel::ensureRange(int start, int count)
{
    std::vector<std::string> missing;
    for (int i = std::max(0, start), end = std::min(this->count(), start + count); i < end; ++i)
        if (const std::string &id = m_ids[size_t(i)]; !m_rows.contains(id) && m_asked.insert(id).second)
            missing.push_back(id);
    for (size_t i = 0; i < missing.size(); i += 100)
        request({missing.begin() + long(i), missing.begin() + long(std::min(i + 100, missing.size()))});
}

void IdModel::request(std::vector<std::string> ids)
{
    m_fetch(ids, [this, ids, generation = m_generation, g = m_life.guard()](bool ok, const Json &objects) {
        if (!g || generation != m_generation)
            return;
        std::vector<int> changed;
        for (const std::string &id : ids) {
            m_asked.erase(id);
            if (!ok)
                continue;   // asked again when the rows are wanted again
            m_rows[id] = m_map(id, jget(objects, id));
            if (const auto at = m_at.find(id); at != m_at.end())
                changed.insert(changed.end(), at->second.begin(), at->second.end());
        }
        std::sort(changed.begin(), changed.end());
        for (size_t i = 0; i < changed.size();) {
            size_t j = i + 1;
            while (j < changed.size() && changed[j] == changed[j - 1] + 1)
                ++j;
            dataChanged.emit(changed[i], changed[j - 1]);
            i = j;
        }
    });
}

void IdModel::setIds(std::vector<std::string> ids)
{
    m_ids = std::move(ids);
    m_at.clear();
    for (size_t i = 0; i < m_ids.size(); ++i)
        m_at[m_ids[i]].push_back(int(i));
    m_loading = false;
    modelReset.emit();
    countChanged.emit();
    totalChanged.emit();
    loadingChanged.emit();
}

void IdModel::setLoading(bool on)
{
    if (std::exchange(m_loading, on) != on)
        loadingChanged.emit();
}

void IdModel::forgetRows()
{
    ++m_generation;
    m_rows.clear();
    m_asked.clear();
}

void IdModel::updateRows(const std::function<void(Json &)> &change)
{
    std::vector<int> changed;
    for (const auto &[id, at] : m_at) {
        const auto it = m_rows.find(id);
        if (it == m_rows.end())
            continue;
        Json row = it->second;
        change(row);
        if (row == it->second)
            continue;
        it->second = std::move(row);
        changed.insert(changed.end(), at.begin(), at.end());
    }
    std::sort(changed.begin(), changed.end());
    for (const int i : changed)
        dataChanged.emit(i, i);
}

} // namespace arc::loomapi
