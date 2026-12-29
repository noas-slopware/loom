// The pages made of blocks: what each asks the backend for and what it shows of the answer.
#pragma once

#include "Backend.h"
#include "Page.h"

#include "base/Loop.h"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace loom::macos9 {

// Opens (or plays, where there is nothing to open) what a row stands for.
void openOfService(const std::string &service, const Json &row, const std::string &kind, bool apart);
void openItem(const Json &row, const std::string &kind, bool newWindow);
std::string playlistKind(const Json &row);   // smart, shared, or whose it is
CellText cellOf(const Json &row);
std::string albumNote(const Json &row, bool inLibrary = true);   // what Customize Album Display asks for; `inLibrary`: that as well
std::vector<std::pair<std::string, Rich>> albumFacts(const Json &album, const std::string &source);
Rich editorial(const Json &source);   // {text, author, source, links, mentions}, as Rich text
std::string reviewTitle(const std::string &title, const Json &all, size_t i);
std::string withAge(const std::string &date, const std::string &aged);   // "1 March 2001 (aged 25)", once
std::string clock(int seconds);   // 3:07, empty for none
std::string timeOf(const base::Json &row);   // its length: seconds, or in a streaming shelf already the text
std::string queueTime();          // " (3:07)", how long until something queued plays; empty for right away
std::string firstOf(const Json &row, std::initializer_list<const char *> keys);

class Pages {
public:
    explicit Pages(std::function<void()> remake);
    ~Pages();

    static bool has(const std::string &page);
    // The backend has one album, artist ... open for all windows; the last who asked owns it.
    void open(const std::string &page, const Json &args);
    void load();
    void leave() const;
    bool mine() const;
    // The answer to load() may be shown: it is there, not what was open before.
    void changed(const std::set<std::string> &names);
    std::string title() const;
    std::string kindTitle() const;   // "Album"
    std::string waiting() const;   // said while there are no blocks
    std::vector<Block> blocks();
    std::function<void()> toTop;   // what was chosen far down changes the page's top
    std::function<bool(const std::string &block)> whole;   // all of its covers are wanted, not only the first rows

private:
    using Blocks = std::vector<Block>;
    struct Kind {
        std::string prop;   // the one it is made of, empty: only models
        Blocks (Pages::*make)();
    };
    static const std::map<std::string, Kind> &kinds();
    static std::string family(const std::string &page);   // "service:tidal" is a "service"

    Blocks album(), artist(), work(), genre(), tag(), search(), home(), service(), radio(), discover(), shelves(), stations(), station(), recents();
    void discography(Blocks &out);
    void recordings(Blocks &out), compositions(Blocks &out);

    const Json &prop() const;
    Json rowsOf(const std::string &model, int most);
    bool known(const std::string &model);
    void moreOf(const std::string &model, const std::string &block, Json args);
    void shelf(const std::string &service, const std::string &method, int count, const Json &more = Json::object());
    void list(const std::string &name, Json args);
    void choose(const std::string &what, const std::string &id);
    std::string whosePart() const;
    std::string chosen(const std::string &what, const std::string &otherwise) const;
    Action choice(const std::string &what, const std::string &otherwise, std::vector<std::pair<std::string, std::string>> options);
    std::vector<Action> playActions(const std::string &category, std::function<void(const std::string &how)> play) const;

    std::string m_page, m_kind;
    Json m_args;
    bool m_fresh = false;
    std::map<std::string, std::string> m_chosen;
public:
    const std::map<std::string, std::string> &choices() const { return m_chosen; }
    void setChoices(std::map<std::string, std::string> c) { m_chosen = std::move(c); }
    // What is on these pages can be narrowed down on the page itself.
    bool filterable() const { return m_kind == "album" || m_kind == "artist" || m_kind == "work" || m_kind == "genre" || m_kind == "tag" || m_kind == "liveradio" || m_kind == "stations" || (m_kind == "search" && !base::jstr(m_args, "terms").empty()); }
    std::string filterText() const { return chosen("filter", ""); }
    bool onlyFavorites() const { return m_kind == "album" && !chosen("hearts", "").empty(); }
    void filter(const std::string &text) { choose("filter", text); }
    void albumFocus();   // whose tracks of the album are shown
    void onlyFavorites(bool on) { choose("hearts", on ? "1" : ""); }
private:
    std::map<std::string, std::unique_ptr<Rows>> m_rows;
    std::set<std::string> m_asked;
    base::Timer m_soon;
    base::Lifetime m_life;
};

} // namespace loom::macos9
