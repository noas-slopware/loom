// Menus as data: what a menu shows is made anew each time it opens, so nothing has to be kept in step.
#pragma once

#include <Carbon.h>

#include <functional>
#include <string>
#include <vector>

namespace loom::macos9 {

// What more than one place can do, or what depends on the window in front.
enum class Command {
    None,
    Open, OpenNew, Edit, FileInfo, Import, Export, Share, Delete,
    Undo, Cut, Copy, Paste, Clear, SelectAll, SelectNone, Find, Filter,
    AsIcons, AsList, Columns, Focus, FilterColumns, Favorites, SourceList, Refresh,
    Back, Forward,
};

struct Entry {
    std::string text;   // "-": a line
    std::function<void()> run;
    bool enabled = true, checked = false;
    char key = 0;             // with the Command key
    UInt8 modifiers = 0;      // kMenuShiftModifier, kMenuOptionModifier ...
    short glyph = 0;          // kMenuLeftArrowGlyph ... instead of `key`
    std::vector<Entry> sub = {};
};
using Entries = std::vector<Entry>;

// At the end of `menu`, in the font of its script: the Menu Manager would draw Korean and Japanese in the Roman one.
void appendItem(MenuRef menu, const std::string &text, MenuItemAttributes attributes = 0);

// Roon's "Add to playlist" the way the Mac writes menus and buttons: "Add to Playlist".
std::string capitals(std::string text);

inline Entry line() { return {"-", {}}; }

// One title of the menu bar. "Help" is the system's own menu, the entries go under what it has.
struct MenuTitle {
    std::string title;
    std::function<Entries()> entries;
};

void setMenuBar(std::vector<MenuTitle> titles);
// The menus as they are now, then the system's tracking. Runs what was chosen.
void clickMenuBar(Point where);
bool menuKey(const EventRecord &e);
// At the pointer. Mac OS puts Help above the entries.
void contextualMenu(Point global, Entries entries);
// Under a button; returns when something was chosen or not.
void popUpMenu(Point global, const Entries &entries, int checked = -1);

} // namespace loom::macos9
