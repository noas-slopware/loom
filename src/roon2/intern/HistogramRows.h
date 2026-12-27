// The order of a Focus column's values, the same in every panel: most first, then Roon's own favourites, then by name.
#pragma once

#include "base/Json.h"
#include "base/Strings.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace loom::intern2 {

using Row = std::pair<loom::base::Json, bool>;   // value row {text, count, ...}, IsPriority

// The rows as one list; `rows` are used up.
inline loom::base::Json byCount(std::vector<Row> &rows)
{
    struct Key {
        int count;
        bool priority;
        const std::string *text;
        loom::base::Json *row;
    };
    std::vector<Key> keys;
    keys.reserve(rows.size());
    for (Row &r : rows)
        keys.push_back({loom::base::jint(r.first, "count"), r.second, r.first["text"].get_ptr<const std::string *>(), &r.first});
    std::stable_sort(keys.begin(), keys.end(), [](const Key &a, const Key &b) {
        if (a.count != b.count)
            return a.count > b.count;
        if (a.priority != b.priority)
            return a.priority;
        return loom::base::localeAwareCompare(*a.text, *b.text) < 0;
    });
    loom::base::Json out = loom::base::Json::array();
    out.get_ref<loom::base::Json::array_t &>().reserve(keys.size());
    for (const Key &k : keys)
        out.push_back(std::move(*k.row));
    return out;
}

} // namespace loom::intern2
