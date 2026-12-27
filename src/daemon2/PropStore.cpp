#include "PropStore.h"

namespace loom::daemon2 {

namespace {
// Whether there are more than `left` values in it.
bool isBig(const Json &v, int &left)
{
    if (--left < 0)
        return true;
    if (v.is_structured())
        for (const Json &x : v)
            if (isBig(x, left))
                return true;
    return false;
}
} // namespace

PropStore::PropStore(loom::base::Loop &loop)
    : m_timer(loop)
    , m_dropTimer(loop)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(0);
    m_timer.setCallback([this] { flush(); });
    m_dropTimer.setSingleShot(true);
    m_dropTimer.setInterval(0);
    m_dropTimer.setCallback([this] { dropSome(); });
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
                drop(std::move(value));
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
                drop(std::move(v));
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
        drop(std::move(*sent));
    sent.reset();
}

void PropStore::drop(Json value)
{
    if (int few = 500; !isBig(value, few))
        return;
    m_dropped.push_back(std::move(value));
    if (!m_dropTimer.isActive())
        m_dropTimer.start();
}

void PropStore::dropSome()
{
    const uint64_t until = loom::base::Loop::nowUsec() + 20000;
    for (int n = 1; !m_dropped.empty(); ++n) {
        if (n % 64 == 0 && loom::base::Loop::nowUsec() >= until) {
            m_dropTimer.start();
            return;
        }
        Json &from = m_dropped.back();
        if (!from.is_structured() || from.empty()) {
            m_dropped.pop_back();
            continue;
        }
        Json part;
        if (from.is_array()) {
            part = std::move(from.back());
            from.get_ref<Json::array_t &>().pop_back();
        } else {
            part = std::move(from.begin().value());
            from.erase(from.begin());
        }
        if (part.is_structured())
            m_dropped.push_back(std::move(part));
    }
    m_dropped.shrink_to_fit();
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
            drop(std::move(*sent));
    }
    m_dirty.clear();
    return changes;
}

void PropStore::flush()
{
    if (flushed.size() == 0) {
        for (auto &[name, sent] : m_dirty)   // nobody to tell
            if (sent)
                drop(std::move(*sent));
        m_dirty.clear();
        return;
    }
    const std::vector<std::string> changes = takeChanges();
    if (!changes.empty())
        flushed.emit(changes);
}

} // namespace loom::daemon2
