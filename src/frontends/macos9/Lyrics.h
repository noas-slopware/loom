// The playing track's lyrics, line by line with the music: the line that is sung is large and stays in the middle.
#pragma once

#include "Scroller.h"

#include "base/Loop.h"
#include "client2/Text.h"

#include <string>
#include <vector>

namespace loom::macos9 {

class LyricsView : public Scroller {
public:
    explicit LyricsView(Window &w);

    bool any() const { return !m_lines.empty(); }
    base::Signal<> changed;   // other lyrics, or none

    void placed() override;
    bool click(const EventRecord &e, Point p) override;
    bool key(const EventRecord &e, char c) override;

protected:
    int contentHeight() const override { return m_height; }
    void paintContent(const Rect &r, int top, int bottom) override;
    bool clickContent(const EventRecord &e, Point p) override;   // goes to that line in the music

private:
    struct Line {
        double time;
        std::vector<std::string> rows;
        int top, height;
    };
    void read();
    void arrange();
    void follow();
    void centre();
    int at(int y) const;

    std::vector<client2::LyricLine> m_lines;
    std::vector<Line> m_laid;
    std::string m_credit;
    int m_height = 0, m_width = 0, m_now = -1;
    int64_t m_looked = 0;   // when somebody last scrolled: it doesn't move away from what is being read
    base::Timer m_next;     // at the start of the next line
    base::Lifetime m_life;
};

} // namespace loom::macos9
