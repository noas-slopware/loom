#include "Lyrics.h"

#include "App.h"
#include "Page.h"
#include "Text.h"

#include "base/Strings.h"

#include <algorithm>
#include <optional>

namespace loom::macos9 {

using base::jbool;
using base::jstr;

namespace {
const int kRowHeight = 20, kGap = 7, kSide = 16;
const int64_t kReading = 6000;   // ms
const RGBColor kSung = {0x9999, 0x9999, 0x9999}, kComing = {0x5555, 0x5555, 0x5555}, kNow = {0x3333, 0x3333, 0x9999}, kSmall = {0x7777, 0x7777, 0x7777};
}

LyricsView::LyricsView(Window &w) : Scroller(w)
{
    lineHeight = kRowHeight + kGap;
    help = "The words of the track, with the music. Click a line to go there.";
    m_next.setSingleShot(true);
    m_next.setCallback([this] { follow(); });
    Backend &b = Backend::get();
    b.state.lyricsDataChanged.connect(m_life, [this](const std::string &, const std::string &, const std::string &) { read(); });
    b.state.positionChanged.connect(m_life, [this] { follow(); });
    b.changed.connect(m_life, [this](const std::set<std::string> &names) {
        if (names.contains("lyricsCredit"))
            arrange();
    });
    read();
}

void LyricsView::read()
{
    const daemon2::DaemonState &s = Backend::get().state;
    m_lines = client2::parseLrc(s.lastLyricsLrc());
    if (m_lines.empty())
        for (const std::string &l : base::split(s.lastLyricsPlain(), '\n'))
            m_lines.push_back({-1, base::trimmed(l)});
    while (!m_lines.empty() && m_lines.back().text.empty())
        m_lines.pop_back();
    m_now = -1;
    m_looked = 0;
    arrange();
    scrollTo(0);
    changed.emit();
    follow();
}

void LyricsView::arrange()
{
    m_laid.clear();
    m_credit.clear();
    m_width = widthOf(inner());
    m_height = 0;
    if (m_width <= 2 * kSide || m_lines.empty()) {
        contentChanged();
        return;
    }
    const Port port(window.port());
    const bool timed = m_lines.front().time >= 0 || m_lines.back().time >= 0;
    // Room above the first and below the last line, so that those get to the middle too.
    int y = timed ? std::max(12, heightOf(frame) / 2 - kRowHeight) : 12;
    for (const client2::LyricLine &l : m_lines) {
        Line line{l.time, {}, y, 0};
        if (l.text.empty()) {
            line.rows.push_back(timed ? "♪" : "");
        } else if (const Larger larger; textWidth(l.text, kThemeEmphasizedSystemFont) <= m_width - 2 * kSide) {
            line.rows.push_back(l.text);   // most of them
        } else {
            std::vector<Piece> pieces;
            int script = 0;
            bool cut = false;
            // As wide as the sung line will be: nothing moves when its turn comes.
            wrapText({{l.text}}, m_width - 2 * kSide, 0, pieces, script, cut, kThemeEmphasizedSystemFont);
            for (Piece &p : pieces) {
                if (size_t(p.line) >= line.rows.size())
                    line.rows.resize(size_t(p.line) + 1);
                line.rows[size_t(p.line)] += p.text;
            }
        }
        line.height = int(line.rows.size()) * kRowHeight;
        y += line.height + kGap;
        m_laid.push_back(std::move(line));
    }
    const Json &by = Backend::get().prop("lyricsCredit");
    if (const std::string who = jstr(by, "author"); !who.empty()) {
        m_credit = "Written by " + who + (jstr(by, "publisher").empty() ? "" : " (" + jstr(by, "publisher") + ")");
        y += 34;
    }
    m_height = y + (timed ? std::max(8, heightOf(frame) / 2 - kRowHeight - (m_credit.empty() ? 0 : 34)) : 8);
    contentChanged();
}

void LyricsView::placed()
{
    if (shown() && (widthOf(inner()) != m_width || !m_height)) {
        arrange();
        Scroller::placed();
        m_now = -1;
        follow();
        return;
    }
    Scroller::placed();
    if (shown())
        follow();
    else
        m_next.stop();
}

// The line that is on now, and a call when the next one is: nothing runs between two lines.
void LyricsView::follow()
{
    m_next.stop();
    if (!shown() || m_laid.empty() || m_lines.back().time < 0)
        return;
    const daemon2::DaemonState &s = Backend::get().state;
    const double at = s.position() + 0.15;   // the eye wants it a little before the voice
    const int line = client2::lyricIndexAt(m_lines, at);
    if (s.playing() && !IsWindowCollapsed(window.ref()))
        for (size_t i = size_t(std::max(0, line + 1)); i < m_lines.size(); ++i)
            if (m_lines[i].time > at) {
                m_next.start(std::clamp(int((m_lines[i].time - at) * 1000) + 5, 5, 600000));
                break;
            }
    if (line == m_now)
        return;
    const int before = std::exchange(m_now, line);
    if (base::Loop::nowMs() - m_looked > kReading)
        centre();
    // After a jump the lines between change their colour too.
    const Line &first = m_laid[size_t(std::max(0, std::min(before, line)))], &last = m_laid[size_t(std::max(before, line))];
    redrawContent(first.top, last.top + last.height);
}

void LyricsView::centre()
{
    if (m_now < 0)
        return scrollTo(0);
    const Line &l = m_laid[size_t(m_now)];
    scrollTo(l.top + l.height / 2 - heightOf(frame) / 2);
}

void LyricsView::paintContent(const Rect &r, int top, int bottom)
{
    if (m_laid.empty()) {
        const Rect all = inner();
        drawMessage(App::get().zone().empty() || jstr(base::jget(App::get().zone(), "nowPlaying"), "title").empty() ? "Nothing is playing." : "No lyrics for this track.",
                    box(all.left + 8, all.top + heightOf(all) / 2 - 8, widthOf(all) - 16, 16));
        return;
    }
    const bool timed = m_lines.back().time >= 0;
    for (size_t i = 0; i < m_laid.size(); ++i) {
        const Line &l = m_laid[i];
        if (l.top + l.height < top || l.top > bottom)
            continue;
        const bool now = int(i) == m_now;
        RGBForeColor(!timed ? &kComing : now ? &kNow : int(i) < m_now ? &kSung : &kComing);
        const std::optional<Larger> larger = now ? std::optional<Larger>(std::in_place) : std::nullopt;
        for (size_t k = 0; k < l.rows.size(); ++k)
            drawText(l.rows[k], box(r.left + 4, r.top + l.top + int(k) * kRowHeight, widthOf(r) - 8, kRowHeight), now ? kThemeEmphasizedSystemFont : timed ? kThemeSystemFont : kThemeViewsFont, teCenter);
    }
    if (!m_credit.empty()) {
        const int y = m_laid.back().top + m_laid.back().height + 12;
        RGBForeColor(&kSmall);
        drawText(m_credit, box(r.left + 4, r.top + y, widthOf(r) - 8, 14), kThemeSmallSystemFont, teCenter);
        drawText("Lyrics Licensed & Provided by LyricFind", box(r.left + 4, r.top + y + 14, widthOf(r) - 8, 14), kThemeSmallSystemFont, teCenter);
    }
    ForeColor(blackColor);
}

int LyricsView::at(int y) const
{
    for (size_t i = 0; i < m_laid.size(); ++i)
        if (y >= m_laid[i].top - kGap / 2 && y < m_laid[i].top + m_laid[i].height + kGap / 2)
            return int(i);
    return -1;
}

bool LyricsView::click(const EventRecord &e, Point p)
{
    const int was = offset();
    const bool taken = Scroller::click(e, p);
    if (offset() != was)
        m_looked = base::Loop::nowMs();
    return taken;
}

bool LyricsView::key(const EventRecord &e, char c)
{
    const int was = offset();
    const bool taken = Scroller::key(e, c);
    if (offset() != was)
        m_looked = base::Loop::nowMs();
    return taken;
}

bool LyricsView::clickContent(const EventRecord &, Point p)
{
    const Json zone = App::get().zone();
    if (const int i = at(p.v); i >= 0 && m_lines[size_t(i)].time >= 0 && jbool(zone, "canSeek")) {
        m_looked = 0;
        Backend::get().call("seek", Json{{"seconds", int(m_lines[size_t(i)].time)}, {"zone", jstr(zone, "id")}});
    }
    return true;
}

} // namespace loom::macos9
