// Covers (or photos) with two lines under them, as the Finder's icon view.
#pragma once

#include "Icons.h"
#include "Images.h"
#include "Scroller.h"

#include <functional>
#include <set>

namespace loom::macos9 {

// What a cell shows of its row.
struct CellText {
    std::string image, title, subtitle;
    std::string note = {};   // an album's badges, in words
};
// 100, or 64 with "Smaller covers" in Preferences.
int coverSide();
inline int coverCell() { return coverSide() + 24; }
inline int coverHeight(bool noted) { return coverSide() + (noted ? 73 : 60); }   // of a cell without and with room for the note
void setSmallCovers(bool on);
base::Signal<> &coversResized();

// A cell `coverCell()` wide: the picture, the title in one or two lines, and one or two lines more.
void paintCover(const CellText &t, const Rect &cell, Icon icon, bool selected, bool noted = true);
int coverHeight(const CellText &t);   // what this one needs

class Grid : public Scroller {
public:
    explicit Grid(Window &w);
    ~Grid() override;

    Rows rows;
    std::function<CellText(const Json &)> cell;
    std::function<void(int, bool newWindow)> open;
    std::function<void()> selectionChanged;
    std::function<void(Point global)> menu;
    std::function<void(const std::string &)> jump;   // typed: a beginning of a name
    Icon icon = Icon::Album;                          // where there is no picture
    std::string empty;                                // said when there is nothing
    void setNoted(bool on);                           // cells have room for the note

    const std::set<int> &selection() const { return m_selection; }
    void select(int i);
    void clearSelection();
    void reveal(int i);

    void placed() override;
    void contextual(const EventRecord &e, Point p) override;
    bool key(const EventRecord &e, char c) override;
    bool can(Command c) const override;
    void run(Command c) override;

protected:
    int contentHeight() const override;
    void paintContent(const Rect &r, int top, int bottom) override;
    bool clickContent(const EventRecord &e, Point p) override;
    void scrolled() override;

private:
    bool m_noted = false;
    int m_height = coverHeight(false);
    int columns() const;
    int at(Point p) const;       // -1: between them
    Rect cellBox(int i) const;   // in the contents
    void repaint(int i);
    void setSelection(std::set<int> s);
    void drag(Point from, const EventRecord &e);

    std::set<int> m_selection;
    int m_anchor = -1, m_lastClick = -1, m_count = 0;
    UInt32 m_lastTick = 0, m_typedTick = 0;
    std::string m_typed;
    base::Lifetime m_life;
};

} // namespace loom::macos9
