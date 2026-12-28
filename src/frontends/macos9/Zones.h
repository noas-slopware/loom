// Every zone with its outputs; below the list, the controls of the one selected.
#pragma once

#include "Controls.h"
#include "Table.h"

namespace loom::macos9 {

class ZonesWindow : public Window {
public:
    explicit ZonesWindow(Rect where);

    void layout() override;

private:
    void refresh();
    void showControls();
    void step(const char *dir);
    std::string withoutLimits() const;   // the endpoint of the selected zone, if it has none and could
    Table *m_table;
    BevelButton *m_play, *m_less, *m_more;
    Label *m_name, *m_level;
    Slider *m_volume;
    CheckBox *m_mute;
    Button *m_pauseAll, *m_setLimits;
    Label *m_limits;
    Json m_row = Json::object(), m_rows = Json::array();
    bool m_suggest = false;
    base::Lifetime m_life;
};

} // namespace loom::macos9
