// What plays now and the controls for it, in a small window.
#pragma once

#include "Controls.h"
#include "Images.h"

namespace loom::macos9 {

class PlayerWindow : public Window {
public:
    explicit PlayerWindow(Point where);

    void layout() override;
    void background() override;
    bool click(Point p) override;

private:
    void refresh();
    void tick();
    std::string m_image;
    std::vector<std::string> m_zoneIds;
    std::string m_output, m_tone;
    bool m_stops = false, m_skips = false, m_muted = false;
    int m_length = 0, m_second = -1;
    BevelButton *m_previous, *m_play, *m_next;
    Label *m_title, *m_artist, *m_album, *m_now, *m_left, *m_path, *m_modes;
    Slider *m_seek, *m_volume;
    PopUp *m_zone;
    base::Lifetime m_life;
};

} // namespace loom::macos9
