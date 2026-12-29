#include "Player.h"

#include "App.h"
#include "Text.h"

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

const int kArt = 120, kWidth = 460, kShut = 172, kOpen = 384, kLeft = 146;
const Rect kArtBox = box(12, 12, kArt, kArt);
const Rect kLight = box(kLeft, 148, 9, 9);
const Rect kSpeaker = box(274, 104, 20, 16);
const Rect kTriangle = box(12, 146, 12, 12);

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

// ---- the display

Display::~Display()
{
    if (m_world)
        DisposeGWorld(m_world);
}

void Display::set(const std::string &title, const std::string &artist, const std::string &album, int length, bool seeks)
{
    if (title == m_title && artist == m_artist && album == m_album && length == m_length && seeks == m_seeks)
        return;
    m_title = title;
    m_artist = artist;
    m_album = album;
    m_length = length;
    m_seeks = seeks;
    draw();
}

void Display::setSecond(int s)
{
    if (m_dragging || std::exchange(m_second, s) == s)
        return;
    draw();
}

Rect Display::bar() const { return rect(50, heightOf(frame) - 20, widthOf(frame) - 50, heightOf(frame) - 11); }

void Display::picture()
{
    const Rect all = box(0, 0, widthOf(frame), heightOf(frame));
    // Darker at the top, where the window's edge would throw a shadow into it.
    const int h = heightOf(all);
    const RgnHandle glass = NewRgn(), before = NewRgn();
    GetClip(before);
    OpenRgn();
    FrameRoundRect(&all, 14, 14);
    CloseRgn(glass);
    SetClip(glass);
    for (int y = 0; y < h; ++y) {
        const int up = std::max(0, 6 - y) * 0x0900, down = y * 0x1000 / h;
        const RGBColor c = {UInt16(0xDC00 - up + down), UInt16(0xE200 - up + down), UInt16(0xCA00 - up + down)};
        RGBForeColor(&c);
        MoveTo(0, short(y));
        LineTo(all.right, short(y));
    }
    SetClip(before);
    DisposeRgn(before);
    DisposeRgn(glass);
    const bool live = window.active();
    const RGBColor edge = {0x5555, 0x5A5A, 0x4A4A}, ink = {0x2222, 0x2626, 0x1818}, soft = {0x5555, 0x5B5B, 0x4545}, played = {0x8080, 0x8C8C, 0x6A6A}, pale = {0x7777, 0x7C7C, 0x6A6A};
    RGBForeColor(&edge);
    FrameRoundRect(&all, 14, 14);
    const int right = all.right - 10;
    RGBForeColor(live ? &ink : &pale);
    drawText(m_title, rect(10, 7, right, 25), kThemeEmphasizedSystemFont, teCenter);
    RGBForeColor(live ? &soft : &pale);
    drawText(m_artist, rect(10, 26, right, 41), kThemeViewsFont, teCenter);
    drawText(m_album, rect(10, 41, right, 56), kThemeViewsFont, teCenter);
    if (m_length > 0) {
        const int second = std::clamp(m_second, 0, m_length);
        const Rect b = bar(), times = inset(b, 0, -3);
        drawText(clock(second), rect(8, times.top, b.left - 6, times.bottom), kThemeSmallSystemFont, teFlushRight);
        drawText("-" + clock(m_length - second), rect(b.right + 6, times.top, right + 2, times.bottom), kThemeSmallSystemFont);
        const Rect line = inset(b, 0, 2);
        const int x = b.left + int(int64_t(widthOf(b) - 1) * second / m_length);
        RGBForeColor(&played);
        const Rect done = rect(line.left, line.top, x, line.bottom);
        PaintRect(&done);
        RGBForeColor(live ? &soft : &pale);
        FrameRect(&line);
        if (m_seeks) {   // a small diamond
            RGBForeColor(live ? &ink : &pale);
            const int y = (b.top + b.bottom) / 2;
            for (int i = -4; i <= 4; ++i) {
                const int w = 4 - std::abs(i);
                MoveTo(short(x - w), short(y + i));
                LineTo(short(x + w), short(y + i));
            }
        }
    }
    ForeColor(blackColor);
}

void Display::paint()
{
    const Rect all = box(0, 0, widthOf(frame), heightOf(frame));
    if (!m_world || !EqualRect(&all, &m_size)) {
        if (m_world)
            DisposeGWorld(std::exchange(m_world, nullptr));
        m_size = all;
        if (NewGWorld(&m_world, 32, &all, nullptr, nullptr, useTempMem) != noErr && NewGWorld(&m_world, 32, &all, nullptr, nullptr, 0) != noErr)
            m_world = nullptr;
    }
    if (!m_world || !LockPixels(GetGWorldPixMap(m_world)))
        return;
    {
        const Port port(m_world);
        ForeColor(blackColor);
        const RGBColor ground = {0xDDDD, 0xDDDD, 0xDDDD};   // the window's own, for the corners
        RGBBackColor(&ground);
        EraseRect(&all);
        BackColor(whiteColor);
        picture();
    }
    ForeColor(blackColor);
    BackColor(whiteColor);
    CGrafPtr port;
    GetPort(&port);
    CopyBits(GetPortBitMapForCopyBits(m_world), GetPortBitMapForCopyBits(port), &all, &frame, srcCopy, nullptr);
    UnlockPixels(GetGWorldPixMap(m_world));
}

bool Display::click(const EventRecord &, Point p)
{
    Rect b = bar();
    OffsetRect(&b, frame.left, frame.top);
    const Rect near = inset(b, -5, -5);
    if (!PtInRect(p, &near)) {
        if (!App::get().zone().empty())
            App::get().showNowPlaying();
        return true;
    }
    if (!m_seeks || m_length <= 0)
        return true;
    m_dragging = true;
    do {
        GetMouse(&p);
        const int s = std::clamp(int(int64_t(p.h - b.left) * m_length / std::max(1, widthOf(b) - 1)), 0, m_length);
        if (std::exchange(m_second, s) != s)
            draw();
    } while (WaitMouseUp());
    m_dragging = false;
    m_seek(m_second);
    return true;
}

// ---- the window

PlayerWindow::PlayerWindow(Point where) : Window(Kind::Fixed, "Player", box(where.h, where.v, kWidth, App::get().prefs.value("playerLyrics", true) != Json(false) ? kOpen : kShut))
{
    m_open = heightOf(size()) > kShut;
    m_display = add<Display>([](int s) { App::get().backend.call("seek", Json{{"seconds", s}, {"zone", jstr(App::get().zone(), "id")}}); });
    m_path = add<Label>(kThemeSmallSystemFont);
    m_modes = add<Label>(kThemeSmallSystemFont, teFlushRight);
    m_words = add<Label>(kThemeSmallEmphasizedSystemFont);
    m_words->set("Lyrics");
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
    m_lyrics = add<LyricsView>();
    m_lyrics->show(m_open);
    m_display->help = "What this zone plays. Drag in the bar to move to another place in the track, click the title for more about it.";
    m_previous->help = "Goes back to the start of the track, or to the track before it.";
    m_volume->help = "Sets how loud this zone plays.";
    m_zone->help = "Choose the zone that you want to control.";
    Backend &b = App::get().backend;
    b.changed.connect(m_life, [this](const std::set<std::string> &names) {
        if (names.contains("zones") || names.contains("currentZone") || names.contains("nowPlaying") || names.contains("signalPath") || names.contains("zoneSettings"))
            refresh();
    });
    b.state.positionChanged.connect(m_life, [this] { m_display->setSecond(int(App::get().backend.state.position())); });
    Images::get().arrived.connect(m_life, [this](const ImageKey &key) {
        if (key == ImageKey{m_image, kArt}) {
            const Rect around = inset(kArtBox, -1, -1);
            InvalWindowRect(ref(), &around);
        }
    });
    refresh();
}

// The lyrics come out below the controls. Where there is no room for them the window moves up.
void PlayerWindow::drawer(bool open)
{
    m_open = open;
    App::get().prefs.setValue("playerLyrics", open);
    BitMap screen;
    GetQDGlobalsScreenBits(&screen);
    Rect at;
    GetWindowBounds(ref(), kWindowContentRgn, &at);
    const int lowest = screen.bounds.bottom - 26, highest = GetMBarHeight() + 24, height = std::min(open ? kOpen : kShut, lowest - highest);
    if (at.top + height > lowest)
        MoveWindow(ref(), at.left, short(std::max(highest, lowest - height)), false);
    SizeWindow(ref(), kWidth, short(height), true);
    m_lyrics->show(open);
    layout();
    const Rect all = size();
    InvalWindowRect(ref(), &all);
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
    const int length = int(jdouble(playing, "length"));
    m_display->set(!title.empty() ? title : zone.empty() ? "No zone selected" : "Nothing playing", jstr(playing, "artist"), jstr(playing, "album"), length, length > 0 && jbool(zone, "canSeek"));
    m_display->setSecond(int(App::get().backend.state.position()));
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
    if (const std::string tone = title.empty() || jstr(path, "tone") == "off" ? "" : jstr(path, "tone"); std::exchange(m_tone, tone) != tone) {
        const Rect around = inset(kLight, -1, -1);
        InvalWindowRect(ref(), &around);
    }
    m_previous->enable(jbool(zone, "canPrevious"));
    m_next->enable(jbool(zone, "canNext") || jbool(zone, "canSkip"));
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
}

void PlayerWindow::layout()
{
    const int right = size().right - 12;
    m_display->place(rect(kLeft, 12, right, 94));
    m_previous->place(box(kLeft, 102, 34, 30));
    m_play->place(box(kLeft + 36, 102, 42, 30));
    m_next->place(box(kLeft + 80, 102, 34, 30));
    m_volume->place(rect(kSpeaker.right + 4, 104, right, 120));
    m_modes->place(rect(kSpeaker.left, 121, right, 135));
    m_path->place(rect(kLeft + 14, 146, kLeft + 120, 160));
    m_zone->place(rect(kSpeaker.left, 143, right, 163));
    m_words->place(rect(28, 145, 130, 160));
    m_lyrics->place(rect(14, kShut, right - 2, size().bottom - 14));
}

void PlayerWindow::background()
{
    Window::background();
    drawCover({m_image, kArt}, kArtBox);
    const ThemeDrawState state = active() ? kThemeStateActive : kThemeStateInactive;
    const ThemeButtonDrawInfo info = {state, ThemeButtonValue(m_open ? kThemeDisclosureDown : kThemeDisclosureRight), kThemeAdornmentNone};
    DrawThemeButton(&kTriangle, kThemeDisclosureButton, &info, nullptr, nullptr, nullptr, 0);
    if (m_open)
        DrawThemeListBoxFrame(&m_lyrics->frame, state);
    if (!m_tone.empty()) {
        const RGBColor colour = lightColour(m_tone);
        RGBForeColor(&colour);
        PaintOval(&kLight);
        ForeColor(blackColor);
        FrameOval(&kLight);
    }
    // A loudspeaker; no sound comes out of a muted one.
    ForeColor(blackColor);
    const int x = kSpeaker.left + 2, y = kSpeaker.top + 4;
    const Rect body = box(x, y + 1, 4, 6);
    PaintRect(&body);
    for (int i = 0; i < 4; ++i) {
        MoveTo(short(x + 4 + i), short(y - i));
        LineTo(short(x + 4 + i), short(y + 7 + i));
    }
    if (m_muted) {
        MoveTo(short(x + 10), short(y + 1));
        LineTo(short(x + 15), short(y + 6));
        MoveTo(short(x + 15), short(y + 1));
        LineTo(short(x + 10), short(y + 6));
    } else {
        for (const int far : {0, 3}) {
            MoveTo(short(x + 10 + far), short(far ? y : y + 2));
            LineTo(short(x + 10 + far), short(far ? y + 7 : y + 5));
        }
    }
}

// The cover opens Now Playing, the triangle the lyrics, the light the signal path, the loudspeaker mutes.
bool PlayerWindow::click(Point p)
{
    const Rect path = rect(kLeft, 144, kLeft + 120, 160), words = rect(8, 142, 134, 164);
    if (PtInRect(p, &kArtBox) && !App::get().zone().empty())
        App::get().showNowPlaying();
    else if (PtInRect(p, &words))
        drawer(!m_open);
    else if (PtInRect(p, &path) && !m_tone.empty())
        App::get().showInfo("signalPath");
    else if (PtInRect(p, &kSpeaker) && !m_output.empty())
        App::get().mute();
    else
        return false;
    return true;
}

} // namespace loom::macos9
