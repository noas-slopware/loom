#include "StreamLease.h"

#include <utility>

namespace arc::player {

StreamLease::StreamLease(std::vector<std::string> uris, Renew renew, uint64_t renewAfterMs)
    : m_uris(std::move(uris)), m_renew(std::move(renew)), m_renewAfterMs(renewAfterMs), m_renewedAt(nowMs())
{
}

void StreamLease::url(size_t i, const std::string &refused, std::function<void(const std::string &)> done)
{
    // Refused, but another request has brought new ones since: use those.
    const bool dead = !refused.empty() && refused == m_uris[i];
    if (!dead && nowMs() - m_renewedAt < m_renewAfterMs)
        return done(m_uris[i]);
    m_waiting.push_back([self = shared_from_this(), i, dead, done = std::move(done)](bool ok) {
        done(ok || !dead ? self->m_uris[i] : std::string());   // old but never refused: still worth a try
    });
    if (m_waiting.size() > 1)
        return;
    m_renew([self = shared_from_this()](std::vector<std::string> uris) {
        const bool ok = uris.size() == self->m_uris.size();
        if (ok) {
            self->m_uris = std::move(uris);
            self->m_renewedAt = nowMs();
        }
        for (auto &w : std::exchange(self->m_waiting, {}))
            w(ok);
    });
}

} // namespace arc::player
