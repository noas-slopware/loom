// Year On Record in the terminal: the recap's pages as text, one at a time, with the page's picture beside them and the
// music loomd plays behind it (docs/ipc-protocol.md "Year On Record").
#include "App.h"

#include "base/ShareTargets.h"
#include "base/Strings.h"

#include <algorithm>
#include <cstdlib>
#include <set>

namespace loom::tui {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::displayWidth;
using client2::sanitize;

namespace {
std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }

std::string rich(const Json &runs)
{
    std::string out;
    if (runs.is_array())
        for (const auto &r : runs)
            out += jstr(r, "t");
    return sanitize(out);
}

std::string album(const Json &a)
{
    const std::string title = s(a, "work").empty() ? s(a, "title") : s(a, "work"), by = s(a, "artist");
    return title.empty() || by.empty() ? title + by : title + " by " + by;
}

std::string cols(std::string t, int width)
{
    t = client2::truncateCols(t, width);
    return t + std::string(size_t(std::max(0, width - displayWidth(t))), ' ');
}

std::string bar(int64_t share, int width)
{
    std::string out;
    for (int64_t i = 0, n = share > 0 ? std::max<int64_t>(1, share * width / 100) : 0; i < n; ++i)
        out += "█";
    return out;
}

const char *const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
constexpr int kMonthDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

int daysIn(int year, int month) { return kMonthDays[month - 1] + (month == 2 && ((year % 4 == 0 && year % 100) || year % 400 == 0)); }

// "Jan  ■·■■…": a day with music is a full square.
std::string monthLine(int year, int month, const std::set<int> &played)
{
    std::string out = std::string(kMonths[month - 1]) + "  ";
    for (int d = 1; d <= daysIn(year, month); ++d)
        out += played.contains(d) ? "■" : "·";
    return out;
}

// The picture beside a page: its person, else its first record.
std::string pictureOf(const Json &p)
{
    if (!jstr(p, "image").empty())
        return jstr(p, "image");
    if (!jstr(jget(p, "album"), "image").empty())
        return jstr(jget(p, "album"), "image");
    for (const char *list : {"albums", "tracks", "top", "tiles", "performers", "groups"})
        if (const Json &l = jget(p, list); l.is_array())
            for (const auto &row : l) {
                if (!jstr(row, "image").empty())
                    return jstr(row, "image");
                for (const auto &a : jget(row, "albums"))
                    if (!jstr(a, "image").empty())
                        return jstr(a, "image");
            }
    return {};
}
} // namespace

bool App::yearOnRecordOffered() const
{
    return feature("yearOnRecord") && jbool(m_store.prop("libraryStatus"), "yearOnRecord");
}

void App::openYearOnRecord()
{
    if (m_yor)
        return;
    m_yor = true;
    m_yorPage = 0;
    m_yorMusic = m_yorSharing = false;
    m_ipc.call("yearOnRecordOpen", Json{{"hold", true}});
    pushPanel("Your Year On Record", [this](std::vector<PRow> &rows) { drawYearOnRecord(rows); }, {},
              [this] {
                  m_yor = false;
                  m_ipc.call("yearOnRecordClose");
              },
              [this](const InputEvent &e, Panel &p) {
                  const int pages = int(jget(m_store.prop("yearOnRecord"), "pages").size());
                  const Json &sound = m_store.prop("yearOnRecordSound");
                  const bool music = !jstr(sound, "state").empty();
                  auto turn = [&](int by) {
                      const int to = std::clamp(m_yorPage + by, 0, pages);
                      if (to != m_yorPage && pages) {
                          m_yorPage = to;
                          p.st = {};
                          yearOnRecordChanged();
                      }
                      return true;
                  };
                  if (e.key == KeyRight || e.key == 'l' || e.key == 'n' || (e.key == KeyEnter && p.scrollOnly))
                      return turn(1);
                  if (e.key == KeyLeft || e.key == 'h' || e.key == 'p' || e.key == KeyBackspace)
                      return turn(-1);
                  if (!music)
                      return false;
                  if (e.key == ' ')
                      m_ipc.call("yearOnRecordSoundtrack", Json{{"action", jstr(sound, "state") == "playing" ? "pause" : "resume"}});
                  else if (e.key == 'm')
                      m_ipc.call("yearOnRecordSoundtrack", Json{{"muted", !jbool(sound, "muted")}});
                  else if (e.key == '+' || e.key == '=' || e.key == '-')
                      m_ipc.call("yearOnRecordSoundtrack", Json{{"volume", std::clamp(base::jdouble(sound, "volume") + (e.key == '-' ? -0.1 : 0.1), 0.0, 1.0)}});
                  else
                      return false;
                  return true;
              });
}

// The recap arrived, went away, or another page is up.
void App::yearOnRecordChanged()
{
    if (!m_yor)
        return;
    const Json &y = m_store.prop("yearOnRecord");
    if (!y.is_object() || y.empty()) {   // closed elsewhere, or loomd started over
        m_yor = false;
        closePanels();
        return;
    }
    if (jstr(y, "status") != "ok")
        return;
    // The music plays on the machine loomd runs on: over SSH nobody sits there.
    if (!m_yorMusic && !std::getenv("SSH_CONNECTION")) {
        m_yorMusic = true;
        m_ipc.call("yearOnRecordSoundtrack", Json{{"action", "start"}});
    }
    const bool sharing = m_yorPage >= int(jget(y, "pages").size());
    if (m_yorMusic && sharing != m_yorSharing) {
        m_yorSharing = sharing;
        m_ipc.call("yearOnRecordSoundtrack", Json{{"sharing", sharing}});
    }
}

void App::openYearOnRecordShare(const Json &page)
{
    const std::string text = "My Year On Record " + std::to_string(jint(m_store.prop("yearOnRecord"), "year")) + "\n"
        + base::replaceAll(base::replaceAll(jstr(page, "eyebrow"), "Your ", "My "), " your ", " my ") + ": " + jstr(page, "fact");
    openMenu("Share", {{"Copy the text", 'c', [this, text] {
                            copyText(text);
                            showMessage("Copied.", 3000);
                        }},
                       {"Share on Mastodon", 'm', [this, text] { openCompose("mastodon", "Mastodon", text); }},
                       {"Share on Bluesky", 'b', [this, text] { openCompose("bluesky", "Bluesky", text); }}});
}

void App::drawYearOnRecord(std::vector<PRow> &rows)
{
    const Json &y = m_store.prop("yearOnRecord");
    Panel &panel = *m_panels.back();
    const std::string status = jstr(y, "status");
    panel.picture.clear();
    if (status != "ok") {
        panel.title = "Your Year On Record";
        panel.hint = "Esc: close";
        const bool waits = status.empty() || status == "loading";
        rows.push_back(pHead(waits || s(y, "title").empty() ? "Getting your year ready." : s(y, "title")));
        if (!waits)
            addWrapped(rows, jstr(y, "text"));
        if (jbool(y, "canRetry"))
            rows.push_back(pItem("Try again", "", [this] { m_ipc.call("yearOnRecordOpen", Json{{"hold", true}}); }));
        return;
    }
    const Json &pages = jget(y, "pages");
    const int count = int(pages.size());
    m_yorPage = std::clamp(m_yorPage, 0, count);
    const Json &sound = m_store.prop("yearOnRecordSound");
    const std::string year = std::to_string(jint(y, "year"));
    panel.title = "Your Year On Record " + year + "   " + std::to_string(m_yorPage + 1) + "/" + std::to_string(count + 1);
    panel.hint = std::string("Left / Right: pages   ")
        + (jstr(sound, "state").empty() ? "" : std::string(jstr(sound, "state") == "playing" ? "Space: pause music   " : "Space: play music   ") + (jbool(sound, "muted") ? "m: unmute   " : "m: mute   "))
        + "Esc: close";

    if (m_yorPage == count) {
        rows.push_back(pHead("Thanks for listening."));
        rows.push_back(pText("Now share the love. Choose a line to share it.", true));
        rows.push_back(pText(""));
        for (const auto &p : pages)
            rows.push_back(pField(cols(s(p, "eyebrow"), 24), s(p, "fact"), [this, p] { openYearOnRecordShare(p); }));
        return;
    }

    const Json &p = pages[size_t(m_yorPage)];
    const std::string kind = jstr(p, "kind");
    panel.picture = pictureOf(p);
    const int width = m_screen.cols() - panelPictureCols(panel, m_screen.rows()) - 6;
    auto para = [&](const std::string &text, bool dim = false) {
        if (!text.empty())
            for (const std::string &l : wrap(text, width))
                rows.push_back(pText(l, dim));
    };
    auto big = [&](const std::string &text) {
        if (!text.empty())
            for (const std::string &l : wrap(text, width))
                rows.push_back(pHead(l));
    };
    auto gap = [&] {
        if (!rows.empty() && !(rows.back().kind == PRow::Text && rows.back().text.empty()))
            rows.push_back(pText(""));
    };
    // A line with a figure at its end, the figures in one column.
    auto line = [&](const std::string &left, const std::string &right = {}) {
        rows.push_back(pText(right.empty() ? client2::truncateCols(left, width) : cols(left, std::min(60, width - 12)) + "  " + right));
    };
    auto records = [&](const Json &list, bool numbered = false) {
        int n = 0;
        if (list.is_array())
            for (const auto &a : list) {
                if (album(a).empty())
                    continue;
                ++n;
                line((numbered ? std::to_string(n) + ". " : std::string()) + album(a), s(a, "time"));
                if (!s(a, "note").empty())
                    rows.push_back(pText(std::string(numbered ? "   " : "  ") + client2::truncateCols(s(a, "note"), width - 3), true));
            }
    };
    auto more = [&] {
        if (jint(p, "more") > 0)
            rows.push_back(pText("and " + std::to_string(jint(p, "more")) + " more", true));
    };
    auto stated = [&](const char *what, const char *call, const std::string &label, const std::string &done) {
        const Json &st = jget(y, what);
        const std::string state = jstr(st, "state");
        PRow r = pItem(state == "busy" ? label + "…" : state == done && !s(st, "text").empty() ? s(st, "text") : label, "", [this, call] { m_ipc.call(call); });
        r.enabled = state != "busy" && state != done;
        rows.push_back(r);
        if (state == "failed" || (state == "error" && !s(st, "text").empty())) {
            rows.push_back(pText(s(st, "text")));
            rows.back().err = true;
        }
    };
    auto headline = [&] { return jget(p, "headline").is_array() ? rich(jget(p, "headline")) : s(p, "headline"); };
    auto text = [&](const char *key) { return jget(p, key).is_array() ? rich(jget(p, key)) : s(p, key); };

    rows.push_back(pText(s(p, "eyebrow"), true));
    if (kind == "opening") {
        big(headline());
        gap();
        for (const auto &l : jget(p, "lines"))
            if (l.is_string())
                para(l.get<std::string>());
        para(text("began"));
    } else if (kind == "timeWellSpent") {
        big(s(p, "headline"));
        big(s(p, "minutesText") + " " + s(p, "unit"));
        para(s(p, "comparison"));
        gap();
        std::map<std::pair<int, int>, std::set<int>> months;
        const Json &cal = jget(p, "calendar");
        for (const auto &d : jget(cal, "played"))
            if (int yy, mm, dd; d.is_string() && std::sscanf(d.get<std::string>().c_str(), "%d-%d-%d", &yy, &mm, &dd) == 3 && mm >= 1 && mm <= 12)
                months[{yy, mm}].insert(dd);
        int fy = 0, fm = 0, ty = 0, tm = 0;
        if (std::sscanf(jstr(cal, "from").c_str(), "%d-%d", &fy, &fm) == 2 && std::sscanf(jstr(cal, "through").c_str(), "%d-%d", &ty, &tm) == 2 && fm >= 1 && fm <= 12
            && ty - fy <= 1)
            for (; fy < ty || (fy == ty && fm <= tm); ++fm) {
                if (fm > 12)
                    fm = 1, ++fy;
                rows.push_back(pText(monthLine(fy, fm, months[{fy, fm}])));
            }
        gap();
        para(s(p, "streak"));
        para(s(p, "days"));
    } else if (kind == "topArtist") {
        big(s(p, "name"));
        para(s(p, "time"));
        para(s(p, "share"));
        gap();
        para(text("discography"));
        for (const auto &a : jget(p, "albums"))
            if (jbool(a, "played") && !album(a).empty())
                line("■ " + s(a, "title"));
        para(s(p, "also"), true);
    } else if (kind == "yourComposer") {
        big(s(p, "name"));
        para(text("line"));
        para(text("hook"));
        for (const auto &f : jget(p, "performers")) {
            gap();
            line(s(f, "name"), s(f, "time"));
            for (const auto &a : jget(f, "albums"))
                rows.push_back(pText("  " + client2::truncateCols(s(a, "work").empty() ? s(a, "title") : s(a, "work"), width - 2), true));
        }
        if (const Json &o = jget(p, "others"); !s(o, "name").empty()) {
            gap();
            line(s(o, "name"), s(o, "time"));
            para(s(o, "detail"), true);
        }
    } else if (kind == "creditedPerformer") {
        big(s(p, "name"));
        para(text("line"));
        para(s(p, "summary"));
        for (const auto &g : jget(p, "groups")) {
            gap();
            para(rich(jget(g, "label")), true);
            records(jget(g, "albums"));
        }
    } else if (kind == "genres") {
        big(headline());
        para(text("line"));
        gap();
        for (const char *list : {"top", "rest"})
            for (const auto &g : jget(p, list)) {
                const int64_t share = jint(g, "share");
                rows.push_back(pText(cols(s(g, "name"), 22) + cols(std::to_string(share) + "%", 5) + bar(share, std::max(8, width - 30))));
                if (!s(g, "artist").empty())
                    rows.push_back(pText("  " + client2::truncateCols(s(g, "artist") + (s(g, "album").empty() ? "" : " · " + s(g, "album")), width - 2), true));
            }
        if (jint(p, "othersShare") > 0)
            rows.push_back(pText(cols("Others", 22) + cols(std::to_string(jint(p, "othersShare")) + "%", 5) + bar(jint(p, "othersShare"), std::max(8, width - 30))));
    } else if (kind == "shelf") {
        big(headline());
        para(text("line"));
        gap();
        for (const auto &t : jget(p, "tiles")) {
            if (!s(t, "month").empty())
                rows.push_back(pText(s(t, "month"), true));
            else if (!album(t).empty())
                line("  " + album(t));
        }
        more();
    } else if (kind == "biggestMonth") {
        big(s(p, "month") + " " + s(p, "headline"));
        para(text("line"));
        gap();
        const Json &cal = jget(p, "calendar");
        std::set<int> played;
        for (const auto &d : jget(cal, "played"))
            if (d.is_number())
                played.insert(d.get<int>());
        if (const int m = int(jint(cal, "month")); m >= 1 && m <= 12)
            rows.push_back(pText(monthLine(int(jint(cal, "year")), m, played)));
        para(s(p, "through"), true);
        gap();
        records(jget(p, "albums"));
        para(s(p, "note"), true);
    } else if (kind == "soundOfYourYear") {
        big(headline());
        para(text("line"));
        gap();
        for (const auto &b : jget(p, "bars")) {
            rows.push_back(pText(cols(s(b, "label"), 14) + cols(std::to_string(jint(b, "share")) + "%", 5) + bar(jint(b, "share"), std::max(8, width - 22))));
            for (const auto &part : jget(b, "parts"))
                if (jint(part, "share") > 0)
                    rows.push_back(pText("  " + s(part, "label") + "  " + std::to_string(jint(part, "share")) + "%", true));
        }
        gap();
        para(s(p, "note"), true);
    } else if (kind == "topTracks") {
        const Json &tracks = jget(p, "tracks");
        if (tracks.is_array() && !tracks.empty()) {
            big(s(tracks[0], "title"));
            para(s(tracks[0], "artist") + (s(tracks[0], "album").empty() ? "" : " · " + s(tracks[0], "album")));
        }
        para(text("line"));
        gap();
        if (jbool(p, "canSave")) {
            stated("play", "yearOnRecordPlay", "Play", "-");
            stated("playlist", "yearOnRecordSavePlaylist", "Save as a playlist", "saved");
            gap();
        }
        // Rows of their own, so the keys reach the end of a long list.
        for (const auto &t : tracks)
            rows.push_back(pItem(std::to_string(jint(t, "rank")) + ". " + album(t), s(t, "plays"), nullptr));
    } else if (kind == "forNext") {
        big(s(jget(p, "album"), "title"));
        para(s(jget(p, "album"), "artist") + (s(p, "year").empty() ? "" : " · " + s(p, "year")), true);
        gap();
        para(headline());
        para(text("reason"));
        gap();
        if (jbool(p, "canAdd"))
            stated("listenLater", "yearOnRecordListenLater", "Add to Listen Later", "added");
    } else if (kind == "endCredits") {
        big(headline());
        gap();
        for (const auto &r : jget(p, "rows"))
            rows.push_back(pText(cols(s(r, "role"), std::min(28, width / 2)) + "  " + s(r, "name")));
        for (const auto &m : jget(p, "months")) {
            gap();
            rows.push_back(pHead(s(m, "month")));
            for (const auto &t : jget(m, "tracks"))
                line(album(t));
        }
    } else {   // soundedLike, startToFinish, topAlbums, and pages a later Core adds
        big(headline());
        para(text("line"));
        gap();
        records(jget(p, "albums"), kind == "topAlbums");
        more();
    }
}

} // namespace loom::tui
