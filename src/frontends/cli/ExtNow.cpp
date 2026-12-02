// Now Playing's pages as text (file facts, credits, disc, artist photos, gallery, review, composition, bio), the radio and audio
// input panels of a zone, Roon Radio's "Be the DJ", and the parts of a queue item.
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

std::string num(const Json &v)
{
    if (v.is_string())
        return sanitize(v.get<std::string>());
    if (v.is_number_integer())
        return std::to_string(v.get<int64_t>());
    if (v.is_boolean())
        return v.get<bool>() ? "yes" : "no";
    return v.is_null() ? std::string() : v.dump();
}

void printTexts(App &a, const Json &texts, const std::string &title, const std::string &sub, const std::string &about)
{
    if (!texts.is_array() || texts.empty()) {
        a.out(a.dim("Roon has no " + about + " for this."));
        return;
    }
    const std::string sel = lower(a.o.value("select"));
    size_t picked = 0;
    for (size_t i = 0; !sel.empty() && i < texts.size(); ++i)
        if (std::to_string(i + 1) == sel || lower(jstr(texts[i], "sourceId")) == sel || lower(jstr(texts[i], "source")) == sel)
            picked = i;
    a.out(a.bold(sanitize(title)) + "  " + a.dim(sanitize(sub)));
    if (texts.size() > 1) {
        a.out(a.bold("About this " + about) + a.dim("  (--select N)"));
        for (size_t i = 0; i < texts.size(); ++i)
            a.out(std::string(i == picked ? "* " : "  ") + std::to_string(i + 1) + ". " + sanitize(jstr(texts[i], "source")) + "  " + sanitize(jstr(texts[i], "language")));
    }
    a.out(sanitize(jstr(texts[picked], "text")) + (jstr(texts[picked], "author").empty() ? "" : "\n - " + sanitize(jstr(texts[picked], "author"))));
    if (jget(texts[picked], "mentions").is_array() && !texts[picked]["mentions"].empty()) {
        a.out(a.bold("Mentioned in this " + about));
        for (const auto &m : texts[picked]["mentions"])
            a.out("  " + fitCols(jstr(m, "kind"), 8) + sanitize(jstr(m, "name")));
    }
}

void nowPage(ExtCtx &c)
{
    App &a = c.a;
    const std::string kind = lower(c.pos[0]);
    static const char *kinds[] = {"file", "credits", "disc", "artist", "gallery", "review", "composition", "bio", "parts", "station", "input"};
    if (std::find(std::begin(kinds), std::end(kinds), kind) == std::end(kinds)) {
        a.fail(Usage, "PAGE is file, credits, disc, artist, gallery, review, composition, bio, parts, station or input");
        return;
    }
    // Pages of the zone itself: nothing to load.
    if (kind == "station" || kind == "input" || kind == "parts") {
        std::string err;
        const Json &z = a.targetZone(&err);
        if (z.is_null()) {
            a.fail(Failed, err);
            return;
        }
        if (kind == "station") {
            const Json &ch = jget(z, "channel");
            if (!ch.is_object() || ch.empty()) {
                a.fail(Failed, "this zone is not playing a Live Radio station");
                return;
            }
            if (a.o.json) {
                a.printJson(ch);
            } else {
                a.out(a.bold(sanitize(jstr(ch, "name"))) + (jstr(ch, "location").empty() ? "" : "  " + sanitize(jstr(ch, "location"))));
                if (!jstr(ch, "trackTitle").empty() || !jstr(ch, "title").empty())
                    a.out(sanitize(jstr(ch, "trackTitle").empty() ? jstr(ch, "title") : jstr(ch, "trackTitle")) + (jstr(ch, "subtitle").empty() ? "" : a.dim("  " + sanitize(jstr(ch, "subtitle")))));
                if (!jstr(ch, "albumTitle").empty())
                    a.out("on " + sanitize(jstr(ch, "albumTitle")));
                if (!jstr(ch, "mainPerformer").empty())
                    a.out("by " + sanitize(jstr(ch, "mainPerformer")));
                a.out(a.dim("station page: loom radio station " + jstr(ch, "key")));
            }
        } else if (kind == "input") {
            const Json &in = jget(z, "audioInput");
            if (!in.is_object() || in.empty()) {
                a.fail(Failed, "this zone is not playing an audio input");
                return;
            }
            if (a.o.json) {
                a.printJson(in);
            } else {
                a.out(a.bold(sanitize(jstr(in, "displayName"))) + a.dim("  loom stop ends it"));
                for (const char *k : {"threeLine1", "threeLine2", "threeLine3", "twoLine1", "twoLine2", "oneLine1"})
                    if (!jstr(in, k).empty())
                        a.out(sanitize(jstr(in, k)));
            }
        } else {
            const client2::Model *m = a.store.findModel("queue");
            Json row;
            for (int i = 0; m && i < m->count(); ++i)
                if (jstr(m->row(i), "kind") == "now")
                    row = m->row(i);
            if (a.o.json)
                a.printJson(row);
            else if (row.is_null() || jint(row, "partCount") < 2)
                a.out(a.dim("The playing item is a single track."));
            else
                a.out("Part " + std::to_string(jint(row, "currentPart")) + " of " + std::to_string(jint(row, "partCount")) + "  " + sanitize(jstr(row, "title")) + a.dim("  loom queue parts " + jstr(row, "id")));
        }
        a.done(Ok);
        return;
    }
    a.ipc.call("nowPlayingDetails", Json{{"on", true}});
    const std::string prop = kind == "bio" || kind == "artist" ? "nowPlayingArtist" : kind == "review" || kind == "composition" ? "nowPlayingInfo" : "nowPlayingFile";
    auto have = [&a, kind]() {
        const std::string key = jstr(a.store.prop("nowPlayingInfo"), "trackKey");
        if (kind == "review")
            return jget(a.store.prop("nowPlayingInfo"), "review").is_array();
        if (kind == "composition")
            return jget(a.store.prop("nowPlayingInfo"), "composition").is_object();
        if (kind == "bio" || kind == "artist")
            return !jstr(a.store.prop("nowPlayingArtist"), "name").empty();
        const Json &f = a.store.prop("nowPlayingFile");
        return !jstr(f, "trackKey").empty() && (key.empty() || jstr(f, "trackKey") == key);
    };
    waitPropNow(a, "", have, 9000, [&a, kind, prop](bool ok) {
        a.ipc.call("nowPlayingDetails", Json{{"on", false}});
        if (!ok) {
            a.fail(Failed, kind == "review" ? "Roon has no review for this album." : kind == "composition" ? "Roon has no description for this composition."
                           : "Roon didn't send the page in time (is anything playing?).");
            return;
        }
        const Json f = a.store.prop("nowPlayingFile"), info = a.store.prop("nowPlayingInfo"), ar = a.store.prop("nowPlayingArtist");
        if (a.o.json) {
            a.printJson(kind == "review" ? jget(info, "review") : kind == "composition" ? jget(info, "composition") : kind == "bio" || kind == "artist" ? ar : f);
            a.done(Ok);
            return;
        }
        if (kind == "file") {
            const Json &fi = jget(f, "file");
            a.out(a.bold("Now playing file") + a.dim("  " + jstr(f, "source")));
            for (const char *k : {"formatText", "format", "bitrate", "dynamicRange", "loudnessRange"})
                if (jget(fi, k).is_number() || !jstr(fi, k).empty())
                    a.out(fitCols(k, 18) + num(fi[k]));
            if (jbool(fi, "corrupt"))
                a.out("CORRUPT");
            if (jbool(f, "albumInLibrary"))
                a.out("In my library");
            if (!jstr(f, "showLine").empty())
                a.out(sanitize(jstr(f, "showLine")));
            for (const auto &r : jget(f, "releaseInformation"))
                a.out(fitCols(sanitize(jstr(r, "label")), 18) + sanitize(jstr(r, "value")));
            if (jget(f, "loudnessMenu").is_object())
                a.out(a.dim("loudness: " + jget(f, "loudnessMenu").dump()));
        } else if (kind == "credits") {
            std::string section;
            for (const auto &x : jget(f, "credits")) {
                if (jstr(x, "section") != section) {
                    section = jstr(x, "section");
                    a.out(a.bold(sanitize(section)));
                }
                a.out("  " + fitCols(sanitize(jstr(x, "name")), 34) + sanitize(jstr(x, "role")));
            }
            if (jget(f, "credits").empty())
                a.out(a.dim("No credits."));
        } else if (kind == "disc") {
            a.out("Disc " + std::to_string(jint(f, "discNumber")) + (jstr(f, "discImage").empty() ? a.dim("  (no disc art)") : "  disc art " + jstr(f, "discImage")));
        } else if (kind == "artist") {
            a.out(a.bold("Artist photo"));
            for (const auto &p : jget(f, "performers"))
                a.out("  " + fitCols(sanitize(jstr(p, "name")), 30) + "photo " + (jstr(p, "photo").empty() ? "-" : jstr(p, "photo")));
        } else if (kind == "gallery") {
            const Json &al = jget(f, "album");
            a.out(a.bold("Gallery"));
            const Json &docs = jget(al, "documents");
            if (!docs.is_array() || docs.empty())
                a.out(a.dim("No PDFs."));
            for (const auto &d : docs)
                a.out("  " + fitCols(sanitize(jstr(d, "title")), 34) + a.dim(jstr(d, "url")));
        } else if (kind == "review") {
            printTexts(a, jget(info, "review"), jstr(info, "albumTitle"), "Album Review", "review");
            const Json &al = jget(f, "album");
            if (al.is_object() && !al.empty()) {
                a.out(a.bold("Album"));
                for (const char *k : {"lengthSeconds", "rating", "profileRating", "isPick", "added", "formatString", "country", "catalogNumber"})
                    if (!num(jget(al, k)).empty())
                        a.out(fitCols(k, 18) + num(al[k]));
            }
        } else if (kind == "composition") {
            const Json &comp = jget(info, "composition");
            printTexts(a, jget(comp, "texts"), jstr(comp, "title"), "Composed by " + [&] {
                std::string s;
                for (const auto &p : jget(info, "composedBy"))
                    s += (s.empty() ? "" : ", ") + jstr(p, "name");
                return s;
            }(), "composition");
        } else {
            const Json &bio = a.store.prop("nowPlayingBio");
            if (jget(bio, "performers").is_array() && bio["performers"].size() > 1) {
                a.out(a.bold("Performers with a biography") + a.dim("  (--select N)"));
                int i = 0;
                for (const auto &p : bio["performers"]) {
                    a.out(std::string(i == jint(bio, "index") ? "* " : "  ") + std::to_string(i + 1) + ". " + sanitize(jstr(p, "name")));
                    ++i;
                }
            }
            printTexts(a, jget(ar, "bioSources"), jstr(ar, "name"), "Artist bio", "biography");
        }
        a.done(Ok);
    });
}

// ---- Roon Radio's Be the DJ --------------------------------------------------------------------------------------------------

const Json &rec(App &a) { return a.store.prop("radioRecommendation"); }

void cardLine(App &a, const Json &x)
{
    a.out("  " + fitCols(jstr(x, "id"), 12) + sanitize(jstr(x, "title")) + a.dim("  " + sanitize(jstr(x, "artist")) + (jstr(x, "albumKey").empty() ? "" : "  album " + jstr(x, "albumKey"))));
}

void radioDj(ExtCtx &c)
{
    App &a = c.a;
    a.ipc.call("radioRecommendation", Json{{"on", true}});
    waitProp(a, "radioRecommendation", [&a] { return !jbool(rec(a), "loading"); }, 10000, [&a](bool ok) {
        const Json r = rec(a);
        a.ipc.call("radioRecommendation", Json{{"on", false}});
        if (!ok) {
            a.fail(TimedOut, "Roon Radio didn't answer in time.");
            return;
        }
        if (a.o.json) {
            a.printJson(r);
            a.done(Ok);
            return;
        }
        const Json &items = jget(r, "items");
        if (items.is_array() && items.size() >= 2) {
            a.out(a.bold("Be the DJ") + a.dim("  Music Similar to " + sanitize(jstr(a.store.prop("radioInfo"), "seed"))));
            cardLine(a, items[0]);
            a.out("  VS");
            cardLine(a, items[1]);
            a.out(a.dim("loom radio dj-add ID adds a card to the queue" + std::string(jbool(r, "reloadable") ? "; loom radio dj-reload reloads the suggestions." : ".")));
        } else if (jget(r, "item").is_object()) {
            a.out(a.bold("Coming up"));
            cardLine(a, r["item"]);
            a.out(a.dim("loom radio dj-add ID adds it to the queue; loom radio dj-skip ID picks another."));
        } else {
            a.out(a.dim(jstr(r, "status").empty() ? "Roon Radio has no suggestion right now." : sanitize(jstr(r, "status"))));
        }
        a.done(Ok);
    });
}

void radioDjReload(ExtCtx &c)
{
    App &a = c.a;
    a.ipc.call("radioRecommendation", Json{{"on", true}});
    waitProp(a, "radioRecommendation", [&a] { return !jbool(rec(a), "loading"); }, 10000, [&a](bool ok) {
        const Json &items = jget(rec(a), "items");
        if (!ok || !items.is_array() || items.size() < 2) {
            a.ipc.call("radioRecommendation", Json{{"on", false}});
            a.fail(Failed, "Be the DJ needs two suggestions (Roon Radio on, loom radio dj shows them).");
            return;
        }
        a.ipc.call("radioPickAnother", Json{{"ids", Json::array({jstr(items[1], "id"), jstr(items[0], "id")})}});
        a.ipc.call("radioRecommendation", Json{{"on", false}});
        finishSent(a, "Reloaded the suggestions.");
    });
}

void radioDjAdd(ExtCtx &c)
{
    c.a.ipc.call(c.a.o.args[0] == "dj-skip" ? "radioPickAnother" : "radioAddToQueue", Json{{"id", c.pos[0]}});
    finishSent(c.a, c.a.o.args[0] == "dj-skip" ? "Picked another." : "ADDED TO QUEUE");
}

// ---- queue parts -----------------------------------------------------------------------------------------------------------------

void queueParts(ExtCtx &c)
{
    App &a = c.a;
    a.ipc.call("queueParts", Json{{"id", c.pos[0]}});
    waitProp(a, "queueParts", [&a, id = c.pos[0]] { const Json &q = a.store.prop("queueParts"); return jstr(q, "id") == id && !jbool(q, "loading"); }, 8000, [&a](bool ok) {
        const Json q = a.store.prop("queueParts");
        a.ipc.call("queuePartsClear");
        if (!ok) {
            a.fail(TimedOut, "Roon didn't answer in time.");
            return;
        }
        if (a.o.json) {
            a.printJson(q);
            a.done(Ok);
            return;
        }
        if (jbool(q, "gone")) {
            a.fail(Failed, "that item is not in the queue any more");
            return;
        }
        a.out(a.bold(sanitize(jstr(q, "title"))));
        std::string cs, ps;
        for (const auto &x : jget(q, "composers"))
            cs += (cs.empty() ? "" : ", ") + jstr(x, "name");
        for (const auto &x : jget(q, "performers"))
            ps += (ps.empty() ? "" : ", ") + jstr(x, "name");
        if (!cs.empty())
            a.out("Composed by " + sanitize(cs));
        if (!ps.empty())
            a.out("Performed by " + sanitize(ps));
        for (const auto &p : jget(q, "parts"))
            a.out(std::string(jbool(p, "playing") ? "> " : "  ") + fitCols(jstr(p, "id"), 12) + fitCols(sanitize(jstr(p, "title")), 40) + fitCols(jstr(p, "length").empty() ? std::to_string(jint(p, "length")) + "s" : jstr(p, "length"), 8)
                  + (jbool(p, "available") ? "" : "Unavailable") + (jbool(p, "corrupt") ? "  Corrupt" : ""));
        a.done(Ok);
    });
}

void queuePartPlay(ExtCtx &c)
{
    const std::string how = lower(c.pos[1]);
    if (how != "now" && how != "from-here") {
        c.a.fail(Usage, "HOW is now or from-here");
        return;
    }
    c.a.ipc.call("itemAction", Json{{"kind", "queuePart"}, {"oid", c.pos[0]}, {"action", how == "now" ? "playNow" : "playFromHere"}});
    finishSent(c.a, how == "now" ? "Playing this now." : "Playing from here.");
}

} // namespace

void extNow(std::vector<ExtVerb> &out)
{
    static const ExtVerb table[] = {
        {"now", "page", "file|credits|disc|artist|gallery|review|composition|bio|parts|station|input [--select N]", "A Now Playing page as text: the file facts, credits, disc art, artist photos, gallery PDFs, review, composition, bio (with its performers and sources), work parts, the Live Radio station or the audio input of the zone.", "NP-33 NP-35 NP-36 NP-37 NP-38 NP-39 NP-40 NP-43 NP-44 NP-45 NP-46 NP-47 NP-48", 1, nowPage},
        {"radio", "dj", "", "Be the DJ: the two suggestions Roon Radio has for the queue (or the coming up one).", "NP-56 NP-82 NP-84", 0, radioDj},
        {"radio", "dj-add", "ID", "Add a suggestion to the queue (its id from `radio dj`).", "NP-84", 1, radioDjAdd},
        {"radio", "dj-skip", "ID", "Pick another suggestion for that one.", "NP-84", 1, radioDjAdd},
        {"radio", "dj-reload", "", "Reload suggestions.", "NP-84", 0, radioDjReload},
        {"queue", "parts", "ITEM_ID", "The parts of a multi-track queue item (View parts...).", "NP-71", 1, queueParts},
        {"queue", "part-play", "PART_ID now|from-here", "Play this part now, or from here.", "NP-71", 2, queuePartPlay},
    };
    for (const ExtVerb &v : table)
        out.push_back(v);
}

} // namespace loom::cli
