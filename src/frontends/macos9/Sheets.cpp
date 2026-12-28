#include "Sheets.h"

#include "App.h"
#include "Extras.h"
#include "Dialog.h"
#include "Pages.h"

#include "base/ShareTargets.h"
#include "daemon2/Ipc.h"

#include <InternetConfig.h>

#include <algorithm>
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
        std::string name = "Credits";
        if (kind == "lyrics") {
            name = "Lyrics";
            const std::string by = firstOf(s, {"footer", "byline"});
            out.push_back({.kind = Block::Kind::Text, .id = "lyrics", .title = title, .text = plain(jstr(s, "text") + (by.empty() ? "" : "\n\n" + by) + (jstr(s, "licensedBy").empty() ? "" : "\n" + jstr(s, "licensedBy")))});
        } else if (kind == "info") {
            name = jstr(s, "heading").empty() ? "File Info" : jstr(s, "heading");
            const Json &items = jget(s, "items");
            if (items.is_array() && items.size() > 1)
                for (size_t i = 0; i < items.size(); ++i)
                    table("item" + std::to_string(i), jstr(items[i], "title"), jget(items[i], "rows"));
            else
                table("item", title, jget(s, "rows"));
            if (const std::string url = jstr(s, "url"); !url.empty())
                out.push_back({.kind = Block::Kind::Text, .id = "url", .text = {{"View on " + (jstr(s, "service").empty() ? "the service" : jstr(s, "service")), [url](bool) { openInBrowser(url); }}}});
        } else {
            std::vector<std::pair<std::string, Block>> sections;
            for (const Json &c : asArray(jget(s, "credits"))) {
                const std::string section = jstr(c, "section"), key = jstr(c, "key"), oid = jstr(c, "oid");
                auto at = std::find_if(sections.begin(), sections.end(), [&](const auto &x) { return x.first == section; });
                if (at == sections.end())
                    at = sections.insert(at, {section, Block{.kind = Block::Kind::Facts, .id = "credits" + section, .title = section.empty() ? title : section}});
                Span who{jstr(c, "name")};
                if (!key.empty() || !oid.empty())
                    who.run = [key, oid](bool apart) { openItem(Json{{"key", key}, {"oid", oid}}, "artist", apart); };
                at->second.facts.emplace_back(jstr(c, "role"), Rich{who});
            }
            for (auto &x : sections)
                out.push_back(std::move(x.second));
            Block release{.kind = Block::Kind::Facts, .id = "release", .title = "Release information"};
            for (const Json &r : asArray(jget(s, "releaseInformation")))
                release.facts.emplace_back(jstr(r, "role"), plain(jstr(r, "name")));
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
};

Sheet *Sheet::open = nullptr;

// ---- deleting

void confirmDelete(int n)
{
    auto d = std::make_unique<Dialog>("", 380, 130);
    Dialog *raw = d.get();
    auto *text = raw->add<Paragraph>("Are you sure you want to delete " + std::string(n == 1 ? "this track" : "these tracks") + "?");
    const auto sure = std::make_shared<bool>(false);
    const auto tick = std::make_shared<CheckBox *>(nullptr);
    raw->cancelButton("Cancel", [] { call("clearDeletePreview"); });
    raw->button("Permanently Delete", [sure] {
        if (!*sure) {
            ask("Please confirm that you understand this action.", "", {{"OK"}});
            return false;
        }
        call("confirmDelete");
        return true;
    });
    *tick = raw->add<CheckBox>("This action cannot be undone.", [sure, tick](bool on) {
        *sure = on;
        (*tick)->set(on);
    });
    raw->arrange = [=](Rect r) {
        text->place(rect(r.left, r.top, r.right, r.top + text->fit(widthOf(r))));
        (*tick)->place(box(r.left, r.top + 38, widthOf(r), 18));
    };
    App::get().show(std::move(d));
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
    auto d = std::make_unique<Dialog>("Delete", 460, 320);
    Dialog *raw = d.get();
    auto *text = raw->add<Paragraph>(jstr(p, "summary"));
    auto *list = raw->add<CheckList>();
    raw->cancelButton("Cancel", [] { call("clearDeletePreview"); });
    raw->button("Delete…", [] {
        const int n = jint(Backend::get().prop("deletePreview"), "count");
        if (n <= 0)
            return false;
        confirmDelete(n);
        return true;
    });
    const auto fill = [list] {
        std::vector<CheckList::Line> lines;
        for (const Json &i : asArray(jget(Backend::get().prop("deletePreview"), "items")))
            lines.push_back({jstr(i, "title") + (jstr(i, "kindLabel").empty() ? "" : " " + jstr(i, "kindLabel")), firstOf(i, {"reason", "artist"}), jbool(i, "selected") ? 1 : 0, jbool(i, "selectable")});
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
            std::string which = jstr(r, "text");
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
    std::string roman(size_t(n) * 2, 0);
    CFIndex used = 0;
    CFStringGetBytes(s, CFRangeMake(0, n), GetApplicationTextEncoding(), '?', false, reinterpret_cast<UInt8 *>(roman.data()), CFIndex(roman.size()), &used);
    PutScrapFlavor(scrap, kScrapFlavorTypeText, kScrapFlavorMaskNone, used, roman.data());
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
