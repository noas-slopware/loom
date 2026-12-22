#include "Models.h"

namespace arc::ipc {

Model::Model(std::vector<std::string> roles)
    : m_roles(std::move(roles))
{
}

Model::~Model()
{
    destroyed.emit();
}

// ---- RowModel ------------------------------------------------------------------------------------

RowModel::RowModel(std::vector<std::string> roles)
    : Model(std::move(roles))
{
}

Json RowModel::get(int row) const
{
    return row >= 0 && row < int(m_rows.size()) ? m_rows[size_t(row)] : Json::object();
}

void RowModel::setLoading(bool on)
{
    const bool was = loading();
    m_loading = on;
    if (!on)
        m_filled = true;
    if (loading() != was)
        loadingChanged.emit();
}

void RowModel::setTotal(int total)
{
    if (m_total == total)
        return;
    m_total = total;
    totalChanged.emit();
}

void RowModel::setRows(const Json &rows)
{
    std::vector<Json> next;
    if (rows.is_array()) {
        next.reserve(rows.size());
        for (const Json &v : rows)
            next.push_back(v.is_object() ? v : Json::object());   // QVariant::toMap()
    }
    if (!m_filled) {
        m_filled = true;
        loadingChanged.emit();
    }
    if (next == m_rows)
        return;
    auto ident = [](const Json &m) -> const Json & {
        if (m.contains("id"))
            return m["id"];
        if (m.contains("key"))
            return m["key"];
        return m;
    };
    const size_t oldN = m_rows.size(), newN = next.size();
    size_t pre = 0;
    while (pre < oldN && pre < newN && ident(m_rows[pre]) == ident(next[pre]))
        ++pre;
    size_t suf = 0;
    while (suf < oldN - pre && suf < newN - pre && ident(m_rows[oldN - 1 - suf]) == ident(next[newN - 1 - suf]))
        ++suf;
    if (oldN - pre - suf > 0) {
        m_rows.erase(m_rows.begin() + long(pre), m_rows.begin() + long(oldN - suf));
        rowsRemoved.emit();
    }
    if (newN - pre - suf > 0) {
        m_rows.insert(m_rows.begin() + long(pre), next.begin() + long(pre), next.begin() + long(newN - suf));
        rowsInserted.emit();
    }
    for (size_t i = 0; i < newN; ++i)
        if (m_rows[i] != next[i]) {
            m_rows[i] = next[i];
            dataChanged.emit(int(i), int(i));
        }
    if (oldN != newN)
        countChanged.emit();
    totalChanged.emit();
}

// ---- ModelStore ----------------------------------------------------------------------------------

Model *ModelStore::model(const std::string &id) const { return find(id); }

RowModel *ModelStore::find(const std::string &id) const
{
    const auto it = m_models.find(id);
    return it == m_models.end() ? nullptr : it->second.get();
}

std::vector<std::pair<std::string, Model *>> ModelStore::all() const
{
    std::vector<std::pair<std::string, Model *>> out;
    for (const auto &[id, m] : m_models)
        out.emplace_back(id, m.get());
    return out;
}

RowModel *ModelStore::rows(const std::string &id, const std::vector<std::string> &roles)
{
    auto &slot = m_models[id];
    if (slot)
        return slot.get();
    slot = std::make_unique<RowModel>(roles);
    modelSet.emit(id, slot.get());
    return slot.get();
}

} // namespace arc::ipc
