// My Albums, Artists, Composers, Tracks and Compositions (docs/arc-ipc.md). The Core sends every order it has and the text
// filter keys in one page, so sorting, filtering, the letter strip and jumps need no further request; Focus does.
#pragma once

#include "IdModel.h"
#include "LoomApi.h"
#include "Markers.h"

#include "arc/Library.h"

#include <map>
#include <memory>

namespace arc::loomapi {

class Browsers {
public:
    Browsers(LoomApi &api, Library &library, Markers &markers);
    // A page's Focus as the Core's focusCriteria (set by the Focus translation).
    std::function<Json(const std::string &page, const Json &view)> criteria;
    std::vector<std::string> ids(const std::string &page) const;
    // The page's view changed, and again when its rows did.
    loom::base::Signal<const std::string &> viewChanged;
    // The whole library's {artists, albums, tracks, composers} (classical composers, as Roon counts them); empty until the lists are here.
    const Json &totals() const { return m_totals; }
    loom::base::Signal<> totalsChanged;

private:
    struct Page {
        std::string name;     // loomd's: albums, artists, composers, tracks, works, genreAlbums, genreArtists
        std::string kind;     // arcd's browser: albums, artists, composers, tracks, compositions
        std::string type;     // the object type of its markers
        std::string genre;    // genreAlbums, genreArtists
        std::unique_ptr<IdModel> model;
        std::shared_ptr<Library::Browser> data;
        Json focus;           // the criteria `data` was asked with
        uint64_t asked = 0;
        std::vector<std::string> labels;   // of the rows, from the order's index
    };

    void add(const std::string &name, const std::string &kind, const std::string &type, const std::string &model, const std::vector<std::string> &roles);
    void loadAll();
    void loadNext();
    void load(Page &p, std::function<void()> done = {});
    void render(Page &p);
    void count(const Page &p);
    Json view(const std::string &page) const;
    Json focusOf(const Page &p) const;
    std::string sortText(const Page &p, const std::string &id) const;
    bool matches(const Page &p, const std::string &id, const std::string &prefix) const;
    void sections(const Page &p);
    void letters(const Page &p, const std::string &prefix);
    void jump(const Page &p, const std::string &text, bool typed);
    void play(const Page &p, const std::string &how, Reply reply);
    void appendAlbums(std::shared_ptr<std::vector<std::string>> ids, size_t at, const std::string &mode, Reply reply);
    Page *page(const Json &args);

    LoomApi &m_api;
    Library &m_library;
    Markers &m_markers;
    std::map<std::string, Page> m_pages;
    std::vector<std::string> m_waiting;   // pages still to load, one after the other
    Json m_totals = Json::object();
    std::string m_loadedFor;              // core and profile the lists are of
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
