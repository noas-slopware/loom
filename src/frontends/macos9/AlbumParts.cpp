#include "AlbumParts.h"

#include "App.h"
#include "Dialog.h"
#include "Files.h"
#include "FormRows.h"
#include "Images.h"
#include "Info.h"
#include "ItemMenu.h"
#include "Pages.h"
#include "Sheets.h"

#include "daemon2/Ipc.h"
#include "daemon2/live/HttpFetch2.h"

#include <algorithm>
#include <format>
#include <set>

namespace loom::macos9 {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;

namespace {

const Json &prop(const std::string &name) { return Backend::get().prop(name); }
void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }
std::string many(int n, const char *what) { return std::to_string(n) + " " + what + (n == 1 ? "" : "s"); }

// A picture as large as the window, one of several or on its own.
class PictureWindow : public Window {
public:
    PictureWindow(std::vector<Picture> all, size_t at, bool keep) : Window(Kind::Document, "Picture", box(80, 60, 420, 420)), m_all(std::move(all)), m_at(at), m_view(add<PictureView>(m_all[at].key, kSide))
    {
        minWidth = minHeight = 160;
        const std::string key = m_all[at].key;
        setTitle(m_all[at].title, "Picture");
        if (m_all.size() > 1) {
            minWidth = 300;
            m_back = add<Button>("Previous", [this] { go(-1); });
            m_on = add<Button>("Next", [this] { go(1); });
            m_about = add<Label>(kThemeSmallSystemFont, teCenter);
            go(0);
        }
        if (!keep)
            return;
        minWidth = 220;
        m_save = add<Button>("Save…", [this, key] { save(key); });
        m_copy = add<Button>("Copy", [key] {
            if (Images::get().copy({key, kSide}))
                App::get().message("Picture copied.");
            else
                ask("The picture couldn't be copied.", "", {{"OK"}});
        });
    }
    void layout() override
    {
        const Rect r = size();
        m_view->place(rect(0, 0, r.right, r.bottom - (m_save || m_on ? 40 : 15)));
        if (m_on) {
            m_back->place(box(12, r.bottom - 30, m_back->width(), 20));
            m_on->place(box(r.right - 24 - m_on->width(), r.bottom - 30, m_on->width(), 20));
            m_about->place(rect(m_back->frame.right + 8, r.bottom - 27, m_on->frame.left - 8, r.bottom - 11));
        }
        if (!m_save)
            return;
        m_save->place(box(12, r.bottom - 30, m_save->width(), 20));
        m_copy->place(box(24 + m_save->width(), r.bottom - 30, m_copy->width(), 20));
    }

    bool otherKey(char c) override
    {
        if (!m_on || (c != kLeftArrowCharCode && c != kRightArrowCharCode))
            return false;
        go(c == kLeftArrowCharCode ? -1 : 1);
        return true;
    }

private:
    static constexpr int kSide = 800;

    void go(int by)
    {
        if ((by < 0 && !m_at) || (by > 0 && m_at + 1 >= m_all.size()))
            return;
        m_at += size_t(by);
        const Picture &p = m_all[m_at];
        if (by) {
            m_view->set(p.key);
            setTitle(p.title, "Picture");
        }
        m_back->enable(m_at > 0);
        m_on->enable(m_at + 1 < m_all.size());
        m_about->set(std::to_string(m_at + 1) + " of " + std::to_string(m_all.size()) + (p.about.empty() ? "" : " · " + p.about));
    }

    // The file as the Core made it, not what was scaled for the window.
    void save(const std::string &url)
    {
        m_save->enable(false);
        daemon2::net::httpFetchAsync(base::Loop::instance(), {.url = url, .timeoutMs = 30000}, [this, g = m_life.guard()](std::optional<daemon2::net::HttpResponse> r) {
            if (!g)
                return;
            m_save->enable(true);
            if (!r || r->status != 200 || r->body.empty()) {
                ask("The picture couldn't be loaded.", "", {{"OK"}});
                return;
            }
            const bool jpeg = r->body.starts_with("\xff\xd8");
            // The dialog runs its own event loop: not from in here.
            base::Loop::instance().invokeLater([body = std::move(r->body), jpeg] {
                saveFile("Save the picture as:", jpeg ? "Loom Picture.jpg" : "Loom Picture.png", body, jpeg ? 'JPEG' : 'PNGf', 'ogle');
            }, g);
        });
    }

    std::vector<Picture> m_all;
    size_t m_at;
    PictureView *m_view;
    Button *m_save = nullptr, *m_copy = nullptr, *m_back = nullptr, *m_on = nullptr;
    Label *m_about = nullptr;
    base::Lifetime m_life;
};

} // namespace

void showPicture(const std::string &key, const std::string &title, bool keep)
{
    if (!key.empty())
        App::get().show(std::make_unique<PictureWindow>(std::vector<Picture>{{key, title.empty() ? "Picture" : title, ""}}, 0, keep));
}

void showPictures(std::vector<Picture> all, size_t at)
{
    if (at < all.size())
        App::get().show(std::make_unique<PictureWindow>(std::move(all), at, false));
}

void albumPictures(const std::string &oid)
{
    call("albumImages", Json{{"oid", oid}});
    const ListDialog l = listDialog("Images", 460, 280, {{"Image", 200, [](const Json &r) { return jstr(r, "title"); }},
                                                         {"Size", 100, [](const Json &r) { return jint(r, "width") ? std::format("{} x {}", jint(r, "width"), jint(r, "height")) : std::string(); }},
                                                         {"Kind", 110, [](const Json &r) { return jstr(r, "subtitle").empty() ? jstr(r, "format") : jstr(r, "subtitle"); }},
                                                         {"Bits per Pixel", 70, [](const Json &r) { return jint(r, "bpp") ? std::to_string(jint(r, "bpp")) : std::string(); }, {}, teFlushRight, false},
                                                         {"File", 160, [](const Json &r) { return jstr(r, "relativePath"); }, {}, teFlushLeft, false}}, false);
    const auto fill = [l, oid] {
        const Json &a = prop("albumImages");
        const bool here = jstr(a, "oid") == oid;
        const Json all = here ? asArray(jget(a, "images")) : Json::array();
        l.note->set(!here || jbool(a, "loading") ? "Loading…" : all.empty() ? "Loom Legacy has no images for this album." : many(int(all.size()), "image"));
        l.table->rows.setList(all);
    };
    const auto show = [l] {
        if (const Json r = chosenRow(l.table); !r.empty()) {
            std::vector<Picture> all;
            size_t at = 0;
            for (const Json &i : asArray(jget(prop("albumImages"), "images"))) {
                if (jstr(i, "url").empty())
                    continue;
                if (jget(i, "id") == jget(r, "id") && jstr(i, "url") == jstr(r, "url"))
                    at = all.size();
                const std::string kind = jstr(i, "subtitle").empty() ? jstr(i, "format") : jstr(i, "subtitle"), wide = jint(i, "width") ? std::format("{} x {}", jint(i, "width"), jint(i, "height")) : "";
                all.push_back({jstr(i, "url"), jstr(i, "title"), kind + (kind.empty() || wide.empty() ? "" : ", ") + wide + (jint(i, "bpp") ? std::format(", {} bits per pixel", jint(i, "bpp")) : "") + (jbool(i, "tooLarge") ? ", too large to be a cover" : "") + (jstr(i, "relativePath").empty() ? "" : ", " + jstr(i, "relativePath"))});
            }
            showPictures(std::move(all), at);
            return true;
        }
        return false;
    };
    l.table->open = [l, show](int, bool) {
        if (show())
            App::get().close(l.dialog);
    };
    l.dialog->button("Show", show);
    l.dialog->needs(l.table);
    l.dialog->cancelButton("Done", [] { call("albumImagesClear"); });
    if (jbool(prop("albumImages"), "supportsSetMain") || jstr(prop("albumImages"), "oid") != oid) {
        l.dialog->sideButton("Set as Cover…", [l, oid] {
            if (const Json r = chosenRow(l.table); !r.empty() && jbool(prop("albumImages"), "supportsSetMain"))
                ask("Are you sure you want to set this image as the album cover?", "", {{"Set as Cover", [oid, id = jget(r, "id")] { call("albumSetMainImage", Json{{"oid", oid}, {"image", id}}); }}, {"Cancel"}});
            return false;
        });
        l.dialog->needs(l.table);
    }
    l.dialog->watch(std::set<std::string>{"albumImages"}, fill);
    l.dialog->layout();
    fill();
}

Entries albumDocuments()
{
    Entries out;
    for (const Json &d : asArray(jget(prop("album"), "documents"))) {
        const std::string url = jstr(d, "url"), title = jstr(d, "title").empty() ? jstr(d, "name") : jstr(d, "title");
        out.push_back({.text = title.empty() ? "PDF" : title, .run = [url] { openInBrowser(url); }, .enabled = !url.empty()});
    }
    return out;
}

// Where a version is: the library, and the services that have it.
static std::string wherefrom(const Json &r)
{
    std::string out = jbool(r, "isLocal") ? "Library" : "";
    for (const auto &[field, name] : {std::pair{"onTidal", "TIDAL"}, {"onQobuz", "Qobuz"}, {"onKkbox", "KKBOX"}})
        if (jbool(r, field))
            out += (out.empty() ? "" : ", ") + std::string(name);
    return out;
}

void albumVersions()
{
    BitMap screen;
    GetQDGlobalsScreenBits(&screen);
    const int wide = std::clamp(screen.bounds.right - screen.bounds.left - 12, 628, 760);
    const ListDialog l = listDialog("Versions", wide, 280, {{"", 32, [](const Json &r) { return std::string(jbool(r, "current") ? "✓" : ""); }, {}, teCenter},
                                                           {"Album", 168, [](const Json &r) { return jstr(r, "title"); }},
                                                           {"Version", 60, [](const Json &r) { return jstr(r, "version"); }},
                                                           {"Format", 126, [](const Json &r) { return jstr(r, "formatText").empty() ? jstr(r, "format") : jstr(r, "formatText"); }},
                                                           {"Range", 44, [](const Json &r) { return jstr(r, "dynamicRange"); }, {}, teCenter},
                                                           {"Where", 80, [](const Json &r) {
                                                                if (!jbool(r, "library"))
                                                                    return wherefrom(r);
                                                                std::string at;
                                                                for (const Json &s : asArray(jget(r, "storageLocations")))
                                                                    at += (at.empty() ? "" : ", ") + (s.is_string() ? s.get<std::string>() : "");
                                                                return at.empty() ? std::string("Library") : at;
                                                            }},
                                                           {"Group", 60, [](const Json &r) { return std::string(jbool(r, "primary") ? "Primary" : jbool(r, "grouped") ? "Grouped" : ""); }}}, false);
    const auto fill = [l] {
        l.note->set("Versions of the same album that are grouped appear as a single cover.");
        l.table->rows.setList(asArray(jget(prop("album"), "versions")));
    };
    const auto chosen = [l](const char *what) {
        std::vector<std::string> oids;
        for (const int i : l.table->selection())
            if (const Json r = l.table->rows.row(i); jbool(r, what))
                oids.push_back(jstr(r, "oid"));
        return oids;
    };
    l.table->open = [l](int i, bool) {
        const Json r = l.table->rows.row(i);
        App::get().close(l.dialog);
        openItem(r, "album", false);
    };
    l.dialog->button("Done", {});
    l.dialog->sideButton("Group", [chosen] {
        const auto oids = chosen("library");
        std::vector<std::string> all;
        for (const Json &r : asArray(jget(prop("album"), "versions")))
            if (jbool(r, "library"))
                all.push_back(jstr(r, "oid"));
        if (oids.size() < 2 && all.size() < 2)
            ask("Only versions in your library can be grouped.", "", {{"OK"}});
        else if (oids.size() < 2)
            ask(std::format("Group all {} versions in your library?", all.size()), "To group only some, select them first.", {{"Group All", [all] { call("versionsGroup", Json{{"oids", all}}); }}, {"Cancel"}});
        else
            call("versionsGroup", Json{{"oids", oids}});
        return false;
    });
    l.dialog->sideButton("Make Primary", [chosen] {
        if (const auto oids = chosen("grouped"); oids.size() == 1)
            call("versionsMakePrimary", Json{{"oid", oids[0]}});
        return false;
    });
    l.dialog->needs(l.table);
    l.dialog->sideButton("Remove from Group", [chosen] {
        for (const std::string &oid : chosen("grouped"))
            call("versionsRemove", Json{{"oid", oid}});
        return false;
    });
    l.dialog->needs(l.table);
    if (jbool(prop("coreFeatures"), "copyAlbumEdits")) {
        l.dialog->sideButton("Copy Edits…", [l] {
            const Json to = chosenRow(l.table);
            const std::string from = jstr(prop("album"), "oid");
            const Json all = asArray(jget(prop("album"), "versions"));
            const bool mine = std::any_of(all.begin(), all.end(), [&](const Json &r) { return jstr(r, "oid") == from && jbool(r, "library"); });
            if (!mine || !jbool(to, "library") || jstr(to, "oid") == from || l.table->selection().size() != 1)
                ask("Edits can be copied from the version with the check mark to another one in your library.", "Select that one version first.", {{"OK"}});
            else
                ask("Copy this version’s edits to “" + jstr(to, "title") + "”" + (jstr(to, "version").empty() ? "" : " (" + jstr(to, "version") + ")") + "?",
                    "Title, artist, original release and recording dates, performers, credits, genres, tags and flags are copied. Edits the other version already has are kept.\n"
                    "The version name, its release date, label, catalog number, images and track edits are not copied.",
                    {{"Copy", [from, oid = jstr(to, "oid")] { call("albumCopyEdits", Json{{"from", from}, {"to", oid}}); }}, {"Cancel"}});
            return false;
        });
        l.dialog->needs(l.table);
    }
    l.dialog->watch(std::set<std::string>{"album"}, fill);
    l.dialog->layout();
    fill();
}

void openVersions(const std::string &key)
{
    static std::unique_ptr<base::Lifetime> waiting;
    if (jstr(prop("album"), "key") == key)   // its versions are looked at already, or its page is
        return;
    waiting = std::make_unique<base::Lifetime>();
    Backend::get().changed.connect(*waiting, [key](const std::set<std::string> &names) {
        if (!names.contains("album") || jstr(prop("album"), "key") != key || asArray(jget(prop("album"), "versions")).empty())
            return;
        base::Loop::instance().invokeLater([] {
            if (std::exchange(waiting, nullptr))
                albumVersions();
        });
    });
    App::get().open("album", Json{{"key", key}});
}

void discVersions(int disc, const std::string &albumKey)
{
    call("discVersions", Json{{"disc", disc}, {"key", albumKey}});
    const ListDialog l = listDialog("Other Versions", 628, 240, {{"Album", 190, [](const Json &r) { return jstr(r, "title"); }},
                                                                 {"Version", 90, [](const Json &r) { return jstr(r, "version"); }},
                                                                 {"Tracks", 70, [](const Json &r) { return jstr(r, "tracksText"); }},
                                                                 {"Format", 146, [](const Json &r) { return jstr(r, "formatText").empty() ? jstr(r, "format") : jstr(r, "formatText"); }},
                                                                 {"From", 84, wherefrom}}, false);
    const auto fill = [l, disc] {
        const Json &v = jget(prop("album"), "discVersions");
        l.note->set(jbool(v, "loading") ? "Loading…" : jstr(v, "status") == "notfound" ? "This album was not found." : "Disc " + std::to_string(disc) + " is an album of its own.");
        l.table->rows.setList(asArray(jget(v, "rows")));
    };
    const auto open = [l] {
        const Json r = chosenRow(l.table);
        if (r.empty())
            return false;
        App::get().open("album", Json{{"key", jstr(r, "key").empty() ? jstr(r, "albumKey") : jstr(r, "key")}});
        call("discVersionsClear");
        return true;
    };
    l.table->open = [l, open](int, bool) {
        if (open())
            App::get().close(l.dialog);
    };
    l.dialog->button("Open", open);
    l.dialog->needs(l.table);
    l.dialog->cancelButton("Cancel", [] { call("discVersionsClear"); });
    l.dialog->watch(std::set<std::string>{"album"}, fill);
    l.dialog->layout();
    fill();
}

// ---- merging

bool canMerge(const std::string &kind, size_t n) { return n >= 2 && (kind == "work" || ((kind == "artist" || kind == "composer") && n <= 30)); }

void mergeItems(const std::string &kind, const std::vector<std::string> &oids)
{
    call("mergeLoad", Json{{"kind", kind}, {"oids", oids}});
    const bool works = kind == "work";
    const ListDialog l = listDialog(works ? "Merge Compositions" : kind == "composer" ? "Merge Composers" : "Merge Artists", 480, 280,
                                    {{works ? "Composition" : "Artist", 240, [](const Json &r) { return jstr(r, "title").empty() ? jstr(r, "name") : jstr(r, "title"); }},
                                     {works ? "Recordings" : kind == "composer" ? "Compositions" : "Albums", 180, [](const Json &r) {
                                          for (const char *k : {"albums", "recordings", "compositions"})
                                              if (jget(r, k).is_string() && !jstr(r, k).empty())
                                                  return jstr(r, k);
                                              else if (jget(r, k).is_number())
                                                  return std::to_string(jint(r, k));
                                          return std::string();
                                      }}}, false);
    const auto fill = [l] {
        const Json &m = prop("mergeInfo");
        l.note->set(jbool(m, "loading") || m.empty() ? "Loading…" : jstr(m, "prompt") + ". All the others will lead there. This can be undone in Preferences, Library.");
        l.table->rows.setList(asArray(jget(m, "items")));
    };
    l.dialog->button("Merge", [l] {
        const Json r = chosenRow(l.table);
        if (r.empty())
            return false;
        call("mergeCommit", Json{{"primary", jstr(r, "oid")}});
        return true;
    });
    l.dialog->needs(l.table);
    l.dialog->cancelButton("Cancel", [] { call("mergeClear"); });
    l.dialog->watch(std::set<std::string>{"mergeInfo"}, fill);
    l.dialog->layout();
    fill();
}

} // namespace loom::macos9
