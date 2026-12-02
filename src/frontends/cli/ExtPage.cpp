// What the detail pages carry beyond the header facts (`loom album show`, `loom artist show`, ...): every section of the page prop as
// text (`sections`, `section`), the review / biography / composition texts with their source selector and "Mentioned in this ...",
// the disc versions of a box set, concerts and the Now Playing pages.
#include "Ext.h"

#include "base/Strings.h"

#include "client2/Text.h"

#include <algorithm>

namespace loom::cli {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::fitCols;
using client2::sanitize;

namespace {

std::string lower(const std::string &s) { return base::toLowerAscii(s); }

std::string brief(const Json &v)
{
    if (v.is_string())
        return sanitize(v.get<std::string>());
    if (v.is_boolean())
        return v.get<bool>() ? "yes" : "no";
    if (v.is_number_integer())
        return std::to_string(v.get<int64_t>());
    if (v.is_number())
        return v.dump();
    return {};
}

std::string firstOf(const Json &row, std::initializer_list<const char *> keys)
{
    for (const char *k : keys) {
        const std::string s = brief(jget(row, k));
        if (!s.empty())
            return s;
    }
    return {};
}

// One row of a list as a line: id, title, then what else a row of this kind usually has.
std::string rowLine(App &a, const Json &r)
{
    if (!r.is_object())
        return "  " + brief(r);
    const std::string id = firstOf(r, {"oid", "key", "id", "performanceOid", "index"});
    std::string title = firstOf(r, {"title", "name", "text", "label", "genre", "headline"});
    std::string extra;
    for (const char *k : {"subtitle", "artist", "performedBy", "composedBy", "form", "period", "year", "date", "dateText", "releaseDate", "showDate", "venue", "location", "length", "count", "tracks", "albums", "reason", "status"}) {
        const std::string s = brief(jget(r, k));
        if (!s.empty() && s != title)
            extra += (extra.empty() ? "" : "  ") + std::string(k == std::string("subtitle") ? "" : std::string(k) + " ") + s;
    }
    if (title.empty() && extra.empty())
        title = r.dump().substr(0, 100);
    return "  " + fitCols(id, 12) + sanitize(title) + (extra.empty() ? "" : a.dim("  " + extra));
}

void printSection(App &a, const std::string &, const Json &v)
{
    if (a.o.json) {
        a.printJson(v);
        return;
    }
    if (v.is_null()) {
        a.out(a.dim("Nothing here."));
        return;
    }
    if (v.is_array()) {
        if (v.empty())
            a.out(a.dim("Nothing here."));
        const std::string lim = a.o.value("limit");
        size_t n = lim.empty() ? 100000 : size_t(base::parseInt32(lim).value_or(0));
        for (const auto &r : v) {
            if (n-- == 0)
                break;
            a.out(rowLine(a, r));
            // groups (discography, one-boxes, forms) carry their own list
            if (r.is_object())
                for (const char *k : {"albums", "works", "tracks", "people", "rows", "items"})
                    if (jget(r, k).is_array() && !jget(r, k).empty() && jget(r, k)[0].is_object()) {
                        size_t m = 0;
                        for (const auto &x : r[k]) {
                            if (m++ >= 6) {
                                a.out(a.dim("      ... " + std::to_string(r[k].size()) + " in all (--json)"));
                                break;
                            }
                            a.out("    " + rowLine(a, x).substr(2));
                        }
                    }
        }
        return;
    }
    if (v.is_object()) {
        for (auto it = v.begin(); it != v.end(); ++it) {
            const Json &x = it.value();
            if (x.is_array())
                a.out(fitCols(it.key(), 26) + std::to_string(x.size()) + (x.size() == 1 ? " item" : " items"));
            else if (!x.is_object())
                a.out(fitCols(it.key(), 26) + brief(x));
            else
                a.out(fitCols(it.key(), 26) + a.dim("{...}"));
        }
        return;
    }
    a.out(brief(v));
}

const Json &at(const Json &root, const std::string &path) { return jpath(root, path); }

// A page: `open` loads it into `prop`; `keyField` says which page it is.
struct Page {
    const char *noun, *open, *argName, *prop, *keyField;
};
const Page kPages[] = {{"artist", "openArtist", "key", "artist", "key"}, {"album", "openAlbum", "key", "album", "key"}, {"work", "openWork", "key", "work", "key"},
                       {"genre", "openGenre", "name", "genre", "name"}};

const Page *pageOf(const std::string &n)
{
    for (const Page &p : kPages)
        if (n == p.noun)
            return &p;
    return nullptr;
}

void openPage(App &a, const Page &p, const std::string &key, std::function<bool()> ready, int ms, std::function<void(bool)> cb)
{
    a.ipc.call(p.open, Json{{p.argName, key}});
    waitPropNow(a, "", [&a, p, key, ready] {
        const Json &v = a.store.prop(p.prop);
        const std::string k = jstr(v, p.keyField), o = jstr(v, "oid");
        return (k == key || o == key || lower(k) == lower(key)) && ready();
    }, ms, cb);
}

void sectionsList(ExtCtx &c)
{
    App &a = c.a;
    const Page &p = *pageOf(a.o.command);
    openPage(a, p, c.pos[0], [&a] { return true; }, 8000, [&a, p](bool ok) {
        if (!ok) {
            a.fail(Failed, std::string("Roon didn't open that ") + p.noun + ".");
            return;
        }
        // The sections fill in after the header: a quiet spell first.
        a.awaitMessage(1500, [&a, p](const std::string &) {
            const Json v = a.store.prop(p.prop);
            if (a.o.json) {
                Json names = Json::object();
                for (auto it = v.begin(); it != v.end(); ++it)
                    if (it.value().is_array() || it.value().is_object())
                        names[it.key()] = it.value().is_array() ? Json(it.value().size()) : Json("object");
                a.printJson(names);
                a.done(Ok);
                return;
            }
            a.out(a.bold(sanitize(firstOf(v, {"title", "name"}))) + a.dim("  " + std::string(p.noun)));
            for (auto it = v.begin(); it != v.end(); ++it) {
                const Json &x = it.value();
                if (x.is_array() && !x.empty())
                    a.out("  " + fitCols(it.key(), 28) + std::to_string(x.size()) + (x.size() == 1 ? " item" : " items"));
                else if (x.is_object() && !x.empty() && it.key() != "view")
                    a.out("  " + fitCols(it.key(), 28) + a.dim("details"));
            }
            a.out(a.dim(std::string("loom ") + p.noun + " section KEY NAME  prints one."));
            a.done(Ok);
        });
    });
}

void sectionShow(ExtCtx &c)
{
    App &a = c.a;
    const Page &p = *pageOf(a.o.command);
    const std::string name = c.pos[1];
    openPage(a, p, c.pos[0], [&a, p, name] { return !at(a.store.prop(p.prop), name).is_null(); }, 9000, [&a, p, name](bool ok) {
        const Json v = a.store.prop(p.prop);
        if (!ok && jstr(v, p.keyField).empty() && jstr(v, "oid").empty()) {
            a.fail(Failed, std::string("Roon didn't open that ") + p.noun + ".");
            return;
        }
        printSection(a, name, at(v, name));
        a.done(Ok);
    });
}

// ---- texts: review, biography, composition description ------------------------------------------------------------------------

void printTexts(App &a, const Json &texts, const std::string &heading, const std::string &mentioned)
{
    if (a.o.json) {
        a.printJson(texts);
        return;
    }
    if (!texts.is_array() || texts.empty()) {
        a.out(a.dim("Roon has no " + mentioned + " for this."));
        return;
    }
    // The source selector: every entry is a source and language.
    const std::string sel = lower(a.o.value("select"));
    size_t picked = 0;
    if (!sel.empty()) {
        bool found = false;
        for (size_t i = 0; i < texts.size(); ++i)
            if (lower(jstr(texts[i], "sourceId")) == sel || lower(jstr(texts[i], "source")) == sel || lower(jstr(texts[i], "language")) == sel || std::to_string(i + 1) == sel) {
                picked = i;
                found = true;
                break;
            }
        if (!found) {
            a.fail(Usage, "no such source (--select N or a name from the list)");
            return;
        }
    }
    if (texts.size() > 1) {
        a.out(a.bold("About this " + mentioned) + a.dim("  (--select N)"));
        for (size_t i = 0; i < texts.size(); ++i)
            a.out(std::string(i == picked ? "* " : "  ") + std::to_string(i + 1) + ". " + sanitize(jstr(texts[i], "source")) + "  " + sanitize(jstr(texts[i], "language")));
    }
    const Json &t = texts[picked];
    a.out(a.bold(heading) + (jstr(t, "source").empty() ? "" : a.dim("  " + sanitize(jstr(t, "source")))));
    a.out(sanitize(jstr(t, "text")));
    if (!jstr(t, "author").empty())
        a.out(" - " + sanitize(jstr(t, "author")));
    if (jget(t, "mentions").is_array() && !t["mentions"].empty()) {
        a.out(a.bold("Mentioned in this " + mentioned));
        for (const auto &m : t["mentions"])
            a.out("  " + fitCols(jstr(m, "kind"), 8) + fitCols(jstr(m, "key"), 12) + sanitize(jstr(m, "name")));
    }
}

void albumReview(ExtCtx &c)
{
    App &a = c.a;
    openPage(a, *pageOf("album"), c.pos[0], [&a] { return jget(a.store.prop("album"), "reviews").is_array(); }, 9000, [&a](bool) {
        const Json &al = a.store.prop("album");
        if (a.o.json || jbool(al, "isShow") == false)
            printTexts(a, jget(al, "reviews"), "Album Review", "review");
        else
            printTexts(a, jget(al, "reviews"), "Show notes", "review");
        a.done(Ok);
    });
}

void artistBio(ExtCtx &c)
{
    App &a = c.a;
    openPage(a, *pageOf("artist"), c.pos[0], [&a] { return jget(a.store.prop("artist"), "bioSources").is_array(); }, 9000, [&a](bool) {
        const Json &ar = a.store.prop("artist");
        printTexts(a, jget(ar, "bioSources"), "Biography", "biography");
        a.done(Ok);
    });
}

void workText(ExtCtx &c)
{
    App &a = c.a;
    openPage(a, *pageOf("work"), c.pos[0], [&a] { return jget(a.store.prop("work"), "texts").is_array(); }, 9000, [&a](bool) {
        printTexts(a, jget(a.store.prop("work"), "texts"), "About this composition", "composition description");
        a.done(Ok);
    });
}

void artistConcerts(ExtCtx &c)
{
    App &a = c.a;
    a.ipc.call("artistExtrasLoad", Json{{"key", c.pos[0]}});
    waitPropNow(a, "artistExtras", [&a, key = c.pos[0]] { const Json &e = a.store.prop("artistExtras"); return jstr(e, "key") == key && !jbool(jget(e, "concerts"), "loading") && jget(e, "concerts").contains("all"); }, 9000, [&a](bool) {
        const Json &cn = jget(a.store.prop("artistExtras"), "concerts");
        if (a.o.json) {
            a.printJson(cn);
            a.done(Ok);
            return;
        }
        a.out(a.bold("Upcoming Concerts"));
        const Json &all = jget(cn, "all");
        if (!all.is_array() || all.empty())
            a.out(a.dim("No upcoming concerts"));
        for (const auto &x : all)
            a.out("  " + fitCols(sanitize(jstr(x, "date")), 12) + fitCols(sanitize(jstr(x, "name")), 36) + sanitize(jstr(x, "venue")) + ", " + sanitize(jstr(x, "location"))
                  + (jbool(x, "canceled") ? "  canceled" : "") + a.dim("  " + jstr(x, "url")));
        a.done(Ok);
    });
}

void albumDiscs(ExtCtx &c)
{
    App &a = c.a;
    openPage(a, *pageOf("album"), c.pos[0], [&a] { return jget(a.store.prop("album"), "discHeaders").is_object(); }, 9000, [&a](bool) {
        const Json &dh = jget(a.store.prop("album"), "discHeaders");
        if (a.o.json) {
            a.printJson(dh);
            a.done(Ok);
            return;
        }
        for (auto it = dh.begin(); it != dh.end(); ++it) {
            const Json &d = it.value();
            a.out("Disc " + it.key() + (jstr(d, "title").empty() ? "" : "  " + sanitize(jstr(d, "title"))) + a.dim("  " + std::to_string(jint(d, "tracks")) + " tracks"
                  + (d["year"].is_number() ? "  " + std::to_string(jint(d, "year")) : "") + (jstr(d, "image").empty() ? "" : "  cover " + jstr(d, "image"))));
            if (!jstr(d, "memberAlbumTitle").empty())
                a.out("    is the album " + sanitize(jstr(d, "memberAlbumTitle")) + " by " + sanitize(jstr(d, "memberAlbumArtist")) + a.dim("  key " + jstr(d, "memberAlbumKey")));
        }
        a.done(Ok);
    });
}

void albumDiscVersions(ExtCtx &c)
{
    App &a = c.a;
    openPage(a, *pageOf("album"), c.pos[0], [&a] { return true; }, 9000, [&a, disc = c.pos[1]](bool ok) {
        if (!ok) {
            a.fail(Failed, "Roon didn't open that album.");
            return;
        }
        a.ipc.call("discVersions", Json{{"disc", base::parseInt32(disc).value_or(1)}});
        waitProp(a, "album", [&a] { const Json &dv = jget(a.store.prop("album"), "discVersions"); return dv.is_object() && !jbool(dv, "loading"); }, 9000, [&a](bool ok2) {
            const Json dv = jget(a.store.prop("album"), "discVersions");
            a.ipc.call("discVersionsClear");
            if (!ok2) {
                a.fail(TimedOut, "Roon didn't answer in time.");
                return;
            }
            if (a.o.json) {
                a.printJson(dv);
                a.done(Ok);
                return;
            }
            a.out(a.bold(sanitize(jstr(dv, "title"))));
            if (jstr(dv, "status") == "notfound")
                a.out("This disc's album is not available.");
            for (const auto &r : jget(dv, "rows"))
                a.out("  " + fitCols(jstr(r, "key"), 10) + fitCols(sanitize(jstr(r, "version")), 28) + fitCols(sanitize(jstr(r, "tracksText")), 10) + sanitize(jstr(r, "formatText"))
                      + std::string(jbool(r, "isLocal") ? "  library" : "") + (jbool(r, "onTidal") ? "  TIDAL" : "") + (jbool(r, "onQobuz") ? "  Qobuz" : "") + (jbool(r, "onKkbox") ? "  KKBOX" : ""));
            a.done(Ok);
        });
    });
}

void artistFind(ExtCtx &c)
{
    App &a = c.a;
    std::string text;
    for (size_t i = 0; i < c.pos.size(); ++i)
        text += (i ? " " : "") + c.pos[i];
    a.ipc.call("artistPicker", Json{{"filter", text}});
    waitProp(a, "artistPicker", [&a, text] { const Json &p = a.store.prop("artistPicker"); return jstr(p, "filter") == text && !jbool(p, "loading"); }, 8000, [&a](bool ok) {
        const Json p = a.store.prop("artistPicker");
        a.ipc.call("artistPickerClear");
        if (!ok) {
            a.fail(TimedOut, "Roon didn't answer in time.");
            return;
        }
        if (a.o.json) {
            a.printJson(jget(p, "rows"));
            a.done(Ok);
            return;
        }
        if (jget(p, "rows").empty())
            a.out(a.dim("No results found"));
        for (const auto &r : jget(p, "rows"))
            a.out("  " + fitCols(jstr(r, "key"), 12) + sanitize(!jstr(r, "name").empty() ? jstr(r, "name") : jstr(r, "title")) + (jstr(r, "subtitle").empty() ? "" : a.dim(" - " + sanitize(jstr(r, "subtitle")))));
        a.done(Ok);
    });
}

} // namespace

void extPage(std::vector<ExtVerb> &out)
{
    static const ExtVerb table[] = {
        {"artist", "sections", "KEY", "List the sections of an artist page (what `artist section` can print).", "DT-56 DT-61 DT-71", 1, sectionsList},
        {"artist", "section", "KEY NAME [--limit N]", "Print one section of the artist page: libraryGroups, discography, featuredCollaboration, coveredPerformer, shows, recordings, heyday, alsoFrom, newReleases, ... (NAME may be a dotted path).", "DT-56 DT-61 DT-67 DT-69 DT-71", 2, sectionShow},
        {"artist", "find", "TEXT...", "Choose artist: search the artists by name (the picker of the artist pages); the first column is the KEY the artist verbs take.", "DT-86", 1, artistFind},
        {"artist", "bio", "KEY [--select N]", "The biography with its sources (Roon's text picker) and the artists and albums mentioned in it.", "DT-53", 1, artistBio},
        {"artist", "concerts", "KEY", "Upcoming concerts of an artist.", "DT-66", 1, artistConcerts},
        {"album", "sections", "KEY", "List the sections of an album page.", "DT-32", 1, sectionsList},
        {"album", "section", "KEY NAME [--limit N]", "Print one section of the album page: tracks, versions, credited, moreFromArtist, moreFromGenre, similarPerformers, documents, ...", "DT-32 DT-44", 2, sectionShow},
        {"album", "review", "KEY [--select N]", "The review (or a show's notes) with its source selector and \"Mentioned in this review\".", "DT-14 DT-15 DT-16", 1, albumReview},
        {"album", "discs", "KEY", "The discs of a box set: titles, years, cover images and the albums they are.", "DT-39", 1, albumDiscs},
        {"album", "disc-versions", "KEY DISC", "Other versions of one disc's album (by quality).", "DT-41", 2, albumDiscVersions},
        {"work", "sections", "KEY", "List the sections of a composition page.", "DT-95", 1, sectionsList},
        {"work", "section", "KEY NAME [--limit N]", "Print one section of the composition page: tags, more (more of the same form), parts, rows (recordings), topConductors, ...", "DT-92 DT-95", 2, sectionShow},
        {"work", "text", "KEY [--select N]", "The composition's description with its sources.", "NP-43", 1, workText},
        {"genre", "sections", "NAME", "List the sections of a genre page.", "LB-80", 1, sectionsList},
        {"genre", "section", "NAME SECTION [--limit N]", "Print one section of a genre page: topComposers, worksByForm, ...", "LB-80 LB-81 LB-82 LB-83", 2, sectionShow},
    };
    for (const ExtVerb &v : table)
        out.push_back(v);
}

} // namespace loom::cli
