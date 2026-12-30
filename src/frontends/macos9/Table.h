// Rows in columns: a Data Browser whose cells are drawn here, because its own can only show Roman text.
#pragma once

#include "Controls.h"
#include "Drag.h"
#include "Icons.h"
#include "Images.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace loom::macos9 {

struct Column {
    std::string title;
    int width;
    std::function<std::string(const Json &)> text;
    std::string sort = {};   // the backend's name for this order; empty: not sortable
    SInt16 just = teFlushLeft;
    bool shown = true;
    bool place = false;   // the row's place in the whole list instead of `text`
    std::function<std::string(const Json &)> picture = {};   // a small one before the text; empty: none for this row
    std::function<Icon(const Json &)> icon = {};             // where there is no picture
};

class Table : public ControlView {
public:
    Table(Window &w, std::vector<Column> columns);
    ~Table() override;

    Rows rows;
    std::string empty;   // in the first line while there are no rows
    std::function<void(int, bool newWindow)> open;
    std::function<void(const std::string &)> sort;       // a title was clicked
    std::function<void()> selectionChanged;
    std::function<void(Point global)> menu;
    std::function<Dragged()> drags;                             // the selection, when it can be dragged
    std::function<bool(const Dragged &)> takes;
    std::function<void(const Dragged &, int row)> take;          // row: -1 below the last one
    std::function<void(const std::string &)> jump;
    std::function<bool(const Json &)> dimmed, bold;

    const std::vector<Column> &columns() const { return m_columns; }
    void showColumn(size_t i, bool on);
    // The order, widths and visibility of the columns, as they are remembered.
    std::string layoutText() const;
    void setLayout(const std::string &text);   // empty: as they were made
    std::function<void()> columnsMoved;        // someone changed their order or widths

    std::vector<int> selection() const;
    int selected() const;   // how many
    void select(int i);
    void about(const std::string &what);   // the page it is for: another one starts at the top
    void selectAll(const std::vector<int> &rows);   // these and no others
    void clearSelection();
    void reveal(int i, int above = -1);   // `above`: always scrolls, with so many rows before it
    void showSort(const std::string &key, bool ascending);

    void placed() override;
    void over() override;
    void contextual(const EventRecord &e, Point p) override;
    bool key(const EventRecord &e, char c) override;
    bool takesFocus() const override { return true; }
    bool click(const EventRecord &e, Point p) override;
    void focused(bool on) override;
    bool can(Command c) const override;
    void run(Command c) override;

private:
    static pascal OSStatus data(ControlRef, DataBrowserItemID, DataBrowserPropertyID, DataBrowserItemDataRef, Boolean set);
    static pascal void notify(ControlRef, DataBrowserItemID, DataBrowserItemNotification);
    static pascal void cell(ControlRef, DataBrowserItemID, DataBrowserPropertyID, DataBrowserItemState, const Rect *, SInt16, Boolean);
    static pascal Boolean hit(ControlRef, DataBrowserItemID, DataBrowserPropertyID, const Rect *, const Rect *) { return true; }
    static pascal DataBrowserTrackingResult track(ControlRef, DataBrowserItemID, DataBrowserPropertyID, const Rect *, Point, EventModifiers) { return kDataBrowserContentHit; }
    static pascal Boolean addToDrag(ControlRef, DragReference, DataBrowserItemID, ItemReference *);
    static pascal Boolean accept(ControlRef, DragReference, DataBrowserItemID);
    static pascal Boolean receive(ControlRef, DragReference, DataBrowserItemID);
    static pascal void dragged(ControlRef, DragReference, OSStatus);
    void addColumn(size_t i, UInt32 at);
    void refill();
    std::vector<std::string> whichRows() const;   // what each row is about, a second time with a number
    void later();
    int rowAt(Point p) const;
    bool turned() const;
    int rowOf(DataBrowserItemID item) const;
    DataBrowserItemID itemOf(int row) const;

    std::vector<Column> m_columns;
    const std::vector<Column> m_made;
    bool m_none = false;
    std::string m_about;
    int room() const;   // for rows, in points
    int m_count = 0, m_from = 0, m_to = -1;   // rows drawn that hadn't come
    mutable int m_selected = -1;   // -1: not counted
    bool m_pending = false, m_quiet = false;
    std::vector<ImageKey> m_pictures;   // the ones drawn last that hadn't come
    std::string m_sort, m_typed;
    std::set<std::string> m_kept;       // selected in a list that is being replaced
    bool m_ascending = true;
    UInt32 m_typedTick = 0;
    base::Lifetime m_life;
};

} // namespace loom::macos9
