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
        extItem(v);
        extPage(v);
        extNow(v);
        extRadio(v);
        extShelf(v);
        extMisc(v);
        extAccount(v);
        return v;
    }();
    return all;
}

const std::vector<ExtNoun> &extNouns()
{
    static const std::vector<ExtNoun> all = {
        {"merge", "Merge artists, composers or compositions."},
        {"item", "What Roon's item menus do for one item: menu, add to playlist or tag, lyrics."},
        {"searches", "Search with every section, and the recent searches."},
        {"import", "Copy files into the library, and the duplicate files found."},
        {"view", "The filter, heart, Focus and sort of the library browsers (My Albums, Artists, Tracks, ...)."},
    };
    return all;
}

} // namespace loom::cli
