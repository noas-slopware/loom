// The queue of the zone chosen now, with Roon Radio.
#pragma once

#include "Controls.h"
#include "Table.h"

namespace loom::macos9 {

class QueueWindow : public Window {
public:
    explicit QueueWindow(Rect where);

    void layout() override;
    void background() override;
    bool can(Command c) const override { return c == Command::Delete && !m_table->selection().empty(); }
    void run(Command c) override;
    Entries menu();   // of the button in its header
    Chosen chosen() const override;

private:
    void refresh();
    int m_current = -1;
    Label *m_head, *m_radioText;
    Button *m_clear, *m_more;
    Table *m_table;
    CheckBox *m_radio;
    base::Lifetime m_life;
};

} // namespace loom::macos9
