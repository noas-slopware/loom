#include "Player.h"

#include "App.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <map>

namespace loom::macos9 {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;

namespace {

const int kArt = 80;
const Rect kArtBox = box(12, 12, kArt, kArt);
const Rect kLight = box(104, 86, 9, 9);
const Rect kSpeaker = box(106, 114, 20, 16);

// The signal path's light, in Roon's colours.
RGBColor lightColour(const std::string &tone)
{
    static const std::map<std::string, RGBColor> tones = {{"purple", {0x9999, 0x6666, 0xFFFF}}, {"blue", {0x3333, 0x99FF, 0xFFFF}}, {"green", {0x3333, 0xCCCC, 0x9999}}, {"yellow", {0xFFFF, 0xCCCC, 0x3333}}, {"red", {0xDDDD, 0x0000, 0x0000}}};
    const auto t = tones.find(tone);
    return t == tones.end() ? RGBColor{0xBBBB, 0xBBBB, 0xBBBB} : t->second;
}

// What isn't as usual: "Shuffle, Repeat One, Sleep in 20 min".
std::string modes(const Json &zone, const Json &settings)
{
    std::vector<std::string> out;
    if (const std::string mode = jstr(zone, "mode"); mode.empty() || mode == "Track") {
        if (jbool(zone, "shuffle"))
            out.push_back("Shuffle");
        if (const std::string loop = jstr(zone, "loop"); loop == "loop" || loop == "loop_one")
            out.push_back(loop == "loop" ? "Repeat" : "Repeat One");
    }
    if (jbool(zone, "sleepPendingAtTrackEnd") || jbool(settings, "sleepPendingAtTrackEnd"))
        out.push_back("Stops after this track");
    else if (jbool(settings, "sleepOn"))
        out.push_back(std::format("Sleep in {} min", jint(settings, "sleepMinutes")));
    const Json &outputs = jget(zone, "outputs");
    const auto control = [](const char *type) { return [type](const Json &o) { return jstr(o, "controlType") == type; }; };
    if (outputs.is_array() && std::ranges::any_of(outputs, control("TemporarilyUnavailable")))
        out.push_back("Volume control is unavailable");
    else if (outputs.is_array() && outputs.size() == 1 && control("Fixed")(outputs[0]))
        out.push_back("Fixed volume");
    return base::join(out, ", ");
}

std::string clock(int s)
{
    s = std::max(0, s);
    return s >= 3600 ? std::format("{}:{:02}:{:02}", s / 3600, s / 60 % 60, s % 60) : std::format("{}:{:02}", s / 60, s % 60);
}

} // namespace

PlayerWindow::PlayerWindow(Point where) : Window(Kind::Fixed, "Player", box(where.h, where.v, 420, 146))
{
    m_title = add<Label>(kThemeEmphasizedSystemFont);
    m_artist = add<Label>(kThemeViewsFont);
    m_album = add<Label>(kThemeViewsFont);
    m_now = add<Label>(kThemeSmallSystemFont, teFlushRight);
    m_left = add<Label>(kThemeSmallSystemFont);
    m_path = add<Label>(kThemeSmallSystemFont);
    m_modes = add<Label>(kThemeSmallSystemFont, teFlushRight);
    m_seek = add<Slider>([this](int s) { App::get().backend.call("seek", Json{{"seconds", s}, {"zone", jstr(App::get().zone(), "id")}}); tick(); },
                         [this](int s) { m_now->set(clock(s)); });
    m_previous = add<BevelButton>(Glyph::Previous, [] { App::get().backend.call("previous"); });
    m_play = add<BevelButton>(Glyph::Play, [this] { m_stops ? App::get().backend.call("stop") : App::get().playPause(); });
    m_next = add<BevelButton>(Glyph::Next, [this] { App::get().backend.call(m_skips ? "skip" : "next"); });
    m_volume = add<Slider>([this](int v) {
        App::get().backend.call("volume", Json{{"output", m_output}, {"value", v}, {"zone", jstr(App::get().zone(), "id")}});
    });
    m_zone = add<PopUp>([this](int i) {
        if (i >= 0 && i < int(m_zoneIds.size()))
            App::get().backend.selectZone(m_zoneIds[size_t(i)]);
    });
    m_seek->help = "Drag this to move to another place in the track.";
    m_previous->help = "Goes back to the start of the track, or to the track before it.";
    m_volume->help = "Sets how loud this zone plays.";
    m_zone->help = "Choose the zone that you want to control.";
    Backend &b = App::get().backend;
    b.changed.connect(m_life, [this](const std::set<std::string> &names) {
        if (names.contains("zones") || names.contains("currentZone") || names.contains("nowPlaying") || names.contains("signalPath") || names.contains("zoneSettings"))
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
    m_stops = plays && zone.contains("canPause") && !jbool(zone, "canPause");   // a stream: it only stops
    m_play->setGlyph(m_stops ? Glyph::Stop : plays ? Glyph::Pause : Glyph::Play);
    m_play->enable(plays || jbool(zone, "canPlay"));
    m_play->help = m_stops ? "Stops the music in this zone." : "Plays or pauses the music in this zone.";
    m_skips = !jbool(zone, "canNext") && jbool(zone, "canSkip");
    m_next->help = m_skips ? "Skips what plays." : "Goes to the next track in the queue.";
    const Json &path = App::get().backend.prop("signalPath");
    m_path->set(jstr(path, "label").empty() || title.empty() ? "" : jstr(path, "label"));
    m_modes->set(modes(zone, App::get().backend.prop("zoneSettings")));
    if (const std::string tone = title.empty() ? "" : jstr(path, "tone"); std::exchange(m_tone, tone) != tone) {
        const Rect around = inset(kLight, -1, -1);
        InvalWindowRect(ref(), &around);
    }
    m_previous->enable(jbool(zone, "canPrevious"));
    m_next->enable(jbool(zone, "canNext") || jbool(zone, "canSkip"));
    m_length = int(jdouble(playing, "length"));
    m_seek->range(0, m_length);
    m_seek->enable(m_length > 0 && jbool(zone, "canSeek"));
    m_output.clear();
    bool muted = false;
    if (const Json &outputs = jget(zone, "outputs"); outputs.is_array())
        for (const Json &o : outputs)
            if (jbool(o, "hasVolume") && m_output.empty()) {
                m_output = jstr(o, "id");
                m_volume->range(int(jdouble(o, "min")), int(jdouble(o, "max")));
                m_volume->stopAt(o.contains("softLimit") ? int(jdouble(o, "softLimit")) : INT_MAX);
                m_volume->setValue(int(std::lround(jdouble(o, "volume"))));
                muted = jbool(o, "muted");
            }
    if (std::exchange(m_muted, muted) != muted)
        InvalWindowRect(ref(), &kSpeaker);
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
    m_path->place(rect(left + 14, 84, left + 88, 98));
    m_modes->place(rect(left + 90, 84, right, 98));
    m_previous->place(box(12, 110, 26, 24));
    m_play->place(box(40, 110, 26, 24));
    m_next->place(box(68, 110, 26, 24));
    m_volume->place(box(left + 24, 114, 110, 16));
    m_zone->place(rect(left + 146, 112, right, 132));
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
    if (!m_tone.empty()) {
        const RGBColor colour = lightColour(m_tone);
        RGBForeColor(&colour);
        PaintOval(&kLight);
        ForeColor(blackColor);
        FrameOval(&kLight);
    }
    // A loudspeaker; no sound comes out of a muted one.
    ForeColor(blackColor);
    const Rect body = box(108, 119, 4, 6);
    PaintRect(&body);
    for (int i = 0; i < 4; ++i) {
        MoveTo(short(112 + i), short(118 - i));
        LineTo(short(112 + i), short(125 + i));
    }
    if (m_muted) {
        MoveTo(118, 119);
        LineTo(123, 124);
        MoveTo(123, 119);
        LineTo(118, 124);
    } else {
        for (const int x : {118, 121}) {
            MoveTo(short(x), short(x == 118 ? 120 : 118));
            LineTo(short(x), short(x == 118 ? 123 : 125));
        }
    }
}

// The cover and the title open Now Playing, the light the signal path, the loudspeaker mutes.
bool PlayerWindow::click(Point p)
{
    const Rect lines = rect(104, 10, size().right - 12, 57), path = rect(104, 84, 192, 98);
    if ((PtInRect(p, &kArtBox) || PtInRect(p, &lines)) && !App::get().zone().empty())
        App::get().showNowPlaying();
    else if (PtInRect(p, &path) && !m_tone.empty() && m_tone != "off")
        App::get().showInfo("signalPath");
    else if (PtInRect(p, &kSpeaker) && !m_output.empty())
        App::get().mute();
    else
        return false;
    return true;
}

} // namespace loom::macos9
