#include "PropStore.h"

namespace loom::daemon2 {

PropStore::PropStore(loom::base::Loop &loop)
    : m_timer(loop)
    , m_free(loop)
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

Json PropStore::some(const std::vector<std::string> &names) const
{
    Json out = Json::object();
    for (const std::string &n : names)
        if (const auto it = m_values.find(n); it != m_values.end())
            out[n] = it->second;
    return out;
}

bool PropStore::set(const std::string &name, Json value)
{
    auto it = m_values.find(name);
    const bool change = it == m_values.end() || it->second != value;
    if (change) {
        if (it == m_values.end()) {
            m_values.emplace(name, std::move(value));
            m_dirty.try_emplace(name);
        } else {
            std::swap(it->second, value);
            if (!m_dirty.contains(name))
                m_dirty.emplace(name, std::move(value));
            else
                m_free.later(std::move(value));
        }
    }
    announce(name, change);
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
                std::swap(value[k], v);
                m_free.later(std::move(v));
                change = true;
            }
    if (change)
        sendAnyway(name);   // a copy of the old value would cost more than sending it once too often
    announce(name, change);
    return change;
}

void PropStore::announce(const std::string &name, bool change)
{
    if (change)
        schedule();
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
        m_dirty.erase(k);
    }
}

void PropStore::resend(const std::string &name)
{
    sendAnyway(name);
    schedule();
}

void PropStore::sendAnyway(const std::string &name)
{
    std::optional<Json> &sent = m_dirty[name];
    if (sent)
        m_free.later(std::move(*sent));
    sent.reset();
}

void PropStore::schedule()
{
    if (!m_timer.isActive())
        m_timer.start();
}

std::vector<std::string> PropStore::takeChanges()
{
    std::vector<std::string> changes;
    for (auto &[name, sent] : m_dirty) {
        const auto cur = m_values.find(name);
        if (cur == m_values.end())
            continue;   // QVariantMap::value() of a missing key never differs from a missing one
        if (!sent || *sent != cur->second)
            changes.push_back(name);
        if (sent)
            m_free.later(std::move(*sent));
    }
    m_dirty.clear();
    return changes;
}

void PropStore::flush()
{
    if (flushed.size() == 0) {
        for (auto &[name, sent] : m_dirty)   // nobody to tell
            if (sent)
                m_free.later(std::move(*sent));
        m_dirty.clear();
        return;
    }
    const std::vector<std::string> changes = takeChanges();
    if (!changes.empty())
        flushed.emit(changes);
}

} // namespace loom::daemon2
