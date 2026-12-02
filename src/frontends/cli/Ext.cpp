// The registry of the C++ verbs: each ExtXxx.cpp adds its table here.
#include "Ext.h"

namespace loom::cli {

const std::vector<ExtVerb> &extVerbs()
{
    static const std::vector<ExtVerb> all = [] {
        std::vector<ExtVerb> v;
        extDevice(v);
        extEdit(v);
        extEdit2(v);
        extView(v);
        extMuse(v);
        return v;
    }();
    return all;
}

const std::vector<ExtNoun> &extNouns()
{
    static const std::vector<ExtNoun> all = {
        {"merge", "Merge artists, composers or compositions."},
        {"view", "The filter, heart, Focus and sort of the library browsers (My Albums, Artists, Tracks, ...)."},
    };
    return all;
}

} // namespace loom::cli
