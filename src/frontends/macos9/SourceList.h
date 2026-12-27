// The places on the left of a browser window, as a tree.
#pragma once

#include "Icons.h"
#include "Scroller.h"

#include <functional>
#include <string>
#include <vector>

namespace loom::macos9 {

struct Source {
    std::string id, title;   // no id: a heading that opens and closes what follows on the next level
    Icon icon = Icon::Playlist;
    int level = 1;
    Json args = Json::object();
    bool operator==(const Source &) const = default;
};

class SourceList : public Scroller {
public:
    explicit SourceList(Window &w);
    void set(std::vector<Source> items);
    void mark(const std::string &id);   // the place shown now
    std::function<void(const Source &, bool newWindow)> open;

    bool key(const EventRecord &e, char c) override;

protected:
    int contentHeight() const override;
    void paintContent(const Rect &r, int top, int bottom) override;
    bool clickContent(const EventRecord &e, Point p) override;

private:
    void arrange();
    std::vector<Source> m_items;
    std::vector<size_t> m_rows;             // what is seen
    std::vector<std::string> m_closed;
    std::string m_current;
};

} // namespace loom::macos9
