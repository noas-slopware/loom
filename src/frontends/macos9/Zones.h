// Every zone with its outputs; below the list, the controls of the one selected.
#pragma once

#include "Controls.h"
#include "Table.h"

namespace loom::macos9 {

class ZonesWindow : public Window {
public:
    explicit ZonesWindow(Rect where);

    void layout() override;
    bool can(Command c) const override { return c == Command::Close; }
    void run(Command c) override;

private:
    void refresh();
    void showControls();
    Table *m_table;
    BevelButton *m_play;
    Label *m_name, *m_level;
    Slider *m_volume;
    CheckBox *m_mute;
    Button *m_pauseAll;
    Json m_row = Json::object(), m_rows = Json::array();
    base::Lifetime m_life;
};

} // namespace loom::macos9
