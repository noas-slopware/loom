#include "Player.h"

#include "App.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace loom::macos9 {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;

namespace {

const int kArt = 80;
const Rect kArtBox = box(12, 12, kArt, kArt);

std::string clock(int s)
{
    s = std::max(0, s);
    return s >= 3600 ? std::format("{}:{:02}:{:02}", s / 3600, s / 60 % 60, s % 60) : std::format("{}:{:02}", s / 60, s % 60);
}

} // namespace

PlayerWindow::PlayerWindow(Point where) : Window(Kind::Fixed, "Player", box(where.h, where.v, 420, 136))
{
    m_title = add<Label>(kThemeEmphasizedSystemFont);
    m_artist = add<Label>(kThemeViewsFont);
    m_album = add<Label>(kThemeViewsFont);
    m_now = add<Label>(kThemeSmallSystemFont, teFlushRight);
    m_left = add<Label>(kThemeSmallSystemFont);
    m_seek = add<Slider>([this](int s) { App::get().backend.call("seek", Json{{"seconds", s}, {"zone", jstr(App::get().zone(), "id")}}); tick(); },
                         [this](int s) { m_now->set(clock(s)); });
    m_previous = add<BevelButton>(Glyph::Previous, [] { App::get().backend.call("previous"); });
    m_play = add<BevelButton>(Glyph::Play, [] { App::get().playPause(); });
    m_next = add<BevelButton>(Glyph::Next, [] { App::get().backend.call("next"); });
    m_volume = add<Slider>([this](int v) {
        App::get().backend.call("volume", Json{{"output", m_output}, {"value", v}, {"zone", jstr(App::get().zone(), "id")}});
    });
    m_zone = add<PopUp>([this](int i) {
        if (i >= 0 && i < int(m_zoneIds.size()))
            App::get().backend.selectZone(m_zoneIds[size_t(i)]);
    });
    m_seek->help = "Drag this to move to another place in the track.";
    m_previous->help = "Goes back to the start of the track, or to the track before it.";
    m_play->help = "Plays or pauses the music in this zone.";
    m_next->help = "Goes to the next track in the queue.";
    m_volume->help = "Sets how loud this zone plays.";
    m_zone->help = "Choose the zone that you want to control.";
    Backend &b = App::get().backend;
    b.changed.connect(m_life, [this](const std::set<std::string> &names) {
        if (names.contains("zones") || names.contains("currentZone") || names.contains("nowPlaying"))
            refresh();
    });
    b.state.positionChanged.connect(m_life, [this] { tick(); });
    Images::get().arrived.connect(m_life, [this](const ImageKey &key) {
        if (key == ImageKey{m_image, kArt})
            InvalWindowRect(ref(), &kArtBox);
    });
    refresh();
}

void PlayerWindow::refresh()
{
    const Json zone = App::get().zone(), playing = jget(zone, "nowPlaying");
    std::vector<std::string> names;
    int current = -1;
    m_zoneIds.clear();
    if (const Json &zones = App::get().backend.prop("zones"); zones.is_array())
        for (const Json &z : zones) {
            if (jstr(z, "id") == jstr(zone, "id"))
                current = int(names.size());
            m_zoneIds.push_back(jstr(z, "id"));
            names.push_back(jstr(z, "name"));
        }
    m_zone->set(names, current);
    const std::string title = jstr(playing, "title");
    m_title->set(!title.empty() ? title : zone.empty() ? "No zone selected" : "Nothing playing");
    m_artist->set(jstr(playing, "artist"));
    m_album->set(jstr(playing, "album"));
    const bool plays = jstr(zone, "state") == "playing" || jstr(zone, "state") == "loading";
    m_play->setGlyph(plays ? Glyph::Pause : Glyph::Play);
    m_play->enable(plays ? jbool(zone, "canPause") || !zone.contains("canPause") : jbool(zone, "canPlay"));
    m_previous->enable(jbool(zone, "canPrevious"));
    m_next->enable(jbool(zone, "canNext") || jbool(zone, "canSkip"));
    m_length = int(jdouble(playing, "length"));
    m_seek->range(0, m_length);
    m_seek->enable(m_length > 0 && jbool(zone, "canSeek"));
    m_output.clear();
    if (const Json &outputs = jget(zone, "outputs"); outputs.is_array())
        for (const Json &o : outputs)
            if (jbool(o, "hasVolume") && m_output.empty()) {
                m_output = jstr(o, "id");
                m_volume->range(int(jdouble(o, "min")), int(jdouble(o, "max")));
                m_volume->setValue(int(std::lround(jdouble(o, "volume"))));
            }
    m_volume->enable(!m_output.empty());
    if (const std::string image = jstr(playing, "image"); image != m_image) {
        m_image = image;
        Images::get().want(this, image.empty() ? std::vector<ImageKey>() : std::vector<ImageKey>{{image, kArt}});
        InvalWindowRect(ref(), &kArtBox);
    }
    m_second = -1;
    tick();
}

void PlayerWindow::tick()
{
    const int s = m_length ? std::min(m_length, int(App::get().backend.state.position())) : 0;
    if (s == m_second || m_seek->dragging())
        return;
    m_second = s;
    m_seek->setValue(s);
    m_now->set(m_length ? clock(s) : "");
    m_left->set(m_length ? "-" + clock(m_length - s) : "");
}

void PlayerWindow::layout()
{
    const int left = 104, right = size().right - 12;
    m_title->place(rect(left, 10, right, 26));
    m_artist->place(rect(left, 27, right, 42));
    m_album->place(rect(left, 42, right, 57));
    m_now->place(box(left, 66, 40, 14));
    m_seek->place(rect(left + 46, 64, right - 46, 80));
    m_left->place(rect(right - 40, 66, right, 80));
    m_previous->place(box(12, 102, 26, 24));
    m_play->place(box(40, 102, 26, 24));
    m_next->place(box(68, 102, 26, 24));
    m_volume->place(box(left + 24, 106, 110, 16));
    m_zone->place(rect(left + 146, 104, right, 124));
}

void PlayerWindow::background()
{
    Window::background();
    const Rect edge = inset(kArtBox, -1, -1);
    ForeColor(blackColor);
    FrameRect(&edge);
    if (m_image.empty() || !Images::get().draw({m_image, kArt}, kArtBox)) {
        const RGBColor grey = {0xDDDD, 0xDDDD, 0xDDDD};
        RGBForeColor(&grey);
        PaintRect(&kArtBox);
        ForeColor(blackColor);
    }
    // A loudspeaker.
    ForeColor(blackColor);
    const Rect body = box(108, 111, 4, 6);
    PaintRect(&body);
    for (int i = 0; i < 4; ++i) {
        MoveTo(short(112 + i), short(110 - i));
        LineTo(short(112 + i), short(117 + i));
    }
    for (const int x : {118, 121}) {
        MoveTo(short(x), short(x == 118 ? 112 : 110));
        LineTo(short(x), short(x == 118 ? 115 : 117));
    }
}


} // namespace loom::macos9
