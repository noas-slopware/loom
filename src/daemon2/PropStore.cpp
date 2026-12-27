#include "PropStore.h"

namespace loom::daemon2 {

PropStore::PropStore(loom::base::Loop &loop)
    : m_timer(loop)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(0);
    m_timer.setCallback([this] { flush(); });
}

const Json &PropStore::get(std::string_view name) const
{
    static const Json null;
    const auto it = m_values.find(name);
    return it == m_values.end() ? null : it->second;
}

Json PropStore::all() const
{
    Json out = Json::object();
    for (const auto &[k, v] : m_values)
        out[k] = v;
    return out;
}

bool PropStore::set(const std::string &name, Json value)
{
    auto it = m_values.find(name);
    const bool change = it == m_values.end() || it->second != value;
    if (change) {
        if (it == m_values.end())
            m_values.emplace(name, std::move(value));
        else
            it->second = std::move(value);
    }
    note(name, change);
    return change;
}

bool PropStore::merge(const std::string &name, Json keys)
{
    Json &value = m_values[name];
    bool change = !value.is_object();
    if (change)
        value = Json::object();
    if (keys.is_object())
        for (auto &[k, v] : keys.get_ref<Json::object_t &>())
            if (const auto it = value.find(k); it == value.end() || *it != v) {
                value[k] = std::move(v);
                change = true;
            }
    note(name, change);
    return change;
}

void PropStore::note(const std::string &name, bool change)
{
    if (change) {
        m_dirty.insert(name);
        schedule();
    }
    const loom::base::Guard alive = m_life.guard();
    if (change)
        changed.emit(name);
    if (alive)
        written.emit(name);
}

void PropStore::seed(const Json &object)
{
    if (!object.is_object())
        return;
    for (const auto &[k, v] : object.items()) {
        m_values[k] = v;
        m_sent[k] = v;
        m_dirty.erase(k);
    }
}

void PropStore::resend(const std::string &name)
{
    m_sent.erase(name);
    m_dirty.insert(name);
    schedule();
}

void PropStore::schedule()
{
    if (!m_timer.isActive())
        m_timer.start();
}

Json PropStore::takeChanges()
{
    Json changes = Json::object();
    for (const std::string &name : m_dirty) {
        const auto cur = m_values.find(name);
        if (cur == m_values.end())
            continue;   // QVariantMap::value() of a missing key never differs from a missing one
        const auto sent = m_sent.find(name);
        if (sent == m_sent.end() || sent->second != cur->second) {
            changes[name] = cur->second;
            m_sent[name] = cur->second;
        }
    }
    m_dirty.clear();
    return changes;
}

void PropStore::flush()
{
    const Json changes = takeChanges();
    if (!changes.empty())
        flushed.emit(changes);
}

} // namespace loom::daemon2
