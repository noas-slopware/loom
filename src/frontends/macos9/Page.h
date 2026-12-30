// A page made of blocks, one below the other: heading, text with links, covers, a short table, facts, buttons.
#pragma once

#include "Grid.h"
#include "Table.h"

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace loom::macos9 {

struct Span {
    std::string text;
    std::function<void(bool newWindow)> run = {};   // a link
};
using Rich = std::vector<Span>;

// Wrapped text: pieces of one line and one span.
struct Piece {
    int x, line, width;
    std::string text;
    int span;
};
const int kTextLine = 15;   // its height
// How many lines `text` takes at `width`; no more than `most` (0: all), `cut` when there would be more.
int wrapText(const Rich &text, int width, int most, std::vector<Piece> &out, int &script, bool &cut, ThemeFontID font = kThemeViewsFont);
void drawMessage(const std::string &text, const Rect &first);   // in the middle of `first`, going on below it in as many lines as it takes

// Text of some lines on the window's background.
class Paragraph : public View {
public:
    Paragraph(Window &w, std::string text) : View(w), m_text{{std::move(text)}} {}
    int fit(int width);   // the height it needs then
    void set(std::string text) { m_text = {{std::move(text)}}; }   // then fit()
    void paint() override;

private:
    Rich m_text;
    std::vector<Piece> m_pieces;
    int m_script = 0;
};

struct Action {
    std::string title;
    std::function<void()> run;
    bool enabled = true;
    std::function<Entries()> menu = {};   // instead of `run`: a menu under the button
};

struct Block {
    enum class Kind { Head, Text, Covers, Tracks, Facts, Buttons };
    Kind kind = Kind::Text;
    std::string id;                // keeps what was opened, closed and selected when the page is made anew
    std::string title = {};        // a heading with a disclosure triangle; empty: none
    Span link = {};                // at the right of the heading
    bool closed = false;           // at first
    bool wholePage = false;        // covers: `link` shows all of them somewhere else, instead of "Show all" here

    // Head
    std::string image = {}, name = {}, kindLine = {};
    Icon icon = Icon::Album;
    int side = 160;                // of the picture
    std::vector<Rich> lines = {};
    std::function<void()> press = {};   // a click on the picture
    // Head and Buttons. For the others: a row of them between the heading and the content.
    std::vector<Action> actions = {};
    // Text
    Rich text = {};
    bool large = false;            // in the system font
    int show = 0;                  // lines before "Show more", 0: all. For covers: rows.
    // Covers and Tracks. A track row with "_head" is a heading in the list, "_link" its link's number in `links`,
    // and "_sub" makes it a grey line about the track above it.
    Json rows = Json::array();
    size_t total = 0;              // covers: how many there are, when `rows` are only the first (see Page::whole)
    std::string rowKind = {};     // their kind, where the rows don't say it themselves
    std::function<CellText(const Json &)> cell = {};
    std::vector<Column> columns = {};
    std::function<bool(const Json &)> dimmed = {}, bold = {};
    std::function<void(const Json &, bool newWindow)> open = {};
    std::vector<Span> links = {};
    // Facts
    std::vector<std::pair<std::string, Rich>> facts = {};
};

class Page : public Scroller {
public:
    explicit Page(Window &w);
    ~Page() override;

    void set(std::vector<Block> blocks);
    void restart();   // another page: from the top, nothing opened or selected
    bool start();   // the first row of a list on the page is chosen; false: there is none
    bool blank() const { return m_blocks.empty(); }
    std::vector<Json> selection() const;   // with their kind in "kind"
    void clearSelection();
    int topOf(const std::string &block) const;   // -1: it isn't there
    bool revealRow(const std::string &block, const std::string &oid, bool select = true);
    // All of a block's covers are shown; before, it needs only the first. `needsRows`: that changed for a block with too few.
    bool whole(const std::string &block) const { return m_toggled.contains(block + "+"); }
    std::function<void()> needsRows;
    std::function<void()> selectionChanged;
    std::function<void(Point global)> menu;
    std::string empty;   // while there are no blocks

    void placed() override;
    bool key(const EventRecord &e, char c) override;
    void contextual(const EventRecord &e, Point p) override;
    void activated(bool on) override;
    bool can(Command c) const override;
    void run(Command c) override;

protected:
    int contentHeight() const override { return m_height; }
    void paintContent(const Rect &r, int top, int bottom) override;
    bool clickContent(const EventRecord &e, Point p) override;
    void scrolled() override;

private:
    int listed() const;
    // A block at the width of the view.
    struct Laid {
        int cell = 146;   // the height of its covers
        int top = 0, height = 0, body = 0;   // body: where it starts below the heading
        std::vector<std::vector<Piece>> texts;   // Text: one; Head: one for each line; Facts: one for each value
        std::vector<int> tops, lines;            // of `texts`
        std::vector<int> scripts;
        std::vector<Rect> buttons;
        std::vector<int> widths;                 // of columns
        int shown = 0;                           // covers
        bool cut = false;                        // there is more than is shown
        Rect more{};
    };
    using Item = std::pair<int, int>;

    void arrange();
    void lay(const Block &b, Laid &l, int width) const;
    void paintRich(const Block &b, const std::vector<Piece> &pieces, const Rich &text, int script, int left, int top, int from, int to) const;
    void paintBlock(size_t i, const Rect &r, int top, int bottom);
    const Span *linkAt(size_t block, Point p) const;
    Item itemAt(size_t block, Point p) const;
    Rect itemBox(Item i) const;
    void setSelection(std::set<Item> s);
    void toggle(const std::string &what);
    static size_t total(const Block &b) { return std::max(b.total, b.rows.size()); }
    bool isOpen(const Block &b) const { return b.closed == m_toggled.contains(b.id); }
    int perRow() const;

    std::vector<Block> m_blocks;
    std::vector<Laid> m_laid;
    std::set<std::string> m_toggled;   // "id" and "id+" (all of it shown)
    std::set<Item> m_selection;
    Item m_anchor{-1, -1}, m_last{-1, -1};
    UInt32 m_lastTick = 0;
    int m_height = 0, m_width = 0, m_pressed = -1;
    base::Lifetime m_life;
};

} // namespace loom::macos9
