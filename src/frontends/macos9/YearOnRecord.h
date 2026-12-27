// Year On Record, Roon's yearly recap: one page at a time, and a last one to share from.
#pragma once

#include "Controls.h"
#include "Page.h"

namespace loom::macos9 {

bool yearOnRecordOffered();

class YearWindow : public Window {
public:
    explicit YearWindow(const Rect &where);
    ~YearWindow() override;
    void layout() override;
    void background() override;
    bool otherKey(char c) override;

private:
    void refresh();
    void turn(int by);
    std::vector<Block> blocks() const;

    Page *m_page;
    Button *m_back, *m_next, *m_share, *m_music;
    Label *m_where;
    int m_at = 0;
    bool m_started = false, m_last = false;   // the music; the last page is on screen
    base::Lifetime m_life;
};

} // namespace loom::macos9
