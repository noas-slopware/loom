// What plays now and the controls for it, in a small window; a triangle opens the lyrics below them.
#pragma once

#include "Controls.h"
#include "Images.h"
#include "Lyrics.h"

namespace loom::macos9 {

// The player's display: what plays, and how far it is. Drag in its bar to go somewhere else.
class Display : public View {
public:
    Display(Window &w, std::function<void(int)> seek) : View(w), m_seek(std::move(seek)) {}
    ~Display() override;

    void set(const std::string &title, const std::string &artist, const std::string &album, int length, bool seeks);
    void setSecond(int s);
    void paint() override;
    bool click(const EventRecord &e, Point p) override;
    void activated(bool) override { draw(); }

private:
    Rect bar() const;   // from the view's top left
    void picture();

    std::string m_title, m_artist, m_album;
    int m_length = 0, m_second = -1;
    bool m_seeks = false, m_dragging = false;
    GWorldPtr m_world = nullptr;   // drawn there first, so that the time doesn't flicker
    Rect m_size{};
    std::function<void(int)> m_seek;
};

class PlayerWindow : public Window {
public:
    explicit PlayerWindow(Point where);

    void layout() override;
    void background() override;
    bool click(Point p) override;

private:
    void refresh();
    void drawer(bool open);
    std::string m_image;
    std::vector<std::string> m_zoneIds;
    std::string m_output, m_tone;
    bool m_stops = false, m_skips = false, m_muted = false, m_open = false;
    Display *m_display;
    BevelButton *m_previous, *m_play, *m_next;
    Label *m_path, *m_modes, *m_words;
    Slider *m_volume;
    PopUp *m_zone;
    LyricsView *m_lyrics;
    base::Lifetime m_life;
};

} // namespace loom::macos9
