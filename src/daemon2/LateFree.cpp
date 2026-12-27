#include "LateFree.h"

namespace loom::daemon2 {

using loom::base::Json;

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

LateFree::LateFree(loom::base::Loop &loop)
    : m_timer(loop)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(0);
    m_timer.setCallback([this] { some(); });
}

void LateFree::later(Json value)
{
    if (int few = 500; !isBig(value, few))
        return;
    m_values.push_back(std::move(value));
    if (!m_timer.isActive())
        m_timer.start();
}

void LateFree::some()
{
    const uint64_t until = loom::base::Loop::nowUsec() + 20000;
    for (int n = 1; !m_values.empty(); ++n) {
        if (n % 64 == 0 && loom::base::Loop::nowUsec() >= until) {
            m_timer.start();
            return;
        }
        Json &from = m_values.back();
        if (!from.is_structured() || from.empty()) {
            m_values.pop_back();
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
            m_values.push_back(std::move(part));
    }
    m_values.shrink_to_fit();
}

} // namespace loom::daemon2
