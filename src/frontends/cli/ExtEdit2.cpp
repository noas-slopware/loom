// The editors that are a conversation of their own: merge artists / composers / compositions, the metadata wizard (identify),
// the track grouping editor (albumizer: Group tracks, Missing or extra tracks, Merge albums), un-merge, genre mappings,
// the genre editor and the library settings that go with them (import settings, clean up, analysis, skipped files).
#include "Ext.h"

#include "base/Strings.h"

#include "client2/Text.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace loom::cli {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::fitCols;
using client2::sanitize;

namespace {

std::string lower(const std::string &s) { return base::toLowerAscii(s); }

std::string num(const Json &v)
{
    if (v.is_string())
        return v.get<std::string>();
    if (v.is_number_integer())
        return std::to_string(v.get<int64_t>());
    return v.is_null() ? std::string() : v.dump();
}

std::string textOf(const Json &v)
{
    if (v.is_string())
        return sanitize(v.get<std::string>());
    if (v.is_boolean())
        return v.get<bool>() ? "yes" : "no";
    return num(v);
}

// ---- loom merge show|do ------------------------------------------------------------------------------------------------

void mergeLoad(App &a, const std::string &kind, const std::vector<std::string> &oids, std::function<void(const Json &)> cb)
{
    a.ipc.call("mergeLoad", Json{{"kind", kind}, {"oids", oids}});
    waitProp(a, "mergeInfo", [&a] { const Json &m = a.store.prop("mergeInfo"); return !jbool(m, "loading") && m.contains("items"); }, 8000, [&a, cb](bool ok) {
        if (!ok) {
            a.ipc.call("mergeClear");
            a.fail(TimedOut, "Roon didn't answer in time.");
            return;
        }
        cb(a.store.prop("mergeInfo"));
    });
}

bool mergeKind(App &a, const std::string &k)
{
    if (k == "artist" || k == "composer" || k == "work")
        return true;
    a.fail(Usage, "KIND is artist, composer or work (compositions)");
    return false;
}

void printMerge(App &a, const Json &m)
{
    if (a.o.json) {
        a.printJson(m);
        return;
    }
    a.out(a.bold(sanitize(jstr(m, "title"))));
    a.out(sanitize(jstr(m, "prompt")));
    a.out(a.dim(sanitize(jstr(m, "text"))));
    for (const auto &i : jget(m, "items")) {
        std::string line = fitCols(jstr(i, "oid"), 12) + fitCols(sanitize(!jstr(i, "name").empty() ? jstr(i, "name") : jstr(i, "title")), 34);
        for (const char *k : {"albums", "compositions", "recordings", "period", "dates", "form", "instrumentation"})
            if (i.contains(k) && !textOf(i[k]).empty())
                line += "  " + std::string(k) + " " + textOf(i[k]);
        a.out(line);
    }
}

void mergeShow(ExtCtx &c)
{
    App &a = c.a;
    if (!mergeKind(a, c.pos[0]))
        return;
    mergeLoad(a, c.pos[0], std::vector<std::string>(c.pos.begin() + 1, c.pos.end()), [&a](const Json &m) {
        printMerge(a, m);
        a.ipc.call("mergeClear");
        a.done(Ok);
    });
}

void mergeDo(ExtCtx &c)
{
    App &a = c.a;
    if (!mergeKind(a, c.pos[0]))
        return;
    const std::string primary = c.pos[1];
    std::vector<std::string> oids(c.pos.begin() + 1, c.pos.end());
    if (std::find(oids.begin(), oids.end(), primary) == oids.end() || oids.size() < 2) {
        a.fail(Usage, "PRIMARY is one of the OIDs, and there must be two or more");
        return;
    }
    if (!a.o.flag("yes")) {
        a.fail(Failed, "Everything of the other items is redirected to the primary one (a merge can be undone with `loom library unmerge`). Run it again with --yes to go ahead; nothing was sent.");
        return;
    }
    mergeLoad(a, c.pos[0], oids, [&a, primary](const Json &) {
        a.ipc.call("mergeCommit", Json{{"primary", primary}});
        waitProp(a, "mergeInfo", [&a] { return a.store.prop("mergeInfo").contains("merged"); }, 8000, [&a](bool ok) {
            const bool merged = jbool(a.store.prop("mergeInfo"), "merged");
            a.ipc.call("mergeClear");
            finishWith(a, ok && merged, ok && merged ? "Merged." : "Roon didn't merge them.");
        });
    });
}

// ---- loom library unmerge-list / unmerge / genre-mappings / genre-map -------------------------------------------------------

void mappingsLoad(App &a, const std::string &what, std::function<void(const Json &)> cb)
{
    a.ipc.call("libraryMappingsLoad", Json{{"what", what}});
    waitProp(a, "libraryMappings", [&a, what] { const Json &m = a.store.prop("libraryMappings"); return !jbool(m, "loading") && m.contains(what); }, 8000, [&a, cb](bool ok) {
        if (!ok) {
            a.ipc.call("libraryMappingsClear");
            a.fail(TimedOut, "Roon didn't answer in time.");
            return;
        }
        cb(a.store.prop("libraryMappings"));
    });
}

void unmergeList(ExtCtx &c)
{
    App &a = c.a;
    const std::string what = c.pos[0] == "artists" || c.pos[0] == "artist" ? "artists" : c.pos[0] == "works" || c.pos[0] == "compositions" ? "works" : "";
    if (what.empty()) {
        a.fail(Usage, "WHAT is artists or works (compositions)");
        return;
    }
    mappingsLoad(a, what, [&a, what](const Json &m) {
        a.ipc.call("libraryMappingsClear");
        const Json &rows = jget(m, what);
        if (a.o.json) {
            a.printJson(rows);
        } else if (rows.empty()) {
            a.out(a.dim("Nothing has been merged."));
        } else {
            a.out(a.dim(fitCols("SOURCE OID", 12) + fitCols("Merged", 40) + "Into"));
            for (const auto &r : rows)
                a.out(fitCols(jstr(jget(r, "source"), "oid"), 12) + fitCols(sanitize(!jstr(jget(r, "source"), "name").empty() ? jstr(jget(r, "source"), "name") : jstr(jget(r, "source"), "title")), 40)
                      + sanitize(!jstr(jget(r, "target"), "name").empty() ? jstr(jget(r, "target"), "name") : jstr(jget(r, "target"), "title")));
        }
        a.done(Ok);
    });
}

void unmerge(ExtCtx &c)
{
    App &a = c.a;
    const std::string kind = c.pos[0] == "artists" || c.pos[0] == "artist" ? "artist" : c.pos[0] == "works" || c.pos[0] == "work" ? "work" : "";
    if (kind.empty()) {
        a.fail(Usage, "KIND is artist or work");
        return;
    }
    Json sources = Json::array();
    for (size_t i = 1; i < c.pos.size(); ++i)
        sources.push_back(c.pos[i]);
    a.ipc.call("unmerge", Json{{"kind", kind}, {"sources", sources}});
    finishSent(a, "Un-merged.");
}

void genreMappings(ExtCtx &c)
{
    App &a = c.a;
    mappingsLoad(a, "genres", [&a](const Json &m) {
        a.ipc.call("libraryMappingsClear");
        const Json &rows = jget(m, "genres");
        if (a.o.json) {
            a.printJson(rows);
        } else {
            a.out(a.bold("Genre mappings") + a.dim("  Map genres embedded in your music files to genres within Roon."));
            for (const auto &r : rows)
                a.out(fitCols(sanitize(jstr(r, "fileGenre")), 30) + (jbool(r, "hidden") ? std::string("Hidden") : sanitize(jstr(r, "genre"))) + (jbool(r, "edited") ? "  (edited)" : ""));
            if (rows.empty())
                a.out(a.dim("No genres in your files."));
        }
        a.done(Ok);
    });
}

void genreMap(ExtCtx &c)
{
    App &a = c.a;
    const std::string &file = c.pos[0];
    const std::string to = c.pos[1];
    if (lower(to) == "hide")
        a.ipc.call("genreMappingHide", Json{{"fileGenre", file}});
    else if (lower(to) == "default")
        a.ipc.call("genreMappingReset", Json{{"fileGenre", file}, {"genre", c.pos.size() > 2 ? c.pos[2] : ""}});
    else
        a.ipc.call("genreMappingSet", Json{{"fileGenre", file}, {"genre", to}});
    finishSent(a, "Saved.");
}

// ---- loom genre edit NAME [--set parent=NAME|none|default] [--set description=TEXT|default] ----------------------------------

void genreEdit(ExtCtx &c)
{
    App &a = c.a;
    const std::string name = c.pos[0];
    a.ipc.call("loadGenreEdit", Json{{"name", name}});
    waitProp(a, "genreEdit", [&a, name] { const Json &g = a.store.prop("genreEdit"); return jstr(g, "name") == name && !jbool(g, "loading") && g.contains("choices"); }, 8000, [&a, name](bool ok) {
        const Json g = a.store.prop("genreEdit");
        if (!ok || jbool(g, "failed")) {
            a.fail(Failed, "Roon didn't send the editor for " + name + ".");
            return;
        }
        if (a.o.all("set").empty()) {
            if (a.o.json) {
                a.printJson(g);
            } else {
                a.out(a.bold(sanitize(name)));
                a.out("Parent genre  " + sanitize(jbool(g, "parentCustom") ? jstr(g, "parentEdit") : jstr(g, "parentMeta")) + a.dim(jbool(g, "parentCustom") ? "  (your edit)" : "  (Roon's)"));
                a.out("Description   " + sanitize(jbool(g, "descriptionCustom") ? jstr(g, "descriptionEdit") : jstr(g, "descriptionMeta")) + a.dim(jbool(g, "descriptionCustom") ? "  (your edit)" : "  (Roon's)"));
                std::string ch;
                for (const auto &x : jget(g, "choices"))
                    ch += (ch.empty() ? "" : ", ") + jstr(x, "name");
                a.out(a.dim("Parent genres: " + ch));
            }
            a.done(Ok);
            return;
        }
        Json args = Json{{"parentCustom", jbool(g, "parentCustom")}, {"parentOid", jstr(g, "parentEditOid")}, {"descriptionCustom", jbool(g, "descriptionCustom")},
                         {"description", jstr(g, "descriptionEdit")}};
        for (const std::string &t : a.o.all("set")) {
            const size_t eq = t.find('=');
            const std::string k = lower(t.substr(0, eq)), v = eq == std::string::npos ? "" : t.substr(eq + 1);
            if (k == "parent") {
                if (lower(v) == "default") {
                    args["parentCustom"] = false;
                    args["parentOid"] = "0";
                } else if (lower(v) == "none") {
                    args["parentCustom"] = true;
                    args["parentOid"] = "0";
                } else {
                    std::string oid;
                    for (const auto &x : jget(g, "choices"))
                        if (lower(jstr(x, "name")) == lower(v))
                            oid = jstr(x, "oid");
                    if (oid.empty()) {
                        a.fail(Failed, "'" + v + "' is not a genre that can be the parent.");
                        return;
                    }
                    args["parentCustom"] = true;
                    args["parentOid"] = oid;
                }
            } else if (k == "description") {
                args["descriptionCustom"] = lower(v) != "default";
                args["description"] = lower(v) == "default" ? "" : v;
            } else {
                a.fail(Usage, "genre fields: parent, description");
                return;
            }
        }
        a.ipc.call("saveGenreEdit", args);
        finishSent(a, "Saved.", 1500);
    });
}

// ---- loom edit identify ALBUM_OID [--search ALBUM] [--artist ARTIST] [--choose OID] [--edition N] [--yes] -------------------------

const Json &idf(App &a) { return a.store.prop("identify"); }

void printAlbumRows(App &a, const Json &rows)
{
    for (const auto &r : rows)
        a.out("  " + fitCols(jstr(r, "oid"), 12) + fitCols(sanitize(jstr(r, "title")), 40) + fitCols(sanitize(jstr(r, "performedBy")), 24) + (r.contains("year") ? num(r["year"]) : ""));
}

void identifyFinish(App &a, int code, const std::string &msg)
{
    a.ipc.call("identifyClear");
    if (code == Ok && msg.empty())
        a.done(Ok);
    else if (code == Ok)
        finishWith(a, true, msg);
    else
        a.fail(code, msg);
}

void identify(ExtCtx &c)
{
    App &a = c.a;
    const std::string oid = c.pos[0];
    a.ipc.call("identifyStart", Json{{"oid", oid}});
    waitProp(a, "identify", [&a] { const Json &i = idf(a); return jstr(i, "status") != "InProgress" && !jstr(i, "status").empty(); }, 15000, [&a](bool ok) {
        if (!ok) {
            identifyFinish(a, TimedOut, "Roon didn't answer in time.");
            return;
        }
        const std::string album = a.o.value("search"), artist = a.o.value("artist");
        auto afterSearch = [&a]() {
            const Json &i = idf(a);
            if (a.o.json && !a.o.values.count("select")) {
                a.printJson(i);
                identifyFinish(a, Ok, "");
                return;
            }
            if (jstr(i, "status") != "Success") {
                identifyFinish(a, Failed, "Error while trying to detect your album: " + jstr(i, "status") + (jstr(i, "error").empty() ? "" : " " + jstr(i, "error")));
                return;
            }
            if (!a.o.values.count("select")) {
                a.out(a.bold(jstr(i, "mode") == "autofind" ? "Please check if your album is below. If so, select it to continue." : "Search results"));
                if (jget(i, "list").empty())
                    a.out(a.dim("No results found."));
                printAlbumRows(a, jget(i, "list"));
                a.out(a.dim("loom edit identify OID --select ALBUM_OID shows its editions; --page N picks one; --yes saves."));
                identifyFinish(a, Ok, "");
                return;
            }
            a.ipc.call("identifyChoose", Json{{"oid", a.o.value("select")}});
            waitProp(a, "identify", [&a] { const Json &x = idf(a); return jstr(x, "mode") == "reorder" && jstr(x, "status") != "InProgress" && x.contains("editions"); }, 15000, [&a](bool ok2) {
                if (!ok2) {
                    identifyFinish(a, TimedOut, "Roon didn't find editions in time.");
                    return;
                }
                const auto pick = [&a]() {
                    const Json &x = idf(a);
                    if (a.o.json) {
                        a.printJson(x);
                    } else {
                        a.out(a.bold("Let's make sure everything is in order") + a.dim("  " + sanitize(jstr(x, "header"))));
                        for (const auto &r : jget(x, "rows"))
                            a.out("  " + fitCols(sanitize(jstr(jget(r, "file"), "title").empty() ? jstr(jget(r, "file"), "path") : jstr(jget(r, "file"), "title")), 38) + " -> "
                                  + sanitize(jstr(jget(r, "track"), "title")) + (jbool(r, "badLength") ? "  (length differs)" : ""));
                        if (!jstr(x, "mismatchText").empty())
                            a.out(sanitize(jstr(x, "mismatchText")));
                    }
                    if (!a.o.flag("yes")) {
                        if (!a.o.json)
                            a.out(a.dim("Nothing saved. --yes saves this match (Roon's Save)."));
                        identifyFinish(a, Ok, "");
                        return;
                    }
                    a.ipc.call("identifySave");
                    waitProp(a, "identify", [&a] { const Json &x2 = idf(a); return jbool(x2, "saved") || !jstr(x2, "error").empty(); }, 15000, [&a](bool ok3) {
                        const Json &x2 = idf(a);
                        if (ok3 && jbool(x2, "saved"))
                            identifyFinish(a, Ok, "Saved.");
                        else
                            identifyFinish(a, Failed, ok3 ? jstr(x2, "error") : "Roon didn't confirm the save.");
                    });
                };
                const auto ed = base::parseInt32(a.o.value("page", "1"));
                if (!a.o.json) {
                    const Json &x = idf(a);
                    const size_t n = jget(x, "editions").size();
                    a.out(a.bold(n == 1 ? "We found 1 different edition of " + sanitize(jstr(jget(x, "chosen"), "title")) : "We found " + std::to_string(n) + " different editions of " + sanitize(jstr(jget(x, "chosen"), "title"))));
                    int k = 0;
                    for (const auto &e : jget(x, "editions"))
                        a.out("  " + std::to_string(++k) + ". " + fitCols(sanitize(jstr(e, "releaseTitle")), 36) + fitCols(sanitize(jstr(e, "format")), 12) + fitCols(sanitize(jstr(e, "releaseDate")), 12) + std::to_string(jint(e, "tracks")) + " tracks  confidence " + num(jget(e, "confidence")));
                }
                if (ed && *ed > 1) {
                    a.ipc.call("identifyEdition", Json{{"index", *ed - 1}});
                    waitProp(a, "identify", [&a, e = *ed] { return jint(idf(a), "selected") == e - 1 && jstr(idf(a), "status") != "InProgress"; }, 8000, [pick](bool) { pick(); });
                } else {
                    pick();
                }
            });
        };
        if (!album.empty() || !artist.empty()) {
            a.ipc.call("identifySearch", Json{{"album", album}, {"artist", artist}});
            waitProp(a, "identify", [&a] { const Json &i = idf(a); return jstr(i, "mode") == "search" && jstr(i, "searchStatus") != "InProgress" && jstr(i, "status") != "InProgress"; }, 15000, [afterSearch](bool) { afterSearch(); });
        } else {
            afterSearch();
        }
    });
}

// ---- loom edit regroup album|track OID... [--set "OP ..."]... : the track grouping editor ------------------------------------

const Json &azf(App &a) { return a.store.prop("albumizer"); }

std::vector<std::string> words(const std::string &s)
{
    std::vector<std::string> w;
    for (const std::string &p : base::split(s, ' '))
        if (!p.empty())
            w.push_back(p);
    return w;
}

Json intList(const std::string &s)
{
    Json l = Json::array();
    for (const std::string &p : base::split(s, ','))
        if (const auto n = base::parseInt32(p))
            l.push_back(*n);
    return l;
}

Json strList(const std::string &s)
{
    Json l = Json::array();
    for (const std::string &p : base::split(s, ','))
        if (!p.empty())
            l.push_back(p);
    return l;
}

void printAlbumizer(App &a)
{
    const Json &z = azf(a);
    if (a.o.json) {
        a.printJson(z);
        return;
    }
    a.out(a.bold(sanitize(jstr(z, "title"))) + "  " + sanitize(jstr(z, "summary")));
    if (!jstr(z, "warning").empty())
        a.out(sanitize(jstr(z, "warning")));
    for (const auto &d : jget(z, "discs")) {
        std::string marks;
        for (const auto &m : jget(d, "markers"))
            marks += (marks.empty() ? "" : ", ") + m.get<std::string>();
        a.out(a.bold(sanitize(jstr(d, "title"))) + "  " + std::to_string(jint(d, "trackCount")) + " tracks" + (marks.empty() ? "" : a.dim("  [" + marks + "]")));
        for (const auto &t : jget(d, "tracks"))
            a.out("  " + fitCols(num(t["oid"]), 10) + fitCols(std::to_string(jint(t, "trackNumber")), 4) + fitCols(sanitize(jstr(t, "title")), 40) + a.dim(sanitize(jstr(t, "duration")) + (jbool(t, "duplicate") ? "  duplicate" : "") + (jbool(t, "edited") ? "  edited" : "")));
    }
    a.out(a.dim(sanitize(jstr(z, "saveLabel"))));
}

// Runs one operation; returns an error text or "".
std::string albumizeOp(App &a, const std::string &op)
{
    const std::vector<std::string> w = words(op);
    if (w.empty())
        return "empty operation";
    const std::string &n = w[0];
    auto arg = [&w](size_t i) { return i < w.size() ? w[i] : std::string(); };
    auto toInt = [](const std::string &s) { return base::parseInt32(s).value_or(0); };
    if (n == "sort-all") a.ipc.call("albumizerSortAll");
    else if (n == "sort-discs") a.ipc.call("albumizerSortDiscs");
    else if (n == "sort-tracks") a.ipc.call("albumizerSortTracks", Json{{"disc", toInt(arg(1))}});
    else if (n == "organize") a.ipc.call("albumizerOrganize");
    else if (n == "renumber-discs") a.ipc.call("albumizerRenumberDiscs");
    else if (n == "renumber-tracks") a.ipc.call("albumizerRenumberTracks", Json{{"disc", toInt(arg(1))}});
    else if (n == "select-disc") a.ipc.call("albumizerSelectDisc", Json{{"disc", toInt(arg(1))}});
    else if (n == "move-disc") a.ipc.call("albumizerMoveDisc", Json{{"from", toInt(arg(1))}, {"to", toInt(arg(2))}});
    else if (n == "move-track") a.ipc.call("albumizerMoveTrack", Json{{"disc", toInt(arg(1))}, {"from", toInt(arg(2))}, {"to", toInt(arg(3))}});
    else if (n == "set-disc") a.ipc.call("albumizerSetDisc", Json{{"disc", toInt(arg(1))}, {"mediaNumber", toInt(arg(2))}});
    else if (n == "set-track") {
        Json args = Json{{"track", arg(1)}};
        if (!arg(2).empty() && arg(2) != "-") args["trackNumber"] = toInt(arg(2));
        if (!arg(3).empty()) args["mediaNumber"] = toInt(arg(3));
        a.ipc.call("albumizerSetTrack", args);
    }
    else if (n == "merge-discs") a.ipc.call("albumizerMergeDiscs", Json{{"discs", intList(arg(1))}, {"to", toInt(arg(2))}});
    else if (n == "move-tracks") a.ipc.call("albumizerMoveTracks", Json{{"tracks", strList(arg(1))}, {"to", toInt(arg(2))}});
    else if (n == "remove-discs") a.ipc.call("albumizerRemoveDiscs", Json{{"discs", intList(arg(1))}});
    else if (n == "remove-tracks") a.ipc.call("albumizerRemoveTracks", Json{{"tracks", strList(arg(1))}});
    else if (n == "revert") a.ipc.call("albumizerRevert");
    else if (n == "add-tracks") {
        Json args = Json{{"tracks", strList(arg(1))}};
        if (!arg(2).empty()) args["mediaNumber"] = toInt(arg(2));
        a.ipc.call("albumizerAddTracks", args);
    } else
        return "unknown operation '" + n + "' (sort-all, sort-discs, sort-tracks D, organize, renumber-discs, renumber-tracks D, select-disc D, move-disc A B, move-track D A B, set-disc D N, set-track TRACK [N] [DISC], merge-discs D1,D2 TO, move-tracks T1,T2 TO, remove-discs D.., remove-tracks T.., add-tracks T.. [DISC], revert, find TEXT, save, save-renumber)";
    return {};
}

void regroup(ExtCtx &c)
{
    App &a = c.a;
    const std::string what = c.pos[0];
    if (what != "album" && what != "track") {
        a.fail(Usage, "WHAT is album (Missing or extra tracks, Merge albums) or track (Group tracks)");
        return;
    }
    Json list = Json::array();
    for (size_t i = 1; i < c.pos.size(); ++i)
        list.push_back(c.pos[i]);
    a.ipc.call("albumizerStart", Json{{what == "album" ? "albums" : "tracks", list}});
    waitProp(a, "albumizer", [&a] { const Json &z = azf(a); return !jbool(z, "loading") && (z.contains("discs") || jbool(z, "failed")); }, 20000, [&a](bool ok) {
        if (!ok || jbool(azf(a), "failed")) {
            a.ipc.call("albumizerClear");
            a.fail(Failed, jbool(azf(a), "failed") ? sanitize(jstr(azf(a), "error").empty() ? "Roon couldn't read the files." : jstr(azf(a), "error")) : "Roon didn't answer in time.");
            return;
        }
        bool save = false, renumber = false;
        for (const std::string &op : a.o.all("set")) {
            if (op == "save" || op == "save-renumber") {
                save = true;
                renumber = op == "save-renumber";
                continue;
            }
            if (op.starts_with("find ")) {
                a.ipc.call("albumizerFindMissing", Json{{"text", op.substr(5)}});
                waitProp(a, "albumizer", [&a] { const Json &f = jget(azf(a), "findMissing"); return f.is_object() && !jbool(f, "loading") && f.contains("results"); }, 15000, [&a](bool) {
                    const Json &f = jget(azf(a), "findMissing");
                    if (a.o.json)
                        a.printJson(f);
                    else {
                        a.out(a.bold("Find missing tracks") + "  " + sanitize(jstr(f, "countText")));
                        for (const auto &r : jget(f, "results"))
                            a.out("  " + fitCols(num(r["track"]), 10) + fitCols(sanitize(jstr(r, "title")), 36) + fitCols(sanitize(jstr(r, "artist")), 22) + sanitize(jstr(r, "path")));
                    }
                    a.ipc.call("albumizerClear");
                    a.done(Ok);
                });
                return;
            }
            const std::string err = albumizeOp(a, op);
            if (!err.empty()) {
                a.ipc.call("albumizerClear");
                a.fail(Usage, err);
                return;
            }
        }
        if (!save) {
            // Give loomd a moment to apply the operations, then show the grouping.
            a.awaitMessage(700, [&a](const std::string &) {
                printAlbumizer(a);
                a.ipc.call("albumizerClear");
                a.done(Ok);
            });
            return;
        }
        a.ipc.call("albumizerSave", Json{{"renumber", renumber}, {"confirmDuplicates", a.o.flag("yes")}});
        waitProp(a, "albumizer", [&a] { const Json &z = azf(a); return jbool(z, "saved") || z.contains("confirmSave") || z.contains("renumberWarning") || z.contains("confirmFixDuplicates"); }, 20000, [&a](bool ok2) {
            const Json &z = azf(a);
            const bool saved = ok2 && jbool(z, "saved");
            std::string msg = saved ? "Saved." : ok2 ? "Not saved: " : "Roon didn't answer in time.";
            if (!saved && ok2) {
                if (z.contains("renumberWarning"))
                    msg += "Save without re-numbering? (use `--set save-renumber` to re-number and save)";
                else if (z.contains("confirmSave") || z.contains("confirmFixDuplicates"))
                    msg += "Warning: This album has more than one track with the same disc and track numbers. Are you sure? (--yes confirms)";
            }
            a.ipc.call("albumizerClear");
            finishWith(a, saved, saved && !jstr(z, "album").empty() ? msg + " Album oid " + num(z["album"]) : msg);
        });
    });
}

// ---- library maintenance: import settings, clean up, analysis, skipped files ------------------------------------------------

const Json &maint(App &a) { return a.store.prop("libraryMaintenance"); }

void importSettings(ExtCtx &c)
{
    App &a = c.a;
    a.ipc.call("importSettingsLoad");
    waitProp(a, "libraryMaintenance", [&a] { return jget(maint(a), "import").is_object() && !jget(maint(a), "import").empty(); }, 8000, [&a](bool ok) {
        if (!ok) {
            a.fail(TimedOut, "Roon didn't send the import settings in time.");
            return;
        }
        const Json imp = jget(maint(a), "import");
        const auto &sets = a.o.all("set");
        if (sets.empty()) {
            if (a.o.json)
                a.printJson(imp);
            else {
                a.out(a.bold("Import settings") + a.dim("  Settings relating to how your music files are imported into Roon."));
                for (auto it = imp.begin(); it != imp.end(); ++it)
                    a.out(fitCols(it.key(), 36) + textOf(it.value()));
            }
            a.done(Ok);
            return;
        }
        Json changes = Json::object();
        for (const std::string &t : sets) {
            const size_t eq = t.find('=');
            if (eq == std::string::npos || !imp.contains(t.substr(0, eq))) {
                a.fail(Usage, "no import setting '" + t.substr(0, eq) + "' (loom library import-settings lists them)");
                return;
            }
            changes[t.substr(0, eq)] = parseLoose(t.substr(eq + 1));
        }
        a.ipc.call("importSettingsSet", Json{{"changes", changes}});
        finishSent(a, "Saved.");
    });
}

void libraryCleanup(ExtCtx &c)
{
    App &a = c.a;
    Json args = Json::object();
    for (const std::string &w : c.pos)
        if (w == "deleted" || w == "unconfigured" || w == "disabled")
            args[w] = true;
        else {
            a.fail(Usage, "WHAT is deleted, unconfigured or disabled (none: all three)");
            return;
        }
    a.ipc.call("libraryCleanUp", args);
    finishSent(a, "Cleaning up the library.", 1500);
}

void analysisSet(ExtCtx &c)
{
    App &a = c.a;
    Json args = Json::object();
    for (const std::string &t : a.o.all("set")) {
        const size_t eq = t.find('=');
        if (eq == std::string::npos) {
            a.fail(Usage, "--set takes KEY=VALUE (speed, onDemand, parallel, scheduleStart, scheduleEnd, scheduleDisabled)");
            return;
        }
        const std::string k = t.substr(0, eq);
        if (k != "speed" && k != "onDemand" && k != "parallel" && k != "scheduleStart" && k != "scheduleEnd" && k != "scheduleDisabled") {
            a.fail(Usage, "analysis settings: speed, onDemand, parallel, scheduleStart, scheduleEnd, scheduleDisabled");
            return;
        }
        args[k] = parseLoose(t.substr(eq + 1));
    }
    if (args.empty()) {
        const Json &an = jget(maint(a), "analysis");
        if (a.o.json)
            a.printJson(an);
        else {
            a.out(a.bold("Background audio analysis speed") + "  " + sanitize(jstr(an, "speed")) + (jstr(an, "speed") == "Fast" ? " (" + std::to_string(jint(an, "parallel")) + " cores)" : ""));
            a.out(a.bold("On-demand audio analysis speed") + "  " + sanitize(jstr(an, "onDemand")));
            if (jbool(an, "working"))
                a.out(std::to_string(jint(an, "completedItems")) + "/" + std::to_string(jint(an, "totalItems")) + (jstr(an, "speed") == "Scheduled" && !jbool(an, "withinWindow") ? "  " + sanitize(jstr(an, "pausedUntilText")) : ""));
            if (jstr(an, "speed") == "Scheduled")
                a.out("Current schedule: " + sanitize(jstr(an, "scheduleStartText")) + "-" + sanitize(jstr(an, "scheduleEndText")) + ".");
            if (jbool(an, "stale"))
                a.out("Background work hasn't run in 7+ days! Consider adjusting your schedule.");
        }
        a.done(Ok);
        return;
    }
    a.ipc.call("analysisSet", args);
    finishSent(a, "Saved.");
}

void skippedFiles(ExtCtx &c)
{
    App &a = c.a;
    a.ipc.call("skippedFilesLoad");
    waitProp(a, "libraryMaintenance", [&a] { return maint(a).contains("skipped"); }, 8000, [&a](bool ok) {
        if (!ok) {
            a.fail(TimedOut, "Roon didn't send the skipped files in time.");
            return;
        }
        Json rows = Json::array();
        const std::string f = lower(a.o.value("filter"));
        for (const auto &r : jget(maint(a), "skipped"))
            if (f.empty() || lower(jstr(r, "fullPath") + " " + jstr(r, "reason") + " " + jstr(r, "storageLocation")).find(f) != std::string::npos)
                rows.push_back(r);
        if (a.o.json)
            a.printJson(rows);
        else {
            a.out(a.bold("Skipped files") + a.dim("  See a list of files that Roon skipped while importing."));
            if (rows.empty())
                a.out(a.dim("Nothing was skipped."));
            for (const auto &r : rows)
                a.out(fitCols(sanitize(jstr(r, "storageLocation")), 24) + fitCols(sanitize(jstr(r, "reason")), 22) + fitCols(sanitize(jstr(r, "sizeText")), 10) + sanitize(jstr(r, "fullPath").empty() ? jstr(r, "path") : jstr(r, "fullPath")));
        }
        a.done(Ok);
    });
}

void skippedExport(ExtCtx &c)
{
    App &a = c.a;
    Json args = Json::object();
    if (a.o.values.count("dir"))
        args["dir"] = a.o.value("dir");
    a.ipc.call("skippedFilesLoad");
    waitProp(a, "libraryMaintenance", [&a] { return maint(a).contains("skipped"); }, 8000, [&a, args](bool) {
        a.ipc.call("skippedFilesExport", args);
        waitProp(a, "spreadsheetExport", [&a] { const Json &s = a.store.prop("spreadsheetExport"); return !jbool(s, "loading") && !jstr(s, "status").empty(); }, 15000, [&a](bool ok) {
            const Json &s = a.store.prop("spreadsheetExport");
            if (!ok || jbool(s, "failed"))
                finishWith(a, false, "Roon couldn't save the spreadsheet (" + jstr(s, "status") + ").");
            else
                finishWith(a, true, "Saved " + std::to_string(jint(s, "count")) + " rows to " + jstr(s, "path"));
        });
    });
}

// ---- loom edit disc-suggest ALBUM_OID N [--search ALBUM] [--artist ARTIST] ----------------------------------------------------------
// dialog_identify_disc: the albums that match a disc's track layout, or a search; `edit disc ... --set link=identify:LINK_ID` picks one.

void discSuggest(ExtCtx &c)
{
    App &a = c.a;
    const auto n = base::parseInt32(c.pos[1]);
    if (!n) {
        a.fail(Usage, "N is the disc number");
        return;
    }
    a.ipc.call("editLoad", Json{{"kind", "album"}, {"oid", c.pos[0]}});
    waitProp(a, "editInfo", [&a, oid = c.pos[0]] { const Json &e = a.store.prop("editInfo"); return !jbool(e, "loading") && jstr(e, "oid") == oid; }, 10000, [&a, n](bool ok) {
        if (!ok) {
            a.fail(TimedOut, "Roon didn't open the editor in time.");
            return;
        }
        auto done = [&a](int code, const std::string &m) {
            a.ipc.call("identifyClear");
            a.ipc.call("editClear");
            if (code == Ok)
                a.done(Ok);
            else
                a.fail(code, m);
        };
        a.ipc.call("discIdentifyStart", Json{{"mediaNumber", *n}});
        waitProp(a, "identify", [&a] { const Json &i = idf(a); return jstr(i, "mode") == "disc" && jstr(i, "phase") != "Loading" && !jstr(i, "phase").empty(); }, 15000, [&a, done](bool ok2) {
            if (!ok2) {
                done(TimedOut, "Roon didn't answer in time.");
                return;
            }
            auto show = [&a, done]() {
                const Json &i = idf(a);
                if (a.o.json) {
                    a.printJson(i);
                    done(Ok, "");
                    return;
                }
                const bool results = jbool(i, "showingResults");
                a.out(a.bold(sanitize(jstr(i, "title"))) + "  " + sanitize(jstr(i, "text")));
                const Json &rows = results ? jget(i, "results") : jget(i, "suggestions");
                a.out(a.dim(results ? "Search results" : "Suggested from this disc's track layout"));
                if (rows.empty())
                    a.out(a.dim(results ? "No albums found. Try fewer words." : "No albums match this disc's track layout"));
                for (const auto &r : rows) {
                    if (jbool(r, "isSet")) {
                        a.out("  (this set)  This is the set you are editing. Choosing it leaves the disc as its own number.");
                        continue;
                    }
                    a.out("  " + fitCols(num(jget(r, "linkId")), 10) + fitCols(sanitize(jstr(r, "title")), 40) + fitCols(sanitize(jstr(r, "performedBy")), 22)
                          + (jbool(r, "linkedElsewhere") ? "  Already linked to another disc in this set." : ""));
                }
                done(Ok, "");
            };
            if (a.o.values.count("search") || a.o.values.count("artist")) {
                a.ipc.call("discIdentifySearch", Json{{"album", a.o.value("search")}, {"artist", a.o.value("artist")}});
                waitProp(a, "identify", [&a] { const Json &i = idf(a); return jbool(i, "showingResults") && jstr(i, "searchPhase") != "Loading" && !jstr(i, "searchPhase").empty(); }, 15000, [show](bool) { show(); });
            } else {
                show();
            }
        });
    });
}

} // namespace

void extEdit2(std::vector<ExtVerb> &out)
{
    static const ExtVerb table[] = {
        {"merge", "show", "artist|composer|work OID OID...", "Show what a merge would redirect (Merge artists / composers / compositions).", "ED-048 ED-049 ED-117 ED-118", 3, mergeShow},
        {"merge", "do", "artist|composer|work PRIMARY_OID OID... --yes", "Merge the items into the primary one (undo with `loom library unmerge`).", "ED-048 ED-049 ED-117 ED-118", 3, mergeDo},
        {"library", "unmerge-list", "artists|works", "List what was merged (Settings > Library > Un-merge artists / compositions).", "ST-132 ST-133", 1, unmergeList},
        {"library", "unmerge", "artist|work SOURCE_OID...", "Un-merge (SOURCE_OID is the first column of unmerge-list).", "ST-132 ST-133", 2, unmerge},
        {"library", "genre-mappings", "", "List the genres of your files and the Roon genre each is mapped to.", "ST-134", 0, genreMappings},
        {"library", "genre-map", "FILE_GENRE GENRE|hide|default", "Map a file genre to a Roon genre, hide it, or go back to the default.", "ST-135", 2, genreMap},
        {"library", "import-settings", "[--set KEY=VALUE]...", "Show the import settings, or change them.", "ST-131", 0, importSettings},
        {"library", "cleanup", "[deleted|unconfigured|disabled]...", "Clean up the library: files that are deleted, not associated with a location, or on disabled locations.", "ST-130", 0, libraryCleanup},
        {"library", "analysis", "[--set speed=Off|Normal|Fast|Scheduled] [--set onDemand=...] [--set parallel=N] [--set scheduleStart=SECONDS] [--set scheduleEnd=SECONDS] [--set scheduleDisabled=true]", "Show or change the audio analysis speed and the Background Work schedule.", "ST-139 ST-140 ST-141 ST-142", 0, analysisSet},
        {"library", "skipped", "[--filter TEXT]", "List the files Roon skipped while importing.", "ST-136 ST-137", 0, skippedFiles},
        {"library", "skipped-export", "[--dir FOLDER]", "Export the skipped files to Excel (SkippedFiles-<ticks>.xlsx on the Core machine's desktop or FOLDER).", "ST-136", 0, skippedExport},
        {"genre", "edit", "NAME [--set parent=GENRE|none|default] [--set description=TEXT|default]", "Show or change a genre's parent and description (Genre editor).", "ED-113 ED-114", 1, genreEdit},
        {"edit", "identify", "ALBUM_OID [--search ALBUM] [--artist ARTIST] [--select FOUND_OID] [--page EDITION] [--yes]", "Metadata wizard: find the album, pick a match (--select), pick an edition (--page N), and save it (--yes).", "ED-064 ED-150", 1, identify},
        {"edit", "disc-suggest", "ALBUM_OID N [--search ALBUM] [--artist ARTIST]", "Identify disc: the albums that match disc N's track layout, or a search. LINK_ID goes to `edit disc ... --set link=identify:LINK_ID`.", "ED-127", 2, discSuggest},
        {"edit", "regroup", "album|track OID... [--set OPERATION]...", "Track grouping editor: Group tracks, Missing or extra tracks, Merge albums. Operations (--set, in order): sort-all, sort-discs, organize, renumber-discs, set-disc D N, set-track TRACK [N] [DISC], merge-discs D1,D2 TO, move-tracks T1,T2 TO, remove-discs D, remove-tracks T, add-tracks T.. [DISC], find TEXT, revert, save, save-renumber. Without save nothing is written.", "ED-065 ED-066 ED-151 ED-152 ED-153 ED-154 ED-155 ED-156 ED-157", 2, regroup},
    };
    for (const ExtVerb &v : table)
        out.push_back(v);
}

} // namespace loom::cli
