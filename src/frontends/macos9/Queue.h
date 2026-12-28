// The queue of the zone chosen now, with Roon Radio.
#pragma once

#include "Controls.h"
#include "Table.h"

namespace loom::macos9 {

// The Core makes Roon Radio's suggestions while anybody wants them. Every true is followed by a false.
void wantSuggestions(bool on);
// Why a pick of Roon Radio was not wanted. No answer is fine too.
void showParts(const std::string &id);   // of a recording that is one row in the queue
void thumbDown(const std::string &id, const std::string &title);
void askWhy(const std::string &id, const std::string &title);

class QueueWindow : public Window {
public:
    explicit QueueWindow(Rect where);

    void layout() override;
    void background() override;
    bool can(Command c) const override { return c == Command::Columns || (c == Command::Clear && !m_table->selection().empty()); }
    void run(Command c) override;
    bool otherKey(char c) override;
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
