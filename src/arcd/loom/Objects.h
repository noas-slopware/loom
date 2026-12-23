// The objects behind ids that come without them (/sync's recents, tags and Listen Later), read once with /metadata.
#pragma once

#include "arc/Library.h"

#include "base/Loop.h"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace arc::loomapi {

class Objects {
public:
    explicit Objects(Library &library) : m_library(library)
    {
        library.outdated.connect(m_life, [this] {
            m_known.clear();
            ++m_round;
        });
    }

    // Reads the objects of ids that aren't known yet, then runs `then`. False: some are on their way.
    bool have(const std::vector<std::string> &ids, std::function<void()> then)
    {
        std::vector<std::string> missing;
        std::set<std::string> seen;
        for (const std::string &id : ids)
            if (!id.empty() && !m_known.contains(id) && seen.insert(id).second)
                missing.push_back(id);
        if (missing.empty())
            return true;
        m_library.fetchObjects(missing, [this, guard = m_life.guard(), round = m_round, missing, then](bool ok, const loom::base::Json &objects) {
            if (!guard || !ok || round != m_round)
                return;
            for (const std::string &id : missing)
                m_known[id] = loom::base::jget(objects, id);
            then();
        });
        return false;
    }
    bool known(const std::string &id) const { return m_known.contains(id); }
    // null: not read yet, or the Core doesn't know it.
    const loom::base::Json &get(const std::string &id) const
    {
        static const loom::base::Json none;
        const auto at = m_known.find(id);
        return at == m_known.end() ? none : at->second;
    }

private:
    Library &m_library;
    std::map<std::string, loom::base::Json> m_known;
    uint64_t m_round = 0;   // an answer from before a change of the browse settings is dropped
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
