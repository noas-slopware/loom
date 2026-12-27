#include "AlbumParts.h"

#include "App.h"
#include "FormRows.h"
#include "Images.h"
#include "Info.h"
#include "ItemMenu.h"
#include "Pages.h"
#include "Sheets.h"

#include "daemon2/Ipc.h"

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

// One picture, as large as the window.
class PictureWindow : public Window {
public:
    PictureWindow(const std::string &key, const std::string &title) : Window(Kind::Document, title, box(80, 60, 420, 420)), m_view(add<Shown>(key))
    {
        minWidth = minHeight = 160;
    }
    void layout() override
    {
        const Rect r = size();
        m_view->place(rect(0, 0, r.right, r.bottom - 15));
    }

private:
    class Shown : public View {
    public:
        Shown(Window &w, std::string key) : View(w), m_key(std::move(key), 800)
        {
            Images::get().want(this, {m_key});
            Images::get().arrived.connect(m_life, [this](const ImageKey &k) {
                if (k == m_key)
                    redraw();
            });
        }
        ~Shown() override { Images::get().forget(this); }
        void paint() override
        {
            const Rect r = frame;
            BackColor(whiteColor);
            EraseRect(&r);
            Images::get().draw(m_key, r);
        }

    private:
        ImageKey m_key;
        base::Lifetime m_life;
    };
    Shown *m_view;
};

} // namespace

void showPicture(const std::string &key, const std::string &title)
{
    if (!key.empty())
        App::get().show(std::make_unique<PictureWindow>(key, title.empty() ? "Picture" : title));
}

void albumPictures(const std::string &oid, const std::string &title)
{
    call("albumImages", Json{{"oid", oid}});
    const ListDialog l = listDialog(title, 460, 280, {{"Image", 200, [](const Json &r) { return jstr(r, "title"); }},
                                                      {"Size", 100, [](const Json &r) { return jint(r, "width") ? std::format("{} x {}", jint(r, "width"), jint(r, "height")) : std::string(); }},
                                                      {"Kind", 110, [](const Json &r) { return jstr(r, "subtitle").empty() ? jstr(r, "format") : jstr(r, "subtitle"); }}}, false);
    const auto fill = [l, oid] {
        const Json &a = prop("albumImages");
        const bool here = jstr(a, "oid") == oid;
        const Json all = here ? asArray(jget(a, "images")) : Json::array();
        l.note->set(!here || jbool(a, "loading") ? "Loading…" : all.empty() ? "This album has no images." : many(int(all.size()), "image"));
        l.table->rows.setList(all);
    };
    const auto show = [l] {
        if (const Json r = chosenRow(l.table); !r.empty()) {
            showPicture(jstr(r, "url"), jstr(r, "title"));
            return true;
        }
        return false;
    };
    l.table->open = [l, show](int, bool) {
        if (show())
            App::get().close(l.dialog);
    };
    l.dialog->button("Show", show);
    l.dialog->cancelButton("Done");
    if (jbool(prop("albumImages"), "supportsSetMain") || jstr(prop("albumImages"), "oid") != oid)
        l.dialog->sideButton("Set as Cover…", [l, oid] {
            if (const Json r = chosenRow(l.table); !r.empty() && jbool(prop("albumImages"), "supportsSetMain"))
                ask("Are you sure you want to set this image as the album cover?", "", {{"Set as Cover", [oid, id = jget(r, "id")] { call("albumSetMainImage", Json{{"oid", oid}, {"image", id}}); }}, {"Cancel"}});
            return false;
        });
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

void albumVersions()
{
    const ListDialog l = listDialog("Versions", 520, 280, {{"", 24, [](const Json &r) { return std::string(jbool(r, "current") ? "✓" : ""); }, {}, teCenter},
                                                           {"Album", 170, [](const Json &r) { return jstr(r, "title"); }},
                                                           {"Version", 100, [](const Json &r) { return jstr(r, "version"); }},
                                                           {"Format", 110, [](const Json &r) { return jstr(r, "formatText").empty() ? jstr(r, "format") : jstr(r, "formatText"); }},
                                                           {"Group", 60, [](const Json &r) { return std::string(jbool(r, "grouped") ? "Grouped" : jbool(r, "library") ? "" : "Streaming"); }}}, false);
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
        if (oids.size() < 2)
            ask("Select two or more versions from your library first.", "", {{"OK"}});
        else
            call("versionsGroup", Json{{"oids", oids}});
        return false;
    });
    l.dialog->sideButton("Make Primary", [chosen] {
        if (const auto oids = chosen("grouped"); oids.size() == 1)
            call("versionsMakePrimary", Json{{"oid", oids[0]}});
        return false;
    });
    l.dialog->sideButton("Remove from Group", [chosen] {
        for (const std::string &oid : chosen("grouped"))
            call("versionsRemove", Json{{"oid", oid}});
        return false;
    });
    l.dialog->watch(std::set<std::string>{"album"}, fill);
    l.dialog->layout();
    fill();
}

void discVersions(int disc, const std::string &albumKey)
{
    call("discVersions", Json{{"disc", disc}, {"key", albumKey}});
    const ListDialog l = listDialog("Other Versions", 460, 240, {{"Album", 200, [](const Json &r) { return jstr(r, "title"); }},
                                                                 {"Version", 100, [](const Json &r) { return jstr(r, "version"); }},
                                                                 {"Format", 120, [](const Json &r) { return jstr(r, "formatText").empty() ? jstr(r, "format") : jstr(r, "formatText"); }}}, false);
    const auto fill = [l] {
        const Json &v = jget(prop("album"), "discVersions");
        l.note->set(jbool(v, "loading") ? "Loading…" : jstr(v, "status") == "notfound" ? "This album was not found." : jstr(v, "title"));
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
    l.dialog->cancelButton("Cancel", [] { call("discVersionsClear"); });
    l.dialog->watch(std::set<std::string>{"album"}, fill);
    l.dialog->layout();
    fill();
}

// ---- merging

bool canMerge(const std::string &kind, size_t n) { return (kind == "artist" || kind == "composer" || kind == "work") && n >= 2 && n <= 30; }

void mergeItems(const std::string &kind, const std::vector<std::string> &oids)
{
    call("mergeLoad", Json{{"kind", kind}, {"oids", oids}});
    const bool works = kind == "work";
    const ListDialog l = listDialog(works ? "Merge Compositions" : kind == "composer" ? "Merge Composers" : "Merge Artists", 480, 280,
                                    {{works ? "Composition" : "Artist", 240, [](const Json &r) { return jstr(r, "title").empty() ? jstr(r, "name") : jstr(r, "title"); }},
                                     {works ? "Recordings" : "Albums", 180, [](const Json &r) {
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
    l.dialog->cancelButton("Cancel", [] { call("mergeClear"); });
    l.dialog->watch(std::set<std::string>{"mergeInfo"}, fill);
    l.dialog->layout();
    fill();
}

} // namespace loom::macos9
