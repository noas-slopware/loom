#include "Menu.h"

#include "Text.h"
#include "Ui.h"
#include "Window.h"

#include <algorithm>
#include <map>
#include <set>
#include <string_view>

namespace loom::macos9 {

namespace {

const MenuID kApple = 128, kFirstSub = 160;   // hierarchical menus take 1 to 235

std::vector<MenuTitle> g_titles;
std::vector<MenuRef> g_bar, g_subs;
std::map<std::pair<MenuID, int>, std::function<void()>> g_run;
// The arrow keys' items, by character and modifiers. The Menu Manager can't have these characters: 0x1c to 0x1e in an item's
// key field mean a script or a small icon, and the item is drawn with room for one.
std::map<std::pair<char, UInt8>, std::pair<MenuRef, MenuItemIndex>> g_arrows;
MenuID g_nextSub = kFirstSub;
MenuItemIndex g_ownHelp = 0;   // where ours begin in the Help menu

void fill(MenuRef menu, const Entries &entries)
{
    const MenuID id = GetMenuID(menu);
    for (const Entry &e : entries) {
        if (e.text == "-") {
            AppendMenuItemTextWithCFString(menu, CFSTR("-"), kMenuItemAttrSeparator, 0, nullptr);
            continue;
        }
        MenuItemIndex i = 0;
        appendItem(menu, e.text, e.enabled ? 0 : kMenuItemAttrDisabled);
        i = CountMenuItems(menu);
        if (e.key || e.glyph) {
            SetMenuItemModifiers(menu, i, e.modifiers);
            if (e.key >= 0x1c && e.key <= 0x1f)
                g_arrows[{e.key, UInt8(e.modifiers)}] = {menu, i};
            else if (e.key)
                SetItemCmd(menu, i, e.key);
            if (e.glyph)
                SetMenuItemKeyGlyph(menu, i, e.glyph);
        }
        if (e.checked)
            CheckMenuItem(menu, i, true);
        if (!e.sub.empty() && g_nextSub < 236) {
            MenuRef sub;
            CreateNewMenu(g_nextSub++, 0, &sub);
            fill(sub, e.sub);
            InsertMenu(sub, kInsertHierarchicalMenu);
            g_subs.push_back(sub);
            SetMenuItemHierarchicalID(menu, i, GetMenuID(sub));
        }
        if (e.run)
            g_run[{id, i}] = e.run;
    }
}

void dropSubs()
{
    for (MenuRef m : g_subs) {
        DeleteMenu(GetMenuID(m));
        DisposeMenu(m);
    }
    g_subs.clear();
    g_nextSub = kFirstSub;
    g_run.clear();
    g_arrows.clear();
}

void refill()
{
    dropSubs();
    for (size_t i = 0; i < g_bar.size(); ++i) {
        if (g_ownHelp && g_titles[i].title == "Help") {
            if (const int n = CountMenuItems(g_bar[i]) - g_ownHelp + 1; n > 0)
                DeleteMenuItems(g_bar[i], g_ownHelp, ItemCount(n));
            fill(g_bar[i], g_titles[i].entries());
            continue;
        }
        DeleteMenuItems(g_bar[i], 1, i ? CountMenuItems(g_bar[i]) : 1);
        if (i) {
            fill(g_bar[i], g_titles[i].entries());
        } else {
            // The Apple menu keeps the system's items under About.
            const Entries about = g_titles[0].entries();
            InsertMenuItemTextWithCFString(g_bar[0], Str(about.at(0).text), 0, 0, 0);
            g_run[{kApple, 1}] = about.at(0).run;
        }
    }
}

void choose(long picked)
{
    const MenuID id = MenuID(HiWord(picked));
    const int item = LoWord(picked);
    std::function<void()> run;
    if (const auto at = g_run.find({id, item}); id && at != g_run.end())
        run = at->second;   // a copy: it may open a menu itself
    HiliteMenu(0);
    if (run)
        run();
}

} // namespace

std::string capitals(std::string text)
{
    static const std::set<std::string_view> small = {"a", "an", "and", "as", "at", "by", "for", "from", "in", "of", "on", "or", "the", "to", "with"};
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(' ', at), text.size());
        if (const std::string_view word(text.data() + at, end - at); !word.empty() && word[0] >= 'a' && word[0] <= 'z' && (!at || (!small.contains(word) || (end == text.size() && word != "to"))))
            text[at] = char(text[at] - 'a' + 'A');
        at = end + 1;
    }
    if (text.ends_with("..."))   // Roon's three dots are one character on a Mac
        text.replace(text.size() - 3, 3, "…");
    return text;
}

void appendItem(MenuRef menu, const std::string &item, MenuItemAttributes attributes)
{
    // An item that starts with a hyphen is drawn as a dividing line, whatever follows: "-14 LUFS". Another dash looks the same and is text.
    std::string text = item;
    if (text.starts_with('-') && !(attributes & kMenuItemAttrSeparator))
        text.replace(0, 1, textScript(text) == smRoman ? "–" : "－");
    AppendMenuItemTextWithCFString(menu, Str(text), attributes, 0, nullptr);
    const std::vector<TextRun> runs = textRuns(text);
    if (runs.size() != 1 || runs[0].emoji || runs[0].script == smRoman || runs[0].bytes.size() > 255)
        return;
    Str255 s, name;
    CopyCStringToPascal(runs[0].bytes.c_str(), s);
    const SInt16 i = SInt16(CountMenuItems(menu));
    SetMenuItemText(menu, i, s);
    SetMenuItemTextEncoding(menu, i, TextEncoding(runs[0].script));
    SInt16 size, font;
    Style face;
    GetThemeFont(kThemeMenuItemFont, runs[0].script, name, &size, &face);
    GetFNum(name, &font);
    SetMenuItemFontID(menu, i, font);
}

void setMenuBar(std::vector<MenuTitle> titles)
{
    g_titles = std::move(titles);
    for (size_t i = 0; i < g_titles.size(); ++i) {
        MenuRef m;
        if (g_titles[i].title == "Help" && HMGetHelpMenu(&m, &g_ownHelp) == noErr && m) {
            g_bar.push_back(m);
            continue;
        }
        CreateNewMenu(MenuID(kApple + i), 0, &m);
        if (i) {
            SetMenuTitleWithCFString(m, Str(g_titles[i].title));
        } else {
            const unsigned char apple[] = {1, appleMark};
            SetMenuTitle(m, apple);
            AppendMenuItemTextWithCFString(m, CFSTR("About"), 0, 0, nullptr);
            AppendMenuItemTextWithCFString(m, CFSTR("-"), kMenuItemAttrSeparator, 0, nullptr);
        }
        InsertMenu(m, 0);
        g_bar.push_back(m);
    }
    refill();
    DrawMenuBar();
}

void clickMenuBar(Point where)
{
    refill();
    choose(MenuSelect(where));
}

bool menuKey(const EventRecord &e)
{
    refill();
    const char key = char(e.message & charCodeMask);
    const UInt8 modifiers = UInt8((e.modifiers & shiftKey ? kMenuShiftModifier : 0) | (e.modifiers & optionKey ? kMenuOptionModifier : 0) | (e.modifiers & controlKey ? kMenuControlModifier : 0));
    UInt32 picked = 0;
    if (const auto at = g_arrows.find({key, modifiers}); at == g_arrows.end()) {
        picked = MenuEvent(&e);
    } else if (const auto [menu, item] = at->second; IsMenuItemEnabled(menu, item)) {
        picked = UInt32(GetMenuID(menu)) << 16 | item;
        HiliteMenu(GetMenuID(menu));
    }
    choose(long(picked));
    return HiWord(picked) != 0;
}

void contextualMenu(Point global, Entries entries)
{
    dropSubs();
    MenuRef m;
    CreateNewMenu(159, 0, &m);
    fill(m, entries);
    InsertMenu(m, kInsertHierarchicalMenu);
    UInt32 type = 0;
    SInt16 id = 0;
    UInt16 item = 0;
    Window::updateAll();
    ContextualMenuSelect(m, global, false, kCMHelpItemNoHelp, nullptr, nullptr, &type, &id, &item);
    DeleteMenu(159);
    if (type == kCMMenuItemSelected)
        choose(long(UInt32(id) << 16 | item));
    DisposeMenu(m);
}

void popUpMenu(Point global, const Entries &entries, int checked)
{
    dropSubs();
    MenuRef m;
    CreateNewMenu(159, 0, &m);
    fill(m, entries);
    InsertMenu(m, kInsertHierarchicalMenu);
    Window::updateAll();
    if (checked < 0) {   // under a button: all of it on the screen, or the Menu Manager lets it run off the bottom and scroll
        CalcMenuSize(m);
        const Rect here = {global.v, global.h, short(global.v + 1), short(global.h + 1)};
        const GDHandle device = GetMaxDevice(&here);
        const Rect screen = (**(device ? device : GetMainDevice())).gdRect;
        global.v = std::max(short(screen.top + 1), std::min(global.v, short(screen.bottom - GetMenuHeight(m) - 8)));
    }
    const long picked = PopUpMenuSelect(m, global.v, global.h, short(checked + 1));
    DeleteMenu(159);
    choose(picked);
    DisposeMenu(m);
}

} // namespace loom::macos9
