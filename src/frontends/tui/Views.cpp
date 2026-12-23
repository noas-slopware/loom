// Drawing and per-view keys of loom-tui.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>
#include <cmath>

namespace loom::tui {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using client2::displayWidth;
using client2::formatTime;
using client2::sanitize;

namespace {

const Json kNull;

uint32_t toneColor(const std::string &tone, bool light)
{
    if (tone == "purple")
        return 0x9D88EE;
    if (tone == "blue")
        return 0x5D9CE1;
    if (tone == "green")
        return 0x57C6B9;
    if (tone == "yellow")
        return 0xE6BB72;
    if (tone == "red")
        return 0xE02954;
    // Roon's grey "off" dot: #2C2C2E at 40% on light, white at 10% on dark, over the background.
    return light ? 0xABABAC : 0x3A3A3C;
}

const char *viewTitle(View v, bool shortName)
{
    switch (v) {
    case View::NowPlaying: return shortName ? "Now" : "Now Playing";
    case View::Queue: return "Queue";
    case View::Library: return shortName ? "Lib" : "Library";
    case View::Search: return shortName ? "Find" : "Search";
    case View::Lyrics: return shortName ? "Lyr" : "Lyrics";
    case View::Muse: return "MUSE";
    case View::Browse: return "Browse";
    case View::Album: return "Album";
    case View::Artist: return "Artist";
    }
    return "";
}

std::string stateWord(const std::string &s)
{
    return s == "playing" ? "Playing" : s == "paused" ? "Paused" : s == "loading" ? "Loading" : "Stopped";
}

std::string str(const Json &row, const char *k) { return sanitize(jstr(row, k)); }

} // namespace

// --- frame -----------------------------------------------------------------------------------------

void App::render()
{
    if (m_quit)
        return;
    const int W = m_screen.cols(), H = m_screen.rows();
    m_screen.clear();
    m_hits.clear();
    m_images->beginFrame();
    const Style dim = Style{}.withFg(m_theme.dim);
    if (W < 40 || H < 10) {
        m_screen.text(0, 0, "Loom: the terminal is too small (40×10 at least).", dim);
        Term::write(m_screen.flush() + m_images->endFrame());
        return;
    }
    if (m_help)
        m_images->addOccluder({0, 0, W, H});
    drawTabs();
    const Rect content{0, 1, W, H - 4};
    if (!m_ipc.ready() || !m_store.hasSnapshot()) {
        const std::string s = m_status.empty() ? std::string("Connecting to ") + backend::daemonName(arcMode() ? backend::Kind::Arcd : backend::Kind::Loomd) + "…" : m_status;
        m_screen.text(std::max(0, (W - displayWidth(s)) / 2), H / 2 - 1, s, dim);
    } else if (!m_panels.empty()) {
        drawPanel(content);
    } else {
        switch (m_view) {
        case View::NowPlaying: drawNowPlaying(content); break;
        case View::Queue: drawQueue(content); break;
        case View::Library: drawLibrary(content); break;
        case View::Search: drawSearch(content); break;
        case View::Lyrics: drawLyrics(content); break;
        case View::Muse: drawMuse(content); break;
        case View::Browse: drawBrowse(content); break;
        case View::Album: drawAlbum({content.x, content.y + 1, content.w, content.h - 1}); break;
        case View::Artist: drawArtist({content.x, content.y + 1, content.w, content.h - 1}); break;
        }
    }
    if (m_panels.empty()) {
        drawSelectionBar(content);
        drawQueueBar(content);
    }
    drawPlayer();
    if (!m_menu.empty())
        drawMenu();
    if (m_prompt.active)
        drawPrompt();
    if (m_help)
        drawHelp();
    std::string out = m_screen.flush();
    out += m_images->endFrame();
    if (!out.empty())
        Term::write(out);
    armTick();
    armLyricTimer();
}

void App::drawCover(const Rect &r, const std::string &key, int size)
{
    if (r.w <= 0 || r.h <= 0)
        return;
    if (!key.empty() && m_images->draw(m_screen, r, art(key, size)))
        return;
    const Style st = Style{}.withBg(m_theme.cover).withFg(m_theme.dim);
    m_screen.fill(r, st);
    m_screen.text(r.x + r.w / 2, r.y + r.h / 2, "♪", st, 1);
}

void App::listRow(const Rect &row, bool selected, ListState &st, int index, std::function<void()> activate, std::function<void()> menu)
{
    if (selected)
        m_screen.fill(row, Style{}.withBg(m_theme.selBg));
    m_hits.push_back({row, [this, &st, index, activate, menu](const InputEvent &e) {
                          if (e.button == 2) {   // right click: Roon's item menu
                              st.sel = index;
                              if (menu)
                                  menu();
                              else
                                  menuKey();
                              return;
                          }
                          if (e.button == 64 || e.button == 65) {
                              st.sel += e.button == 64 ? -3 : 3;
                              if (st.sel < 0)
                                  st.sel = 0;
                              return;
                          }
                          if (e.button != 0)
                              return;
                          const bool second = st.sel == index && m_lastClickList == &st && activate;
                          st.sel = index;
                          m_lastClickList = &st;
                          if (second) {   // last: it may pop the panel that owns `st`
                              auto fn = activate;
                              fn();
                          }
                      }});
}

void App::scrollTarget(const Rect &r, ListState &st, int count)
{
    m_hits.push_back({r, [&st, count](const InputEvent &e) {
                          if (e.button == 64)
                              st.move(-3, count);
                          else if (e.button == 65)
                              st.move(3, count);
                      }});
}

void App::drawTabs()
{
    const int W = m_screen.cols();
    const Style accent = Style{}.withFg(m_theme.accent).with(AttrBold);
    const Style dim = Style{}.withFg(m_theme.dim);
    int x = m_screen.text(0, 0, arcMode() ? " Loom ARC " : " Loom ", accent) + 1;
    const bool shortNames = W < 96;
    const View views[] = {View::NowPlaying, View::Queue, View::Library, View::Search, View::Lyrics, View::Muse, View::Browse};
    const View active = (m_view == View::Album || m_view == View::Artist) ? (m_backStack.empty() ? View::Library : m_backStack.front()) : m_view;
    for (int i = 0; i < 7; ++i) {
        const std::string label = std::to_string(i + 1) + " " + viewTitle(views[i], shortNames);
        const bool on = views[i] == active;
        const int w = displayWidth(label);
        if (x + w + 2 > W - 14)
            break;
        m_screen.text(x, 0, label, on ? Style{}.withFg(m_theme.accent).with(AttrBold | AttrUnderline) : dim);
        const View v = views[i];
        m_hits.push_back({{x, 0, w, 1}, [this, v](const InputEvent &e) {
                              if (e.button == 0)
                                  go(v);
                          }});
        x += w + 2;
    }
    // Alerts and background work (F6): a count, shown while there is something.
    const int alerts = jint(m_store.prop("alerts"), "count");
    if (alerts > 0 && W > 70) {
        const std::string a = "◌" + std::to_string(alerts);
        const int ax = W - displayWidth(str(zone(), "name")) - 12;
        if (ax > x) {
            m_screen.text(ax, 0, a, Style{}.withFg(m_theme.accent));
            m_hits.push_back({{ax, 0, displayWidth(a), 1}, [this](const InputEvent &e) {
                                  if (e.button == 0)
                                      openAlerts();
                              }});
        }
    }
    // Zone (click: zone picker); in ARC mode the output this machine plays to.
    const std::string zname = !m_ipc.ready() ? std::string() : arcMode() ? str(arcOutput(), "name") : str(zone(), "name");
    std::string label = (zname.empty() ? std::string(arcMode() ? "No output" : "No zone") : zname) + " ▾";
    label = client2::truncateCols(label, std::max(8, W - x - 2));
    const int lw = displayWidth(label);
    const int zx = W - lw - 1;
    if (zx > x) {
        m_screen.text(zx, 0, label, Style{}.with(AttrBold));
        m_hits.push_back({{zx, 0, lw, 1}, [this](const InputEvent &e) {
                              if (e.button == 0)
                                  arcMode() ? openOutputs() : openZoneList();
                          }});
    }
}

void App::drawPlayer()
{
    const int W = m_screen.cols(), H = m_screen.rows();
    const Style dim = Style{}.withFg(m_theme.dim);
    const Style accent = Style{}.withFg(m_theme.accent);
    const int yRule = H - 3, yInfo = H - 2, yBar = H - 1;
    // Rule / message / confirm / connection line.
    if (!m_confirmText.empty()) {
        m_screen.field(0, yRule, " " + m_confirmText + "  [y/N]", Style{}.withFg(m_theme.red).with(AttrBold), W);
    } else if (!m_message.empty()) {
        m_screen.field(0, yRule, " " + m_message, accent.with(AttrBold), W);
    } else if (const std::string cu = m_ipc.ready() ? comingUp() : std::string(); !cu.empty()) {
        m_screen.field(0, yRule, " " + cu, accent.with(AttrBold), W);
    } else if (!statusLine().empty() && m_ipc.ready()) {
        m_screen.field(0, yRule, " " + statusLine(), dim, W);
    } else {
        m_screen.hline(0, yRule, W, Style{}.withFg(m_theme.rule));
    }
    if (!m_ipc.ready())
        return;
    const Json &z = zone();
    const Json &np = jget(z, "nowPlaying");
    const std::string state = jstr(z, "state");
    // Transport buttons.
    int x = 1;
    auto button = [&](const std::string &glyph, std::function<void()> fn, bool enabled = true) {
        const int w = displayWidth(glyph);
        m_screen.text(x, yInfo, glyph, enabled ? Style{}.with(AttrBold) : dim);
        m_hits.push_back({{x - 1, yInfo, w + 2, 1}, [fn](const InputEvent &e) {
                              if (e.button == 0)
                                  fn();
                          }});
        x += w + 2;
    };
    button("|◀", [this] { transport("previous"); }, base::jboolOr(z, "canPrevious", true));
    button(state == "playing" ? "❚❚" : "▶", [this] { transport("playpause"); });
    button("▶|", [this] { transport("next"); }, base::jboolOr(z, "canNext", true));
    // Signal path dot.
    const Json &sp = m_store.prop("signalPath");
    if (!jstr(sp, "tone").empty() && jstr(np, "title").size()) {
        m_screen.text(x, yInfo, "●", Style{}.withFg(toneColor(jstr(sp, "tone"), m_theme.light)));
        m_hits.push_back({{x, yInfo, 1, 1}, [this](const InputEvent &e) {
                              if (e.button == 0)
                                  openSignalPath();
                          }});
        x += 2;
    }
    // Right side: heart, volume, modes.
    std::string right;
    const Json &info = m_store.prop("nowPlayingInfo");
    if (jbool(info, "favorite"))
        right += "♥  ";
    if (jbool(z, "shuffle"))
        right += "⤨ ";
    if (jstr(z, "loop") == "loop" || jstr(z, "loop") == "loop_one")
        right += jstr(z, "loop") == "loop_one" ? "↻1 " : "↻ ";
    if (jbool(z, "radio"))
        right += "radio ";
    std::string vol;
    for (const auto &out : jget(z, "outputs"))
        if (jbool(out, "hasVolume")) {
            vol = jbool(out, "muted") ? "muted" : "vol " + base::formatDouble(jdouble(out, "volume"));
            break;
        }
    right += vol;
    const int rw = displayWidth(right);
    const int rx = W - rw - 1;
    if (rw)
        m_screen.text(rx, yInfo, right, dim);
    if (!vol.empty()) {
        const int vw = displayWidth(vol);
        m_hits.push_back({{W - vw - 1, yInfo, vw, 1}, [this](const InputEvent &e) {
                              if (e.button == 64)
                                  changeVolume(2);
                              else if (e.button == 65)
                                  changeVolume(-2);
                              else if (e.button == 0)
                                  openVolumePanel();
                          }});
    }
    // Title - artist · album (a Live Radio channel or an audio input has its own lines).
    const int tw = std::max(0, rx - x - 2);
    if (jstr(z, "mode") == "Channel" && jstr(np, "title").empty()) {
        const Json &ch = jget(z, "channel");
        std::string line = str(ch, "trackTitle").empty() ? str(ch, "title") : str(ch, "trackTitle");
        line += (str(ch, "mainPerformer").empty() ? "" : " - " + str(ch, "mainPerformer")) + (str(ch, "name").empty() ? "" : "  · " + str(ch, "name"));
        m_screen.text(x, yInfo, line.empty() ? "Live Radio" : line, Style{}.with(AttrBold), tw);
    } else if (jstr(z, "mode").rfind("AudioInput", 0) == 0 && jstr(np, "title").empty()) {
        const Json &ai = jget(z, "audioInput");
        m_screen.text(x, yInfo, str(ai, "displayName") + (str(ai, "twoLine1").empty() ? "" : "  · " + str(ai, "twoLine1")), Style{}.with(AttrBold), tw);
    } else if (jstr(np, "title").empty()) {
        m_screen.text(x, yInfo, "Nothing playing", dim, tw);
    } else {
        int used = m_screen.text(x, yInfo, str(np, "title"), Style{}.with(AttrBold), tw);
        std::string rest;
        if (!jstr(np, "artist").empty())
            rest += " — " + str(np, "artist");
        if (!jstr(np, "album").empty())
            rest += " · " + str(np, "album");
        if (used < tw)
            m_screen.text(x + used, yInfo, client2::truncateCols(rest, tw - used), dim);
        m_hits.push_back({{x, yInfo, tw, 1}, [this](const InputEvent &e) {
                              if (e.button == 0)
                                  go(View::NowPlaying);
                          }});
    }
    // Progress.
    const double len = jdouble(np, "length");
    const double pos = std::min(len > 0 ? len : 1e9, m_store.position());
    const std::string t0 = " " + formatTime(pos), t1 = formatTime(len) + " ";
    m_screen.text(0, yBar, t0, dim);
    const int bx = displayWidth(t0) + 1, bw = W - bx - displayWidth(t1) - 2;
    if (bw > 4) {
        const int fill = len > 0 ? int(std::lround(std::clamp(pos / len, 0.0, 1.0) * bw)) : 0;
        const Json &wf = m_store.prop("waveform");
        const Json &pts = jget(wf, "points");
        double top = 0;
        if (jbool(wf, "available") && pts.is_array() && pts.size() >= 8)
            for (const auto &p : pts)
                top = std::max(top, p.is_number() ? p.get<double>() : 0.0);
        static const char *blocks[] = {"▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
        for (int i = 0; i < bw; ++i) {
            std::string g = i < fill ? "━" : "─";
            if (top > 0) {   // the waveform: one block per column, taller where the track is louder
                const size_t a = size_t(i) * pts.size() / size_t(bw), b = std::max(a + 1, size_t(i + 1) * pts.size() / size_t(bw));
                double v = 0;
                for (size_t j = a; j < b && j < pts.size(); ++j)
                    v = std::max(v, pts[j].is_number() ? pts[j].get<double>() : 0.0);
                g = blocks[std::clamp(int(v / top * 7.0 + 0.5), 0, 7)];
            }
            m_screen.setCell(bx + i, yBar, g, Style{}.withFg(i < fill ? m_theme.accent : m_theme.rule));
        }
        m_hits.push_back({{bx, yBar, bw, 1}, [this, bx, bw, len](const InputEvent &e) {
                              if (e.button == 0 && len > 0)
                                  seekTo(len * double(e.x - bx) / double(std::max(1, bw - 1)));
                              else if (e.button == 64)
                                  seekBy(10);
                              else if (e.button == 65)
                                  seekBy(-10);
                          }});
    }
    m_screen.text(W - displayWidth(t1) - 1, yBar, t1, dim);
}

// --- Now Playing -------------------------------------------------------------------------------------

void App::drawNowPlaying(const Rect &r)
{
    const Style dim = Style{}.withFg(m_theme.dim);
    const Json &z = zone();
    const Json &np = jget(z, "nowPlaying");
    if (z.is_null()) {
        const std::string s = jget(m_store.props(), "zones").empty() ? "No audio devices found. z: Audio" : "No zone selected: press z";
        m_screen.text(std::max(0, (r.w - displayWidth(s)) / 2), r.y + r.h / 2, s, dim);
        return;
    }
    int rows = std::max(0, r.h - 2);
    int cols = coverCols(rows);
    if (cols > r.w * 45 / 100) {
        cols = r.w * 45 / 100;
        rows = std::max(1, int(std::lround(double(cols) * m_caps.cellW / std::max(1, m_caps.cellH))));
    }
    const bool cover = r.w >= 60 && rows >= 5;
    int tx = 2;
    if (cover) {
        drawCover({2, r.y + 1, cols, rows}, jstr(np, "image"), 600);
        tx = 2 + cols + 3;
    }
    const int tw = r.w - tx - 2;
    int y = r.y + 1;
    if (jstr(np, "title").empty()) {
        m_screen.text(tx, y, arcMode() ? std::string("Nothing playing") : "Nothing playing in " + str(z, "name"), dim, tw);
        return;
    }
    m_screen.text(tx, y++, str(np, "title"), Style{}.with(AttrBold), tw);
    if (!jstr(np, "artist").empty())
        m_screen.text(tx, y++, str(np, "artist"), Style{}, tw);
    if (!jstr(np, "album").empty()) {
        const std::string albumKey = jstr(m_store.prop("nowPlayingInfo"), "albumKey");
        const int w = m_screen.text(tx, y, str(np, "album"), dim, tw);
        if (!albumKey.empty())
            m_hits.push_back({{tx, y, w, 1}, [this, albumKey](const InputEvent &e) {
                                  if (e.button == 0)
                                      openAlbum(albumKey);
                              }});
        ++y;
    }
    ++y;
    const Json &sp = m_store.prop("signalPath");
    const Json &info = m_store.prop("nowPlayingInfo");
    if (!jstr(sp, "label").empty() && y < r.y + r.h) {
        int x = tx;
        x += m_screen.text(x, y, "● ", Style{}.withFg(toneColor(jstr(sp, "tone"), m_theme.light)));
        x += m_screen.text(x, y, jstr(sp, "label"), Style{});
        if (!jstr(info, "format").empty())
            m_screen.text(x, y, "  " + str(info, "format"), dim, tw - (x - tx));
        ++y;
    }
    if (y < r.y + r.h) {
        std::string s = (arcMode() ? str(arcOutput(), "name") : str(z, "name")) + " · " + stateWord(jstr(z, "state"));
        const Json &ri = m_store.prop("radioInfo");
        if (jbool(ri, "running"))
            s += " · Roon Radio";
        m_screen.text(tx, y++, s, dim, tw);
    }
    // Synced lyrics around the current line.
    if (!m_lines.empty() && m_lines.front().time >= 0 && y + 5 < r.y + r.h) {
        ++y;
        const int idx = client2::lyricIndexAt(m_lines, m_store.position());
        for (int i = idx - 1; i <= idx + 2 && y < r.y + r.h; ++i) {
            if (i < 0 || i >= int(m_lines.size())) {
                ++y;
                continue;
            }
            const bool cur = i == idx;
            m_screen.text(tx, y++, sanitize(m_lines[size_t(i)].text), cur ? Style{}.withFg(m_theme.accent).with(AttrBold) : dim, tw);
        }
    }
    // Signal path stages.
    const Json &eps = jget(sp, "endpoints");
    if (eps.is_array() && !eps.empty() && y + 3 < r.y + r.h) {
        ++y;
        m_screen.text(tx, y++, "Signal path", dim.with(AttrBold), tw);
        for (const auto &ep : eps)
            for (const auto &st : jget(ep, "stages")) {
                if (y >= r.y + r.h)
                    break;
                int x = tx + 1;
                x += m_screen.text(x, y, "● ", Style{}.withFg(toneColor(jstr(st, "tone"), m_theme.light)));
                x += m_screen.text(x, y, str(st, "title"), Style{}, tw - 3);
                m_screen.text(x, y, "  " + str(st, "subtitle"), dim, tw - (x - tx));
                ++y;
            }
    }
}

// --- Library -------------------------------------------------------------------------------------------

void App::drawLibrary(const Rect &r)
{
    const Style dim = Style{}.withFg(m_theme.dim);
    const char *names[] = {"Albums", "Artists", "Tracks", "Composers", "Compositions"};
    const char *models[] = {"albums", "artists", "library:tracks", "library:composers", "library:works"};
    int x = 1;
    for (int i = 0; i < 5; ++i) {
        const client2::Model *m = m_store.findModel(models[i]);
        std::string label = std::string(names[i]) + (m && m->known ? " " + std::to_string(m->total) : std::string());
        const bool on = i == m_libTab;
        const int w = m_screen.text(x, r.y, label, on ? Style{}.withFg(m_theme.accent).with(AttrBold | AttrUnderline) : dim);
        m_hits.push_back({{x, r.y, w, 1}, [this, i](const InputEvent &e) {
                              if (e.button == 0 && m_libTab != i) {
                                  m_libTab = i;
                                  m_filterText = currentFilter();
                              }
                          }});
        x += w + 3;
    }
    // Filter field.
    const std::string applied = currentFilter();
    std::string f = m_filterEditing ? "Filter: " + m_filterText + "█" : !applied.empty() ? "Filter: " + sanitize(applied) + "  (Esc clears)" : "/ filter";
    const bool filterFits = x + displayWidth(f) + 2 <= r.w;
    int filterRoom = 0;   // columns the filter takes from the second line when the tab line is full
    if (filterFits) {
        m_screen.text(r.w - displayWidth(f) - 1, r.y, f, m_filterEditing ? Style{}.withFg(m_theme.accent) : dim);
    } else {
        f = client2::truncateCols(f, std::max(10, r.w / 3));
        filterRoom = displayWidth(f) + 2;
        m_screen.text(r.w - displayWidth(f) - 1, r.y + 1, f, m_filterEditing ? Style{}.withFg(m_theme.accent) : dim);
    }
    // Second line: the heart, the sort and what plays everything in view.
    const std::string page = libPage(m_libTab);
    const bool heart = m_libTab == 0 ? jbool(m_store.prop("albumsView"), "favorites") : jbool(jget(m_store.prop("browserViews"), page), "favorites");
    const Json &sort = jget(m_store.prop("sorts"), page);
    std::string sortText;
    for (const auto &o : jget(m_store.prop("sortOptionsAll"), page))
        if (jstr(o, "key") == jstr(sort, "key"))
            sortText = jstr(o, "button");
    std::string line = std::string(heart ? "♥ favorites only" : "♡ all") + "  *";
    if (!sortText.empty())
        line += "   " + sanitize(sortText) + (jbool(sort, "asc") ? " ▲" : " ▼") + "  o";
    line += "   V play everything in view";
    m_screen.text(1, r.y + 1, client2::truncateCols(line, r.w - 2 - filterRoom), heart ? Style{}.withFg(m_theme.accent) : dim);
    m_hits.push_back({{1, r.y + 1, std::min(r.w - 2 - filterRoom, displayWidth(line)), 1}, [this](const InputEvent &e) {
                          if (e.button == 0)
                              openSortMenu(libPage(m_libTab));
                      }});
    const Rect body{0, r.y + 3, r.w, r.h - 3};
    if (m_libTab == 0)
        drawAlbums(body);
    else if (m_libTab == 1)
        drawArtists(body);
    else if (m_libTab == 2)
        drawTracks(body);
    else {
        const std::string id = models[m_libTab];
        ListState &st = m_libTab == 3 ? m_composers : m_works;
        const client2::Model *m = m_store.findModel(id);
        if (!m || !m->known) {
            m_screen.text(2, body.y, "Loading…", dim);
            return;
        }
        if (!m->count()) {
            m_screen.text(2, body.y, m_libTab == 3 ? "No composers." : "No compositions.", dim);
            return;
        }
        st.clamp(m->count(), body.h);
        scrollTarget(body, st, m->count());
        m_store.ensureRows(id, st.top, body.h + 10);
        drawRows(body, st, m->count(), [this, id](int i) -> const Json & { return m_store.findModel(id)->row(i); },
                 [this](const Json &row) {
                     if (m_libTab == 3)
                         openArtist(jstr(row, "key"));
                     else
                         playItem(row, "work", "now");
                 });
    }
}

void App::drawAlbums(const Rect &r)
{
    const Style dim = Style{}.withFg(m_theme.dim);
    const client2::Model *m = m_store.findModel("albums");
    const int count = m ? m->count() : 0;
    if (!m || !m->known || (!count && m->loading)) {
        m_screen.text(2, r.y, "Loading albums…", dim);
        return;
    }
    if (!count) {
        m_screen.text(2, r.y, currentFilter().empty() ? "No albums." : "No albums match the filter.", dim);
        return;
    }
    const int coverRows = r.h >= 26 ? 8 : r.h >= 18 ? 6 : 4;
    const int cc = coverCols(coverRows);
    const int tileW = cc + 2, tileH = coverRows + 3;
    const int cols = std::max(1, (r.w - 1) / tileW);
    const int visRows = std::max(1, r.h / tileH);
    m_gridCols = cols;
    const int totalRows = (count + cols - 1) / cols;
    // Keep the selected tile's row visible (top counts rows here).
    m_albums.sel = std::clamp(m_albums.sel, 0, count - 1);
    const int selRow = m_albums.sel / cols;
    if (selRow < m_albums.top)
        m_albums.top = selRow;
    if (selRow >= m_albums.top + visRows)
        m_albums.top = selRow - visRows + 1;
    m_albums.top = std::clamp(m_albums.top, 0, std::max(0, totalRows - visRows));
    m_hits.push_back({r, [this, cols, count](const InputEvent &e) {
                          if (e.button == 64)
                              m_albums.move(-cols, count);
                          else if (e.button == 65)
                              m_albums.move(cols, count);
                      }});
    const int first = m_albums.top * cols;
    m_store.ensureRows("albums", first, (visRows + 1) * cols);
    const int x0 = 1 + std::max(0, (r.w - 1 - cols * tileW) / 2);
    for (int gr = 0; gr < visRows; ++gr)
        for (int gc = 0; gc < cols; ++gc) {
            const int idx = first + gr * cols + gc;
            if (idx >= count)
                break;
            const int tx = x0 + gc * tileW, ty = r.y + gr * tileH;
            const Json &row = m->row(idx);
            const bool sel = idx == m_albums.sel;
            if (sel)
                m_screen.fill({tx - 1, ty + coverRows, cc + 2, 2}, Style{}.withBg(m_theme.selBg));
            if (row.is_null()) {
                m_screen.fill({tx, ty, cc, coverRows}, Style{}.withBg(m_theme.cover));
                continue;
            }
            drawCover({tx, ty, cc, coverRows}, jstr(row, "image"), 300);
            const Style base = sel ? Style{}.withBg(m_theme.selBg) : Style{};
            if (isMarked(jstr(row, "oid")))
                m_screen.text(tx, ty, " ✓ ", Style{}.withBg(m_theme.accent).withFg(0xFFFFFF).with(AttrBold));
            m_screen.field(tx, ty + coverRows, str(row, "title"), sel ? base.with(AttrBold) : base, cc);
            m_screen.field(tx, ty + coverRows + 1, str(row, "artist"), base.withFg(m_theme.dim), cc);
            const std::string key = jstr(row, "key");
            m_hits.push_back({{tx - 1, ty, cc + 2, tileH - 1}, [this, idx, key](const InputEvent &e) {
                                  if (e.button == 64 || e.button == 65) {
                                      m_albums.move(e.button == 64 ? -m_gridCols : m_gridCols, 1 << 30);
                                      return;
                                  }
                                  if (e.button == 2) {
                                      m_albums.sel = idx;
                                      menuKey();
                                      return;
                                  }
                                  if (e.button != 0)
                                      return;
                                  if (m_albums.sel == idx && m_lastClickList == &m_albums)
                                      openAlbum(key);
                                  m_albums.sel = idx;
                                  m_lastClickList = &m_albums;
                              }});
        }
    (void)dim;
}

void App::drawArtists(const Rect &r)
{
    const Style dim = Style{}.withFg(m_theme.dim);
    const client2::Model *m = m_store.findModel("artists");
    const int count = m ? m->count() : 0;
    if (!m || !m->known) {
        m_screen.text(2, r.y, "Loading artists…", dim);
        return;
    }
    if (!count) {
        m_screen.text(2, r.y, "No artists.", dim);
        return;
    }
    m_artists.clamp(count, r.h);
    scrollTarget(r, m_artists, count);
    m_store.ensureRows("artists", m_artists.top, r.h + 10);
    for (int i = 0; i < r.h && m_artists.top + i < count; ++i) {
        const int idx = m_artists.top + i;
        const Json &row = m->row(idx);
        const bool sel = idx == m_artists.sel;
        const std::string key = jstr(row, "key");
        listRow({0, r.y + i, r.w, 1}, sel, m_artists, idx, [this, key] { openArtist(key); });
        const Style base = sel ? Style{}.withBg(m_theme.selBg) : Style{};
        if (row.is_null()) {
            m_screen.text(2, r.y + i, "…", base.withFg(m_theme.dim));
            continue;
        }
        if (isMarked(jstr(row, "oid")))
            m_screen.text(0, r.y + i, "✓", base.withFg(m_theme.accent).with(AttrBold));
        const int w = m_screen.text(2, r.y + i, str(row, client2::firstStr(row, {"name"}).empty() ? "title" : "name"), sel ? base.with(AttrBold) : base, r.w - 4);
        if (!jstr(row, "subtitle").empty())
            m_screen.text(2 + w + 2, r.y + i, str(row, "subtitle"), base.withFg(m_theme.dim), r.w - w - 6);
    }
}

void App::drawTracks(const Rect &r)
{
    const Style dim = Style{}.withFg(m_theme.dim);
    const client2::Model *m = m_store.findModel("library:tracks");
    const int count = m ? m->count() : 0;
    if (!m || !m->known) {
        m_screen.text(2, r.y, "Loading tracks…", dim);
        return;
    }
    if (!count) {
        m_screen.text(2, r.y, "No tracks.", dim);
        return;
    }
    m_tracks.clamp(count, r.h);
    scrollTarget(r, m_tracks, count);
    m_store.ensureRows("library:tracks", m_tracks.top, r.h + 10);
    const int lenW = 7;
    const int avail = r.w - 4 - lenW;
    const int titleW = avail * 45 / 100, artistW = avail * 25 / 100, albumW = avail - titleW - artistW - 2;
    for (int i = 0; i < r.h && m_tracks.top + i < count; ++i) {
        const int idx = m_tracks.top + i;
        const Json &row = m->row(idx);
        const bool sel = idx == m_tracks.sel;
        listRow({0, r.y + i, r.w, 1}, sel, m_tracks, idx, [this, idx] {
            const client2::Model *mm = m_store.findModel("library:tracks");
            if (mm && mm->hasRow(idx))
                playItem(mm->row(idx), "track", "now");
        });
        const Style base = sel ? Style{}.withBg(m_theme.selBg) : Style{};
        if (row.is_null()) {
            m_screen.text(2, r.y + i, "…", base.withFg(m_theme.dim));
            continue;
        }
        if (isMarked(jstr(row, "oid")))
            m_screen.text(0, r.y + i, "✓", base.withFg(m_theme.accent).with(AttrBold));
        // LB-58: Roon's row tags: Unavailable / Corrupt / Live in red, lyrics, Listen Later, the heart (favorite or ban).
        std::string tags;
        if (jget(row, "available").is_boolean() && !jbool(row, "available"))
            tags += " Unavailable";
        if (jbool(row, "corrupt"))
            tags += " Corrupt";
        if (jbool(row, "isLive"))
            tags += " Live";
        std::string icons;
        if (jbool(row, "hasLrc"))
            icons += " LRC";
        else if (jbool(row, "hasLyrics"))
            icons += " ♪";
        if (jbool(row, "listenLater"))
            icons += " ⏲";
        if (jbool(row, "favorite"))
            icons += " ♥";
        if (jbool(row, "banned"))
            icons += " ⊘";
        const std::string tt = str(row, "title");
        m_screen.field(2, r.y + i, tt, sel ? base.with(AttrBold) : base, titleW);
        const int used = std::min(displayWidth(tt), titleW);
        if (used < titleW - 2 && !(tags + icons).empty()) {
            int x = 2 + std::min(displayWidth(tt), titleW);
            if (!tags.empty())
                x += m_screen.text(x, r.y + i, tags, base.withFg(m_theme.red), 2 + titleW - x);
            if (!icons.empty() && 2 + titleW - x > 1)
                m_screen.text(x, r.y + i, icons, base.withFg(m_theme.accent), 2 + titleW - x);
        }
        m_screen.field(2 + titleW + 1, r.y + i, str(row, "subtitle"), base.withFg(m_theme.dim), artistW);
        m_screen.field(2 + titleW + artistW + 2, r.y + i, str(row, "albumTitle"), base.withFg(m_theme.dim), albumW);
        m_screen.field(r.w - lenW - 1, r.y + i, formatTime(jdouble(row, "length")), base.withFg(m_theme.dim), lenW, true);
    }
}

// --- Search --------------------------------------------------------------------------------------------

void App::drawSearch(const Rect &r)
{
    const Style dim = Style{}.withFg(m_theme.dim);
    const std::string field = m_searchText + (m_searchEditing ? "█" : "");
    int x = m_screen.text(1, r.y, "Search: ", Style{}.with(AttrBold));
    m_screen.text(1 + x, r.y, field, m_searchEditing ? Style{}.withFg(m_theme.accent) : Style{}, r.w - x - 3);
    m_hits.push_back({{1, r.y, r.w - 2, 1}, [this](const InputEvent &e) {
                          if (e.button == 0)
                              m_searchEditing = true;
                      }});
    const Json &sv = m_store.prop("searchView");
    const std::string st = jstr(sv, "state");
    const std::vector<Json> rows = searchRows();
    const int listY = r.y + 2;
    const int listH = r.h - 2;
    if (rows.empty()) {
        std::string s = st == "searching" ? "Searching…" : !jstr(sv, "terms").empty() ? (m_searchFilter.empty() ? "No results found" : "No matches for \"" + sanitize(m_searchFilter) + "\"") : "Type, then Enter. F filters the results, O limits them to the library.";
        m_screen.text(2, listY, s, dim);
        if (m_searchEditing)
            drawSearchSuggest(r);
        return;
    }
    if (st == "timeout" || !sanitize(jstr(sv, "notice")).empty())
        m_screen.text(r.w - 44, r.y, sanitize(jstr(sv, "notice")).empty() ? std::string("Can't connect to Roon Search. Library results only.") : sanitize(jstr(sv, "notice")), Style{}.withFg(m_theme.red), 43);
    if (m_libOnly || !m_searchFilter.empty())
        m_screen.text(r.w - 44, r.y + 1, std::string(m_libOnly ? "Library only  " : "") + (m_searchFilter.empty() ? "" : "Filter: " + sanitize(m_searchFilter)), dim, 43);
    // Keep the selection on an item.
    m_search.sel = std::clamp(m_search.sel, 0, int(rows.size()) - 1);
    while (m_search.sel < int(rows.size()) - 1 && rows[size_t(m_search.sel)].contains("_header"))
        ++m_search.sel;
    const bool side = r.w >= 80;
    const int listW = side ? r.w * 60 / 100 : r.w;
    m_search.clamp(int(rows.size()), listH);
    scrollTarget({0, listY, listW, listH}, m_search, int(rows.size()));
    for (int i = 0; i < listH && m_search.top + i < int(rows.size()); ++i) {
        const int idx = m_search.top + i;
        const Json &row = rows[size_t(idx)];
        const int y = listY + i;
        if (row.contains("_header")) {
            m_screen.text(1, y, jstr(row, "_header"), Style{}.withFg(m_theme.accent).with(AttrBold));
            continue;
        }
        const bool sel = idx == m_search.sel;
        const std::string kind = jstr(row, "kind");
        listRow({0, y, listW, 1}, sel, m_search, idx, [this, row] {
            if (row.contains("_more"))
                openSearchAll(jstr(row, "_more"));
            else
                searchOpenRow(row);
        });
        const Style base = sel ? Style{}.withBg(m_theme.selBg) : Style{};
        int w = m_screen.text(3, y, str(row, "title"), sel ? base.with(AttrBold) : base, listW - 6);
        std::string sub = str(row, "subtitle");
        if (kind == "track" && jdouble(row, "length") > 0)
            sub += (sub.empty() ? "" : "  ") + formatTime(jdouble(row, "length"));
        if (!base::jboolOr(row, "lib", true))
            sub += "  " + (jget(row, "sources").is_array() && !jget(row, "sources").empty() ? jstr(jget(row, "sources")[0]) : std::string("streaming"));
        if (!sub.empty() && 3 + w + 2 < listW - 2)
            m_screen.text(3 + w + 2, y, sub, base.withFg(m_theme.dim), listW - w - 7);
    }
    if (m_searchEditing)
        drawSearchSuggest(r);
    // The selected item's art.
    if (side) {
        const Json &row = rows[size_t(m_search.sel)];
        const int px = listW + 2;
        const int rowsAvail = std::min(listH - 3, (r.w - px - 2) * m_caps.cellW / std::max(1, m_caps.cellH));
        if (rowsAvail >= 4) {
            const int cc = coverCols(rowsAvail);
            drawCover({px, listY, cc, rowsAvail}, jstr(row, "image"), 300);
            m_screen.field(px, listY + rowsAvail + 1, str(row, "title"), Style{}.with(AttrBold), r.w - px - 1);
            m_screen.field(px, listY + rowsAvail + 2, str(row, "subtitle"), dim, r.w - px - 1);
        }
    }
}

// --- Lyrics --------------------------------------------------------------------------------------------

void App::drawLyrics(const Rect &r)
{
    const Style dim = Style{}.withFg(m_theme.dim);
    const Json &np = m_store.nowPlaying();
    if (m_lines.empty()) {
        const std::string s = jstr(np, "title").empty() ? "Nothing playing" : "No lyrics for " + str(np, "title");
        m_screen.text(std::max(0, (r.w - displayWidth(s)) / 2), r.y + r.h / 2, s, dim);
        return;
    }
    const bool synced = m_lines.front().time >= 0;
    const int idx = synced ? client2::lyricIndexAt(m_lines, m_store.position()) : -1;
    const int n = int(m_lines.size());
    // Synced: the sung line sits in the middle row, the others above and below it.
    // Plain: a scrollable list.
    const int rowsAvail = r.h - 1;
    int first, yOf0;
    if (synced) {
        const int mid = rowsAvail / 2;
        first = std::max(0, idx - mid);
        yOf0 = r.y + mid - std::max(0, idx);   // row of line 0
    } else {
        m_lyrics.clamp(n, rowsAvail);
        first = m_lyrics.top;
        yOf0 = r.y - first;
        scrollTarget(r, m_lyrics, n);
    }
    for (int li = first; li < n; ++li) {
        const int y = yOf0 + li;
        if (y < r.y)
            continue;
        if (y >= r.y + rowsAvail)
            break;
        const std::string t = sanitize(m_lines[size_t(li)].text);
        const bool cur = li == idx;
        const int w = std::min(r.w - 4, displayWidth(t));
        m_screen.text(std::max(2, (r.w - w) / 2), y, t, cur ? Style{}.withFg(m_theme.accent).with(AttrBold) : synced && li < idx ? dim : Style{}, r.w - 4);
        if (synced) {
            const double time = m_lines[size_t(li)].time;
            m_hits.push_back({{0, y, r.w, 1}, [this, time](const InputEvent &e) {
                                  if (e.button == 0)
                                      seekTo(time);
                              }});
        }
    }
    if (!m_store.lyricsSource().empty())
        m_screen.text(r.w - displayWidth(m_store.lyricsSource()) - 10, r.y + r.h - 1, "Lyrics: " + m_store.lyricsSource(), dim);
}

// --- MUSE ----------------------------------------------------------------------------------------------

void App::drawMuse(const Rect &r)
{
    const Style dim = Style{}.withFg(m_theme.dim);
    if (arcMode()) {   // what is on, behind the MUSE page
        const Json &m = arc("muse");
        m_screen.text(1, r.y, "MUSE  " + str(jget(m, "preset"), "name"), Style{}.with(AttrBold), r.w - 2);
        m_screen.text(1, r.y + 1, str(jget(m, "output"), "name") + (jbool(arcOutput(), "bitPerfect") ? ": bit-perfect, so MUSE is skipped" : "") + "   Enter: change", dim, r.w - 2);
        int y = r.y + 3;
        for (const auto &b : arcwords::kBlocks) {
            if (y >= r.y + r.h)
                break;
            const bool on = !b.switchable || jbool(arcMuse(b.key), "is_enabled");
            if (b.switchable)
                m_screen.text(2, y, on ? "●" : "○", Style{}.withFg(on ? m_theme.accent : m_theme.dim));
            const int x = 4 + m_screen.text(4, y, b.title, on ? Style{} : dim, r.w - 6);
            m_screen.text(x + 2, y++, sanitize(arcMuseSummary(b)), dim, r.w - x - 4);
        }
        return;
    }
    const Json &d = m_store.prop("zoneDsp");
    const Json &c = jget(d, "config");
    if (!jbool(d, "supported")) {
        m_screen.text(2, r.y + 1, jbool(d, "loading") ? "Loading MUSE…" : "MUSE isn't available for this zone.", dim);
        return;
    }
    std::string endpoint;
    for (const auto &e : jget(d, "endpoints"))
        if (jstr(e, "oid") == jstr(d, "endpoint"))
            endpoint = jstr(e, "name");
    const bool enabled = jbool(c, "isEnabled"), bypass = jbool(c, "isBypass");
    int x = 1 + m_screen.text(1, r.y, "MUSE", Style{}.with(AttrBold));
    if (!endpoint.empty())
        x += m_screen.text(x + 1, r.y, sanitize(endpoint), dim) + 1;
    m_screen.text(x + 2, r.y, enabled ? (bypass ? "Bypassed" : "On") : "Off", Style{}.withFg(enabled && !bypass ? m_theme.accent : m_theme.dim).with(AttrBold));
    const Json &preset = jget(c, "activePreset");
    m_screen.text(1, r.y + 1, "Preset: " + (preset.is_object() && !jstr(preset, "name").empty() ? str(preset, "name") + (jbool(c, "activePresetIsModified") ? " (modified)" : "") : std::string("none")),
                  dim, r.w - 2);
    m_screen.text(1, r.y + 2, std::string("b: ") + (bypass ? "Restore" : "Bypass all") + "   e: " + (enabled ? "turn off" : "turn on") + "   Enter: toggle item / load preset", dim, r.w - 2);
    // Items, then presets.
    struct Row {
        std::string label, oid;
        bool header = false, on = false, preset = false, canToggle = false;
    };
    std::vector<Row> rows;
    rows.push_back({"Processing", "", true});
    for (const auto &it : jget(d, "items"))
        if (!jstr(it, "title").empty())
            rows.push_back({str(it, "title"), jstr(it, "oid"), false, jbool(it, "enabled"), false, base::jboolOr(it, "canToggle", true)});
    const Json &presets = jget(c, "presets");
    if (presets.is_array() && !presets.empty()) {
        rows.push_back({"Presets", "", true});
        for (const auto &p : presets)
            rows.push_back({str(p, "name"), jstr(p, "oid"), false, jstr(preset, "oid") == jstr(p, "oid"), true});
    }
    const Rect list{0, r.y + 4, r.w, r.h - 4};
    m_muse.sel = std::clamp(m_muse.sel, 0, int(rows.size()) - 1);
    while (m_muse.sel < int(rows.size()) - 1 && rows[size_t(m_muse.sel)].header)
        ++m_muse.sel;
    m_muse.clamp(int(rows.size()), list.h);
    scrollTarget(list, m_muse, int(rows.size()));
    for (int i = 0; i < list.h && m_muse.top + i < int(rows.size()); ++i) {
        const int idx = m_muse.top + i;
        const Row &row = rows[size_t(idx)];
        const int y = list.y + i;
        if (row.header) {
            m_screen.text(1, y, row.label, Style{}.withFg(m_theme.accent).with(AttrBold));
            continue;
        }
        const bool sel = idx == m_muse.sel;
        const std::string oid = row.oid, label = row.label;
        const bool isPreset = row.preset, on = row.on, canToggle = row.canToggle;
        listRow({0, y, r.w, 1}, sel, m_muse, idx, [this, oid, label, isPreset, on, canToggle] {
            if (isPreset)
                confirm("Load " + label + "? This will replace the configuration for MUSE with the selected preset. It cannot be undone.",
                        [this, oid] { m_ipc.call("loadDspPreset", Json{{"oid", oid}}); });
            else if (canToggle)
                m_ipc.call("setDspItemEnabled", Json{{"oid", oid}, {"on", !on}});
        });
        const Style base = sel ? Style{}.withBg(m_theme.selBg) : Style{};
        m_screen.text(2, y, on ? "●" : "○", base.withFg(on ? m_theme.accent : m_theme.dim));
        m_screen.text(4, y, row.label, on ? base : base.withFg(m_theme.dim), r.w - 6);
    }
}

// --- Album / Artist pages ------------------------------------------------------------------------------

void App::drawAlbum(const Rect &r)
{
    const Style dim = Style{}.withFg(m_theme.dim);
    const Json &a = m_store.prop("album");
    if (jstr(a, "key") != m_albumKey || jstr(a, "title").empty()) {
        m_screen.text(2, r.y + 1, jstr(a, "key") == m_albumKey && !jstr(a, "statusText").empty() && jstr(a, "status") != "InProgress" ? str(a, "statusText") : std::string("Loading album..."), dim);
        return;
    }
    const int coverRows = std::min(10, std::max(4, r.h / 2 - 1));
    const int cc = coverCols(coverRows);
    const bool cover = r.w >= 50;
    int tx = 2;
    if (cover) {
        drawCover({2, r.y, cc, coverRows}, jstr(a, "image"), 600);
        tx = 2 + cc + 3;
    }
    const int tw = r.w - tx - 2;
    int y = r.y;
    m_screen.text(tx, y++, str(a, "title"), Style{}.with(AttrBold), tw);
    const int aw = m_screen.text(tx, y, str(a, "artist"), Style{}, tw);
    const Json &artists = jget(a, "artists");
    if (artists.is_array() && !artists.empty() && !jstr(artists[0], "key").empty()) {
        const std::string key = jstr(artists[0], "key");
        m_hits.push_back({{tx, y, aw, 1}, [this, key](const InputEvent &e) {
                              if (e.button == 0)
                                  openArtist(key);
                          }});
    }
    ++y;
    std::string meta = str(a, "date");
    for (const std::string &part : {str(a, "formatName"), jint(a, "lengthSeconds") ? formatTime(jdouble(a, "lengthSeconds")) : std::string()})
        if (!part.empty())
            meta += (meta.empty() ? "" : " · ") + part;
    if (jbool(a, "favorite"))
        meta += "  ♥";
    if (arcMode())
        if (const Json dl = arcDownloadOf("album", jstr(a, "oid").empty() ? m_albumKey : jstr(a, "oid")); dl.is_object())
            meta += jstr(dl, "status") == "completed" ? "  · Downloaded" : "  · Download: " + arcDownloadText(dl);
    m_screen.text(tx, y++, meta, dim, tw);
    ++y;
    m_screen.text(tx, y++, "Enter play  P S R N Q  i info  c credits  C track credits  D discs  o menu", dim, tw);
    const Json &tracks = jget(a, "tracks");
    const int count = tracks.is_array() ? int(tracks.size()) : 0;
    const int listY = cover ? r.y + coverRows + 1 : y + 1;
    Rect list{0, listY, r.w, r.y + r.h - listY};
    // The credits of the selected track under the list (Roon's credit lines of a track row).
    if (count && m_album.sel < count && list.h > 4) {
        const Json &t = tracks[size_t(m_album.sel)];
        std::string credits;
        for (const auto &[label, field] : {std::pair<const char *, const char *>{"Composed by", "composedBy"}, {"Conducted by", "conductedBy"}, {"Performed by", "performedBy"}, {"Lyrics by", "lyricsBy"}, {"Arranged by", "arrangedBy"}, {"Ensembles", "ensembles"}}) {
            std::string names;
            for (const auto &p : jget(t, field))
                names += (names.empty() ? "" : ", ") + sanitize(jstr(p, "name"));
            if (!names.empty())
                credits += (credits.empty() ? "" : "  ·  ") + std::string(label) + " " + names;
        }
        if (jint(t, "plays"))
            credits += (credits.empty() ? "" : "  ·  ") + std::to_string(jint(t, "plays")) + (jint(t, "plays") == 1 ? " play" : " plays");
        if (!credits.empty())
            m_screen.text(2, list.y + list.h - 1, credits, dim, r.w - 4);
        list.h -= 1;
    }
    m_album.clamp(count, list.h);
    scrollTarget(list, m_album, count);
    for (int i = 0; i < list.h && m_album.top + i < count; ++i) {
        const int idx = m_album.top + i;
        const Json &t = tracks[size_t(idx)];
        const bool sel = idx == m_album.sel;
        listRow({0, list.y + i, r.w, 1}, sel, m_album, idx, [this, idx] { m_ipc.call("playAlbumTrack", Json{{"index", idx}, {"how", "from"}}); });
        const Style base = sel ? Style{}.withBg(m_theme.selBg) : Style{};
        std::string num = jstr(t, "number");
        if (!jstr(t, "disc").empty() && jstr(t, "disc") != "0")
            num = jstr(t, "disc") + "-" + num;
        m_screen.field(2, list.y + i, num, base.withFg(m_theme.dim), 5, true);
        if (isMarked(jstr(t, "oid")))
            m_screen.text(0, list.y + i, "✓", base.withFg(m_theme.accent).with(AttrBold));
        const std::string len = formatTime(jdouble(t, "length"));
        const int lenX = r.w - 8;
        int used = m_screen.text(9, list.y + i, str(t, "title"), sel ? base.with(AttrBold) : base, lenX - 12);
        std::string marks;
        if (jbool(t, "favorite"))
            marks += "♥";
        if (jbool(t, "isPick"))
            marks += "★";
        if (jbool(t, "banned"))
            marks += "⊘";
        if (jbool(t, "hidden"))
            marks += "…";
        if (jbool(t, "listenLater"))
            marks += "⏲";
        if (!jbool(t, "available") || jbool(t, "corrupt"))
            marks += "⚠";
        if (!marks.empty())
            m_screen.text(9 + used + 1, list.y + i, marks, base.withFg(m_theme.accent));
        if (!marks.empty())
            used += displayWidth(marks) + 1;
        if (str(t, "artist") != str(a, "artist") && used + 14 < lenX - 12)
            m_screen.text(9 + used + 3, list.y + i, str(t, "artist"), base.withFg(m_theme.dim), lenX - used - 14);
        m_screen.field(lenX, list.y + i, len, base.withFg(m_theme.dim), 6, true);
    }
}

std::vector<Json> App::artistRows() const
{
    std::vector<Json> out;
    const Json &ar = m_store.prop("artist");
    const Json &popular = jget(ar, "popularTracks");
    if (popular.is_array() && !popular.empty()) {
        out.push_back(Json{{"_header", "Popular"}});
        for (const auto &t : popular) {
            Json x = t;
            x["kind"] = "track";
            out.push_back(x);
        }
    }
    const Json &libt = jget(ar, "libraryTracks");
    if (libt.is_array() && !libt.empty()) {
        out.push_back(Json{{"_header", "Top tracks in my library by " + jstr(ar, "name")}});
        for (const auto &t : libt) {
            Json x = t;
            x["kind"] = "track";
            out.push_back(x);
        }
    }
    for (const char *field : {"libraryGroups", "discography"}) {
        const Json &groups = jget(ar, field);
        if (!groups.is_array())
            continue;
        for (const auto &g : groups) {
            const Json &albums = jget(g, "albums");
            if (!albums.is_array() || albums.empty())
                continue;
            std::string title = jstr(g, "title");
            if (std::string(field) == "discography")
                title = "Discography · " + title;
            out.push_back(Json{{"_header", title}});
            for (const auto &a : albums) {
                Json x = a;
                x["kind"] = "album";
                out.push_back(x);
            }
        }
    }
    return out;
}

void App::drawArtist(const Rect &r)
{
    const Style dim = Style{}.withFg(m_theme.dim);
    const Json &ar = m_store.prop("artist");
    if (jstr(ar, "key") != m_artistKey || jstr(ar, "name").empty()) {
        m_screen.text(2, r.y + 1, jstr(ar, "key") == m_artistKey && !jstr(ar, "statusText").empty() && jstr(ar, "status") != "InProgress" ? str(ar, "statusText") : std::string("Loading artist..."), dim);
        return;
    }
    const int coverRows = std::min(8, std::max(4, r.h / 3));
    const int cc = coverCols(coverRows);
    const bool cover = r.w >= 50;
    int tx = 2;
    if (cover) {
        drawCover({2, r.y, cc, coverRows}, jstr(ar, "image"), 300);
        tx = 2 + cc + 3;
    }
    m_screen.text(tx, r.y, str(ar, "name") + (jbool(ar, "favorite") ? "  ♥" : ""), Style{}.with(AttrBold), r.w - tx - 2);
    std::string meta;
    for (const char *k : {"born", "from", "country"})
        if (!jstr(ar, k).empty())
            meta += (meta.empty() ? "" : " · ") + str(ar, k);
    if (!meta.empty())
        m_screen.text(tx, r.y + 1, meta, dim, r.w - tx - 2);
    m_screen.text(tx, r.y + 3, "P S R play  i info  t pages  o menu  Enter open", dim, r.w - tx - 2);
    const std::vector<Json> rows = artistRows();
    const int listY = cover ? r.y + coverRows + 1 : r.y + 5;
    const Rect list{0, listY, r.w, r.y + r.h - listY};
    m_artist.sel = std::clamp(m_artist.sel, 0, std::max(0, int(rows.size()) - 1));
    while (m_artist.sel < int(rows.size()) - 1 && rows[size_t(m_artist.sel)].contains("_header"))
        ++m_artist.sel;
    m_artist.clamp(int(rows.size()), list.h);
    scrollTarget(list, m_artist, int(rows.size()));
    for (int i = 0; i < list.h && m_artist.top + i < int(rows.size()); ++i) {
        const int idx = m_artist.top + i;
        const Json &row = rows[size_t(idx)];
        const int y = list.y + i;
        if (row.contains("_header")) {
            m_screen.text(1, y, sanitize(jstr(row, "_header")), Style{}.withFg(m_theme.accent).with(AttrBold));
            continue;
        }
        const bool sel = idx == m_artist.sel;
        const std::string kind = jstr(row, "kind");
        listRow({0, y, r.w, 1}, sel, m_artist, idx, [this, row, kind] {
            if (kind == "album")
                openAlbum(jstr(row, "key"));
            else
                playItem(row, "track", "now");
        });
        const Style base = sel ? Style{}.withBg(m_theme.selBg) : Style{};
        const int w = m_screen.text(3, y, str(row, "title"), sel ? base.with(AttrBold) : base, r.w - 12);
        const std::string sub = kind == "album" ? str(row, "artist") : str(row, "albumTitle");
        if (!sub.empty())
            m_screen.text(3 + w + 2, y, sub, base.withFg(m_theme.dim), r.w - w - 14);
        if (kind == "track")
            m_screen.field(r.w - 8, y, formatTime(jdouble(row, "length")), base.withFg(m_theme.dim), 6, true);
    }
}

// --- overlays --------------------------------------------------------------------------------------------

void App::drawHelp()
{
    const int W = m_screen.cols(), H = m_screen.rows();
    static const char *lines[][2] = {
        {"1-7, Tab", "Now Playing, Queue, Library, Search, Lyrics, MUSE, Browse"},
        {"Space", "Play / pause"},
        {"n  >  .", "Next track"},
        {"p  <  ,", "Previous track"},
        {"[  ]  ←  →", "Seek -10 / +10 s (arrows on Now Playing and Lyrics)"},
        {"+  -  m", "Volume up / down, mute"},
        {"z", "Zones (Enter select, Space play/pause the zone)"},
        {"f", "Heart the playing track"},
        {"j k ↑ ↓", "Move; g / G first / last; PgUp / PgDn"},
        {"h l ← →", "Move in the album grid"},
        {"Enter", "Open album / artist, play track, play from here"},
        {"P N Q S R", "Play now, add next, queue, shuffle, start radio"},
        {"Esc  Backspace", "Back from an album or artist page"},
        {"/", "Filter the library / edit the search"},
        {"a i t C w", "Library: Albums, Artists, Tracks, Composers, Compositions"},
        {"o  *  V  W", "Library: sort menu, favorites only, play everything in view, a track's location"},
        {"7  h l", "Browse: Home, History, Listen Later, Genres, Tags, Playlists"},
        {"d  J  K  c  r", "Queue: remove, move down / up, clear, Roon Radio"},
        {"b  e", "MUSE: bypass / restore, on / off"},
        {"Mouse", "Click to select, again to open; wheel scrolls; bar seeks"},
        {"v  ^A", "Select rows (library, album, playlist, folders, Listen Later, view-all pages); M the menu of the selection"},
        {"=", "Play with the first entry of your Play actions list"},
        {"t", "Artist page: Discography, Recordings, Compositions, Shows, Concerts, View all"},
        {"D  C  c  i", "Album page: discs, credits of the track, credits, info"},
        {"i", "Playlist / tag / genre page: info, Edit Focus; J K move a playlist row"},
        {"p  b", "Listen Later: jump to the played items, back to my list"},
        {"/  O", "Tags: filter; owner, Shared Tags and sort"},
        {"H", "Queue: back to the current row"},
        {"F9  F10", "Live Radio (/ filters, M the station menu), the menu (Exports, Bookmarks ...)"},
        {"q  Ctrl+C", "Quit"},
    };
    const int n = int(sizeof lines / sizeof lines[0]);
    const int w = std::min(W - 2, 78), h = std::min(H, n + 2);
    const Rect box{(W - w) / 2, (H - h) / 2, w, h};
    const int vis = h - 2;
    m_helpTop = std::clamp(m_helpTop, 0, std::max(0, n - vis));
    m_screen.fill({0, box.y, W, box.h}, Style{});
    m_screen.box(box, Style{}.withFg(m_theme.rule));
    m_screen.text(box.x + 2, box.y, " Keys ", Style{}.with(AttrBold));
    if (n > vis)
        m_screen.text(box.x + w - 22, box.y, " j/k scroll  Esc close ", Style{}.withFg(m_theme.dim));
    for (int i = 0; i < vis && m_helpTop + i < n; ++i) {
        m_screen.field(box.x + 2, box.y + 1 + i, lines[m_helpTop + i][0], Style{}.withFg(m_theme.accent), 16);
        m_screen.text(box.x + 19, box.y + 1 + i, lines[m_helpTop + i][1], Style{}, w - 21);
    }
    m_hits.push_back({{0, 0, W, H}, [this](const InputEvent &) { m_help = false; }});
}

// --- keys per view -------------------------------------------------------------------------------------

bool App::handleView(const InputEvent &e)
{
    const int k = e.key;
    const bool ctrl = e.mods & ModCtrl;
    const int pageH = std::max(1, m_screen.rows() - 10);
    auto nav = [&](ListState &st, int count, int step = 1) -> bool {
        if (k == KeyDown || k == 'j')
            st.move(step, count);
        else if (k == KeyUp || k == 'k')
            st.move(-step, count);
        else if (k == KeyPageDown || (ctrl && k == 'd'))
            st.move(pageH, count);
        else if (k == KeyPageUp || (ctrl && k == 'u'))
            st.move(-pageH, count);
        else if (k == 'g' || k == KeyHome)
            st.sel = 0;
        else if (k == 'G' || k == KeyEnd)
            st.sel = std::max(0, count - 1);
        else
            return false;
        return true;
    };
    auto playMode = [&]() -> std::string {
        switch (k) {
        case 'P': return "now";
        case 'N': return "next";
        case 'Q': return "queue";
        case 'S': return "shuffle";
        case 'R': return "radio";
        case '=': {   // ST-123: the first entry of the saved Play actions list of this kind of page
            const std::string cat = m_view == View::Album ? "albums"
                                    : m_view == View::Artist ? "composers_artists"
                                    : m_view == View::Library ? (m_libTab == 0 ? "albums" : m_libTab == 2 ? "tracks_and_performances" : m_libTab == 4 ? "compositions" : "composers_artists")
                                    : m_view == View::Browse ? (m_drillKind == "tag" ? "tags" : "playlists") : "albums";
            for (const auto &c : jget(m_store.prop("playActions"), "categories"))
                if (jstr(c, "id") == cat && jget(c, "items").is_array() && !jget(c, "items").empty()) {
                    const std::string first = jstr(jget(c, "items")[0]);
                    return first == "nowFromHere" ? "now" : first == "nextFromHere" ? "next" : first == "queueFromHere" ? "queue" : first;
                }
            return "now";
        }
        default: return {};
        }
    };
    // Skip section headers when moving in mixed lists.
    auto skipHeaders = [&](ListState &st, const std::vector<Json> &rows, int dir) {
        while (st.sel >= 0 && st.sel < int(rows.size()) && rows[size_t(st.sel)].contains("_header")) {
            if (st.sel + dir < 0 || st.sel + dir >= int(rows.size())) {
                dir = -dir;
            }
            st.sel += dir;
        }
    };
    if (k == 'M' && menuKey())
        return true;
    if (k == 'n' && !ctrl) {
        transport("next");
        return true;
    }
    if (k == 'p' && !ctrl) {
        transport("previous");
        return true;
    }
    switch (m_view) {
    case View::NowPlaying:
    case View::Lyrics:
        if (k == KeyLeft || k == 'h') {
            seekBy(-10);
            return true;
        }
        if (k == KeyRight || k == 'l') {
            seekBy(10);
            return true;
        }
        if (m_view == View::Lyrics && nav(m_lyrics, int(m_lines.size())))
            return true;
        if (m_view == View::NowPlaying && k == 'i') {
            openNowPlayingPages();
            return true;
        }
        if (m_view == View::NowPlaying && k == KeyEnter) {
            const std::string key = jstr(m_store.prop("nowPlayingInfo"), "albumKey");
            openAlbum(key);
            return true;
        }
        return false;
    case View::Queue:
        return handleQueue(e);
    case View::Library: {
        if (k == '/') {
            m_filterEditing = true;
            m_filterText = currentFilter();
            return true;
        }
        if (k == 'a' || k == 'i' || k == 't' || k == 'C' || k == 'w') {
            const int tab = k == 'a' ? 0 : k == 'i' ? 1 : k == 't' ? 2 : k == 'C' ? 3 : 4;
            if (tab != m_libTab) {
                m_libTab = tab;
                m_filterText = currentFilter();
            }
            return true;
        }
        if (k == KeyEscape && !currentFilter().empty()) {
            m_filterText.clear();
            applyFilter();
            return true;
        }
        if (k == 'o') {
            openSortMenu(libPage(m_libTab));
            return true;
        }
        if (k == 'W' && m_libTab == 2) {   // LB-58: the location link of a track row
            const client2::Model *mm = m_store.findModel("library:tracks");
            if (mm && mm->hasRow(m_tracks.sel)) {
                const Json &row = mm->row(m_tracks.sel);
                const std::string path = !jstr(row, "path").empty() ? jstr(row, "path") : !jstr(row, "relativePath").empty() ? jstr(row, "relativePath") : jstr(row, "location");
                pushPanel("Location", [this, row, path](std::vector<PRow> &rows) {
                    rows.push_back(pField("Storage location", sanitize(jstr(row, "storage").empty() ? (jstr(row, "service").empty() ? std::string("Local") : "Streaming from " + jstr(row, "service")) : jstr(row, "storage")), nullptr));
                    rows.push_back(pHead("Path to file"));
                    addWrapped(rows, path.empty() ? "No file path for this track." : path);
                    if (!path.empty())
                        rows.push_back(pItem("Copy the path", "", [this, path] {
                            copyText(path);
                            showMessage("Path copied.", 2500);
                        }));
                }, "Esc: back");
            }
            return true;
        }
        if (k == '*') {
            // Roon's heart filter: RequireIsFavorite of the page's view.
            if (m_libTab == 0) {
                Json v = m_store.prop("albumsView");
                if (!v.is_object())
                    v = Json::object();
                v["favorites"] = !jbool(v, "favorites");
                m_ipc.setProp("albumsView", v);
            } else {
                const std::string page = libPage(m_libTab);
                Json v = jget(m_store.prop("browserViews"), page);
                if (!v.is_object())
                    v = Json::object();
                v["favorites"] = !jbool(v, "favorites");
                m_ipc.call("browserView", Json{{"page", page}, {"view", v}});
            }
            return true;
        }
        if (k == 'V') {
            openPlayViewMenu(libPage(m_libTab));
            return true;
        }
        if (k == 'F') {
            openFocus();
            return true;
        }
        if (k == 'd') {
            openFolders("", "");
            return true;
        }
        if (k == 'c' && (m_libTab == 3 || m_libTab == 4)) {   // Roon's "My Classical Composers / Compositions" switch
            if (m_libTab == 3) {
                m_ipc.call("setSetting", Json{{"key", "composersClassicalOnly"}, {"value", !jbool(m_store.prop("composersClassicalOnly"))}});
            } else {
                Json v = jget(m_store.prop("browserViews"), "works");
                if (!v.is_object())
                    v = Json::object();
                v["classical"] = !jbool(v, "classical");
                m_ipc.call("browserView", Json{{"page", "works"}, {"view", v}});
            }
            return true;
        }
        if (k == 'J') {   // Roon's type-to-jump: the first row that starts with the text (or the date, number, length the sort is by)
            openPrompt("Jump to", "", [this](const std::string &t) { m_ipc.call("browserJump", Json{{"page", libPage(m_libTab)}, {"text", base::trimmed(t)}}); });
            return true;
        }
        const char *models[] = {"albums", "artists", "library:tracks", "library:composers", "library:works"};
        const client2::Model *m = m_store.findModel(models[m_libTab]);
        const int count = m ? m->count() : 0;
        ListState &st = m_libTab == 0 ? m_albums : m_libTab == 1 ? m_artists : m_libTab == 2 ? m_tracks : m_libTab == 3 ? m_composers : m_works;
        if (m_libTab == 0) {
            if (k == KeyLeft || k == 'h') {
                st.move(-1, count);
                return true;
            }
            if (k == KeyRight || k == 'l') {
                st.move(1, count);
                return true;
            }
            if (nav(st, count, k == KeyPageDown || k == KeyPageUp || ctrl ? 1 : m_gridCols))
                return true;
        } else if (nav(st, count)) {
            return true;
        }
        if (!m || !m->hasRow(st.sel))
            return false;
        const Json &row = m->row(st.sel);
        const std::string kind = m_libTab == 0 ? "album" : m_libTab == 1 ? "artist" : m_libTab == 2 ? "track" : m_libTab == 3 ? "artist" : "work";
        if (k == KeyEnter) {
            if (kind == "album")
                openAlbum(jstr(row, "key"));
            else if (kind == "artist")
                openArtist(jstr(row, "key"));
            else
                playItem(row, kind == "work" ? "work" : "track", "now");
            return true;
        }
        if (const std::string how = playMode(); !how.empty()) {
            playItem(row, kind, how);
            return true;
        }
        return false;
    }
    case View::Search: {
        if (k == '/' || (k == KeyEnter && searchRows().empty())) {
            m_searchEditing = true;
            searchTyped();
            return true;
        }
        if (k == 'F') {
            openPrompt("Filter the results (empty clears)", m_searchFilter, [this](const std::string &t) {
                m_searchFilter = base::trimmed(t);
                m_search = {};
            });
            return true;
        }
        if (k == 'O') {
            m_libOnly = !m_libOnly;
            m_search = {};
            showMessage(m_libOnly ? "Library only: on" : "Library only: off", 2000);
            return true;
        }
        const std::vector<Json> rows = searchRows();
        const int before = m_search.sel;
        if (nav(m_search, int(rows.size()))) {
            skipHeaders(m_search, rows, m_search.sel >= before ? 1 : -1);
            return true;
        }
        if (m_search.sel >= int(rows.size()) || rows.empty())
            return false;
        const Json &row = rows[size_t(m_search.sel)];
        const std::string kind = jstr(row, "kind");
        if (k == KeyEnter) {
            if (row.contains("_more"))
                openSearchAll(jstr(row, "_more"));
            else
                searchOpenRow(row);
            return true;
        }
        if (const std::string how = playMode(); !how.empty() && !row.contains("_more")) {
            playItem(row, kind, how);
            return true;
        }
        return false;
    }
    case View::Browse:
        return handleBrowse(e);
    case View::Muse: {
        if (arcMode()) {
            if (k != KeyEnter)
                return false;
            openArcMuse();
            return true;
        }
        const Json &d = m_store.prop("zoneDsp");
        const Json &c = jget(d, "config");
        if (k == 'b') {
            if (jbool(c, "isBypass") || jbool(c, "canRestore"))
                m_ipc.call("dspRestore");
            else if (jbool(c, "canBypass"))
                m_ipc.call("dspBypass");
            return true;
        }
        if (k == 'e') {
            m_ipc.call("setDspEnabled", Json{{"on", !jbool(c, "isEnabled")}});
            return true;
        }
        // Rows: header, items, header, presets (as drawMuse builds them).
        int count = 1;
        for (const auto &it : jget(d, "items"))
            if (!jstr(it, "title").empty())
                ++count;
        const int itemsEnd = count;
        const Json &presets = jget(c, "presets");
        if (presets.is_array() && !presets.empty())
            count += 1 + int(presets.size());
        const int before = m_muse.sel;
        if (nav(m_muse, count)) {
            if (m_muse.sel == 0 || m_muse.sel == itemsEnd)
                m_muse.sel += m_muse.sel >= before ? 1 : -1;
            m_muse.sel = std::clamp(m_muse.sel, 1, std::max(1, count - 1));
            return true;
        }
        if (k == KeyEnter) {
            int i = 0;
            for (const auto &it : jget(d, "items")) {
                if (jstr(it, "title").empty())
                    continue;
                if (++i == m_muse.sel) {
                    if (base::jboolOr(it, "canToggle", true))
                        m_ipc.call("setDspItemEnabled", Json{{"oid", jstr(it, "oid")}, {"on", !jbool(it, "enabled")}});
                    return true;
                }
            }
            const int pi = m_muse.sel - itemsEnd - 1;
            if (presets.is_array() && pi >= 0 && pi < int(presets.size())) {
                const std::string oid = jstr(presets[size_t(pi)], "oid");
                confirm("Load " + sanitize(jstr(presets[size_t(pi)], "name")) + "? This will replace the configuration for MUSE with the selected preset. It cannot be undone.",
                        [this, oid] { m_ipc.call("loadDspPreset", Json{{"oid", oid}}); });
            }
            return true;
        }
        return false;
    }
    case View::Album: {
        const Json &a = m_store.prop("album");
        const Json &tracks = jget(a, "tracks");
        const int count = tracks.is_array() ? int(tracks.size()) : 0;
        if (nav(m_album, count))
            return true;
        if (jstr(a, "key") != m_albumKey)
            return false;
        if (k == KeyEnter && count) {
            m_ipc.call("playAlbumTrack", Json{{"index", m_album.sel}, {"how", "from"}});
            return true;
        }
        if (const std::string how = playMode(); !how.empty()) {
            playItem(a, "album", how);
            return true;
        }
        if (k == 'i') {
            openAlbumInfo();
            return true;
        }
        if (k == 'c') {
            openAlbumCredits();
            return true;
        }
        if (k == 'D') {   // the disc headers
            openAlbumDiscs();
            return true;
        }
        if (k == 'C') {   // the credits of this track
            openTrackCreditsMenu();
            return true;
        }
        if (k == 'o') {   // the album's header menu
            openItemMenu("album", "", Json{{"context", "albumPage"}, {"title", jstr(a, "title")}, {"subtitle", jstr(a, "artist")}, {"image", jstr(a, "image")}, {"hidden", jbool(a, "hidden")}});
            return true;
        }
        if (k == 'A') {
            const Json &artists = jget(a, "artists");
            if (artists.is_array() && artists.size() == 1) {
                openArtist(jstr(artists[0], "key"));
            } else if (artists.is_array() && artists.size() > 1) {
                std::vector<MenuItem> items;
                for (const auto &ar : artists) {
                    const std::string key = jstr(ar, "key");
                    items.push_back({sanitize(jstr(ar, "name")), 0, [this, key] { openArtist(key); }});
                }
                openMenu("Go to", std::move(items));
            }
            return true;
        }
        return false;
    }
    case View::Artist: {
        const std::vector<Json> rows = artistRows();
        const int before = m_artist.sel;
        if (nav(m_artist, int(rows.size()))) {
            skipHeaders(m_artist, rows, m_artist.sel >= before ? 1 : -1);
            return true;
        }
        const Json &ar = m_store.prop("artist");
        if (jstr(ar, "key") != m_artistKey)
            return false;
        if (k == 'i') {
            openArtistInfo();
            return true;
        }
        if (k == 't') {   // Discography, Recordings, Compositions, Shows, Concerts, View all
            openArtistTabs();
            return true;
        }
        if (k == 'o') {   // the artist's header menu
            openItemMenu("artist", "", Json{{"context", "artistPage"}, {"title", jstr(ar, "name")}, {"image", jstr(ar, "image")}});
            return true;
        }
        if (const std::string how = playMode(); !how.empty()) {
            m_ipc.call("playArtist", Json{{"how", how}});
            showMessage("Playing " + str(ar, "name"), 3000);
            return true;
        }
        if (k == KeyEnter && m_artist.sel < int(rows.size())) {
            const Json &row = rows[size_t(m_artist.sel)];
            if (jstr(row, "kind") == "album")
                openAlbum(jstr(row, "key"));
            else if (!row.contains("_header"))
                playItem(row, "track", "now");
            return true;
        }
        return false;
    }
    }
    return false;
}

} // namespace loom::tui

namespace loom::tui {

// M on the row under the cursor: the item menu of whatever is selected in the view on screen.
bool App::menuKey()
{
    auto model = [this](const char *id, int sel, const std::string &kind, const std::string &ctx) {
        const client2::Model *m = m_store.findModel(id);
        if (!m || !m->hasRow(sel))
            return false;
        openRowMenu(m->row(sel), kind, ctx);
        return true;
    };
    switch (m_view) {
    case View::Library:
        switch (m_libTab) {
        case 0: return model("albums", m_albums.sel, "album", "grid");
        case 1: return model("artists", m_artists.sel, "artist", "grid");
        case 2: return model("library:tracks", m_tracks.sel, "track", "tracks");
        case 3: return model("library:composers", m_composers.sel, "composer", "grid");
        default: return model("library:works", m_works.sel, "work", "grid");
        }
    case View::Queue:
        return false;   // handleQueue: M on a queue row
    case View::Search: {
        const std::vector<Json> rows = searchRows();
        if (m_search.sel < int(rows.size()) && !rows[size_t(m_search.sel)].contains("_header")) {
            openRowMenu(rows[size_t(m_search.sel)], "", "search");
            return true;
        }
        return false;
    }
    case View::Album: {
        const Json &a = m_store.prop("album");
        const Json &tracks = jget(a, "tracks");
        if (jstr(a, "key") != m_albumKey)
            return false;
        if (m_album.sel >= 0 && m_album.sel < int(tracks.size())) {
            openRowMenu(tracks[size_t(m_album.sel)], "track", "albumTrack", Json{{"albumKey", m_albumKey}, {"trackIndex", m_album.sel}});
            return true;
        }
        return false;
    }
    case View::Artist: {
        const std::vector<Json> rows = artistRows();
        if (m_artist.sel < int(rows.size()) && !rows[size_t(m_artist.sel)].contains("_header")) {
            openRowMenu(rows[size_t(m_artist.sel)], "", "artistPage");
            return true;
        }
        return false;
    }
    case View::Browse: {
        const Json &row = browseRow(m_browse.sel);
        if (row.contains("_header") || row.is_null())
            return false;
        std::string kind = m_drillModel.empty() ? (m_browseTab == 1 ? "track" : m_browseTab == 3 ? "genre" : m_browseTab == 4 ? "tag" : m_browseTab == 5 ? "playlist" : "") : "";
        if (!jstr(row, "kind").empty() && m_drillModel.empty() && m_browseTab != 3 && m_browseTab != 4 && m_browseTab != 5)
            kind = "";   // the row names its own kind (Home shelves, Listen Later)
        if (!m_drillModel.empty() && jstr(row, "kind").empty())
            kind = m_drillKind == "playlist" ? "track" : "album";
        if (kind == "show")
            kind = "album";
        Json hint = Json::object();
        if (!m_drillModel.empty() && m_drillKind == "tag")
            hint["tagOid"] = jstr(m_store.prop("tagInfo"), "oid");
        if (!m_drillModel.empty() && m_drillKind == "playlist")
            hint["playlistItem"] = jstr(row, "key");
        openRowMenu(row, kind, m_browseTab == 1 ? "history" : m_browseTab == 2 ? "listenLater" : !m_drillModel.empty() ? (m_drillKind == "playlist" ? "playlistItem" : "tagItem") : "home", hint);
        return true;
    }
    case View::NowPlaying: {
        const Json &info = m_store.prop("nowPlayingInfo");
        if (jstr(info, "oid").empty())
            return false;
        openItemMenu("track", jstr(info, "oid"), Json{{"context", "nowPlaying"}, {"title", jstr(info, "title")}});
        return true;
    }
    default:
        return false;
    }
}

} // namespace loom::tui
