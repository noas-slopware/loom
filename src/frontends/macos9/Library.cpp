#include "Library.h"

#include "App.h"
#include "Dates.h"
#include "Devices.h"
#include "Preferences.h"
#include "Sheets.h"
#include "Table.h"

#include "base/Strings.h"
#include "daemon2/Ipc.h"

#include <algorithm>
#include <ctime>
#include <format>
#include <map>
#include <memory>

namespace loom::macos9 {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;

namespace {

using Rows_ = std::vector<FormRow>;
const Json &prop(const std::string &name) { return Backend::get().prop(name); }
void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }
std::string text(const char *name) { return prop(name).is_string() ? prop(name).get<std::string>() : std::string(); }

bool has(const std::string &in, const std::string &what) { return base::toLowerAscii(in).find(what) != std::string::npos; }

std::string sizeText(double bytes)
{
    static const char *const units[] = {"bytes", "K", "MB", "GB", "TB"};
    size_t i = 0;
    for (; bytes >= 1024 && i < 4; ++i)
        bytes /= 1024;
    return i ? std::format("{:.1f} {}", bytes, units[i]) : std::format("{:.0f} {}", bytes, units[i]);
}
std::string dayText(double ms)
{
    if (ms <= 0)
        return {};
    const time_t t = time_t(ms / 1000);
    char s[16];
    std::strftime(s, sizeof s, "%Y-%m-%d", std::localtime(&t));
    return s;
}

} // namespace

// ---- folders of the Server

void releaseFolders() { call("storageCloseBrowse"); }

void chooseCoreFolder(bool dropbox, std::function<void(const std::string &, const std::string &)> then)
{
    call("storageDrives", Json{{"dropbox", dropbox}});
    const ListDialog l = listDialog("Choose a Folder on the Server", 420, 300, {{"Name", 220, [](const Json &r) { return jstr(r, "name"); }}, {"", 130, [](const Json &r) { return jstr(r, "more"); }}}, false);
    const auto inside = [] { return jget(prop("storageBrowse"), "entries").is_array() || !jstr(prop("storageBrowse"), "drive").empty(); };
    const auto look = [l, inside] { l.dialog->enable("Remove Drive…", !inside() && jbool(chosenRow(l.table), "share")); };   // a network share that was added once can go again
    const auto fill = [l, inside, look] {
        const Json &b = prop("storageBrowse");
        Json rows = Json::array();
        if (inside()) {
            for (const Json &e : asArray(jget(b, "entries")))
                rows.push_back({{"name", jstr(e, "name")}, {"more", jbool(e, "restricted") ? "restricted" : ""}, {"drive", jstr(b, "drive")}, {"entry", jstr(e, "oid")}});
        } else {
            for (const Json &d : asArray(jget(b, "drives")))
                rows.push_back({{"name", jstr(d, "title")}, {"more", jstr(d, "subtitle")}, {"drive", jstr(d, "oid")}, {"entry", jstr(d, "root")}, {"share", jint(d, "type") == 1}});
        }
        const std::string none = !jstr(b, "error").empty() ? jstr(b, "error") : !jget(b, inside() ? "entries" : "drives").is_array() ? "Loading…" : inside() ? "Empty folder" : "No drives";
        if (std::exchange(l.table->empty, none) != none)
            l.table->redraw();
        l.table->rows.setList(std::move(rows));
        l.note->set(!inside() ? "Drives" : jbool(b, "restricted") ? "Using this folder is not recommended in Roon." : jstr(b, "path"));
        l.dialog->enableDefault(inside());
        l.dialog->enable("Up", inside());
        l.dialog->enable("New Folder…", inside());
        look();
    };
    l.table->selectionChanged = look;
    l.table->open = [l](int i, bool) {
        const Json r = l.table->rows.row(i);
        call("storageEntries", Json{{"drive", jstr(r, "drive")}, {"entry", jstr(r, "entry")}});
    };
    l.dialog->button("Choose", [then = std::move(then)] {
        const Json b = prop("storageBrowse");
        then(jstr(b, "entry"), jstr(b, "path"));
        return true;
    });
    l.dialog->cancelButton("Cancel", releaseFolders);
    l.dialog->sideButton("Up", [dropbox] {
        const Json &b = prop("storageBrowse");
        if (!jbool(b, "isRoot"))
            call("storageEntries", Json{{"drive", jstr(b, "drive")}, {"entry", jstr(b, "entry")}, {"up", 1}});
        else
            call("storageDrives", Json{{"dropbox", dropbox}});
        return false;
    });
    l.dialog->sideButton("New Folder…", [] {
        askText("New Folder", "Name:", "untitled folder", "Create", [drive = jstr(prop("storageBrowse"), "drive"), entry = jstr(prop("storageBrowse"), "entry")](const std::string &n) {
            call("storageNewFolder", Json{{"drive", drive}, {"entry", entry}, {"name", base::trimmed(n)}});
        });
        return false;
    });
    l.dialog->sideButton("Remove Drive…", [l] {
        const Json r = chosenRow(l.table);
        ask("Are you sure you want to remove " + jstr(r, "name") + "?", "", {{"Cancel"}, {"Remove", [drive = jstr(r, "drive")] { call("storageRemoveShare", Json{{"drive", drive}}); }}});
        return false;
    });
    l.dialog->watch(std::set<std::string>{"storageBrowse"}, fill);
    l.dialog->layout();
    fill();
}

// Whether the folder that is being chosen is on a network share.
static bool onShare()
{
    const Json &b = prop("storageBrowse");
    for (const Json &d : asArray(jget(b, "drives")))
        if (jstr(d, "oid") == jstr(b, "drive"))
            return jint(d, "type") == 1;
    return false;
}

void storageOptions(const Json &location, const std::string &entry)
{
    const Json &config = jget(location, "config");
    const bool adding = !entry.empty(), options = adding || jbool(location, "canEditOptions"), move = !adding && jbool(location, "canEditLocation");
    const bool share = adding ? onShare() : jstr(location, "type") == "CIFSShare";
    auto st = std::make_shared<Json>(Json{{"ignoreItunes", jbool(config, "ignoreItunes")}, {"ignorePlaylists", jbool(config, "ignorePlaylists")},
                                          {"ignorePatterns", jget(config, "ignorePatterns").is_array() ? jget(config, "ignorePatterns") : asArray(jget(prop("storage"), "defaultIgnorePatterns"))},
                                          {"rescanDelay", adding ? 4 : jint(config, "rescanDelay")}, {"schedule", jbool(config, "schedule")}});
    auto folder = std::make_shared<std::pair<std::string, std::string>>(entry, adding ? jstr(prop("storageBrowse"), "path") : jstr(location, "path"));   // the chosen one, and its path
    showForm(adding ? "Add Folder" : "Edit " + jstr(location, "name"), 460, 340, {"backups"}, [=](FormDialog &d) {
        const auto flip = [st, &d](const char *key, bool inverse) {
            return [st, &d, key, inverse](bool on) {
                (*st)[key] = on != inverse;
                d.redo();
            };
        };
        Rows_ rows;
        for (const Json &s : asArray(jget(prop("backups"), "schedules")))
            if (!jstr(jget(s, "status"), "state").empty()) {
                rows.push_back(note("Backup in progress. Please save after backup is complete."));
                break;
            }
        rows.push_back(head("Folder", "Roon will scan this folder, and any supported files it finds will be added to your library. It will also monitor this folder for future imports."));
        if (move)
            rows.push_back(buttons({{"Choose…", [folder, &d] {
                                         chooseCoreFolder(false, [folder, &d](const std::string &e, const std::string &path) {
                                             *folder = {e, path};
                                             d.redo();
                                         });
                                     }}}, folder->second));
        else
            rows.push_back(note(folder->second));
        if (!options)
            return rows;
        rows.push_back(head("Options"));
        rows.push_back(check("Import iTunes playlists", !jbool(*st, "ignoreItunes"), flip("ignoreItunes", true), "If an iTunes XML is found in this folder, Roon will import any iTunes playlists into your library."));
        rows.push_back(check("Import other playlists", !jbool(*st, "ignorePlaylists"), flip("ignorePlaylists", true), "If any M3U files are found in this folder, Roon will import them into your library."));
        if (share) {
            std::vector<Option> hours = {{"Only on startup", 0}, {"1 hour", 1}};
            for (int h : {2, 4, 8, 12, 24})
                hours.push_back({std::format("{} hours", h), h});
            FormRow every = choice("rescan", "Automatic rescan", hours, jint(*st, "rescanDelay"), [st, &d](const Json &v) {
                (*st)["rescanDelay"] = v;
                (*st)["schedule"] = false;
                d.redo();
            });
            every.help = "How often the folder is also searched for changes that it didn't report.";
            rows.push_back(std::move(every));
            rows.push_back(check("Only rescan during scheduled background work", jbool(*st, "schedule"), flip("schedule", false)));
        }
        rows.push_back(head("Ignored paths", "Folders matching any of these patterns will be skipped when Roon scans."));
        const Json patterns = (*st)["ignorePatterns"];
        for (size_t i = 0; i < patterns.size(); ++i)
            rows.push_back(buttons({{"Remove", [st, &d, i] {
                                         (*st)["ignorePatterns"].erase(i);
                                         d.redo();
                                     }}}, jstr(patterns[i])));
        rows.push_back(buttons({{"Add…", [st, &d] {
                                     askText("Ignored Paths", "Pattern (several with ; between them):", "", "Add", [st, &d](const std::string &typed) {
                                         Json &all = (*st)["ignorePatterns"];
                                         for (size_t from = 0; from <= typed.size();) {
                                             const size_t to = std::min(typed.find(';', from), typed.size());
                                             if (const Json one = base::trimmed(typed.substr(from, to - from)); one != "" && std::find(all.begin(), all.end(), one) == all.end())
                                                 all.push_back(one);
                                             from = to + 1;
                                         }
                                         d.redo();
                                     });
                                 }}}));
        return rows;
    }, [=, oid = jstr(location, "oid")](FormDialog &d) {
        d.button(adding ? "Add" : "Save", [=] {
            Json a = options ? *st : Json::object();
            if (!adding)
                a["oid"] = oid;
            if (!folder->first.empty())
                a["entry"] = folder->first;
            call(adding ? "storageAdd" : "storageEdit", a);
            return true;
        });
        d.cancelButton();
        d.closed = releaseFolders;
    });
}

void addShare()
{
    auto st = std::make_shared<std::map<std::string, std::string>>();
    showForm("Add Network Share", 420, 180, {}, [st](FormDialog &d) {
        const auto line = [&](const char *key, const char *label, bool secret = false) {
            return field(key, label, (*st)[key], [st, key = std::string(key)](const std::string &t) { (*st)[key] = t; }, secret);
        };
        FormRow path = needed(line("path", "Network path"), d);
        path.help = "Like //server/share.";
        return Rows_{path, line("username", "User name"), line("password", "Password", true), line("workgroup", "Workgroup")};
    }, [st](FormDialog &d) {
        d.button("Add", [st] {
            call("storageAddShare", Json{{"path", (*st)["path"]}, {"username", (*st)["username"]}, {"password", (*st)["password"]}, {"workgroup", (*st)["workgroup"]}});
            return true;
        });
        d.cancelButton();
    });
}

// ---- Import settings

namespace {

struct Import {
    const char *label, *key;
    char kind = 'c';   // h: title, n: note, f: check box, c: Roon or file, b: or the best, m: or both, d: import date, t: text, o: check box, where the Server has it
};
const Import kImport[] = {
    {"Genre settings", "", 'h'}, {"These settings determine which genres will be displayed within Roon.", "", 'n'},
    {"Use genres from Roon's metadata database", "UseMetadataGenres", 'f'}, {"Use genres extracted from file tags", "UseLocalGenres", 'f'},
    {"Metadata preferences for albums", "", 'h'}, {"Artwork", "AlbumPreferLocalMainImage", 'b'}, {"Title", "AlbumPreferLocalTitle"}, {"Album artist", "AlbumPreferLocalPerformedBy"},
    {"Part grouping", "AlbumPreferLocalPerformanceGrouping"}, {"Original release date", "AlbumPreferLocalOriginalReleaseDate"}, {"Release date", "AlbumPreferLocalReleaseDate"}, {"Labels", "AlbumPreferLocalLabels"},
    {"Country", "AlbumPreferLocalCountry"}, {"Product code", "AlbumPreferLocalProductCode"}, {"Catalog number", "AlbumPreferLocalCatalogNumber"},
    {"Metadata preferences for discs", "", 'h'}, {"Disc artwork", "DiscPreferLocalImage", 'b'}, {"Disc title", "DiscPreferLocalTitle"}, {"Disc year", "DiscPreferLocalReleaseDate"},
    {"Display disc metadata", "DisplayDiscMetadata", 'o'},
    {"Metadata preferences for tracks", "", 'h'}, {"Title", "TrackPreferLocalTitle"}, {"Lyrics", "TrackPreferLocalLyrics"}, {"Timecode lyrics", "TrackPreferLocalLRC"}, {"Track number", "TrackPreferLocalTrackNumber"},
    {"Media number", "TrackPreferLocalMediaNumber"}, {"Recording location", "TrackPreferLocalPerformanceLocation"}, {"Recording start date", "TrackPreferLocalPerformanceStartDate"},
    {"Recording end date", "TrackPreferLocalPerformanceEndDate"}, {"Main performers", "TrackPreferLocalMainPerformerCredits", 'm'}, {"Other performers", "TrackPreferLocalPerformerCredits", 'm'},
    {"Composers", "TrackPreferLocalComposerCredits", 'm'}, {"Conductors", "TrackPreferLocalConductorCredits", 'm'}, {"Ensembles", "TrackPreferLocalEnsembleCredits", 'm'}, {"Production", "TrackPreferLocalProductionCredits", 'm'},
    {"Track import dates", "", 'h'}, {"Applies only to local media.", "", 'n'}, {"Defaults to", "TrackImportDateBehavior", 'd'}, {"Use IMPORTDATE tag when present", "TrackImportDateUseImportDateTag", 'f'},
    {"ReplayGain tags", "", 'h'},
    {"Roon performs volume leveling with a target loudness of -14 LUFS, per the EBU R128 specification. When importing ReplayGain values, Roon will adjust gain values based on REPLAYGAIN_REFERENCE_LOUDNESS or, if that is not present, an assumed reference loudness of -18 LUFS.", "", 'n'},
    {"Use REPLAYGAIN_* tags when present", "TrackUseReplayGainTags", 'f'}, {"REPLAYGAIN_* tags override Roon's audio analysis", "TrackPreferReplayGainTags", 'f'},
    {"Album version settings", "", 'h'},
    {"Album version information is used to represent distinguishing information about the album like \"Remastered\" or \"SACD\". These settings determine how Roon populates this information automatically.", "", 'n'},
    {"Look for album version in parentheses", "AlbumVersionSupportsParens", 'f'}, {"Look for album version in square brackets", "AlbumVersionSupportsBrackets", 'f'}, {"Look for album version in curly braces", "AlbumVersionSupportsBraces", 'f'},
    {"Look for album version in angle brackets", "AlbumVersionSupportsAngles", 'f'}, {"Extract album version from album title", "AlbumVersionExtractFromAlbumTitleTag", 'f'},
    {"Extract album version from file path", "AlbumVersionExtractFromPaths", 'f'}, {"Extract album version from VERSION tag", "AlbumVersionExtractFromVersionTag", 'f'},
    {"File tag delimiters", "", 'h'}, {"These delimiters are used to split file tags that contain multiple values. To use multiple delimiters, separate them with spaces.", "", 'n'},
    {"Genre tags", "GenreTagDelimiters", 't'}, {"Artist, composer and label tags", "ArtistTagDelimiters", 't'}};

} // namespace

void importSettings()
{
    call("importSettingsLoad");
    showForm("Import Settings", 500, 350, {"libraryMaintenance"}, [](FormDialog &) {
        const Json &info = jget(prop("libraryMaintenance"), "import");
        Rows_ rows = {note("Import settings enable you to exercise control over how Roon interprets your music files. After making changes to import settings, Roon will re-evaluate the data from your files and then apply the updates to your library. Depending on the size of your library and the performance of your Roon Server, this process may take some time.")};
        if (!info.is_object() || info.empty()) {
            rows.push_back(note("Loading…"));
            return rows;
        }
        for (const Import &i : kImport) {
            const auto set = [key = std::string(i.key)](const Json &v) { call("importSettingsSet", Json{{"changes", Json{{key, v}}}}); };
            const Json &now = jget(info, i.key);
            if (i.kind == 'h') {
                rows.push_back(head(i.label));
            } else if (i.kind == 'n') {
                rows.push_back(note(i.label));
            } else if (i.kind == 'o') {
                if (now.is_boolean())
                    rows.push_back(check(i.label, now.get<bool>(), set));
            } else if (i.kind == 'f') {
                rows.push_back(check(i.label, jbool(info, i.key), set));
            } else if (i.kind == 't') {
                rows.push_back(field(i.key, i.label, jstr(now), set));
            } else if (i.kind == 'd') {
                rows.push_back(choice(i.key, i.label, {{"File creation time", "file_creation_time"}, {"File modification time", "file_modification_time"}, {"Roon import timestamp", "roon_import_time"}}, now, set));
            } else {
                const bool two = i.kind != 'b' && i.kind != 'm';   // yes or no; the Server leaves out what is no
                std::vector<Option> options = {{"Prefer Roon metadata", two ? Json(false) : Json("metadata")}, {"Prefer file", two ? Json(true) : Json("local")}};
                if (i.kind == 'b')
                    options.push_back({"Prefer best", "best"});
                if (i.kind == 'm')
                    options.push_back({"Merge Roon and file", "merge"});
                rows.push_back(choice(i.key, i.label, options, two ? Json(jbool(info, i.key)) : now, set));
            }
        }
        return rows;
    });
}

// ---- Genre mappings

namespace {

// The genre a row's file genre became: an object, or null when it is hidden.
std::string mappedGenre(const Json &row) { return jstr(jget(row, "genre"), "name"); }

void editMapping(const Json &row)
{
    const std::string file = jstr(row, "fileGenre");
    call("editPicker", Json{{"kind", "genres"}, {"filter", ""}});
    const ListDialog l = listDialog("Edit Genre Mapping", 400, 310, {{"Genres in Roon", 330, [](const Json &r) { return std::string(size_t(std::clamp(jint(r, "level"), 0, 6)) * 4, ' ') + jstr(r, "name"); }}}, true);
    l.note->set(file);
    const auto fill = [l] {
        if (const Json &p = prop("editPicker"); jstr(p, "kind") == "genres")
            l.table->rows.setList(asArray(jget(p, "items")));
        l.dialog->enableDefault(l.table->selected() > 0);
    };
    l.table->selectionChanged = [l] { l.dialog->enableDefault(l.table->selected() > 0); };
    l.filter->changed = [l] { call("editPicker", Json{{"kind", "genres"}, {"filter", base::trimmed(l.filter->text())}}); };
    l.dialog->button("Save", [l, file] {
        const std::string genre = jstr(chosenRow(l.table), "name");
        if (genre.empty())
            return false;
        call("genreMappingSet", Json{{"fileGenre", file}, {"genre", genre}});
        call("editPickerClear");
        return true;
    });
    l.dialog->cancelButton("Cancel", [] { call("editPickerClear"); });
    l.dialog->sideButton("Hide", [file] {
        call("genreMappingHide", Json{{"fileGenre", file}});
        call("editPickerClear");
        return true;
    });
    if (jbool(row, "edited"))
        l.dialog->sideButton("Default", [file, genre = mappedGenre(row)] {
            call("genreMappingReset", Json{{"fileGenre", file}, {"genre", genre}});
            call("editPickerClear");
            return true;
        });
    l.dialog->watch(std::set<std::string>{"editPicker"}, fill);
    l.dialog->layout();
    fill();
}

} // namespace

void genreMappings()
{
    call("libraryMappingsLoad", Json{{"what", "genres"}});
    const ListDialog l = listDialog("Genre Mappings", 480, 330, {{"Genre in Your Files", 190, [](const Json &r) { return jstr(r, "fileGenre"); }},
                                                                 {"Genre in Roon", 170, [](const Json &r) { return jbool(r, "hidden") ? std::string("Hidden") : mappedGenre(r); }},
                                                                 {"", 50, [](const Json &r) { return std::string(jbool(r, "edited") ? "edited" : ""); }}}, true);
    const auto fill = [l] {
        const Json &all = prop("libraryMappings");
        const std::string q = base::toLowerAscii(base::trimmed(l.filter->text()));
        Json rows = Json::array();
        if (const Json &list = jget(all, "genres"); list.is_array())
            for (const Json &g : list)
                if (q.empty() || has(jstr(g, "fileGenre") + " " + mappedGenre(g), q))
                    rows.push_back(g);
        l.note->set(jstr(all, "failed") == "genres" ? "Roon couldn't load the genre mappings." : !jget(all, "genres").is_array() ? "Loading…"
                    : asArray(jget(all, "genres")).empty() ? "Your files have no genres." : rows.size() == 1 ? "1 genre" : std::format("{} genres", rows.size()));
        l.table->rows.setList(std::move(rows));
    };
    l.table->open = [l](int i, bool) { editMapping(l.table->rows.row(i)); };
    l.filter->changed = fill;
    l.dialog->button("Done", [] {
        call("libraryMappingsClear");
        return true;
    });
    l.dialog->sideButton("Edit…", [l] {
        if (const Json r = chosenRow(l.table); !jstr(r, "fileGenre").empty())
            editMapping(r);
        else
            SysBeep(1);
        return false;
    });
    l.dialog->needs(l.table);
    l.dialog->sideButton("About Mappings", [] {
        ask("Genre mappings let you customize Roon's handling of the genre tags embedded in your files.",
            "These mappings only affect how your genres are displayed in Roon, and your files are not modified. To see mapped genres in Roon, turn on \"Use genres extracted from file tags\" in Import Settings.", {{"OK"}}, false);
        return false;
    });
    l.dialog->watch(std::set<std::string>{"libraryMappings"}, fill);
    l.dialog->layout();
    fill();
}

// ---- Skipped files

void skippedFiles()
{
    struct State {
        std::string sort = "path", folder;
        bool up = true;
    };
    auto st = std::make_shared<State>();
    call("skippedFilesLoad");
    const ListDialog l = listDialog("Skipped Files", 590, 340, {{"Path", 240, [](const Json &r) { return jstr(r, "path"); }, "path"},
                                                                {"Reason", 150, [](const Json &r) { return jstr(r, "reason"); }, "reason"},
                                                                {"Size", 56, [](const Json &r) { return sizeText(jdouble(r, "size")); }, "size", teFlushRight},
                                                                {"Created", 70, [](const Json &r) { return dayText(jdouble(r, "createdMs")); }, "createdMs"},
                                                                {"Modified", 70, [](const Json &r) { return dayText(jdouble(r, "modifiedMs")); }, "modifiedMs"}}, true);
    const auto fill = [l, st] {
        const Json &all = jget(prop("libraryMaintenance"), "skipped");
        const std::string q = base::toLowerAscii(base::trimmed(l.filter->text()));
        std::vector<Json> rows;
        if (all.is_array())
            for (size_t i = 0; i < all.size(); ++i)
                if (const std::string path = jstr(all[i], "path"); path.starts_with(st->folder) && (q.empty() || has(path + " " + jstr(all[i], "reason"), q))) {
                    rows.push_back(all[i]);
                    rows.back()["index"] = i;
                }
        std::stable_sort(rows.begin(), rows.end(), [st](const Json &a, const Json &b) {
            const Json &x = jget(st->up ? a : b, st->sort), &y = jget(st->up ? b : a, st->sort);
            return x < y;
        });
        l.note->set(!all.is_array() ? "Loading…" : rows.empty() ? "No skipped files." : std::format("Roon was unable to import {} file{}. Unsupported formats, and files whose names it can't read, aren't listed.", rows.size(), rows.size() == 1 ? "" : "s"));
        l.table->showSort(st->sort, st->up);
        l.table->rows.setList(Json(rows));
    };
    l.table->sort = [st, fill](const std::string &key) {
        st->up = st->sort != key || !st->up;
        st->sort = key;
        fill();
    };
    l.table->open = [l](int i, bool) {
        const Json r = l.table->rows.row(i);
        ask(jstr(r, "storage").empty() ? "Path to file" : jstr(r, "storage"), jstr(r, "path") + "\n" + jstr(r, "reason"), {{"OK"}, {"Copy Path", [p = jstr(r, "path")] { copyText(p); }}}, false);
    };
    l.table->menu = [l, st, fill](Point at) {
        const std::string path = jstr(chosenRow(l.table), "path");
        const size_t cut = path.find_last_of("/\\");
        popUpMenu(at, {{.text = "Filter from Same Directory", .run = [st, fill, dir = cut == std::string::npos ? path : path.substr(0, cut + 1)] {
                            st->folder = dir;
                            fill();
                        }, .enabled = !path.empty()},
                       {.text = "Show Every Directory", .run = [st, fill] {
                            st->folder.clear();
                            fill();
                        }, .enabled = !st->folder.empty()},
                       {.text = "Copy Path", .run = [path] { copyText(path); }, .enabled = !path.empty()}});
    };
    l.filter->changed = fill;
    l.dialog->button("Done", {});
    l.dialog->sideButton("Refresh", [] {
        call("skippedFilesLoad");
        return false;
    });
    l.dialog->sideButton("Export to Excel", [l] {
        Json indexes = Json::array();
        for (int i = 0; i < l.table->rows.count(); ++i)
            indexes.push_back(jint(l.table->rows.row(i), "index"));
        call("skippedFilesExport", Json{{"indexes", indexes}});
        return false;
    });
    l.dialog->watch(std::set<std::string>{"libraryMaintenance"}, fill);
    l.dialog->layout();
    fill();
}

// ---- backups

void backupSchedule(const Json &s)
{
    struct State {
        int days, hour, minute, kept;
        std::string entry, path;
    };
    const bool adding = jstr(s, "oid").empty();
    const int at = adding ? 7200 : jint(s, "secondsAfterMidnightLocal");
    auto st = std::make_shared<State>(State{adding ? 1 : std::max(1, jint(s, "secondsBetweenBackups") / 86400), at / 3600, at / 60 % 60, adding ? 10 : std::clamp(jint(s, "backupsKept"), 2, 99), "", jstr(jget(s, "location"), "path")});
    showForm(adding ? "Add a Schedule" : "Edit Schedule", 480, 330, {"backups"}, [st, adding](FormDialog &d) {
        Rows_ rows;
        if (!adding && jstr(jget(prop("backups"), "immediate"), "state") == "InProgress")
            rows.push_back(note("Backup in progress. Please save after the backup is complete."));
        const auto whole = [&](const char *id, const char *label, int &where, int least, int most, const char *unit, const char *help) {
            rows.push_back(number(id, label, where, least, most, unit, [st, &where](double v) { where = int(v); }));
            rows.back().help = help;
        };
        whole("days", "Every", st->days, 1, 365, st->days == 1 ? "day" : "days", "If the backup fails, Roon will try again the next day. If the backup succeeds, Roon will try again after this period.");
        std::vector<Option> hours, minutes;
        for (int h = 0; h < 24; ++h)
            hours.push_back({std::format("{} {}", h % 12 ? h % 12 : 12, h < 12 ? "AM" : "PM"), h});
        for (int m = 0; m < 60; m += 5)
            minutes.push_back({std::format(":{:02}", m), m});
        if (st->minute % 5)
            minutes.push_back({std::format(":{:02}", st->minute), st->minute});
        const auto put = [st, &d](int State::*where) {
            return [st, &d, where](const Json &v) {
                (*st).*where = v.get<int>();
                d.redo();
            };
        };
        rows.push_back(choice("hour", "Start at", hours, st->hour, put(&State::hour)));
        rows.push_back(choice("minute", "Minutes", minutes, st->minute, put(&State::minute)));
        whole("kept", "Keep", st->kept, 2, 99, "backups", "These backups are incremental, so they shouldn't consume a lot of disk storage. Valid values are 2 to 99.");
        rows.push_back(head("Backup location", "We will create a folder called \"RoonBackups\" in the folder you choose, and that folder can support backing up multiple Roon Servers."));
        rows.push_back(fact("Folder", st->path.empty() ? "No folder chosen" : st->path));
        rows.push_back(buttons({{"Choose Folder…", [st, &d] {
                                     st->entry.clear();   // looking again lets go of the one before
                                     chooseCoreFolder(true, [st, &d](const std::string &entry, const std::string &path) {
                                         st->entry = entry;
                                         st->path = path;
                                         d.redo();
                                     });
                                 }}}));
        d.enableDefault(!adding || !st->entry.empty());
        return rows;
    }, [st, adding, oid = jstr(s, "oid")](FormDialog &d) {
        d.button("Save", [st, adding, oid] {
            Json a{{"secondsAfterMidnightLocal", st->hour * 3600 + st->minute * 60}, {"secondsBetween", st->days * 86400}, {"kept", st->kept}};
            if (!st->entry.empty())
                a["location"] = st->entry;
            if (!adding)
                a["oid"] = oid;
            call(adding ? "backupScheduleAdd" : "backupScheduleEdit", a);
            return true;
        });
        d.cancelButton();
        d.closed = releaseFolders;
    });
}

// How far the Server is with it.
static void deleting()
{
    showForm("Delete Backup", 380, 110, {"backups"}, [](FormDialog &) {
        const Json &d = jget(prop("backups"), "deleting");
        const bool stalled = jbool(d, "stalled"), done = jbool(d, "done");
        const double percent = jdouble(d, "percent");
        Rows_ rows = {note(stalled ? "Stalled due to network issues" : !jstr(d, "text").empty() ? jstr(d, "text") : done ? "Deleted." : "Deleting selected backup files")};
        if (!done && percent > 0)
            rows.push_back(fact("Progress", std::format("{}%", std::lround(percent))));
        if (!done)
            rows.push_back(buttons({{"Stop", [] { call("backupDeleteCancel"); }}, {"Retry", [] { call("backupDeleteRetry"); }, stalled}}));
        return rows;
    }, [](FormDialog &d) {
        d.button("Hide", [] {
            call("backupDeleteClose");
            return true;
        });
    });
}

static void restoring()
{
    showForm("Restoring Backup", 380, 100, {"backups"}, [](FormDialog &) {
        const Json &r = jget(prop("backups"), "restore");
        const std::string end = jstr(r, "resultText"), now = jstr(r, "text");
        return Rows_{note(!end.empty() ? end : !now.empty() ? now : "Preparing")};
    }, [](FormDialog &d) {
        d.button("OK", [] {
            if (!jstr(jget(prop("backups"), "restore"), "resultText").empty())
                call("backupRestoreClear");
            return true;
        });
    });
}

void backupList(const std::string &location)
{
    const ListDialog l = listDialog("Backups", 610, 280, {{"Server", 150, [](const Json &r) { return jstr(r, "machineName"); }}, {"Date", 185, [](const Json &r) { return jdouble(r, "dateMs") > 0 ? dayAndTime(jdouble(r, "dateMs")) : std::string(); }},
                                                             {"Backup", 215, [](const Json &r) { return jstr(r, "description").empty() ? jstr(r, "backupName") : jstr(r, "description"); }}}, false);
    const auto fill = [l] {
        const Json items = asArray(jget(prop("backups"), "items"));
        l.note->set(!items.empty() ? std::format("{} backup{}", items.size(), items.size() == 1 ? "" : "s") : jstr(prop("backups"), "itemsState") == "loading" ? "Loading…" : jstr(prop("backups"), "itemsText"));
        l.table->rows.setList(items);
    };
    const auto act = [l, location](const char *title, const char *question, const char *more, const char *method) {
        l.dialog->sideButton(title, [=] {
            const Json b = chosenRow(l.table);
            const bool deletes = method == std::string("backupDelete");
            ask(question, more, {{"Cancel"}, {deletes ? "Delete" : "Restore", [=] {
                                                  deletes ? deleting() : restoring();
                                                  call(method, Json{{"location", location}, {"machineId", jstr(b, "machineId")}, {"backupName", jstr(b, "backupName")}});
                                              }}});
            return false;
        });
        l.dialog->needs(l.table);
    };
    l.dialog->button("Done", [] {
        releaseFolders();
        return true;
    });
    act("Restore…", "Restore this backup?", "This can take a while and can’t be undone. All changes since this backup was made will be lost.", "backupRestore");
    act("Delete…", "Delete this backup?", "This can take a while and can’t be undone.", "backupDelete");
    l.dialog->watch(std::set<std::string>{"backups"}, fill);
    l.dialog->layout();
    fill();
}

// ---- extensions

void authorizations()
{
    showForm("Authorizations", 460, 300, {"extensionAuthorizations"}, [](FormDialog &) {
        Rows_ rows;
        for (const Json &a : asArray(prop("extensionAuthorizations"))) {
            rows.push_back(head(jstr(a, "name") + (jstr(a, "version").empty() ? "" : " " + jstr(a, "version")), jstr(a, "publisher")));
            for (const char *key : {"servicesText", "lastSeenText"})
                if (!jstr(a, key).empty())
                    rows.push_back(note(jstr(a, key)));
            std::vector<Action> actions = {{"Remove…", [oid = jstr(a, "oid"), name = jstr(a, "name")] {
                                                ask("Remove the authorization of " + name + "?", "", {{"Cancel"}, {"Remove", [oid] { call("revokeAuthorization", Json{{"oid", oid}}); }}});
                                            }}};
            if (!jstr(a, "website").empty())
                actions.push_back({"Website", [w = jstr(a, "website")] { openInBrowser(w); }});
            if (!jstr(a, "email").empty())
                actions.push_back({"Copy Email", [e = jstr(a, "email")] { copyText(e); }});
            rows.push_back(buttons(std::move(actions)));
        }
        if (rows.empty())
            rows.push_back(note("No authorized extensions."));
        return rows;
    });
}

void extensionSettings(const std::string &oid)
{
    struct State {
        Json values = Json::object();
        bool seen = false, begun = false;
    };
    auto st = std::make_shared<State>();
    call("extensionSettingsOpen", Json{{"oid", oid}});
    showForm("Extension Settings", 480, 330, {"extensions", "zones"}, [st, oid](FormDialog &d) {
        Json ext = Json::object();
        for (const Json &e : asArray(prop("extensions")))
            if (jstr(e, "oid") == oid)
                ext = e;
        const Json &set = jget(ext, "settings"), &inner = jget(set, "settings"), &result = jget(set, "result");
        const bool there = set.is_object() && !set.empty();
        d.enableDefault(there ? !jbool(set, "saving") : false);
        if (!there)
            return Rows_{note(st->seen ? "Saved." : "Loading…")};
        st->seen = true;
        if (!st->begun || jbool(result, "dryRun")) {
            st->begun = st->begun || inner.is_object();
            if (jget(inner, "values").is_object())
                st->values = jget(inner, "values");
        }
        Rows_ rows = {head(jstr(set, "title").empty() ? jstr(ext, "name") : jstr(set, "title"), jstr(set, "version"))};
        if (result.is_object() && !jbool(result, "ok")) {
            std::string m = jstr(result, "message");
            for (const Json &e : asArray(jget(result, "errors")))
                m += (m.empty() ? "" : "\n") + jstr(e);
            if (m.empty() && !jbool(result, "dryRun"))
                m = "There was an unexpected error: " + jstr(result, "status");
            if (!m.empty())
                rows.push_back(note(m));
        }
        if (jbool(set, "loading") && !inner.is_object()) {
            rows.push_back(note("Loading…"));
            return rows;
        }
        const std::function<void(const Json &)> add = [&](const Json &list) {
            for (const Json &it : asArray(list)) {
                const std::string type = jstr(it, "type"), key = jstr(it, "setting"), title = jstr(it, "title");
                const Json now = jget(st->values, key);
                const auto changed = [st, key, &d, feedback = jbool(it, "needs_feedback")](const Json &v) {
                    st->values[key] = v;
                    if (feedback)
                        call("extensionSettingsSave", Json{{"values", st->values}, {"dryRun", true}, {"feedback", Json::object()}});
                    d.redo();
                };
                if (type == "group") {
                    rows.push_back(head(title.empty() ? "Untitled" : title, jstr(it, "subtitle")));
                    add(jget(it, "items"));
                } else if (type == "label") {
                    rows.push_back(note(title));
                } else if (type == "dropdown") {
                    rows.push_back(choice(key, title, optionsOf(jget(it, "values")), now, changed));
                } else if (type == "zone") {
                    std::vector<Option> zones;
                    Json current;
                    for (const Json &z : asArray(prop("zones"))) {
                        const Json outputs = asArray(jget(z, "outputs"));
                        for (const Json &o : outputs)
                            if (jstr(o, "id") == jstr(now, "output_id"))
                                current = jstr(outputs[0], "id");
                        if (!outputs.empty())
                            zones.push_back({jstr(z, "name"), jstr(outputs[0], "id")});
                    }
                    rows.push_back(choice(key, title, zones, current, [changed, zones](const Json &v) {
                        for (const Option &z : zones)
                            if (z.value == v)
                                changed(Json{{"output_id", v}, {"name", z.label}});
                    }));
                } else if (type == "integer") {
                    const double value = now.is_number() ? now.get<double>() : base::parseDouble(jstr(now)).value_or(0);
                    rows.push_back(number(key, title, value, it.contains("min") ? jdouble(it, "min") : -1e9, it.contains("max") ? jdouble(it, "max") : 1e9, "", [changed](double v) { changed(int64_t(v)); }));
                } else if (type == "string") {
                    rows.push_back(field(key, title, jstr(now), changed));
                } else if (type == "button") {
                    rows.push_back(buttons({{title, [st, id = jstr(it, "buttonid").empty() ? key : jstr(it, "buttonid")] { call("extensionSettingsButton", Json{{"buttonId", id}, {"values", st->values}}); }}}));
                }
                if (!jstr(it, "error").empty())
                    rows.push_back(note(jstr(it, "error")));
            }
        };
        add(jget(inner, "layout"));
        return rows;
    }, [st](FormDialog &d) {
        d.button("Save", [st] {
            call("extensionSettingsSave", Json{{"values", st->values}});
            return false;   // the extension may have something to say about it
        });
        d.cancelButton("Close");
        d.closed = [] { call("extensionSettingsClose"); };
    });
}

// ---- signing in

namespace {

void address(Rows_ &rows, const std::string &url)
{
    if (url.empty())
        return;
    rows.push_back(note("Open this address in a browser, on this Mac or any other computer or phone:\n" + url));
    rows.push_back(buttons({{"Open Browser", [url] {
                                 if (!openInBrowser(url))
                                     ask("Couldn't open a browser.", "Copy the address and open it on another computer.", {{"OK"}});
                             }}, {"Copy Address", [url] { copyText(url); }}}));
}

} // namespace

void signIn(const std::string &id)
{
    Json service = Json::object();
    for (const Json &s : asArray(prop("serviceLogins")))
        if (jstr(s, "id") == id)
            service = s;
    const std::string name = jstr(service, "name"), how = jstr(service, "signInHow");
    call("serviceSignInClear");
    struct State {
        std::string user, secret, state;
    };
    auto st = std::make_shared<State>(State{jstr(service, "username"), "", ""});
    showForm("Log In to " + name, 440, 220, {"signIn"}, [st, id, name, how](FormDialog &d) {
        const Json now = jstr(prop("signIn"), "id") == id ? prop("signIn") : Json::object();
        st->state = jstr(now, "state");
        const bool busy = st->state == "starting" || st->state == "checking", done = st->state == "done";
        d.enableDefault(!busy && (st->state != "waiting" || how == "code"));
        Rows_ rows;
        if (!jstr(now, "error").empty())
            rows.push_back(note(jstr(now, "error")));
        const auto secret = [&](const char *label, bool hidden) { rows.push_back(field("secret", label, st->secret, [st](const std::string &t) { st->secret = t; }, hidden)); };
        if (done) {
            rows.push_back(note("Successfully signed in."));
        } else if (busy) {
            rows.push_back(note("Logging in…"));
        } else if (how == "password") {
            rows.push_back(field("user", "Email", st->user, [st](const std::string &t) { st->user = base::trimmed(t); }));
            secret("Password", true);
        } else if (how == "token") {
            rows.push_back(note("Get your user token from ListenBrainz.org > Settings > User Token."));
            secret("User token", true);
        } else if (st->state == "waiting" || (how == "code" && !jstr(now, "url").empty())) {
            rows.push_back(note(how == "code" ? "Allow Roon to use your Dropbox account in the browser, then enter the code Dropbox gives you." : "Waiting for " + name + " login."));
            address(rows, jstr(now, "url"));
            if (how == "code")
                secret("Authentication code", false);
        } else {
            rows.push_back(note("If you already have a " + name + " account, log in now."));
        }
        return rows;
    }, [st, id, how](FormDialog &d) {
        d.button("Log In", [st, id, how] {
            if (st->state == "done")
                return true;
            Json a{{"id", id}};
            if (how == "password")
                a["username"] = st->user, a["password"] = st->secret;
            else if (how == "token")
                a["token"] = st->secret;
            else if (how == "code" && !st->secret.empty())
                a["code"] = st->secret;
            if (a.size() == 1 && how != "token") {
                call("serviceSignIn", a);
                return false;
            }
            if (st->secret.empty() || (how == "password" && st->user.empty())) {
                SysBeep(1);
                return false;
            }
            st->secret.clear();
            call("serviceLogin", a);
            return false;
        });
        d.cancelButton("Close");
        d.closed = [st] { call(st->state == "starting" || st->state == "waiting" ? "serviceSignInCancel" : "serviceSignInClear"); };
    });
}

// ---- which Server

void chooseServer()
{
    call("rescan");
    const ListDialog l = listDialog("Choose a Roon Server", 628, 260, {{"", 38, [](const Json &r) { return std::string(jstr(r, "id") == text("coreId") ? "✓" : ""); }, {}, teCenter},
                                                                       {"Name", 148, [](const Json &r) { return jstr(r, "name"); }},
                                                                       {"Status", 112, [](const Json &r) { return jstr(r, "statusText"); }},
                                                                       {"Version", 194, [](const Json &r) { return jstr(r, "version"); }},
                                                                       {"Address", 104, [](const Json &r) { return jstr(r, "host"); }}}, false);
    // The line above the list: what the columns leave out of the chosen one.
    const auto about = [l] {
        const Json r = chosenRow(l.table);
        const int64_t seen = base::jint64(r, "lastSeenMs");
        std::string more = jstr(r, "osVersion");
        if (seen && jstr(r, "status") == "connectionFailed")
            more += (more.empty() ? "last seen " : ", last seen ") + dayAndTime(seen);
        l.note->set(asArray(prop("cores")).empty() ? "No Roon Server found. Make sure it is running and on the same network, or enter its address."
                    : more.empty()                 ? "Servers on your network"
                                                   : jstr(r, "name") + ": " + more);
    };
    const auto fill = [l, about] {
        l.table->rows.setList(asArray(prop("cores")));
        about();
    };
    const auto connect = [l](const Json &r) {
        if (jstr(r, "id").empty())
            return false;
        call("chooseCore", Json{{"id", jstr(r, "id")}});
        return true;
    };
    l.table->open = [l, connect](int i, bool) {
        if (connect(l.table->rows.row(i)))
            App::get().close(l.dialog);
    };
    l.dialog->button("Connect", [l, connect] { return connect(chosenRow(l.table)); });
    l.table->selectionChanged = about;
    l.dialog->needs(l.table);
    l.dialog->cancelButton();
    l.dialog->sideButton("Look Again", [] {
        call("rescan");
        return false;
    });
    l.dialog->sideButton("Enter Address…", [] {
        askText("Roon Server Address", "Address:", "", "Connect", [](const std::string &h) {
            const std::string host = base::trimmed(h);
            if (host.empty() || host.find_first_of(" /\\@") != std::string::npos)
                return ask("Please enter a valid IP address or host name.", "Like 192.0.2.10 or server.local.", {{"OK"}});
            call("connectManualCore", Json{{"host", host}});
        });
        return false;
    });
    l.dialog->sideButton("Help", [] {
        ask("Need help finding your Roon Server?", "Please check that:\n\n• this Mac is connected to your network,\n• the other device is powered on and connected to your network,\n• Roon is running on the other device,\n"
            "• Roon on the other device is configured to accept remote connections.\n\nIf everything else is working properly, enter the address of the other device.", {{"OK"}});
        return false;
    });
    l.dialog->watch(std::set<std::string>{"cores", "coreId"}, fill);
    l.dialog->layout();
    fill();
}

// ---- a Server of another version: Roon's words, and the button that updates it from here

std::string updateText(const Json &u)
{
    const std::string s = jstr(u, "status");
    const Json &p = jget(u, "progress");
    return s == "upToDate"      ? "You have the latest version installed."
           : s == "checking"    ? "Checking for an update…"
           : s == "available"   ? "An update is ready to be downloaded."
           : s == "downloading" ? "Downloading…" + (p.is_number() && p.get<double>() > 0 ? std::format(" {}%", std::lround(p.get<double>())) : std::string())
           : s == "installing"  ? "Installing…"
           : s == "pending"     ? "An update is awaiting relaunch."
           : s == "error"       ? "There was an error checking for an update."
                                : "";
}

void versionMismatch()
{
    call("coreVersionCheck");
    showForm("Roon Server", 440, 230, {"coreVersionMismatch"}, [](FormDialog &) {
        const Json &m = prop("coreVersionMismatch"), &its = jget(m, "serverUpdates");
        if (!jbool(m, "active"))
            return Rows_{note("Loom Legacy and your Roon Server understand each other again.")};
        const std::string screen = jstr(m, "screen"), version = jstr(jget(its, "currentVersion"), "displayValue");
        Rows_ rows = {screen == "softwareUpdateNeeded"   ? head("Software update needed", "Loom Legacy is trying to connect, but it looks like one or more devices on your network need a software update.")
                      : screen == "legacy"               ? head("One of your devices is running Roon Legacy", "Loom Legacy needs a Roon Server of the current generation.")
                      : screen == "upgrade"              ? head("Time for an upgrade", "Install a new version of Roon Server to continue.")
                                                         : head("Incompatible versions", "Loom Legacy is trying to connect, but your Roon Server is running a different version."),
                      fact(jstr(m, "coreName").empty() ? "Roon Server" : jstr(m, "coreName"), version.empty() ? jstr(m, "serverBranchLabel") : version + ", " + jstr(m, "serverBranchLabel"))};
        std::vector<Action> actions;
        if (jbool(m, "updateNowVisible"))
            actions.push_back({jstr(its, "status") == "pending" ? "Relaunch" : "Update Now", [] { call("coreVersionUpdate"); }});
        if (jbool(m, "retryNowVisible"))
            actions.push_back({"Retry Now", [] { call("coreVersionCheck"); }});
        const std::string state = updateText(its);
        if (!actions.empty())
            rows.push_back(buttons(std::move(actions), "", state));
        else if (!state.empty())
            rows.push_back(note(state));
        return rows;
    }, [](FormDialog &d) {
        d.button("OK", {});
        d.sideButton("Choose a Server…", [] {
            chooseServer();
            return true;
        });
    });
}

// ---- the first steps

namespace {

Rows_ stepRows(const std::string &step)
{
    const Json &now = prop("onboarding");
    Rows_ rows;
    if (step == "login") {
        const Json &l = jget(now, "login");
        const std::string state = jstr(l, "state");
        rows.push_back(head("Log in to Roon"));
        if (state == "waiting") {
            rows.push_back(note("Finish logging in in your browser. Loom Legacy continues by itself."));
            address(rows, jstr(l, "url"));
            rows.push_back(buttons({{"Nothing Happens…", [] {
                                         askText("Log In to Roon", "Address the browser stopped at (roon://login?code=…):", "", "Continue", [](const std::string &u) {
                                             if (!base::trimmed(u).empty())
                                                 call("accountSignInCode", Json{{"url", base::trimmed(u)}});
                                         });
                                     }}, {"Cancel Login", [] { call("accountSignInCancel"); }}}));
        } else if (state == "starting" || state == "checking") {
            rows.push_back(note(state == "checking" ? "Logging in…" : "Getting the address…"));
        } else {
            rows.push_back(note(jstr(l, "text") + " If you already have a Roon account, log in now."));
            if (!jstr(l, "error").empty())
                rows.push_back(note(jstr(l, "error")));
            if (l.contains("supported") && !jbool(l, "supported"))
                rows.push_back(note("This Roon Server is too old for signing in from Loom Legacy. Update it first."));
            else
                rows.push_back(buttons({{"Log In", [] { call("accountSignIn"); }}}));
        }
        rows.push_back(buttons({{"Restore a Backup…", [] { preferences("Backups"); }}}));
    } else if (step == "license") {
        const Json &l = jget(now, "license");
        const bool free = !jbool(l, "busy");
        rows.push_back(head(jstr(l, "title"), jstr(l, "text")));
        if (!jstr(l, "error").empty())
            rows.push_back(note(jstr(l, "error")));
        if (!free)
            rows.push_back(note("Checking…"));
        if (jstr(l, "kind") == "move") {
            const std::string server = jstr(l, "server").empty() ? "Roon Server" : jstr(l, "server");
            rows.push_back(fact("Your new server", server));
            for (const Json &m : asArray(jget(l, "machines")))
                rows.push_back(buttons({{"Disconnect…", [id = jstr(m, "id"), name = jstr(m, "name"), server] {
                                             ask("Switch to " + server + " and disconnect " + name + "?", "Your music and settings are safe.", {{"Cancel"}, {"Switch", [id] { call("accountUseMachine", Json{{"id", id}}); }}});
                                         }, free}}, jstr(m, "name"), "Currently connected"));
        }
        rows.push_back(buttons({{"Retry", [] { call("accountRetry"); }, free}, {"Not Right Now", [] { call("accountLater"); }}, {"Log Out", [] { call("accountSignOut"); }}}));
    } else if (step == "folders") {
        rows.push_back(head("Add your music", "If you keep your music on a USB drive or NAS, add its folder in Storage. Your files won't be moved or modified in any way."));
        for (const Json &l : asArray(jget(prop("storage"), "locations"))) {
            const std::string type = base::toLowerAscii(jstr(l, "type")), oid = jstr(l, "oid"), path = jstr(l, "path");
            const bool tunes = type == "itunes";
            if ((tunes || type == "defaultmusicfolder") && jget(l, "canEnableDisable") != Json(false))
                rows.push_back(check(std::string("Watch for music in the ") + (tunes ? "iTunes music library" : "music folder"), jbool(l, "isEnabled"), [oid](bool on) { call(on ? "storageEnable" : "storageDisable", Json{{"oid", oid}}); }, path));
            else
                rows.push_back(note((jstr(l, "name").empty() ? path : jstr(l, "name")) + (jbool(l, "isEnabled") ? "" : " (off)")));
        }
        rows.push_back(buttons({{"Storage…", [] { preferences("Storage"); }}}));
    } else if (step == "services") {
        rows.push_back(head("Add a music service", "Expand your library with millions of lossless albums from the artists you love. Discover new favorites, and add them to your library with a single click."));
        for (const char *id : {"tidal", "qobuz", "kkbox", "nugs"})
            for (const Json &s : asArray(prop("serviceLogins")))
                if (jstr(s, "id") == id && jstr(s, "status") != "NotSupported")
                    rows.push_back(buttons({{jbool(s, "signedIn") ? "Logged In" : "Log In…", [i = std::string(id)] { signIn(i); }, jbool(s, "canSignIn")}}, jstr(s, "name"), jbool(s, "signedIn") ? jstr(s, "username") : ""));
        rows.push_back(note("You can always add a music service later."));
    } else {
        rows.push_back(head("Set up your audio devices", "Connect any supported audio device to your local network or your Roon Server and they'll appear in Audio."));
        rows.push_back(buttons({{"Audio…", [] { preferences("Audio"); }}}));
    }
    return rows;
}

Dialog *g_steps = nullptr;
std::string g_kind;

} // namespace

void onboardingChanged()
{
    const std::string step = jstr(prop("onboarding"), "step");
    // Signing in has other buttons than the steps after it.
    const std::string kind = step.empty() ? "" : step == "login" || step == "license" ? "account" : "setup";
    if (kind == g_kind)
        return;
    g_kind = kind;
    if (g_steps)
        App::get().close(std::exchange(g_steps, nullptr));
    if (kind.empty())
        return;
    call("coreLoad");
    g_steps = showForm("Set Up Roon", 480, 300, {"onboarding", "storage", "serviceLogins"}, [](FormDialog &) { return stepRows(jstr(prop("onboarding"), "step")); }, [kind](FormDialog &d) {
        if (kind == "account") {
            d.button("Choose a Server…", [] {
                chooseServer();
                return false;
            });
        } else {
            d.button("Continue", [] {
                call("onboardingNext");
                return false;
            });
            d.button("Go Back", [] {
                if (jstr(prop("onboarding"), "step") != "folders")
                    call("onboardingBack");
                return false;
            });
            d.sideButton("Skip Setup", [] {
                call("onboardingSkip");
                return false;
            });
        }
    });
}

} // namespace loom::macos9
