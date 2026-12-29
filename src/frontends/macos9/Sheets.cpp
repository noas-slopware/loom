#include "Sheets.h"
#include "Editors.h"

#include "App.h"
#include "Extras.h"
#include "Dialog.h"
#include "FormRows.h"
#include "Pages.h"
#include "Text.h"

#include "base/ShareTargets.h"
#include "daemon2/Ipc.h"

#include <InternetConfig.h>

#include <algorithm>
#include <format>
#include <map>
#include <memory>

namespace loom::macos9 {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;

namespace {

void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }
Rich plain(std::string s) { return {{std::move(s)}}; }

// ---- file info, lyrics, credits

class Sheet : public Window {
public:
    Sheet() : Window(Kind::Document, "Info", box(90, 90, 460, 360))
    {
        minWidth = 280;
        minHeight = 160;
        m_page = add<Page>();
        focus(m_page);
        fill();
    }
    ~Sheet() override
    {
        open = nullptr;
        call("clearTrackSheet");
    }

    void fill()
    {
        const Json &s = Backend::get().prop("trackSheet");
        const std::string kind = jstr(s, "kind"), title = jstr(s, "title");
        std::vector<Block> out;
        const auto table = [&](std::string id, std::string heading, const Json &rows) {
            Block b{.kind = Block::Kind::Facts, .id = std::move(id), .title = std::move(heading)};
            for (const Json &r : asArray(rows))
                b.facts.emplace_back(jstr(r, "label"), plain(jstr(r, "value")));
            out.push_back(std::move(b));
        };
        std::string name = "Credits", path;
        for (const Json &r : asArray(jget(s, "rows")))
            if (jstr(r, "label") == "File path")
                path = jstr(r, "value");
        if (kind == "lyrics") {
            name = "Lyrics";
            const std::string by = firstOf(s, {"byline", "footer"});
            if (base::trimmed(jstr(s, "text")).empty()) {
                setTitle(name);
                m_page->set({{.kind = Block::Kind::Text, .id = "none", .title = title, .text = plain("No lyrics found for this track.")}});
                return;
            }
            const bool large = App::get().prefs.boolValue("largeLyrics");
            Rich about;
            if (const std::string album = jstr(s, "albumTitle"), key = jstr(s, "albumKey"); !album.empty() && !key.empty())
                about = {{"on "}, {album, [key](bool apart) { App::get().open("album", Json{{"key", key}}, apart); }}, {"\n"}};
            about.push_back({large ? "Smaller text" : "Larger text", [this, large](bool) {
                                 App::get().prefs.setValue("largeLyrics", !large);
                                 App::get().prefs.sync();
                                 fill();
                             }});
            out.push_back({.kind = Block::Kind::Text, .id = "about", .text = std::move(about)});
            out.push_back({.kind = Block::Kind::Text, .id = "lyrics", .title = title, .text = plain(jstr(s, "text") + (by.empty() ? "" : "\n\n" + by) + "\n")});
            out.back().large = large;
            if (const std::string whose = jstr(s, "licensedBy"), url = jstr(s, "licenseUrl"); !whose.empty())
            {
                Span by{whose};
                if (!url.empty())
                    by.run = [url](bool) { openInBrowser(url); };
                out.back().text.push_back(std::move(by));
            }
        } else if (kind == "info") {
            name = jstr(s, "heading").empty() ? "File Info" : capitals(jstr(s, "heading"));
            const Json &items = jget(s, "items");
            if (items.is_array() && items.size() > 1)
                for (size_t i = 0; i < items.size(); ++i)
                    table("item" + std::to_string(i), jstr(items[i], "title"), jget(items[i], "rows"));
            else
                table("item", title, jget(s, "rows"));
            if (!path.empty())
                out.push_back({.kind = Block::Kind::Text, .id = "path", .text = {{"Copy file path", [path](bool) {
                                   copyText(path);
                                   App::get().message("Copied to the Clipboard.");
                               }}}});
            if (const Json file = jget(s, "file"); !asArray(jget(file, "fileTags")).empty())
                out.push_back({.kind = Block::Kind::Text, .id = "tags", .text = {{"File tags", [file](bool) { fileTags(file); }}}});
            if (const std::string url = jstr(s, "url"); !url.empty())
                out.push_back({.kind = Block::Kind::Text, .id = "url", .text = {{"View on " + (jstr(s, "service").empty() ? "the service" : jstr(s, "service")), [url](bool) { openInBrowser(url); }}}});
        } else {
            // Whose they are, and in which order.
            Rich of = plain(title);
            if (const std::string album = jstr(s, "albumTitle"), at = jstr(s, "albumKey"); !album.empty()) {
                of.push_back({" on "});
                of.push_back({album, [at](bool apart) { App::get().open("album", Json{{"key", at}}, apart); }});
            }
            bool first = true;
            for (const Json &p : asArray(jget(s, "mainPerformers"))) {
                of.push_back({first ? " by " : ", "});
                of.push_back({jstr(p, "name"), [p](bool apart) { openItem(p, "artist", apart); }});
                first = false;
            }
            of.push_back({"\nSort by "});
            of.push_back({m_byName ? "role" : "name", [this](bool) {
                              m_byName = !m_byName;
                              fill();
                          }});
            out.push_back({.kind = Block::Kind::Text, .id = "of", .text = std::move(of)});
            Json credits = asArray(jget(s, "credits"));
            if (m_byName) {   // a line for each person, with all they did
                Json people = Json::array();
                for (const Json &c : credits) {
                    const auto same = std::find_if(people.begin(), people.end(), [&](const Json &p) { return jstr(p, "name") == jstr(c, "name"); });
                    if (same == people.end())
                        people.push_back(c);
                    else if (("," + jstr(*same, "role") + ",").find(jstr(c, "role")) == std::string::npos)
                        (*same)["role"] = jstr(*same, "role") + ", " + jstr(c, "role");
                }
                std::stable_sort(people.begin(), people.end(), [](const Json &a, const Json &b) { return base::toLowerAscii(jstr(a, "name")) < base::toLowerAscii(jstr(b, "name")); });
                for (Json &p : people)
                    p["section"] = "";
                credits = std::move(people);
            }
            std::vector<std::pair<std::string, Block>> sections;
            for (const Json &c : credits) {
                const std::string section = jstr(c, "section"), key = jstr(c, "key"), oid = jstr(c, "oid");
                auto at = std::find_if(sections.begin(), sections.end(), [&](const auto &x) { return x.first == section; });
                if (at == sections.end())
                    at = sections.insert(at, {section, Block{.kind = Block::Kind::Facts, .id = "credits" + section, .title = section.empty() ? "Credits" : section}});
                Span who{jstr(c, "name")};
                std::string role = jstr(c, "role");
                if (!key.empty() || !oid.empty())
                    who.run = [key, oid](bool apart) { openItem(Json{{"key", key}, {"oid", oid}}, "artist", apart); };
                if (m_byName)
                    std::swap(who.text, role);
                Rich value;
                value.push_back(std::move(who));
                at->second.facts.emplace_back(role, std::move(value));
            }
            for (auto &x : sections)
                out.push_back(std::move(x.second));
            Block release{.kind = Block::Kind::Facts, .id = "release", .title = "Release information"};
            for (const Json &r : asArray(jget(s, "releaseInformation")))
            {
                Rich what = plain(jstr(r, "name"));
                if (jbool(r, "label"))
                    what[0].run = [label = jstr(r, "name")](bool apart) { openItem(Json{{"key", label}, {"title", label}}, "label", apart); };
                release.facts.emplace_back(jstr(r, "role"), std::move(what));
            }
            if (!release.facts.empty())
                out.push_back(std::move(release));
        }
        setTitle(name);
        m_page->empty = "Nothing to show";
        m_page->set(std::move(out));
    }

    void layout() override
    {
        const Rect r = size();
        m_page->place(rect(0, 0, r.right, r.bottom - 15));
    }

    static Sheet *open;

private:
    Page *m_page;
    bool m_byName = false;
};

Sheet *Sheet::open = nullptr;

// ---- deleting

// Roon has one box for every kind of thing that goes, and one that says it is for good.
void confirmDelete(int n)
{
    struct Kind {
        const char *key, *one, *many, *what;
    };
    static constexpr Kind kinds[] = {{"local", "local file", "local files", "These files will be permanently deleted from your hard drive."},
                                     {"tidal", "TIDAL track", "TIDAL tracks", "These tracks will be removed from your TIDAL favorites."},
                                     {"qobuz", "Qobuz track", "Qobuz tracks", "These tracks will be removed from your Qobuz favorites."},
                                     {"kkbox", "KKBOX track", "KKBOX tracks", "These tracks will be removed from your KKBOX favorites."}};
    const auto sure = std::make_shared<std::map<std::string, bool>>();
    const Json counts = jget(Backend::get().prop("deletePreview"), "counts");
    for (const Kind &k : kinds)
        if (jint(counts, k.key) > 0)
            (*sure)[k.key] = false;
    (*sure)["all"] = false;
    showForm("", 420, 120 + int(sure->size()) * 44, {}, [sure, counts, n](FormDialog &d) {
        const auto tick = [sure, &d](const std::string &key) {
            return [sure, &d, key](bool on) {
                (*sure)[key] = on;
                d.redo();
            };
        };
        std::vector<FormRow> rows = {note("Are you sure you want to delete " + std::string(n == 1 ? "this track" : "these tracks") + "?")};
        for (const Kind &k : kinds)
            if (const int c = jint(counts, k.key); c > 0)
                rows.push_back(check(std::format("{} {}", c, c == 1 ? k.one : k.many), (*sure)[k.key], tick(k.key), k.what));
        rows.push_back(check("This action cannot be undone.", (*sure)["all"], tick("all")));
        return rows;
    }, [sure](FormDialog &d) {
        d.cancelButton("Cancel", [] { call("clearDeletePreview"); });
        d.button("Permanently Delete", [sure] {
            if (std::any_of(sure->begin(), sure->end(), [](const auto &x) { return !x.second; })) {
                ask("Please confirm that you understand this action.", "", {{"OK"}});
                return false;
            }
            call("confirmDelete");
            return true;
        });
    });
}

bool g_deleting;

void previewDelete()
{
    const Json &p = Backend::get().prop("deletePreview");
    if (!jbool(p, "open")) {
        g_deleting = false;
        return;
    }
    if (std::exchange(g_deleting, true))
        return;
    const bool streaming = jint(jget(p, "counts"), "local") == 0;   // nothing on a disk: it only leaves the library
    auto d = std::make_unique<Dialog>(streaming ? "Remove from Library" : "Delete", 460, 320);
    Dialog *raw = d.get();
    auto *text = raw->add<Paragraph>(jstr(p, "summary"));
    auto *list = raw->add<CheckList>();
    raw->cancelButton("Cancel", [] { call("clearDeletePreview"); });
    raw->button(streaming ? "Remove" : "Delete…", [] {
        const int n = jint(Backend::get().prop("deletePreview"), "count");
        if (n <= 0)
            return false;
        if (jint(jget(Backend::get().prop("deletePreview"), "counts"), "local") == 0)
            call("confirmDelete");
        else
            confirmDelete(n);
        return true;
    });
    const auto fill = [list, text] {
        std::vector<CheckList::Line> lines;
        const Json &now = Backend::get().prop("deletePreview");
        text->set(jint(now, "count") > 0 ? jstr(now, "summary") : "Nothing is selected.");
        for (const Json &i : asArray(jget(now, "items")))
            lines.push_back({jstr(i, "title") + (jstr(i, "kindLabel").empty() ? "" : " " + jstr(i, "kindLabel")), firstOf(i, {"reason", "artist"}) + (jstr(i, "source").empty() ? "" : " (" + jstr(i, "source") + ")"), jbool(i, "selected") ? 1 : 0, jbool(i, "selectable")});
        list->set(std::move(lines));
    };
    list->toggle = [](int at) {
        Json indexes = Json::array();
        int k = 0;
        for (const Json &i : asArray(jget(Backend::get().prop("deletePreview"), "items")))
            if (jbool(i, "selected") != (k++ == at))
                indexes.push_back(jget(i, "index"));
        call("setDeleteSelection", Json{{"indexes", indexes}});
    };
    // Every line that can be chosen, or none.
    const auto all = [](bool on) {
        return [on] {
            Json indexes = Json::array();
            if (on)
                for (const Json &i : asArray(jget(Backend::get().prop("deletePreview"), "items")))
                    if (jbool(i, "selectable"))
                        indexes.push_back(jget(i, "index"));
            call("setDeleteSelection", Json{{"indexes", indexes}});
            return false;
        };
    };
    raw->sideButton("Select All", all(true));
    raw->sideButton("Select None", all(false));
    raw->arrange = [=](Rect r) {
        const int h = text->fit(widthOf(r));
        text->place(rect(r.left, r.top, r.right, r.top + h));
        list->place(rect(r.left, r.top + h + 8, r.right, r.bottom));
    };
    raw->watch({"deletePreview"}, fill);
    fill();
    App::get().show(std::move(d));
}

} // namespace

void sheetsChanged(const std::set<std::string> &names)
{
    if (names.contains("trackSheet") && !jstr(Backend::get().prop("trackSheet"), "kind").empty()) {
        if (Sheet::open) {
            Sheet::open->fill();
            Sheet::open->bring();
        } else {
            auto s = std::make_unique<Sheet>();
            Sheet::open = s.get();
            App::get().show(std::unique_ptr<Window>(std::move(s)));
        }
    }
    if (names.contains("deletePreview"))
        previewDelete();
    if (names.contains("deleteResult"))
        if (const Json &r = Backend::get().prop("deleteResult"); !asArray(jget(r, "failed")).empty()) {
            const Json &tunes = jget(r, "itunes");
            std::string which = tunes.is_object() ? jstr(tunes, "text") + "\n" + jstr(tunes, "hint") + "\n" : "";
            which += jstr(r, "text");
            for (const Json &f : asArray(jget(r, "failed")))
                which += "\n" + jstr(f, "title") + ": " + jstr(f, "reason");
            ask(jstr(r, "title"), which, {{"OK"}});
        }
}

// ---- sharing

bool openInBrowser(const std::string &url)
{
    ICInstance ic;
    if (ICStart(&ic, 'Loom') != noErr)
        return false;
    long from = 0, to = long(url.size());
    const OSStatus err = ICLaunchURL(ic, "\p", url.data(), to, &from, &to);
    ICStop(ic);
    return err == noErr;
}

void copyText(const std::string &utf8)
{
    const Str s(utf8);
    const CFIndex n = CFStringGetLength(s);
    ScrapRef scrap;
    ClearCurrentScrap();
    GetCurrentScrap(&scrap);
    // For applications that don't read Unicode: each part in its script's own encoding, and a 'styl' that has its font.
    std::string plain, styles;
    const auto word = [&styles](int v) { styles += {char(v >> 8), char(v)}; };
    short count = 0;
    GrafPtr port;
    GetPort(&port);
    const short font = GetPortTextFont(port), size = GetPortTextSize(port);
    for (const TextRun &run : textRuns(utf8)) {
        Str255 name;
        SInt16 points, family;
        Style face;
        GetThemeFont(kThemeViewsFont, run.script, name, &points, &face);
        GetFNum(name, &family);
        TextFont(family);
        TextSize(points);
        FontInfo f;
        GetFontInfo(&f);
        word(int(plain.size() >> 16)), word(int(plain.size()));
        word(f.ascent + f.descent + f.leading), word(f.ascent), word(family), word(0), word(points), word(0), word(0), word(0);
        plain += run.emoji ? "?" : run.bytes;
        ++count;
    }
    TextFont(font);
    TextSize(size);
    styles.insert(0, {char(count >> 8), char(count)});
    PutScrapFlavor(scrap, kScrapFlavorTypeText, kScrapFlavorMaskNone, Size(plain.size()), plain.data());
    PutScrapFlavor(scrap, kScrapFlavorTypeTextStyle, kScrapFlavorMaskNone, Size(styles.size()), styles.data());
    std::vector<UniChar> chars(static_cast<size_t>(n));
    CFStringGetCharacters(s, CFRangeMake(0, n), chars.data());
    PutScrapFlavor(scrap, kScrapFlavorTypeUnicode, kScrapFlavorMaskNone, n * 2, chars.data());
}

void shareItem(const std::string &kind, const std::string &oid, const Json &header)
{
    const auto picture = [kind, oid, header] {
        Json about{{"title", jstr(header, "title")}, {"artist", jstr(header, "subtitle")}};
        const Json &page = Backend::get().prop(kind == "artist" ? "artist" : "album");   // more is known of what is open
        if (kind != "track" && (jstr(page, "oid") == oid || oid.empty())) {
            about["title"] = jstr(page, kind == "artist" ? "name" : "title");
            about["artist"] = jstr(page, "artist");
            about["date"] = jstr(page, "date");
            about["genres"] = jget(page, "genres");
            about["rating"] = jget(page, "rating");
            about["profileRating"] = jget(page, "profileRating");
            Json credits = Json::array(), albums = Json::array();
            for (const Json &c : asArray(jget(page, "credited")))
                credits.push_back(Json{{"oid", jstr(c, "oid")}, {"name", jstr(c, "name")}, {"role", jstr(c, "role")}});
            for (const Json &group : asArray(jget(page, "discography")))
                for (const Json &a : asArray(jget(group, "albums")))
                    if (albums.size() < 60)
                        albums.push_back(Json{{"oid", jstr(a, "oid")}, {"title", jstr(a, "title")}, {"date", jstr(a, "date")}});
            if (kind == "artist") {
                about["albums"] = std::move(albums);
                about["similar"] = jget(page, "similar");
            } else {
                about["credits"] = std::move(credits);
            }
        }
        shareCard(kind, oid.empty() ? jstr(page, "oid") : oid, about);
        return true;
    };
    // A Core without links has the picture only.
    if (!jbool(Backend::get().prop("shareSupport"), "linkSharing")) {
        picture();
        return;
    }
    std::string about = jstr(header, "title");
    if (kind != "artist" && !about.empty() && !jstr(header, "subtitle").empty())
        about += " by " + jstr(header, "subtitle");
    call("shareLink", Json{{"kind", kind}, {"oid", oid}});
    auto d = std::make_unique<Dialog>("Share", 480, 150);
    Dialog *raw = d.get();
    auto *what = raw->add<Paragraph>(about);
    auto *link = raw->add<TextField>();
    const auto url = [] { return jstr(Backend::get().prop("shareLink"), "url"); };
    raw->button("Copy Link", [url] {
        copyText(url());
        App::get().message("Link copied.");
        return true;
    });
    raw->cancelButton("Cancel");
    raw->sideButton("Picture…", picture);
    raw->sideButton("Email…", [url, about] {
        if (!url().empty())
            openInBrowser("mailto:?subject=" + share::percentEncoded(about) + "&body=" + share::percentEncoded(url()));
        return false;
    });
    const auto fill = [=] {
        const Json &s = Backend::get().prop("shareLink");
        link->set(jbool(s, "failed") ? "Roon couldn't make a link for this." : url().empty() ? "Getting the link…" : url());
        raw->enableDefault(!url().empty());
    };
    raw->arrange = [=](Rect r) {
        const int h = what->fit(widthOf(r));
        what->place(rect(r.left, r.top, r.right, r.top + h));
        link->place(rect(r.left, r.top + h + 8, r.right, r.top + h + 30));
    };
    raw->watch({"shareLink"}, fill);
    fill();
    App::get().show(std::move(d));
}

} // namespace loom::macos9
