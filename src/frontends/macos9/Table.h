// Rows in columns: a Data Browser whose cells are drawn here, because its own can only show Roman text.
#pragma once

#include "Controls.h"

#include <functional>
#include <string>
#include <vector>

namespace loom::macos9 {

struct Column {
    std::string title;
    int width;
    std::function<std::string(const Json &)> text;
    std::string sort = {};   // the backend's name for this order; empty: not sortable
    SInt16 just = teFlushLeft;
};

class Table : public ControlView {
public:
    Table(Window &w, std::vector<Column> columns);

    Rows rows;
    std::function<void(int, bool newWindow)> open;
    std::function<void(const std::string &)> sort;       // a title was clicked
    std::function<void()> selectionChanged;
    std::function<void(Point global)> menu;
    std::function<void(const std::string &)> jump;
    std::function<bool(const Json &)> dimmed, bold;

    std::vector<int> selection() const;
    void select(int i);
    void clearSelection();
    void reveal(int i);
    void showSort(const std::string &key, bool ascending);

    void placed() override;
    void contextual(const EventRecord &e, Point p) override;
    bool key(const EventRecord &e, char c) override;
    bool takesFocus() const override { return true; }
    bool click(const EventRecord &e, Point p) override;
    void focused(bool on) override;
    bool can(Command c) const override;
    void run(Command c) override;

private:
    static pascal OSStatus data(ControlRef, DataBrowserItemID, DataBrowserPropertyID, DataBrowserItemDataRef, Boolean set);
    static pascal Boolean less(ControlRef, DataBrowserItemID, DataBrowserItemID, DataBrowserPropertyID);
    static pascal void notify(ControlRef, DataBrowserItemID, DataBrowserItemNotification);
    static pascal void cell(ControlRef, DataBrowserItemID, DataBrowserPropertyID, DataBrowserItemState, const Rect *, SInt16, Boolean);
    void refill();
    void later();
    int rowAt(Point p) const;

    std::vector<Column> m_columns;
    int m_count = 0, m_from = 0, m_to = -1;   // rows drawn that hadn't come
    bool m_pending = false, m_quiet = false;
    std::string m_sort, m_typed;
    bool m_ascending = true;
    UInt32 m_typedTick = 0;
    base::Lifetime m_life;
};

} // namespace loom::macos9
