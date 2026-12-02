// Home statistics lists, Listen Later's played section, History's count and relative times, importing files (with the duplicate files
// dialog), Excel / Soundiiz exports, share cards, and the settings dialog of an extension.
#include "Ext.h"

#include "base/Strings.h"

#include "client2/Http.h"
#include "client2/Text.h"

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace loom::cli {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::fitCols;
using client2::sanitize;

namespace {

std::string lower(const std::string &s) { return base::toLowerAscii(s); }

std::string absPath(const std::string &p)
{
    std::error_code ec;
    return std::filesystem::absolute(p, ec).lexically_normal().string();
}

// ---- Home: the MORE lists of the stats cards ---------------------------------------------------------------------------------------------

void homeMore(ExtCtx &c)
{
    App &a = c.a;
    const std::string kind = lower(c.pos[0]);
    if (kind != "artists" && kind != "albums" && kind != "genres") {
        a.fail(Usage, "KIND is artists, albums or genres");
        return;
    }
    Json args = Json{{"kind", kind}};
    if (c.pos.size() > 1)
        args["period"] = lower(c.pos[1]);
    a.ipc.call("homeStatsMore", args);
    waitProp(a, "homeStatsMore", [&a, kind] { const Json &h = a.store.prop("homeStatsMore"); return jstr(h, "kind") == kind && !jbool(h, "loading"); }, 12000, [&a, kind](bool ok) {
        const Json h = a.store.prop("homeStatsMore");
        a.ipc.call("homeStatsMoreClear");
        if (!ok || jbool(h, "failed")) {
            a.fail(Failed, "Roon couldn't load that list.");
            return;
        }
        if (a.o.json) {
            a.printJson(h);
            a.done(Ok);
            return;
        }
        const std::string title = kind == "artists" ? "Your top artists" : kind == "albums" ? "Your top releases" : "Your top genres";
        a.out(a.bold(title) + a.dim("  " + jstr(h, "period")));
        int n = 0;
        for (const auto &r : jget(h, "rows"))
            a.out("  " + fitCols(std::to_string(++n), 4) + fitCols(sanitize(!jstr(r, "title").empty() ? jstr(r, "title") : jstr(r, "name")), 40) + std::to_string(jint(r, "minutes")) + " min");
        if (jget(h, "rows").empty())
            a.out(a.dim("Nothing yet."));
        a.done(Ok);
    });
}

// ---- Listen Later ----------------------------------------------------------------------------------------------------------------------

void listenLaterPlayed(ExtCtx &c)
{
    App &a = c.a;
    a.ipc.call("loadList", Json{{"name", "listenlater"}});
    waitModel(a, "list:listenlater", 8000, [&a](bool ok) {
        const client2::Model *m = a.store.findModel("list:listenlater");
        if (!ok || !m) {
            a.fail(TimedOut, "Roon didn't send the list in time.");
            return;
        }
        Json played = Json::array();
        int first = -1, waiting = 0;
        for (int i = 0; i < m->count(); ++i)
            if (jbool(m->row(i), "played")) {
                played.push_back(m->row(i));
                if (first < 0)
                    first = i + 1;
            } else {
                ++waiting;
            }
        if (a.o.json) {
            a.printJson(Json{{"waiting", waiting}, {"played", played}, {"firstPlayedPosition", first}});
            a.done(Ok);
            return;
        }
        a.out(a.bold("Listen Later") + "  " + std::to_string(m->count()) + (m->count() == 1 ? " item" : " items"));
        if (played.empty()) {
            a.out(a.dim("No played items."));
        } else {
            a.out(std::to_string(played.size()) + (played.size() == 1 ? " played item" : " played items") + a.dim("  (Jump to played items: position " + std::to_string(first) + " of the list)"));
            for (const auto &r : played)
                a.out("  " + fitCols(jstr(r, "kind"), 7) + sanitize(jstr(r, "title")) + (jstr(r, "subtitle").empty() ? "" : a.dim(" - " + sanitize(jstr(r, "subtitle")))));
            a.out(a.dim("loom listen-later clear-played removes them; loom listen-later mark-unplayed puts them back."));
        }
        a.done(Ok);
    });
}

// ---- History -----------------------------------------------------------------------------------------------------------------------------

std::string relative(const std::string &iso)
{
    std::tm tm{};
    if (iso.size() < 19 || !strptime(iso.c_str(), "%Y-%m-%dT%H:%M:%S", &tm))
        return iso;
    tm.tm_isdst = -1;
    const long secs = long(std::time(nullptr) - std::mktime(&tm));
    auto n = [](long v, const char *unit) { return std::to_string(v) + " " + unit + (v == 1 ? "" : "s") + " ago"; };
    if (secs < 0)
        return "Just now";
    if (secs < 60)
        return "Just now";
    if (secs < 3600)
        return n(secs / 60, "minute");
    if (secs < 86400)
        return n(secs / 3600, "hour");
    if (secs < 86400 * 30)
        return n(secs / 86400, "day");
    return iso.substr(0, 10);
}

void historyList(ExtCtx &c)
{
    App &a = c.a;
    const int limit = a.o.values.count("limit") ? base::parseInt32(a.o.value("limit")).value_or(20) : 20;
    a.store.ensureRows("library:history", 0, limit);
    a.awaitMessage(1200, [&a, limit](const std::string &) {
        const client2::Model *m2 = a.store.findModel("library:history");
        if (!m2 || !m2->known) {
            a.fail(Failed, "Roon didn't send the history.");
            return;
        }
        Json rows = Json::array();
        for (int i = 0; i < m2->count() && i < limit; ++i)
            if (m2->hasRow(i))
                rows.push_back(m2->row(i));
        if (a.o.json) {
            a.printJson(Json{{"total", m2->total}, {"rows", rows}});
            a.done(Ok);
            return;
        }
        a.out(a.bold("History") + a.dim("  " + std::to_string(m2->total) + (m2->total == 1 ? " play" : " plays")));
        for (const auto &r : rows)
            a.out("  " + fitCols(relative(jstr(r, "playedAt")), 16) + fitCols(sanitize(jstr(r, "title")), 38) + fitCols(sanitize(jstr(r, "artist")), 22) + a.dim(sanitize(jstr(r, "playedText"))));
        a.done(Ok);
    });
}

// ---- importing files -------------------------------------------------------------------------------------------------------------------

const Json &imp(App &a) { return a.store.prop("importStatus"); }

void printDuplicates(App &a, const Json &s)
{
    a.out(a.bold(sanitize(jstr(s, "duplicatesTitle").empty() ? "Import duplicates" : jstr(s, "duplicatesTitle"))));
    a.out("Duplicate files were found while importing.");
    a.out("Select which files you would like to import.");
    a.out(a.dim(fitCols("New file name", 36) + fitCols("Existing track", 36) + "Source"));
    for (const auto &d : jget(s, "duplicates"))
        a.out(fitCols(sanitize(jstr(d, "fileName")), 36) + fitCols(sanitize(jstr(jget(d, "existingTrack"), "title")), 36) + sanitize(jstr(jget(d, "existingTrack"), "contentSource")) + a.dim("  " + sanitize(jstr(d, "path"))));
    a.out(a.dim("loom import duplicates all | PATH...  imports them anyway; loom import dismiss drops the list."));
}

void importFiles(ExtCtx &c)
{
    App &a = c.a;
    Json paths = Json::array();
    for (const std::string &p : c.pos) {
        std::error_code ec;
        const std::string full = absPath(p);
        if (!std::filesystem::exists(full, ec)) {
            a.fail(Failed, "no such file or folder: " + full);
            return;
        }
        paths.push_back(full);
    }
    Json args = Json{{"paths", paths}};
    if (a.o.values.count("select"))
        args["location"] = a.o.value("select");
    a.ipc.call("importFiles", args);
    // The copy runs in loomd: wait until it is done (or the dialog of duplicate files is up).
    waitProp(a, "importStatus", [&a] { const Json &s = imp(a); return (!jbool(s, "inProgress") && jint(s, "total") > 0) || !jstr(s, "error").empty(); }, 600000, [&a](bool ok) {
        const Json s = imp(a);
        if (!ok) {
            a.fail(TimedOut, "The import is still running in loomd (loom import status).");
            return;
        }
        if (!jstr(s, "error").empty()) {
            a.fail(Failed, sanitize(jstr(s, "error")));
            return;
        }
        if (a.o.json) {
            a.printJson(s);
            a.done(Ok);
            return;
        }
        a.out("Imported " + std::to_string(jint(s, "completed")) + " of " + std::to_string(jint(s, "total")) + " files.");
        if (!jget(s, "duplicates").empty())
            printDuplicates(a, s);
        a.done(Ok);
    });
}

void importStatus(ExtCtx &c)
{
    App &a = c.a;
    const Json &s = imp(a);
    if (a.o.json) {
        a.printJson(s);
        a.done(Ok);
        return;
    }
    a.out(std::string(jbool(s, "inProgress") ? "Importing " : "Import done: ") + std::to_string(jint(s, "completed")) + " of " + std::to_string(jint(s, "total")) + " files" + (jstr(s, "fileName").empty() ? "" : "  " + sanitize(jstr(s, "fileName"))));
    if (!jstr(s, "error").empty())
        a.out(sanitize(jstr(s, "error")));
    if (!jget(s, "duplicates").empty())
        printDuplicates(a, s);
    a.done(Ok);
}

void importDuplicates(ExtCtx &c)
{
    App &a = c.a;
    Json paths = Json::array();
    if (lower(c.pos[0]) == "all") {
        for (const auto &d : jget(imp(a), "duplicates"))
            paths.push_back(jstr(d, "path"));
    } else {
        for (const std::string &p : c.pos)
            paths.push_back(p.starts_with("/") ? p : absPath(p));
    }
    if (paths.empty()) {
        a.fail(Failed, "There are no duplicate files waiting.");
        return;
    }
    a.ipc.call("importDuplicates", Json{{"paths", paths}});
    finishSent(a, "Import " + std::to_string(paths.size()) + (paths.size() == 1 ? " duplicate" : " duplicates") + ": sent.", 1500);
}

void importDismiss(ExtCtx &c)
{
    c.a.ipc.call("importDuplicatesDismiss");
    finishSent(c.a, "Dismissed.");
}

// ---- Excel / Soundiiz ----------------------------------------------------------------------------------------------------------------------

void exportSupport(ExtCtx &c)
{
    App &a = c.a;
    const Json &s = a.store.prop("shareSupport");
    if (a.o.json) {
        a.printJson(s);
        a.done(Ok);
        return;
    }
    a.out(a.bold("Export"));
    a.out("Excel      " + std::string(jbool(s, "excel") ? "Detailed information about these items (Save to desktop)" : "not supported by this Core"));
    a.out("Soundiiz   " + std::string(jbool(s, "soundiiz") ? "Generate a CSV for importing to Soundiiz (https://soundiiz.com/)" : "not supported by this Core"));
    a.out(a.dim(std::string("Share links: ") + (jbool(s, "linkSharing") ? "copied as a link" : "an image card (loom share card)")));
    a.done(Ok);
}

void exportSheet(ExtCtx &c)
{
    App &a = c.a;
    const std::string format = lower(c.pos[0]), kind = lower(c.pos[1]);
    if (format != "excel" && format != "soundiiz") {
        a.fail(Usage, "FORMAT is excel or soundiiz");
        return;
    }
    Json oids = Json::array();
    for (size_t i = 2; i < c.pos.size(); ++i)
        oids.push_back(c.pos[i]);
    Json args = Json{{"format", format}, {"kind", kind}};
    if (oids.size() == 1)
        args["oid"] = oids[0];
    else if (!oids.empty())
        args["oids"] = oids;
    if (a.o.values.count("dir"))
        args["dir"] = absPath(a.o.value("dir"));
    a.ipc.call("spreadsheetExport", args);
    waitProp(a, "spreadsheetExport", [&a] { const Json &s = a.store.prop("spreadsheetExport"); return !jbool(s, "loading") && !jstr(s, "status").empty(); }, 60000, [&a](bool ok) {
        const Json s = a.store.prop("spreadsheetExport");
        if (!ok) {
            a.fail(TimedOut, "Roon didn't finish the export in time.");
            return;
        }
        if (jbool(s, "failed")) {
            a.fail(Failed, "Roon couldn't save the file (" + jstr(s, "status") + ").");
            return;
        }
        if (a.o.json)
            a.printJson(s);
        else
            a.out("Saved " + std::to_string(jint(s, "count")) + " rows to " + sanitize(jstr(s, "path")));
        a.done(Ok);
    });
}

// ---- share cards ---------------------------------------------------------------------------------------------------------------------------------

void shareCard(ExtCtx &c)
{
    App &a = c.a;
    const std::string kind = lower(c.pos[0]);
    if (kind != "album" && kind != "track" && kind != "artist") {
        a.fail(Usage, "KIND is album, track or artist");
        return;
    }
    Json gen = Json::object();
    for (const std::string &t : a.o.all("set")) {
        const size_t eq = t.find('=');
        const std::string k = lower(t.substr(0, eq)), v = eq == std::string::npos ? "" : t.substr(eq + 1);
        if (eq == std::string::npos) {
            a.fail(Usage, "--set takes KEY=VALUE (quote, author, rating=editorial|mine|none, genres=on|off, review=on|off, date, location, credits=OID:ROLE,.., albums=OID,.., similar=OID:ROLE,.., lyrics=LINE_NUMBER,..)");
            return;
        }
        auto list = [&v] {
            Json l = Json::array();
            for (const std::string &p : base::split(v, ','))
                if (!base::trimmed(p).empty())
                    l.push_back(base::trimmed(p));
            return l;
        };
        auto roles = [&list] {
            Json l = Json::array();
            for (const auto &x : list()) {
                const std::string s = x.get<std::string>();
                const size_t cpos = s.find(':');
                l.push_back(Json{{"oid", s.substr(0, cpos)}, {"role", cpos == std::string::npos ? "" : s.substr(cpos + 1)}});
            }
            return l;
        };
        bool on = false;
        if (k == "quote" || k == "comment")
            gen["quote"] = v;
        else if (k == "author" || k == "name")
            gen["author"] = v;
        else if (k == "rating")
            gen["rating"] = v;
        else if (k == "date" || k == "location")
            gen[k] = v;
        else if (k == "review" && parseSwitch(v, &on))
            gen["review"] = on;
        else if (k == "genres")
            gen["genres"] = list();
        else if (k == "credits")
            gen["credits"] = roles();
        else if (k == "albums")
            gen["albums"] = list();
        else if (k == "similar")
            gen["similar"] = roles();
        else if (k == "lyrics") {   // up to 8 lines, separated by |
            Json l = Json::array();
            for (const std::string &p : base::split(v, '|'))
                if (!base::trimmed(p).empty() && l.size() < 8)
                    l.push_back(base::trimmed(p));
            gen["lyrics"] = l;
        }
        else {
            a.fail(Usage, "unknown card setting '" + k + "'");
            return;
        }
    }
    a.ipc.call("shareCardOpen", Json{{"kind", kind}, {"oid", c.pos[1]}});
    waitProp(a, "shareCard", [&a, kind] { const Json &s = a.store.prop("shareCard"); return jstr(s, "kind") == kind && !jbool(s, "loading") && (jbool(s, "ready") || !jstr(s, "error").empty()); }, 20000, [&a, gen](bool ok) {
        const Json s = a.store.prop("shareCard");
        if (!ok || !jstr(s, "error").empty()) {
            a.ipc.call("shareCardClose");
            a.fail(Failed, ok ? sanitize(jstr(s, "error")) : "Roon didn't open the card in time.");
            return;
        }
        auto finishCard = [&a](const Json &card) {
            a.ipc.call("shareCardClose");
            if (a.o.json)
                a.printJson(card);
            else
                a.out(sanitize(jstr(card, "title")) + ": " + sanitize(jstr(card, "imageUrl")) + a.dim("  (" + jstr(card, "fileName") + ")"));
            a.done(Ok);
        };
        if (gen.empty() && !a.o.values.count("output")) {
            // Just show what the card would have to choose from.
            if (a.o.json) {
                a.printJson(s);
            } else {
                a.out(a.bold(sanitize(jstr(s, "title"))) + a.dim("  loom share card KIND OID --set ... --output FILE makes the picture"));
                a.out("Comment, Your name, Share rating (editorial|mine|none), Share genres, Share Album review, Share credits, Share albums, Share related artists");
            }
            a.ipc.call("shareCardClose");
            a.done(Ok);
            return;
        }
        a.ipc.call("shareCardGenerate", gen);
        waitProp(a, "shareCard", [&a] { const Json &x = a.store.prop("shareCard"); return jbool(x, "generated") || !jstr(x, "error").empty(); }, 60000, [&a, finishCard](bool ok2) {
            const Json card = a.store.prop("shareCard");
            if (!ok2 || !jstr(card, "error").empty()) {
                a.ipc.call("shareCardClose");
                a.fail(Failed, ok2 ? "Failed to share image: " + sanitize(jstr(card, "error")) : "Roon didn't render the card in time.");
                return;
            }
            if (!a.o.values.count("output")) {
                finishCard(card);
                return;
            }
            // Save image to disk: the picture is a plain http file on the Core.
            auto http = std::make_shared<client2::HttpClient>(a.loop);
            const std::string out = absPath(a.o.value("output"));
            const uint64_t id = http->get(jstr(card, "imageUrl"), [&a, http, out, card, finishCard](const client2::HttpResponse &r) {
                if (r.status != 200) {
                    a.ipc.call("shareCardClose");
                    a.fail(Failed, "Couldn't fetch the image (" + std::to_string(r.status) + " " + r.error + ").");
                    return;
                }
                std::ofstream f(out, std::ios::binary);
                f.write(reinterpret_cast<const char *>(r.body.data()), std::streamsize(r.body.size()));
                f.close();
                a.ipc.call("shareCardShared");
                Json done = card;
                done["savedTo"] = out;
                a.ipc.call("shareCardClose");
                if (a.o.json)
                    a.printJson(done);
                else
                    a.out("Saved " + out);
                a.done(Ok);
            });
            if (!id) {
                a.ipc.call("shareCardClose");
                a.fail(Failed, "The image address is not plain http: " + jstr(card, "imageUrl"));
            }
        });
    });
}

void shareCardLyrics(ExtCtx &c)
{
    App &a = c.a;
    a.ipc.call("shareCardOpen", Json{{"kind", "track"}, {"oid", c.pos[0]}});
    waitProp(a, "shareCard", [&a] { const Json &s = a.store.prop("shareCard"); return jstr(s, "kind") == "track" && jbool(s, "ready"); }, 15000, [&a](bool ok) {
        if (!ok) {
            a.ipc.call("shareCardClose");
            a.fail(TimedOut, "Roon didn't open the card in time.");
            return;
        }
        a.ipc.call("shareCardLyrics");
        waitProp(a, "shareCard", [&a] { return jget(a.store.prop("shareCard"), "lyricsLines").is_array(); }, 15000, [&a](bool ok2) {
            const Json s = a.store.prop("shareCard");
            a.ipc.call("shareCardClose");
            if (!ok2 || jget(s, "lyricsLines").empty()) {
                a.out(a.dim("No lyrics selected"));
                a.done(Ok);
                return;
            }
            if (a.o.json) {
                a.printJson(jget(s, "lyricsLines"));
                a.done(Ok);
                return;
            }
            a.out(a.bold("Choose up to 8 lyrics"));
            int n = 0;
            for (const auto &l : s["lyricsLines"])
                a.out("  " + fitCols(std::to_string(++n), 4) + sanitize(l.get<std::string>()));
            a.done(Ok);
        });
    });
}

// ---- extension settings -----------------------------------------------------------------------------------------------------------------------

const Json *extRow(App &a, const std::string &spec)
{
    for (const auto &e : a.store.prop("extensions"))
        if (jstr(e, "oid") == spec || jstr(e, "extensionId") == spec || lower(jstr(e, "name")) == lower(spec))
            return &e;
    return nullptr;
}

void printLayout(App &a, const Json &items, const Json &values, int depth)
{
    for (const auto &it : items) {
        const std::string type = jstr(it, "type"), pad(size_t(depth) * 2, ' ');
        const std::string title = jstr(it, "title").empty() ? (type == "group" ? "Untitled" : jstr(it, "setting")) : jstr(it, "title");
        if (type == "group") {
            a.out(pad + a.bold(sanitize(title)) + (jstr(it, "subtitle").empty() ? "" : a.dim("  " + sanitize(jstr(it, "subtitle")))));
            printLayout(a, jget(it, "items"), values, depth + 1);
            continue;
        }
        const Json &v = jget(values, jstr(it, "setting"));
        std::string val = v.is_string() ? v.get<std::string>() : v.is_null() ? "" : v.dump();
        for (const auto &o : jget(it, "values"))
            if (o.contains("value") && o["value"] == v)
                val = jstr(o, "title");
        a.out(pad + fitCols(sanitize(title), 30) + sanitize(val) + a.dim("  [" + jstr(it, "setting") + " " + type + "]"));
        if (!jstr(it, "subtitle").empty())
            a.out(pad + a.dim("  " + sanitize(jstr(it, "subtitle"))));
        if (it.contains("min") || it.contains("max"))
            a.out(pad + a.dim("  " + (it.contains("min") ? "min " + it["min"].dump() : std::string()) + (it.contains("max") ? " max " + it["max"].dump() : std::string())));
        if (!jstr(it, "error").empty())
            a.out(pad + "  " + a.rgb(0xE02954, sanitize(jstr(it, "error"))));
    }
}

void openExtSettings(App &a, const std::string &spec, std::function<void(const Json &row, const std::string &oid)> cb)
{
    const Json *row = extRow(a, spec);
    if (!row) {
        a.fail(Failed, "no extension '" + spec + "' (loom extension list)");
        return;
    }
    if (!jbool(*row, "supportsSettings")) {
        a.fail(Failed, jstr(*row, "name") + " has no settings.");
        return;
    }
    const std::string oid = jstr(*row, "oid");
    a.ipc.call("extensionSettingsOpen", Json{{"oid", oid}});
    waitProp(a, "extensions", [&a, oid] { const Json *r = extRow(a, oid); return r && jget(*r, "settings").is_object() && !jbool(jget(*r, "settings"), "loading") && jget(*r, "settings").contains("settings"); }, 30000, [&a, oid, cb](bool ok) {
        const Json *r = extRow(a, oid);
        if (!ok || !r) {
            a.ipc.call("extensionSettingsClose");
            a.fail(TimedOut, "The extension didn't send its settings in time.");
            return;
        }
        cb(*r, oid);
    });
}

void extSettings(ExtCtx &c)
{
    App &a = c.a;
    openExtSettings(a, c.pos[0], [&a](const Json &row, const std::string &) {
        const Json st = jget(row, "settings");
        a.ipc.call("extensionSettingsClose");
        if (a.o.json) {
            a.printJson(st);
            a.done(Ok);
            return;
        }
        a.out(a.bold(sanitize(jstr(st, "title").empty() ? jstr(row, "name") : jstr(st, "title"))) + "  " + a.dim(sanitize(jstr(st, "version"))));
        printLayout(a, jget(jget(st, "settings"), "layout"), jget(jget(st, "settings"), "values"), 0);
        a.done(Ok);
    });
}

void extSettingsSet(ExtCtx &c)
{
    App &a = c.a;
    openExtSettings(a, c.pos[0], [&a, pos = c.pos](const Json &row, const std::string &) {
        Json values = jget(jget(jget(row, "settings"), "settings"), "values");
        if (!values.is_object())
            values = Json::object();
        for (size_t i = 1; i < pos.size(); ++i) {
            const size_t eq = pos[i].find('=');
            if (eq == std::string::npos) {
                a.ipc.call("extensionSettingsClose");
                a.fail(Usage, "'" + pos[i] + "' is not SETTING=VALUE");
                return;
            }
            values[pos[i].substr(0, eq)] = parseLoose(pos[i].substr(eq + 1));
        }
        // Roon's Save asks for a dry run first: it reports the field errors.
        a.ipc.call("extensionSettingsSave", Json{{"values", values}, {"dryRun", true}});
        waitProp(a, "extensions", [&a, oid = jstr(row, "oid")] { const Json *r = extRow(a, oid); return r && jget(jget(*r, "settings"), "result").is_object() && jbool(jget(jget(*r, "settings"), "result"), "dryRun"); }, 30000, [&a, values, oid = jstr(row, "oid")](bool ok) {
            const Json *r = extRow(a, oid);
            const Json res = r ? jget(jget(*r, "settings"), "result") : Json();
            if (!ok || !jbool(res, "ok")) {
                a.ipc.call("extensionSettingsClose");
                std::string e;
                for (const auto &x : jget(res, "errors"))
                    e += (e.empty() ? "" : "\n") + x.get<std::string>();
                a.fail(Failed, e.empty() ? (jstr(res, "message").empty() ? "The extension refused those settings." : jstr(res, "message")) : e);
                return;
            }
            a.ipc.call("extensionSettingsSave", Json{{"values", values}});
            finishSent(a, "Saved.", 3000);
        });
    });
}

void extSettingsButton(ExtCtx &c)
{
    App &a = c.a;
    openExtSettings(a, c.pos[0], [&a, button = c.pos[1]](const Json &row, const std::string &) {
        const Json values = jget(jget(jget(row, "settings"), "settings"), "values");
        a.ipc.call("extensionSettingsButton", Json{{"buttonId", button}, {"values", values.is_object() ? values : Json::object()}});
        a.awaitMessage(2500, [&a](const std::string &m) {
            a.ipc.call("extensionSettingsClose");
            finishWith(a, m.empty() || !failureWords(m), m.empty() ? "Pressed." : m);
        });
    });
}

} // namespace

void extMisc(std::vector<ExtVerb> &out)
{
    static const ExtVerb table[] = {
        {"home", "more", "artists|albums|genres [week|month|year|alltime]", "The MORE list of a stats card: your top artists, releases or genres for a period.", "HM-29", 1, homeMore},
        {"listen-later", "played", "", "Listen Later's header counts and its played section (N played items, where the played items start).", "HM-58 HM-64", 0, listenLaterPlayed},
        {"history", "list", "[--limit N]", "The play history with its total count and Roon's relative times (Just now, N minutes ago, ...).", "HM-70 HM-72", 0, historyList},
        {"import", "files", "PATH... [--select LOCATION]", "Copy files and folders into the library (Roon's drag and drop import); prints the duplicate files dialog when there are any.", "SH-85 SH-86", 1, importFiles},
        {"import", "status", "", "The running import and the duplicate files found.", "SH-85", 0, importStatus},
        {"import", "duplicates", "all|PATH...", "Import duplicate files anyway (Import N duplicates).", "SH-85", 1, importDuplicates},
        {"import", "dismiss", "", "Drop the list of duplicate files (Cancel).", "SH-85", 0, importDismiss},
        {"export", "support", "", "Which export cards the Core offers: Excel, Soundiiz, and how Share works.", "ED-137 ED-138", 0, exportSupport},
        {"export", "sheet", "excel|soundiiz KIND OID... [--dir FOLDER]", "Save an Excel or Soundiiz file of albums, tracks, artists, composers, compositions, a playlist, the queue or the history (KIND album, track, artist, composer, work, playlist, queue, history).", "ED-137 ED-138", 2, exportSheet},
        {"share", "card", "album|track|artist OID [--set KEY=VALUE]... [--output FILE]", "Make Roon's share image card (quote, name, rating, genres, review, credits, albums, related artists, lyrics) and save the picture.", "ED-144 ED-145 ED-146 ED-148 ED-149", 2, shareCard},
        {"share", "card-lyrics", "TRACK_OID", "The lyric lines a track's share card lets you pick (up to 8).", "ED-147", 1, shareCardLyrics},
        {"extension", "settings", "EXTENSION", "An extension's own settings (its layout and values).", "ST-194", 1, extSettings},
        {"extension", "settings-set", "EXTENSION SETTING=VALUE...", "Change an extension's settings: a dry run first for the field errors, then the real save.", "ST-194", 2, extSettingsSet},
        {"extension", "settings-button", "EXTENSION BUTTON_ID", "Press a button of an extension's settings.", "ST-194", 2, extSettingsButton},
    };
    for (const ExtVerb &v : table)
        out.push_back(v);
}

} // namespace loom::cli
