#include "Transfer.h"

#include "App.h"
#include "Files.h"
#include "FormRows.h"
#include "Preferences.h"

#include "daemon2/Ipc.h"

#include <algorithm>
#include <format>
#include <map>
#include <memory>

namespace loom::macos9 {

using base::jbool;
using base::jget;
using base::jstr;
using Rows_ = std::vector<FormRow>;

namespace {

const Json &prop(const std::string &name) { return Backend::get().prop(name); }
void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }

std::string words(const std::string &kind, size_t n)
{
    static const std::map<std::string, const char *> all = {{"artist", "artist"}, {"composer", "composer"}, {"album", "album"}, {"work", "composition"}, {"playlist", "playlist"}, {"queue", "track"}, {"history", "track"}, {"mix", "track"}, {"track", "track"}};
    const auto w = all.find(kind);
    return (w == all.end() ? "item" : w->second) + std::string(n == 1 ? "" : "s");
}

void exportToFolder()
{
    struct Choice {
        std::string dest;
        bool cleanUp = false;
    };
    auto st = std::make_shared<Choice>();
    showForm("Export to a Folder", 420, 170, {"exportInfo"}, [st](FormDialog &d) {
        const Json &info = prop("exportInfo");
        const size_t n = asArray(jget(info, "tracks")).size();
        d.enableDefault(!st->dest.empty() && n > 0);
        return Rows_{note(jbool(info, "loading") ? "Loading…" : std::format("{} {} will be exported. Streaming content will not be exported.", n, words("track", n))),
                     fact("Folder", st->dest.empty() ? "None chosen" : macPath(st->dest)),
                     buttons({{"Choose Folder…", [st, &d] {
                                   if (const std::string to = chooseFolder("Select destination folder for export"); !to.empty())
                                       st->dest = to;
                                   d.redo();
                               }}}),
                     check("Clean up duplicates", st->cleanUp, [st, &d](bool on) {
                         st->cleanUp = on;
                         d.redo();
                     })};
    }, [st](FormDialog &d) {
        d.button("Export", [st] {
            call("exportRun", Json{{"dest", st->dest}, {"cleanUp", st->cleanUp}});
            App::get().showInfo("activity");
            return true;
        });
        d.cancelButton();
    });
}

} // namespace

void exportItems(const std::string &kind, const std::string &title, const std::string &method, const Json &args)
{
    call(method, args);
    showForm("Export", 420, 250, {"exportInfo", "shareSupport", "spreadsheetExport"}, [kind, title, args](FormDialog &) {
        const Json &can = prop("shareSupport"), &sheet = prop("spreadsheetExport");
        Rows_ rows;
        if (!title.empty())
            rows.push_back(head(title));
        rows.push_back(buttons({{"Folder…", [] { exportToFolder(); }}}, "", kind == "playlist" ? "Exports local media and generates an M3U file." : "Exports local media."));
        const auto save = [kind, args](const char *format) {
            Json a{{"format", format}, {"kind", kind}};
            for (const char *k : {"oid", "oids"})
                if (args.contains(k))
                    a[k] = args[k];
            call("spreadsheetExport", a);
        };
        const bool busy = jbool(sheet, "loading");
        if (jbool(can, "soundiiz") && kind != "work")
            rows.push_back(buttons({{"Soundiiz", [save] { save("soundiiz"); }, !busy}}, "", kind == "playlist" || kind == "queue" || kind == "history" ? "Puts a CSV for importing to Soundiiz on the desktop." : "Puts a CSV list of these " + words(kind, 2) + " for importing to Soundiiz on the desktop."));
        if (jbool(can, "excel"))
            rows.push_back(buttons({{"Excel", [save] { save("excel"); }, !busy}}, "", "Puts detailed information about these " + words(kind, 2) + " on the desktop."));
        if (jstr(sheet, "kind") == kind) {
            const std::string status = jstr(sheet, "status"), path = jstr(sheet, "path");
            if (busy || jbool(sheet, "failed") || !path.empty())
                rows.push_back(note(busy ? "Saving…" : !jbool(sheet, "failed") ? "Saved " + path.substr(path.rfind('/') + 1) + "." : status.empty() ? "Export failed to complete." : status));
        }
        return rows;
    });
}

// ---- import

void importMusic(const std::vector<std::string> &paths)
{
    if (paths.empty())
        return;
    if (asArray(jget(prop("importLocations"), "items")).empty())
        return ask("There is nowhere to copy music to.", "Add or enable a storage location in Preferences first.", {{"Open Preferences", [] { preferences("Storage"); }}, {"Cancel"}});
    auto to = std::make_shared<std::string>();
    auto asked = std::make_shared<bool>(false);   // what is chosen by hand stays
    showForm("Import", 420, 210, {"importLocations"}, [paths, to, asked](FormDialog &d) {
        const Json &all = prop("importLocations");
        std::vector<Option> places;
        for (const Json &l : asArray(jget(all, "items"))) {
            const bool there = jget(l, "online") != Json(false);
            places.push_back({jstr(l, "name") + ((there ? jstr(l, "freeText") : jstr(l, "offlineReason")).empty() ? "" : " (" + (there ? jstr(l, "freeText") : jstr(l, "offlineReason")) + ")"), jstr(l, "oid")});
            if (there && (to->empty() || (jbool(l, "current") && !*asked)))
                *to = jstr(l, "oid");
        }
        d.enableDefault(!to->empty());
        Rows_ rows = {note(paths.size() == 1 ? "Copy “" + paths[0].substr(paths[0].rfind('/') + 1) + "” to your library?" : std::format("Copy these {} items to your library?", paths.size())),
                      choice("to", "Copy to", places, *to, [to, asked, &d](const Json &v) {
                          *asked = true;
                          *to = v.is_string() ? v.get<std::string>() : std::string();
                          call("importLocationSet", Json{{"oid", *to}});
                          d.redo();
                      })};
        if (const std::string n = jstr(all, "notice"); !n.empty())
            rows.push_back(note(n));
        rows.push_back(note("Your own files stay where they are."));
        return rows;
    }, [paths, to](FormDialog &d) {
        d.button("Copy", [paths, to] {
            call("importFiles", Json{{"paths", paths}, {"location", *to}});
            return true;
        });
        d.cancelButton();
        d.sideButton("Storage…", [] {   // a location to add, or music to watch where it is
            preferences("Storage");
            return true;
        });
    });
}

void chooseMusic(bool folder)
{
    if (folder) {
        if (const std::string f = chooseFolder("Choose a folder with music"); !f.empty())
            importMusic({f});
    } else {
        importMusic(chooseFiles("Choose music to copy to your library", {"flac", "mp3", "m4a", "aac", "aif", "aiff", "aifc", "wav", "w64", "ogg", "opus", "dsf", "dff", "wma", "ape", "wv", "mp4"}, true));
    }
}

void transferChanged(const std::set<std::string> &names)
{
    static bool open = false;
    const Json &st = prop("importStatus");
    const Json twice = asArray(jget(st, "duplicates"));
    if (!names.contains("importStatus") || open || twice.empty())
        return;
    open = true;
    auto want = std::make_shared<std::set<std::string>>();
    auto answered = std::make_shared<bool>(false);
    showForm("Import Duplicates", 480, 300, {}, [twice, want, st](FormDialog &d) {
        d.enableDefault(!want->empty());
        Rows_ rows = {note(jstr(st, "duplicatesText").empty() ? "Duplicate files were found while importing." : jstr(st, "duplicatesText")), note("Select which files you would like to import.")};
        for (const Json &x : twice) {
            const Json &old = jget(x, "existingTrack");
            const std::string path = jstr(x, "path"), from = jstr(old, "contentSource");
            rows.push_back(check(jstr(x, "fileName"), want->contains(path), [want, path, &d](bool on) {
                on ? void(want->insert(path)) : void(want->erase(path));
                d.redo();
            }, "Already there: " + jstr(old, "title") + (jstr(old, "artist").empty() ? "" : ", " + jstr(old, "artist")) + (from.empty() ? "" : " (" + from + ")")));
        }
        return rows;
    }, [want, answered](FormDialog &d) {
        d.button("Import", [want, answered] {
            *answered = true;
            call("importDuplicates", Json{{"paths", *want}});
            return true;
        });
        d.cancelButton();
        d.closed = [answered] {
            open = false;
            if (!*answered)
                call("importDuplicatesDismiss");
        };
    });
}

} // namespace loom::macos9
