// The menu of what is selected (or of the open page), as the backend builds it, and what its entries do.
#pragma once

#include "Menu.h"

#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"

#include <memory>
#include <set>
#include <string>
#include <vector>

namespace loom::macos9 {

using base::Json;

struct Chosen {
    std::string kind;                 // "album", "track" ...; empty: nothing
    std::vector<std::string> oids;    // none: the open page's own
    Json hint = Json::object();       // where: {context, tagOid, playlistItem ...}
    std::string all = {};             // instead of `oids`: everything on this library page
    std::string of = {};              // the open page, to tell one album's own menu from the next one's
    bool operator==(const Chosen &) const = default;
};

class ItemMenu {
public:
    ItemMenu();

    void about(Chosen c);                    // asked for once the selection has stood still
    void contextual(Chosen c, Point where, Entries first = {});  // opened when the answer is there; `first` above it
    Entries entries() const;
    bool ready() const { return m_answer != nullptr; }
    bool pending() const { return !m_answer && !m_now.kind.empty(); }
    void whenReady(const std::string &text);   // a shortcut can be faster than the answer: that entry runs once it is there

private:
    void openAt(Point where);
    void request();
    void answered();
    struct Answer {   // shared by every entry: a Select All has thousands of ids
        Json menu;
        std::vector<std::string> oids;
    };
    static Entries build(const std::shared_ptr<const Answer> &answer);

    Chosen m_now;
    std::shared_ptr<const Answer> m_answer;   // about m_now
    std::string m_wait, m_then;
    int m_count = 0;
    bool m_open = false;
    Point m_where{};
    Entries m_first;
    base::Timer m_soon;
    base::Lifetime m_life;
};

// One of the backend's item actions on these; adding asks about duplicates first. No `playlist`: a new one called `name`.
void act(const std::string &kind, const std::vector<std::string> &oids, const std::string &action, Json args = Json::object());
void addTo(const std::string &kind, const std::vector<std::string> &oids, const std::string &playlist, const std::string &name = {}, const std::string &folder = {});
void pickTags(const std::string &kind, const std::vector<std::string> &oids);
void pickPlaylist(const std::string &kind, const std::vector<std::string> &oids);
void newPlaylist(const std::string &folder = {});

} // namespace loom::macos9
