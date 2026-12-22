// Settings pages that were missing: Import settings, Genre mappings (and its editor and help), Skipped files and the
// path popup, the background audio analysis mode dialog, the backup schedule editor, the extensions' Authorizations and
// their settings dialog.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>
#include <set>

namespace loom::tui {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using client2::sanitize;

namespace {
std::string s(const Json &j, const char *k)
{
    const Json &v = jget(j, k);
    return v.is_string() ? sanitize(v.get<std::string>()) : v.is_number() ? std::to_string(v.get<int64_t>()) : std::string();
}

std::string humanSize(double bytes)
{
    const char *u[] = {"B", "KB", "MB", "GB", "TB"};
    int i = 0;
    while (bytes >= 1024 && i < 4) {
        bytes /= 1024;
        ++i;
    }
    char b[32];
    snprintf(b, sizeof b, i ? "%.1f %s" : "%.0f %s", bytes, u[i]);
    return b;
}

std::string whenText(double ms)
{
    if (ms <= 0)
        return "";
    const time_t t = time_t(ms / 1000);
    struct tm tmv;
    localtime_r(&t, &tmv);
    char b[32];
    strftime(b, sizeof b, "%Y-%m-%d", &tmv);
    return b;
}
} // namespace

// --- ST-131: Import settings ---------------------------------------------------------------------------------------------

void App::openImportSettings()
{
    m_ipc.call("importSettingsLoad");
    pushPanel("Import settings", [this](std::vector<PRow> &rows) {
        const Json &info = jget(m_store.prop("libraryMaintenance"), "import");
        addWrapped(rows, "Import settings enable you to exercise control over how Roon interprets your music files. After making changes to Import settings, Roon will re-evaluate the data from your files and then apply the updates your library. Depending on the size of your library and the performance of your Roon Server, this process may take some time.", true);
        if (!info.is_object() || info.empty()) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        auto flag = [&](const char *title, const char *member) {
            const bool on = jbool(info, member);
            const std::string m = member;
            rows.push_back(pToggle(title, on, [this, m, on] { m_ipc.call("importSettingsSet", Json{{"changes", Json{{m, !on}}}}); }));
        };
        using Choices = std::vector<std::pair<std::string, std::string>>;
        auto choice = [&](const char *title, const char *member, const Choices &opts) {
            const Json &v = jget(info, member);
            const std::string cur = v.is_boolean() ? (v.get<bool>() ? "local" : "metadata") : jstr(v);
            std::string label = cur;
            for (const auto &o : opts)
                if (o.second == cur)
                    label = o.first;
            const std::string m = member;
            const bool boolean = v.is_boolean();
            rows.push_back(pField(title, sanitize(label), [this, title = std::string(title), m, opts, boolean] {
                std::vector<std::pair<std::string, Json>> o;
                for (const auto &x : opts)
                    o.push_back({x.first, boolean ? Json(x.second == "local") : Json(x.second)});
                openChoice(title, o, [this, m](const Json &val) { m_ipc.call("importSettingsSet", Json{{"changes", Json{{m, val}}}}); });
            }));
        };
        const Choices two = {{"Prefer Roon metadata", "metadata"}, {"Prefer file", "local"}};
        const Choices three = {{"Prefer Roon metadata", "metadata"}, {"Prefer file", "local"}, {"Prefer best", "best"}};
        const Choices merge = {{"Prefer Roon metadata", "metadata"}, {"Prefer file", "local"}, {"Merge Roon and file", "merge"}};
        rows.push_back(pHead("Genre settings"));
        rows.push_back(pText("These settings determine which genres will be displayed within Roon.", true));
        flag("Use genres from Roon's metadata database", "UseMetadataGenres");
        flag("Use genres extracted from file tags", "UseLocalGenres");
        rows.push_back(pHead("Metadata preferences for albums"));
        choice("Artwork", "AlbumPreferLocalMainImage", three);
        for (const auto &[t, m] : std::vector<std::pair<const char *, const char *>>{{"Title", "AlbumPreferLocalTitle"}, {"Album artist", "AlbumPreferLocalPerformedBy"}, {"Composition/part grouping", "AlbumPreferLocalPerformanceGrouping"},
                                                                                     {"Original release date", "AlbumPreferLocalOriginalReleaseDate"}, {"Release date", "AlbumPreferLocalReleaseDate"}, {"Labels", "AlbumPreferLocalLabels"},
                                                                                     {"Country", "AlbumPreferLocalCountry"}, {"Product code", "AlbumPreferLocalProductCode"}, {"Catalog number", "AlbumPreferLocalCatalogNumber"}})
            choice(t, m, two);
        rows.push_back(pHead("Metadata preferences for discs"));
        choice("Disc artwork", "DiscPreferLocalImage", three);
        choice("Disc title", "DiscPreferLocalTitle", two);
        choice("Disc year", "DiscPreferLocalReleaseDate", two);
        rows.push_back(pHead("Metadata preferences for tracks"));
        for (const auto &[t, m] : std::vector<std::pair<const char *, const char *>>{{"Track's title", "TrackPreferLocalTitle"}, {"Lyrics", "TrackPreferLocalLyrics"}, {"Timecode lyrics", "TrackPreferLocalLRC"},
                                                                                     {"Track's Track number", "TrackPreferLocalTrackNumber"}, {"Track's Media number", "TrackPreferLocalMediaNumber"},
                                                                                     {"Track's Recording location", "TrackPreferLocalPerformanceLocation"}, {"Track's Recording start date", "TrackPreferLocalPerformanceStartDate"},
                                                                                     {"Track's Recording end date", "TrackPreferLocalPerformanceEndDate"}})
            choice(t, m, two);
        for (const auto &[t, m] : std::vector<std::pair<const char *, const char *>>{{"Track's main performer credits", "TrackPreferLocalMainPerformerCredits"}, {"Track's other performer credits", "TrackPreferLocalPerformerCredits"},
                                                                                     {"Track's composer credits", "TrackPreferLocalComposerCredits"}, {"Track's conductor credits", "TrackPreferLocalConductorCredits"},
                                                                                     {"Track's ensemble credits", "TrackPreferLocalEnsembleCredits"}, {"Track's production credits", "TrackPreferLocalProductionCredits"}})
            choice(t, m, merge);
        rows.push_back(pHead("Track import dates"));
        rows.push_back(pText("Applies only to local media.", true));
        choice("Import date defaults to", "TrackImportDateBehavior", {{"File creation time", "file_creation_time"}, {"File modification time", "file_modification_time"}, {"Roon import timestamp", "roon_import_time"}});
        flag("Use IMPORTDATE tag when present", "TrackImportDateUseImportDateTag");
        rows.push_back(pHead("ReplayGain tags"));
        rows.push_back(pText("Roon performs Volume leveling with a target loudness of -14 LUFS, per the EBU R128 specification. When importing ReplayGain values, Roon will adjust gain values based on REPLAYGAIN_REFERENCE_LOUDNESS or, if that is not present, an assumed reference loudness of -18 LUFS.", true));
        flag("Use REPLAYGAIN_* tags when present", "TrackUseReplayGainTags");
        flag("REPLAYGAIN_* tags override Roon's audio analysis", "TrackPreferReplayGainTags");
        rows.push_back(pHead("Album version settings"));
        rows.push_back(pText("Album version information is used to represent distinguishing information about the album like \"Remastered\" or \"SACD\". These settings determine how Roon populates this information automatically.", true));
        flag("Look for Album version in parentheses", "AlbumVersionSupportsParens");
        flag("Look for Album version in square brackets", "AlbumVersionSupportsBrackets");
        flag("Look for Album version in curly braces", "AlbumVersionSupportsBraces");
        flag("Look for Album version in angle brackets", "AlbumVersionSupportsAngles");
        flag("Extract Album version from album title", "AlbumVersionExtractFromAlbumTitleTag");
        flag("Extract Album version from file path", "AlbumVersionExtractFromPaths");
        flag("Extract Album version from VERSION tag", "AlbumVersionExtractFromVersionTag");
        rows.push_back(pHead("File tag delimiters"));
        rows.push_back(pText("These delimiters are used to split file tags that contain Multiple values. To use multiple delimiters, separate them with spaces.", true));
        for (const auto &[t, m] : std::vector<std::pair<const char *, const char *>>{{"Tag delimiters for genre tags", "GenreTagDelimiters"}, {"Tag delimiters for artist/composer/label tags", "ArtistTagDelimiters"}}) {
            const std::string member = m;
            rows.push_back(pField(t, s(info, m), [this, member, t = std::string(t), cur = jstr(info, m)] {
                openPrompt(t, cur, [this, member](const std::string &v) { m_ipc.call("importSettingsSet", Json{{"changes", Json{{member, v}}}}); });
            }));
        }
    }, "Enter: change   Esc: back");
}

// --- ST-134, ST-135: Genre mappings -------------------------------------------------------------------------------------

void App::openGenreMappingHelp()
{
    pushPanel("Genre mapping", [this](std::vector<PRow> &rows) {
        addWrapped(rows, "Genre mappings let you customize Roon's handling of the genre tags embedded in your files. This ensures everything is organized properly.");
        addWrapped(rows, "These mappings only affect how your genres are displayed in Roon, and Your files are not modified.");
        addWrapped(rows, "Note that to see mapped Genres in Roon, you will need to choose \"Show Genres From File tags\" in Import settings.", true);
    }, "Esc: back");
}

void App::openGenreMappings()
{
    auto filter = std::make_shared<std::string>();
    m_ipc.call("libraryMappingsLoad", Json{{"what", "genres"}});
    pushPanel("Edit genre mappings", [this, filter](std::vector<PRow> &rows) {
        const Json &mp = m_store.prop("libraryMappings");
        rows.push_back(pItem("Help", "", [this] { openGenreMappingHelp(); }));
        rows.push_back(pField("Filter genres", sanitize(*filter), [this, filter] { openPrompt("Filter genres", *filter, [filter](const std::string &t) { *filter = base::trimmed(t); }); }));
        rows.push_back(pText("Genres from your files  →  Genres in Roon", true));
        const Json &list = jget(mp, "genres");
        if (!list.is_array()) {
            rows.push_back(pText(jbool(mp, "failed") ? "Roon couldn't load the genre mappings." : "Loading…", true));
            return;
        }
        const std::string q = base::toLowerAscii(*filter);
        for (const auto &g : list) {
            if (!q.empty() && base::toLowerAscii(jstr(g, "fileGenre") + " " + jstr(g, "genre")).find(q) == std::string::npos)
                continue;
            const Json row = g;
            PRow r = pItem(s(g, "fileGenre") + "  →  " + (jbool(g, "hidden") ? std::string("Hidden") : s(g, "genre")), jbool(g, "edited") ? "edited" : "", [this, row] { openGenreMappingEditor(row); });
            rows.push_back(r);
        }
    }, "Enter: edit this mapping   Esc: back", [this] { m_ipc.call("libraryMappingsClear"); });
}

void App::openGenreMappingEditor(const Json &row)
{
    struct St {
        std::string filter, chosen;
    };
    auto st = std::make_shared<St>();
    const std::string file = jstr(row, "fileGenre");
    m_ipc.call("editPicker", Json{{"kind", "genres"}, {"filter", ""}});
    pushPanel("Edit genre mapping", [this, st, row, file](std::vector<PRow> &rows) {
        rows.push_back(pHead(sanitize(file)));
        rows.push_back(pItem("Hide", "", [this, file] {
            m_ipc.call("genreMappingHide", Json{{"fileGenre", file}});
            popPanel();
        }));
        if (jbool(row, "edited"))
            rows.push_back(pItem("Set to default", "", [this, file, row] {
                m_ipc.call("genreMappingReset", Json{{"fileGenre", file}, {"genre", jstr(row, "genre")}});
                popPanel();
            }));
        rows.push_back(pField("Filter Roon genres", sanitize(st->filter), [this, st] {
            openPrompt("Filter Roon genres", st->filter, [this, st](const std::string &t) {
                st->filter = base::trimmed(t);
                m_ipc.call("editPicker", Json{{"kind", "genres"}, {"filter", st->filter}});
            });
        }));
        rows.push_back(pText(st->chosen.empty() ? "Select genre above" : "Selected: " + sanitize(st->chosen), true));
        const Json &p = m_store.prop("editPicker");
        if (jstr(p, "kind") == "genres")
            for (const auto &it : jget(p, "items")) {
                const std::string name = jstr(it, "name");
                rows.push_back(pItem(std::string(size_t(std::min(jint(it, "level"), 6)) * 2, ' ') + sanitize(name), "", [st, name] { st->chosen = name; }));
            }
        PRow save = pItem("Save", "", [this, st, file] {
            m_ipc.call("genreMappingSet", Json{{"fileGenre", file}, {"genre", st->chosen}});
            popPanel();
        });
        save.enabled = !st->chosen.empty();
        rows.push_back(save);
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
    }, "Enter: choose   Esc: back", [this] { m_ipc.call("editPickerClear"); });
}

// --- ST-136, ST-137: Skipped files ---------------------------------------------------------------------------------------

void App::openSkippedFiles()
{
    struct St {
        std::string filter, sort = "Path", dir;
        bool asc = true;
    };
    auto st = std::make_shared<St>();
    m_ipc.call("skippedFilesLoad");
    pushPanel("Skipped files", [this, st](std::vector<PRow> &rows) {
        addWrapped(rows, "When you add a folder, Roon tries to import any supported audio or image file that it finds there. Files that Roon was unable to import are listed below, along with the reason for the failure. Note that this list does not include Unsupported file formats, or files that Roon wasn’t able to read due to the name of the file or the folder it’s stored in.", true);
        const Json &list = jget(m_store.prop("libraryMaintenance"), "skipped");
        if (!list.is_array()) {
            rows.push_back(pText("Loading", true));
            return;
        }
        rows.push_back(pField("Filter tracks", sanitize(st->filter), [this, st] { openPrompt("Filter tracks", st->filter, [st](const std::string &t) { st->filter = base::trimmed(t); }); }));
        rows.push_back(pField("Sort by", st->sort + (st->asc ? ", ascending" : ", descending"), [this, st] {
            std::vector<MenuItem> items;
            for (const char *c : {"Reason", "Size", "Created", "Modified", "Path"}) {
                const std::string col = c;
                items.push_back({col + (st->sort == col ? (st->asc ? "  (again for descending)" : "  (again for ascending)") : ""), 0, [st, col] {
                    st->asc = st->sort == col ? !st->asc : true;
                    st->sort = col;
                }});
            }
            openMenu("Sort by", std::move(items));
        }));
        std::vector<std::pair<int, Json>> shown;
        const std::string q = base::toLowerAscii(st->filter);
        for (size_t i = 0; i < list.size(); ++i) {
            const Json &f = list[i];
            if (!st->dir.empty() && jstr(f, "path").rfind(st->dir, 0) != 0)
                continue;
            if (!q.empty() && base::toLowerAscii(jstr(f, "path") + " " + jstr(f, "reason")).find(q) == std::string::npos)
                continue;
            shown.push_back({int(i), f});
        }
        std::stable_sort(shown.begin(), shown.end(), [st](const auto &a, const auto &b) {
            const Json &x = a.second, &y = b.second;
            bool lt;
            if (st->sort == "Size")
                lt = jdouble(x, "size") < jdouble(y, "size");
            else if (st->sort == "Created")
                lt = jdouble(x, "createdMs") < jdouble(y, "createdMs");
            else if (st->sort == "Modified")
                lt = jdouble(x, "modifiedMs") < jdouble(y, "modifiedMs");
            else if (st->sort == "Reason")
                lt = jstr(x, "reason") < jstr(y, "reason");
            else
                lt = jstr(x, "path") < jstr(y, "path");
            return st->asc ? lt : (!lt && jstr(x, "path") != jstr(y, "path"));
        });
        rows.push_back(pItem("Export to Excel", std::to_string(shown.size()) + " rows", [this, shown] {
            Json idx = Json::array();
            for (const auto &p : shown)
                idx.push_back(p.first);
            m_ipc.call("skippedFilesExport", Json{{"indexes", idx}});
            showMessage("Saving", 3000);
        }));
        rows.push_back(pItem("Refresh list", "", [this] { m_ipc.call("skippedFilesLoad"); }));
        if (!st->dir.empty())
            rows.push_back(pItem("Show every directory", sanitize(st->dir), [st] { st->dir.clear(); }));
        rows.push_back(pHead("Reason · Size · Modified · Path"));
        if (shown.empty())
            rows.push_back(pText("No skipped files.", true));
        for (const auto &[i, f] : shown) {
            const Json row = f;
            const std::string path = jstr(f, "path");
            rows.push_back(pItem(sanitize(path), s(f, "reason") + " · " + humanSize(jdouble(f, "size")) + " · " + whenText(jdouble(f, "modifiedMs")), [this, row] { openSkippedPathLocation(row); }, [this, st, path] {
                openMenu("Skipped file", {{"Filter from same directory", 0, [st, path] {
                    const size_t cut = path.find_last_of("/\\");
                    st->dir = cut == std::string::npos ? path : path.substr(0, cut + 1);
                }}});
            }));
        }
    }, "Enter: the path   M: filter from same directory   Esc: back");
}

void App::openSkippedPathLocation(const Json &f)
{
    pushPanel("Skipped file", [this, f](std::vector<PRow> &rows) {
        rows.push_back(pHead("Storage location"));
        rows.push_back(pText(s(f, "storage")));
        rows.push_back(pHead("Path to file"));
        std::string part, cur;
        for (const std::string &p : base::split(jstr(f, "path"), '/'))
            if (!p.empty()) {
                cur += "/" + p;
                rows.push_back(pText(std::string("  ") + sanitize(p), true));
            }
        rows.push_back(pItem("Copy the path", "", [this, path = jstr(f, "path")] {
            copyText(path);
            showMessage("Copied to clipboard", 2500);
        }));
    }, "Esc: back");
}

// --- ST-140: Background audio analysis ------------------------------------------------------------------------------------

void App::openAnalysisMode()
{
    struct St {
        bool init = false, scheduled = false;
        std::string speed = "Normal";   // unscheduled: Off, Normal (Throttled), Fast
        int parallel = 1;
    };
    auto st = std::make_shared<St>();
    pushPanel("Background audio analysis", [this, st](std::vector<PRow> &rows) {
        const Json &an = jget(m_store.prop("libraryMaintenance"), "analysis");
        if (!st->init) {
            st->init = true;
            st->scheduled = jstr(an, "speed") == "Scheduled";
            st->speed = st->scheduled ? "Normal" : jstr(an, "speed");
            st->parallel = std::max(1, jint(an, "parallel"));
        }
        addWrapped(rows, "Music files in your library are analyzed to enable volume leveling, crossfade, and waveform displays.", true);
        rows.push_back(pToggle("Scheduled", st->scheduled, [st] { st->scheduled = true; }));
        addWrapped(rows, "Recommended - Audio files will be analyzed according to your background work schedule.", true, 4);
        const bool disabled = jbool(an, "scheduleDisabled");
        rows.push_back(pItem(disabled ? "Schedule disabled" : "Current schedule: " + s(an, "scheduleStartText") + "-" + s(an, "scheduleEndText"), "change", [this, an] {
            openPrompt("Start hour (0-23)", std::to_string(jint(an, "scheduleStart") / 3600), [this, an](const std::string &a) {
                openPrompt("End hour (0-23)", std::to_string(jint(an, "scheduleEnd") / 3600), [this, a](const std::string &b) {
                    m_ipc.call("analysisSet", Json{{"scheduleStart", base::parseInt32(base::trimmed(a)).value_or(1) * 3600}, {"scheduleEnd", base::parseInt32(base::trimmed(b)).value_or(5) * 3600}, {"scheduleDisabled", false}});
                });
            });
        }));
        rows.push_back(pToggle("Unscheduled", !st->scheduled, [st] { st->scheduled = false; }));
        addWrapped(rows, "Analysis can happen at any time, including during playback.", true, 4);
        const int maxc = jbool(an, "parallelSupported") ? std::max(1, jint(an, "parallelMax")) : 1;
        std::string label = st->speed == "Off" ? "Off" : st->speed == "Fast" ? "Fast (" + std::to_string(st->parallel) + (st->parallel == 1 ? " core)" : " cores)") : "Throttled";
        rows.push_back(pField("Speed", label, [this, st, maxc] {
            std::vector<MenuItem> items = {{"Off", 0, [st] { st->speed = "Off"; st->scheduled = false; }}, {"Throttled", 0, [st] { st->speed = "Normal"; st->scheduled = false; }}};
            for (int n = 1; n <= maxc; ++n)
                items.push_back({"Fast (" + std::to_string(n) + (n == 1 ? " core)" : " cores)"), 0, [st, n] { st->speed = "Fast"; st->parallel = n; st->scheduled = false; }});
            openMenu("Speed", std::move(items));
        }));
        rows.push_back(pItem("Save", "", [this, st] {
            auto send = [this, st] {
                Json a = Json{{"speed", st->scheduled ? "Scheduled" : st->speed}};
                if (!st->scheduled && st->speed == "Fast")
                    a["parallel"] = st->parallel;
                m_ipc.call("analysisSet", a);
                popPanel();
            };
            if (!st->scheduled && st->speed == "Off")
                confirm("Background audio analysis: Crossfading, volume leveling, and waveform displays depend on audio analysis. Disabling background analysis may cause them to stop working. Do you want to turn it off now? (y/n)", send);
            else if (!st->scheduled && st->speed == "Fast")
                confirm("Background audio analysis: Fast audio analysis requires substantial resources and may cause your PC's fan to run. Do you want to turn it on now? (y/n)", send);
            else
                send();
        }));
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
    }, "Enter: choose   Esc: back");
}

// --- ST-175: Add or edit a backup schedule --------------------------------------------------------------------------------

void App::openBackupScheduleEditor(const Json &existing)
{
    struct St {
        int days = 1, hour = 2, minute = 0, kept = 10;
        std::string entry, path, error;
    };
    auto st = std::make_shared<St>();
    const bool adding = !existing.is_object() || existing.empty();
    if (!adding) {
        st->days = std::max(1, jint(existing, "secondsBetweenBackups") / 86400);
        const int secs = jint(existing, "secondsAfterMidnightLocal");
        st->hour = secs / 3600;
        st->minute = secs / 60 % 60;
        st->kept = std::clamp(jint(existing, "backupsKept"), 2, 99);
        st->path = jstr(jget(existing, "location"), "path");
    }
    const std::string oid = jstr(existing, "oid");
    pushPanel(adding ? "Add a schedule" : "Edit schedule", [this, st, adding, oid](std::vector<PRow> &rows) {
        const Json &im = jget(m_store.prop("backups"), "immediate");
        if (!adding && jstr(im, "state") == "InProgress")
            rows.push_back(pText("Backup in progress. Please save after backup is complete."));
        rows.push_back(pHead("Backup period"));
        addWrapped(rows, "How often to conduct the backup. If the backup fails, Roon will try again the next day. If the backup succeeds, Roon will try again after this period.", true);
        rows.push_back(pField("Every", std::to_string(st->days) + (st->days == 1 ? " Day" : " Days"), [this, st] {
            openPrompt("Days between backups", std::to_string(st->days), [st](const std::string &t) { st->days = std::clamp(base::parseInt32(base::trimmed(t)).value_or(st->days), 1, 365); });
        }));
        rows.push_back(pHead("Time to start backups"));
        addWrapped(rows, "Backups will always start at this time.", true);
        char tb[24];
        snprintf(tb, sizeof tb, "%d:%02d %s", st->hour % 12 == 0 ? 12 : st->hour % 12, st->minute, st->hour >= 12 ? "PM" : "AM");
        rows.push_back(pField("Time", tb, [this, st] {
            openPrompt("Time (like 2:00 AM or 14:30)", "", [st](const std::string &t) {
                std::string x = base::toLowerAscii(base::trimmed(t));
                const bool pm = x.find("pm") != std::string::npos, am = x.find("am") != std::string::npos;
                for (const char *w : {"am", "pm"})
                    if (const size_t p = x.find(w); p != std::string::npos)
                        x.erase(p, 2);
                const auto parts = base::split(base::trimmed(x), ':');
                int h = parts.empty() ? -1 : base::parseInt32(base::trimmed(parts[0])).value_or(-1);
                const int m = parts.size() > 1 ? base::parseInt32(base::trimmed(parts[1])).value_or(0) : 0;
                if (h < 0 || h > 23 || m < 0 || m > 59) {
                    st->error = "Please enter a valid time.";
                    return;
                }
                if (pm && h < 12)
                    h += 12;
                if (am && h == 12)
                    h = 0;
                st->hour = h;
                st->minute = m;
                st->error.clear();
            });
        }));
        rows.push_back(pHead("Number of backups to keep"));
        addWrapped(rows, "These backups are incremental, so they shouldn't consume a lot of disk storage. Valid values are 2 - 99", true);
        rows.push_back(pField("Keep", std::to_string(st->kept), [this, st] {
            openPrompt("Number of backups to keep (2 - 99)", std::to_string(st->kept), [st](const std::string &t) { st->kept = std::clamp(base::parseInt32(base::trimmed(t)).value_or(st->kept), 2, 99); });
        }));
        rows.push_back(pHead("Backup location"));
        addWrapped(rows, "This is where you want your database to be backed up to. We will create a folder called \"RoonBackups\" in the folder you choose, and that folder can support backing up multiple Roon Servers.", true);
        rows.push_back(pField("Folder", st->path.empty() ? "No folder chosen" : sanitize(st->path), [this, st] {
            openStorageBrowse([st](const std::string &entry) {
                st->entry = entry;
                st->path = entry;
            }, true);
        }));
        if (!st->error.empty()) {
            rows.push_back(pText(sanitize(st->error)));
            rows.back().err = true;
        }
        rows.push_back(pItem("Save", "", [this, st, adding, oid] {
            if (adding && st->entry.empty()) {
                st->error = "Invalid path specified";
                return;
            }
            Json a = Json{{"secondsAfterMidnightLocal", st->hour * 3600 + st->minute * 60}, {"secondsBetween", st->days * 86400}, {"kept", st->kept}};
            if (!st->entry.empty())
                a["location"] = st->entry;
            if (!adding)
                a["oid"] = oid;
            m_ipc.call(adding ? "backupScheduleAdd" : "backupScheduleEdit", a);
            popPanel();
        }));
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
        if (!adding)
            rows.push_back(pItem("Delete", "", [this, oid] {
                confirm("Are you sure you want to remove this backup destination? This will not remove any backup files. (y/n)", [this, oid] {
                    m_ipc.call("backupScheduleRemove", Json{{"oid", oid}});
                    popPanel();
                });
            }));
    }, "Enter: change   Esc: back");
}

// --- ST-193: Authorizations -----------------------------------------------------------------------------------------------

void App::openAuthorizations()
{
    pushPanel("Authorizations", [this](std::vector<PRow> &rows) {
        const Json &list = m_store.prop("extensionAuthorizations");
        if (!list.is_array() || list.empty()) {
            rows.push_back(pText("No authorized extensions.", true));
            return;
        }
        for (const auto &a : list) {
            rows.push_back(pHead(s(a, "publisher")));
            rows.push_back(pText(s(a, "name") + (s(a, "version").empty() ? "" : "  Version " + s(a, "version"))));
            if (!s(a, "email").empty())
                rows.push_back(pItem("  " + s(a, "email"), "copies", [this, e = jstr(a, "email")] {
                    copyText(e);
                    showMessage("Copied to clipboard", 2500);
                }));
            if (!s(a, "website").empty())
                rows.push_back(pItem("  Website", s(a, "website"), [this, w = jstr(a, "website")] {
                    copyText(w);
                    showMessage("Copied to clipboard", 2500);
                }));
            rows.push_back(pText("  " + s(a, "servicesText"), true));
            rows.push_back(pText("  " + s(a, "lastSeenText"), true));
            const std::string selfId = m_store.propStr("selfExtensionId");
            const bool isSelf = !selfId.empty() && jstr(a, "extensionId") == selfId;
            if (isSelf) {
                rows.push_back(pText("  Required", true));
            } else {
                rows.push_back(pItem("  Remove", "", [this, oid = jstr(a, "oid"), name = s(a, "name")] {
                    confirm("Remove the authorization of " + name + "? (y/n)", [this, oid] { m_ipc.call("revokeAuthorization", Json{{"oid", oid}}); });
                }));
            }
        }
        rows.push_back(pItem("Done", "", [this] { popPanel(); }));
    }, "Enter: choose   Esc: back");
}

// --- ST-194: an extension's own settings -----------------------------------------------------------------------------------

void App::openExtensionSettings(const std::string &oid)
{
    struct St {
        Json values = Json::object();
        std::string lastLayout;
        bool seen = false, init = false;
    };
    auto st = std::make_shared<St>();
    m_ipc.call("extensionSettingsOpen", Json{{"oid", oid}});
    pushPanel("Extension settings", [this, st, oid](std::vector<PRow> &rows) {
        const Json *ext = nullptr;
        for (const auto &e : m_store.prop("extensions"))
            if (jstr(e, "oid") == oid)
                ext = &e;
        static const Json kEmptyObj = Json::object();
        const Json &set = ext ? jget(*ext, "settings") : kEmptyObj;
        if (!set.is_object() || set.empty()) {
            rows.push_back(pText(st->seen ? "Saved." : "Loading…", true));
            if (st->seen)
                rows.push_back(pItem("Close", "", [this] { popPanel(); }));
            return;
        }
        st->seen = true;
        const Json &inner = jget(set, "settings");
        if (!st->init || (jbool(jget(set, "result"), "dryRun") && inner.is_object())) {
            st->init = true;
            if (jget(inner, "values").is_object())
                st->values = jget(inner, "values");
        }
        rows.push_back(pHead(s(set, "title").empty() ? (ext ? s(*ext, "name") : std::string("Extension")) : s(set, "title")));
        if (!s(set, "version").empty())
            rows.push_back(pText(s(set, "version"), true));
        const Json &res = jget(set, "result");
        if (res.is_object() && !jbool(res, "ok")) {
            std::string msg = s(res, "message");
            for (const auto &e : jget(res, "errors"))
                msg += (msg.empty() ? "" : "  ") + sanitize(e.is_string() ? e.get<std::string>() : std::string());
            if (msg.empty() && !jbool(res, "dryRun"))
                msg = "There was an Unexpected error: " + s(res, "status");
            if (!msg.empty()) {
                rows.push_back(pText(msg));
                rows.back().err = true;
            }
        }
        std::function<void(const Json &, int)> items = [&](const Json &list, int depth) {
            for (const auto &it : list) {
                const std::string type = jstr(it, "type"), key = jstr(it, "setting"), title = s(it, "title");
                const bool feedback = jbool(it, "needs_feedback");
                const std::string pad(size_t(depth) * 2, ' ');
                auto changed = [this, st, feedback](const std::string &k, Json v) {
                    st->values[k] = std::move(v);
                    if (feedback)
                        m_ipc.call("extensionSettingsSave", Json{{"values", st->values}, {"dryRun", true}, {"feedback", Json::object()}});
                };
                if (type == "group") {
                    rows.push_back(pHead(pad + (title.empty() ? "Untitled" : title)));
                    if (!s(it, "subtitle").empty())
                        rows.push_back(pText(pad + s(it, "subtitle"), true));
                    items(jget(it, "items"), depth + 1);
                } else if (type == "label") {
                    rows.push_back(pText(pad + title));
                } else if (type == "dropdown") {
                    std::string curLabel;
                    for (const auto &v : jget(it, "values"))
                        if (st->values.contains(key) && jget(v, "value") == st->values[key])
                            curLabel = sanitize(jstr(v, "title"));
                    rows.push_back(pField(pad + title, curLabel, [this, it, key, changed] {
                        std::vector<std::pair<std::string, Json>> o;
                        for (const auto &v : jget(it, "values"))
                            o.push_back({sanitize(jstr(v, "title")), jget(v, "value")});
                        openChoice(sanitize(jstr(it, "title")), o, [key, changed](const Json &v) { changed(key, v); });
                    }));
                } else if (type == "zone") {
                    const std::string curOut = jstr(st->values.contains(key) ? st->values[key] : Json::object(), "output_id");
                    std::string curName;
                    for (const auto &z : m_store.prop("zones"))
                        for (const auto &o : jget(z, "outputs"))
                            if ((!jstr(o, "id").empty() ? jstr(o, "id") : jstr(o, "outputId")) == curOut)
                                curName = sanitize(jstr(z, "name"));
                    rows.push_back(pField(pad + title, curName, [this, key, changed] {
                        std::vector<MenuItem> items2;
                        for (const auto &z : m_store.prop("zones")) {
                            const Json &o = jget(z, "outputs").is_array() && !jget(z, "outputs").empty() ? jget(z, "outputs")[0] : Json::object();
                            const std::string id = !jstr(o, "id").empty() ? jstr(o, "id") : jstr(o, "outputId"), name = jstr(z, "name");
                            items2.push_back({sanitize(name), 0, [key, changed, id, name] { changed(key, Json{{"output_id", id}, {"name", name}}); }});
                        }
                        openMenu("Zone", std::move(items2));
                    }));
                } else if (type == "integer") {
                    const double lo = it.contains("min") ? jdouble(it, "min") : -1e9, hi = it.contains("max") ? jdouble(it, "max") : 1e9;
                    rows.push_back(pField(pad + title, st->values.contains(key) ? s(st->values, key.c_str()) : std::string("0"), [this, key, title, lo, hi, changed, cur = st->values.contains(key) ? s(st->values, key.c_str()) : std::string("0")] {
                        openPrompt(title, cur, [key, lo, hi, changed](const std::string &t) { changed(key, std::clamp(double(base::parseInt32(base::trimmed(t)).value_or(0)), lo, hi)); });
                    }));
                } else if (type == "string") {
                    rows.push_back(pField(pad + title, st->values.contains(key) ? sanitize(jstr(st->values, key.c_str())) : std::string(), [this, key, title, changed, cur = st->values.contains(key) ? jstr(st->values, key.c_str()) : std::string()] {
                        openPrompt(title, cur, [key, changed](const std::string &t) { changed(key, t); });
                    }));
                } else if (type == "button") {
                    const std::string id = jstr(it, "buttonid").empty() ? key : jstr(it, "buttonid");
                    rows.push_back(pItem(pad + title, "", [this, st, id] { m_ipc.call("extensionSettingsButton", Json{{"buttonId", id}, {"values", st->values}}); }));
                }
                if (!s(it, "error").empty()) {
                    rows.push_back(pText(pad + s(it, "error")));
                    rows.back().err = true;
                }
            }
        };
        if (jbool(set, "loading") && !inner.is_object()) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        items(jget(inner, "layout"), 0);
        PRow save = pItem(jbool(set, "saving") ? "Saving" : "Save", "", [this, st] { m_ipc.call("extensionSettingsSave", Json{{"values", st->values}}); });
        save.enabled = !jbool(set, "saving");
        rows.push_back(save);
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
    }, "Enter: change   Esc: back", [this] { m_ipc.call("extensionSettingsClose"); });
}

// --- SH-85: Duplicate files found (`win_import_dups`) ---------------------------------------------------------------------------

void App::openImportDuplicates()
{
    auto chosen = std::make_shared<std::set<std::string>>();
    pushPanel("Import duplicates", [this, chosen](std::vector<PRow> &rows) {
        const Json &is = m_store.prop("importStatus");
        const Json &dups = jget(is, "duplicates");
        rows.push_back(pText(s(is, "duplicatesText").empty() ? "Duplicate files were found while importing." : s(is, "duplicatesText")));
        rows.push_back(pText(s(is, "duplicatesHint").empty() ? "Select which files you would like to import." : s(is, "duplicatesHint"), true));
        rows.push_back(pText("New file name  ·  Existing track  ·  Source", true));
        if (!dups.is_array() || dups.empty()) {
            rows.push_back(pText("Nothing to import.", true));
            return;
        }
        for (const auto &d : dups) {
            const std::string path = jstr(d, "path");
            const Json &ex = jget(d, "existingTrack");
            rows.push_back(pToggle(s(d, "fileName"), chosen->count(path) > 0, [chosen, path] {
                if (!chosen->erase(path))
                    chosen->insert(path);
            }));
            rows.back().right = s(ex, "title") + (s(ex, "artist").empty() ? "" : " - " + s(ex, "artist")) + (s(ex, "contentSource").empty() ? "" : "  " + s(ex, "contentSource"));
        }
        const int n = int(chosen->size());
        PRow go = pItem("Import " + std::to_string(n) + (n == 1 ? " duplicate" : " duplicates"), "", [this, chosen] {
            Json paths = Json::array();
            for (const auto &p : *chosen)
                paths.push_back(p);
            m_ipc.call("importDuplicates", Json{{"paths", paths}});
            popPanel();
        });
        go.enabled = n > 0;
        rows.push_back(go);
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
    }, "Enter / Space: choose   Esc: cancel", [this] {
        m_importDupsOpen = false;
        m_ipc.call("importDuplicatesDismiss");
    });
}

} // namespace loom::tui
