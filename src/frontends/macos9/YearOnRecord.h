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
    Button *m_back, *m_next, *m_share;
    Label *m_where;
    int m_at = 0;
    base::Lifetime m_life;
};

} // namespace loom::macos9
