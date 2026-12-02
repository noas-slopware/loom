// Now Playing's pages (Roon's page list: Now Playing, Lyrics, Artist photo, Composition, Review, Bio, Credits, Disc) as one
// panel with a tab line, and the Customize list. Data: nowPlayingInfo, nowPlayingFile, nowPlayingArtist, nowPlayingBio.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::tui {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using client2::sanitize;

namespace {
std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }

const char *pageTitle(const std::string &t)
{
    return t == "Nowplaying" ? "Now Playing" : t == "Lyrics" ? "Lyrics" : t == "Clean" ? "Artist photo" : t == "Composition" ? "Composition" : t == "Review" ? "Review" : t == "Bio" ? "Bio" : t == "Credits" ? "Credits" : "Page";
}
} // namespace

void App::openNowPlayingPages()
{
    m_ipc.call("nowPlayingDetails", Json{{"on", true}});
    auto tab = std::make_shared<int>(0);
    pushPanel("Now Playing", [this, tab](std::vector<PRow> &rows) {
        std::vector<std::string> pages;
        for (const auto &p : m_store.prop("nowPlayingPages"))
            if (jbool(p, "checked"))
                pages.push_back(jstr(p, "type"));
        if (pages.empty())
            pages = {"Nowplaying"};
        *tab = std::clamp(*tab, 0, int(pages.size()) - 1);
        std::string bar;
        for (size_t i = 0; i < pages.size(); ++i)
            bar += (int(i) == *tab ? "[ " : "  ") + std::string(pageTitle(pages[i])) + (int(i) == *tab ? " ]" : "  ");
        rows.push_back(pHead(bar));
        rows.push_back(pItem("Customize…", "", [this] { openNowPlayingCustomize(); }));
        const Json &info = m_store.prop("nowPlayingInfo");
        const Json &file = m_store.prop("nowPlayingFile");
        const Json &np = jget(zone(), "nowPlaying");
        const std::string page = pages[size_t(*tab)];
        if (jstr(np, "title").empty()) {
            rows.push_back(pText("Nothing playing.", true));
            return;
        }
        if (page == "Nowplaying") {
            rows.push_back(pHead(s(np, "title")));
            for (const auto &p : jget(info, "mainPerformers"))
                rows.push_back(pItem(s(p, "name"), "", [this, k = jstr(p, "key")] {
                    closePanels();
                    openArtist(k);
                }));
            if (jget(info, "performedBy").is_array() && jget(info, "performedBy").size() > jget(info, "mainPerformers").size())
                rows.push_back(pItem("More...", "", [this] { openAlbumCreditsOfPlaying(); }));
            rows.push_back(pItem(s(np, "album"), s(file, "showLine"), [this, k = jstr(info, "albumKey")] {
                closePanels();
                openAlbum(k);
            }));
            if (jbool(file, "isShow") && !s(file, "showDate").empty())
                rows.push_back(pText(s(file, "showDate") + (s(file, "showLocation").empty() ? "" : " · " + s(file, "showLocation")), true));
            if (!jbool(file, "albumInLibrary") && !jstr(info, "albumKey").empty() && jget(file, "albumInLibrary").is_boolean())
                rows.push_back(pItem("Add album to library", "", [this, ao = jstr(jget(file, "album"), "oid")] { m_ipc.call("itemAction", Json{{"kind", "album"}, {"oid", ao}, {"action", "addLibrary"}, {"args", Json::object()}}); }));
            const Json &f = jget(file, "file");
            if (f.is_object()) {
                std::string q = s(f, "formatText").empty() ? s(info, "format") : s(f, "formatText");
                if (jbool(f, "corrupt"))
                    q += "  CORRUPT";
                if (!q.empty())
                    rows.push_back(pField("Format", q, nullptr));
                {   // NP-35: "<n.n> LU" ("0.0 LU" when unknown); Enter explains it (Roon's loudness menu)
                    char lu[32];
                    snprintf(lu, sizeof lu, "%.1f LU", jdouble(f, "loudnessRange"));
                    rows.push_back(pItem("Dynamic range", lu, [this] {
                        pushPanel("Dynamic range", [this](std::vector<PRow> &rs) {
                            addWrapped(rs, "Dynamic range measures the difference in volume between the softest and the loudest portions of a track or album. It is most useful when comparing different releases of the same material.");
                        }, "Enter: choose   Esc: back");
                    }));
                }
            }
            const client2::Model *q = m_store.findModel("queue");
            for (int i = 0; q && i < q->count(); ++i)
                if (q->hasRow(i) && jstr(q->row(i), "kind") == "now") {
                    if (jbool(q->row(i), "fromRadio"))
                        rows.push_back(pText("Picked by Roon Radio", true));
                    if (jint(q->row(i), "partCount") > 1)
                        rows.push_back(pText("Part " + std::to_string(jint(q->row(i), "currentPart")) + " of " + std::to_string(jint(q->row(i), "partCount")), true));
                }
            const Json &z = zone();
            if (jstr(z, "mode") == "Channel") {
                const Json &ch = jget(z, "channel");
                rows.push_back(pHead("Live Radio"));
                rows.push_back(pField("Station", s(ch, "name"), nullptr));
                rows.push_back(pField("Now", s(ch, "title"), nullptr));
                rows.push_back(pField("", s(ch, "subtitle"), nullptr));
                if (!s(ch, "location").empty())
                    rows.push_back(pField("Location", s(ch, "location"), nullptr));
            } else if (jstr(z, "mode").rfind("AudioInput", 0) == 0) {
                const Json &ai = jget(z, "audioInput");
                rows.push_back(pHead("Audio input"));
                rows.push_back(pField("Source", s(ai, "displayName"), nullptr));
                rows.push_back(pField("", s(ai, "twoLine1") + " " + s(ai, "twoLine2"), nullptr));
                rows.push_back(pItem("Stop", "", [this] { m_ipc.call("stop"); }));
            }
        } else if (page == "Lyrics") {
            if (m_lines.empty())
                rows.push_back(pText("No lyrics for " + s(np, "title"), true));
            for (const auto &l : m_lines)
                rows.push_back(pText(sanitize(l.text)));
            const Json &lc = m_store.prop("lyricsCredit");
            if (!s(lc, "author").empty())
                rows.push_back(pText(" - " + s(lc, "author") + (s(lc, "publisher").empty() ? "" : " (" + s(lc, "publisher") + ")") + "   Lyrics Licensed & Provided by LyricFind", true));
        } else if (page == "Clean") {
            rows.push_back(pHead("Artist photo"));
            for (const auto &p : jget(file, "performers"))
                rows.push_back(pItem(s(p, "name"), "", [this, k = jstr(p, "key")] {
                    closePanels();
                    openArtist(k);
                }));
            if (jget(file, "performers").empty())
                rows.push_back(pText("The photo shows in the GUI frontends; the performers are listed here.", true));
        } else if (page == "Composition") {
            const Json &comp = jget(info, "composition");
            rows.push_back(pHead(s(comp, "title").empty() ? s(np, "title") : s(comp, "title")));
            for (const auto &c : jget(info, "composedBy"))
                rows.push_back(pItem("Composed by " + s(c, "name"), "", [this, k = jstr(c, "key")] {
                    closePanels();
                    openArtist(k);
                }));
            // NP-43: the work's description (Roon's localized text blocks), one block per source.
            if (jget(comp, "texts").is_array() && !jget(comp, "texts").empty()) {
                for (const auto &t : jget(comp, "texts")) {
                    rows.push_back(pHead("About this composition" + (s(t, "source").empty() ? std::string() : " · " + s(t, "source"))));
                    addWrapped(rows, jstr(t, "text"));
                    for (const auto &m : jget(t, "mentions"))
                        rows.push_back(pItem("Mentioned in this description: " + s(m, "name"), "", [this, k = jstr(m, "key"), kind = jstr(m, "kind")] {
                            closePanels();
                            if (kind == "artist" || kind == "composer")
                                openArtist(k);
                            else if (kind == "work")
                                openWork(k);
                        }));
                }
            } else {
                rows.push_back(pText("Composition description", true));
            }
            const Json &a = jget(file, "album");
            if (jget(a, "workKey").is_string())
                rows.push_back(pItem("Open the composition", "", [this, k = jstr(a, "workKey")] { openWork(k); }));
        } else if (page == "Review") {
            const Json &a = jget(file, "album");
            rows.push_back(pHead(s(np, "album")));
            auto fact = [&](const char *l, const std::string &v) {
                if (!v.empty())
                    rows.push_back(pField(l, v, nullptr));
            };
            fact("Released", s(a, "releaseDate"));
            fact("Added", s(a, "added"));
            fact("Rating", jint(a, "rating") > 0 ? std::to_string(jint(a, "rating")) : std::string());
            for (const auto &r : jget(a, "reviews")) {
                rows.push_back(pHead("About this album" + (s(r, "source").empty() ? std::string() : " · " + s(r, "source"))));
                addWrapped(rows, jstr(r, "text"));
                for (const auto &m : jget(r, "mentions"))
                    rows.push_back(pItem("Mentioned in this review: " + s(m, "name"), "", [this, k = jstr(m, "key"), kind = jstr(m, "kind")] {
                        closePanels();
                        if (kind == "album")
                            openAlbum(k);
                        else
                            openArtist(k);
                    }));
            }
            if (!jget(a, "reviews").is_array() || jget(a, "reviews").empty())
                rows.push_back(pText("No review for this album.", true));
        } else if (page == "Bio") {
            const Json &bio = m_store.prop("nowPlayingBio");
            const Json &pa = m_store.prop("nowPlayingArtist");
            if (jget(bio, "performers").is_array() && jget(bio, "performers").size() > 1) {
                rows.push_back(pItem(s(pa, "name"), "choose another performer", [this, bio] {
                    std::vector<MenuItem> items;
                    for (size_t i = 0; i < jget(bio, "performers").size(); ++i) {
                        const int idx = int(i);
                        items.push_back({sanitize(jstr(jget(bio, "performers")[i], "name")), 0, [this, idx] { m_ipc.call("nowPlayingBioIndex", Json{{"index", idx}}); }});
                    }
                    openMenu("Performers", std::move(items));
                }));
            } else {
                rows.push_back(pHead(s(pa, "name")));
            }
            if (!s(pa, "born").empty())
                rows.push_back(pField("Born", s(pa, "born") + s(pa, "agedText"), nullptr));
            if (!s(pa, "from").empty())
                rows.push_back(pField("From", s(pa, "from"), nullptr));
            if (!s(pa, "bio").empty())
                addWrapped(rows, jstr(pa, "bio"));
            for (const auto &b : jget(pa, "bioSources")) {
                rows.push_back(pHead("Biography" + (s(b, "source").empty() ? std::string() : " · " + s(b, "source"))));
                addWrapped(rows, jstr(b, "text"));
            }
            if (s(pa, "bio").empty() && jget(pa, "bioSources").empty())
                rows.push_back(pText("No biography for this artist.", true));
            rows.push_back(pItem("Open the artist page", "", [this, k = jstr(pa, "key")] {
                closePanels();
                openArtist(k);
            }));
        } else if (page == "Credits") {
            std::string section;
            for (const auto &c : jget(file, "credits")) {
                if (jstr(c, "section") != section) {
                    section = jstr(c, "section");
                    rows.push_back(pHead(sanitize(section)));
                }
                rows.push_back(pItem(s(c, "name"), s(c, "role"), [this, k = jstr(c, "key")] {
                    closePanels();
                    openArtist(k);
                }));
            }
            if (jget(file, "credits").empty())
                rows.push_back(pText("No credits.", true));
            for (const auto &r : jget(file, "releaseInformation"))
                rows.push_back(pField(s(r, "label"), s(r, "value"), nullptr));
        }
        if (jint(file, "discNumber") > 0 && page == "Nowplaying")
            rows.push_back(pField("Disc", std::to_string(jint(file, "discNumber")), nullptr));
    }, "Left / Right: page   Enter: open   Esc: close", [this] { m_ipc.call("nowPlayingDetails", Json{{"on", false}}); }, [tab](const InputEvent &e, Panel &p) {
        if (e.key == KeyRight || e.key == 'l') {
            ++*tab;
            p.st = {};
            return true;
        }
        if (e.key == KeyLeft || e.key == 'h') {
            *tab = std::max(0, *tab - 1);
            p.st = {};
            return true;
        }
        return false;
    });
}

void App::openAlbumCreditsOfPlaying()
{
    m_ipc.call("trackAction", Json{{"oid", jstr(m_store.prop("nowPlayingInfo"), "oid")}, {"action", "credits"}});
}

void App::openNowPlayingCustomize()
{
    pushPanel("Customize Now Playing", [this](std::vector<PRow> &rows) {
        const Json list = m_store.prop("nowPlayingPages");
        if (!list.is_array())
            return;
        for (size_t i = 0; i < list.size(); ++i) {
            const size_t idx = i;
            rows.push_back(pToggle(pageTitle(jstr(list[i], "type")), jbool(list[i], "checked"), [this, list, idx] {
                Json l = list;
                l[idx]["checked"] = !jbool(l[idx], "checked");
                m_ipc.call("setSetting", Json{{"key", "nowPlayingPages"}, {"value", l}});
            }));
            rows.back().alt = [this, list, idx] {
                std::vector<MenuItem> items;
                if (idx > 0)
                    items.push_back({"Move up", 0, [this, list, idx] { Json l = list; std::swap(l[idx], l[idx - 1]); m_ipc.call("setSetting", Json{{"key", "nowPlayingPages"}, {"value", l}}); }});
                if (idx + 1 < list.size())
                    items.push_back({"Move down", 0, [this, list, idx] { Json l = list; std::swap(l[idx], l[idx + 1]); m_ipc.call("setSetting", Json{{"key", "nowPlayingPages"}, {"value", l}}); }});
                openMenu("Page", std::move(items));
            };
        }
        rows.push_back(settingToggle("Show lyrics on Now Playing", "nowPlayingLyrics"));
        rows.push_back(settingToggle("Show track format", "nowPlayingFormat"));
    }, "Space: show or hide the page   M: move   Esc: back");
}

} // namespace loom::tui
