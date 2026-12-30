// The browser window: header, places on the left, a page, the status line.
#pragma once

#include "Controls.h"
#include "Grid.h"
#include "PageBar.h"
#include "Pages.h"
#include "SourceList.h"
#include "Table.h"
#include "TextField.h"

#include "base/Loop.h"

#include <map>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace loom::macos9 {

struct Place {
    std::string page;
    Json args = Json::object();
    int offset = 0;
    std::map<std::string, std::string> choices = {};   // the pop-up menus of the page
};

class Browser : public Window {
public:
    explicit Browser(Rect where);

    void go(const std::string &page, const Json &args = Json::object());
    bool searchesRadio() const;
    void back(), forward();
    Json saved() const;              // the pages of this window, for the next launch
    void restore(const Json &saved);
    bool canBack() const { return m_at > 0; }
    bool canForward() const { return m_at + 1 < int(m_history.size()); }
    const std::string &page() const { return m_place.page; }
    const Json &args() const { return m_place.args; }
    const std::string &heading() const { return m_title; }   // of the page
    void say(const std::string &text);   // for some seconds
    Entries sortEntries();
    std::string library() const;   // the page's name in `sorts` and the views; empty: none
    bool icons() const, favorites() const;
    bool showsSources() const { return m_showSources; }
    const std::vector<Source> &sources() const { return m_sources; }

    void layout() override;
    void background() override;
    void opened() override;
    bool can(Command c) const override;
    void run(Command c) override;
    bool otherKey(char c) override;
    Chosen chosen() const override;
    std::vector<Json> chosenRows() const;   // {} until every one of them has come: nobody acts on a part
    bool choseAll() const;
    int count() const { return rows() ? rows()->total() : 0; }
    void showRow(const std::function<bool(const Json &)> &is);   // the first such row to the top

private:
    struct Spec;
    static const std::vector<Spec> &specs();
    static const Spec *spec(const std::string &page);

    void keepPlace();
    void showPlace(const Place &p);
    void load();
    void remake();
    int offset() const;
    void fillSources();
    void retitle();
    void bar();          // the buttons of the page
    bool hasFilter() const;
    bool m_filtering = false;   // the field is out on a page that has it only when asked
    void folderRows();   // the playlists of one folder
    void status();
    void openRow(const Json &row, const std::string &kind, bool newWindow);
    void openFile(const Json &row) const;
    void filter(const std::string &text);
    void jump(const std::string &typed);
    void changed(const std::set<std::string> &names);
    void connection();   // whether the Server and its library are there
    Rows *rows() const;
    std::vector<int> selection() const;
    std::string chosenTracks() const;

    std::vector<Place> m_history;
    int m_at = -1;
    Place m_place;
    const Spec *m_spec = nullptr;
    std::shared_ptr<Spec> m_own;   // of a page that shows one whole shelf
    int m_moreFrom = 0;            // rows it had when more were asked for
    std::vector<Source> m_sources;
    bool m_showSources = true, m_jumping = false;

    BevelButton *m_back, *m_forward;
    Label *m_awayTitle, *m_awayText;
    Button *m_choose;
    Page *m_trouble;
    int m_away = 0;        // the Server: 0 there, 1 not, 2 for long
    bool m_waiting = false, m_awayDue = false;
    std::string m_troubled;   // what the library can't be shown for, as it was last
    Label *m_heading, *m_status, *m_sortLabel, *m_filterLabel;
    TextField *m_search, *m_filter;
    PopUp *m_sort;
    Button *m_focusOn;
    PageHead *m_head;
    std::vector<Button *> m_buttons;
    std::vector<Action> m_actions;
    std::vector<std::string> m_titles;   // of the buttons as they were made last
    std::string m_note;
    std::vector<std::string> m_sortKeys;
    SourceList *m_list;
    Rows m_playlists;
    Grid *m_grid;
    Page *m_page;
    Pages m_pages;
    std::string m_show;   // a track to select in the album that opens
    std::string m_from;   // the section the page is for: it stays at the top while others arrive above it, until somebody scrolls
    int m_fromAt = 0;     // where the page was put for it
    int m_offset = 0;   // of a page made of blocks that isn't there yet
    std::map<std::string, Table *> m_tables;   // by page: each has its own columns
    Table *m_table = nullptr;
    std::string m_said, m_title;
    base::Timer m_unsay, m_filterSoon, m_suggestSoon, m_awaySoon;
    base::Lifetime m_life;
};

} // namespace loom::macos9
