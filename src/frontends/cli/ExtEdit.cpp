// Roon's metadata editors on the command line: every field of the album, track, artist, composer and composition editors
// (and the multi editor), credits, artwork from a file, discs, revert, import date and the pickers.
// editLoad fills the prop editInfo (loading first, then the whole editor), editSave writes the changed fields and reloads it:
// loomd needs the loaded editor to diff against, so every verb waits for it (see Flow.h).
#include "Ext.h"

#include "base/Strings.h"

#include "client2/Text.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <climits>
#include <cstdlib>
#include <filesystem>

namespace loom::cli {

using base::jbool;
using base::jget;
using base::jstr;
using client2::fitCols;
using client2::sanitize;

namespace {

std::string lower(const std::string &s) { return base::toLowerAscii(s); }

bool isKind(const std::string &k) { return k == "album" || k == "track" || k == "artist" || k == "composer" || k == "work"; }

const Json &editInfo(App &a) { return a.store.prop("editInfo"); }

std::string plain(const Json &v)
{
    if (v.is_null())
        return "";
    if (v.is_string())
        return sanitize(v.get<std::string>());
    if (v.is_boolean())
        return v.get<bool>() ? "yes" : "no";
    if (v.is_number_integer())
        return std::to_string(v.get<int64_t>());
    if (v.is_number())
        return v.dump();
    if (v.is_object()) {
        if (v.contains("performer"))
            return sanitize(jstr(v["performer"], "name")) + " (" + sanitize(jstr(v, "role")) + ")";
        if (v.contains("name"))
            return sanitize(jstr(v, "name"));
        if (v.contains("width"))
            return jstr(v, "format") + " " + std::to_string(base::jint(v, "width")) + "x" + std::to_string(base::jint(v, "height"));
        if (v.contains("trackCount"))
            return std::to_string(base::jint(v, "trackCount")) + " tracks / " + std::to_string(base::jint(v, "performanceCount")) + " performances";
        return v.dump();
    }
    if (v.is_array()) {
        std::string s;
        for (const auto &x : v)
            s += (s.empty() ? "" : ", ") + plain(x);
        return s;
    }
    return v.dump();
}

// Loads an editor (one item or several) and waits until loomd has the answer. cb gets the editInfo.
void loadEditor(App &a, const std::string &kind, const std::vector<std::string> &oids, std::function<void(const Json &)> cb)
{
    Json args = Json{{"kind", kind}};
    if (oids.size() == 1)
        args["oid"] = oids[0];
    else
        args["oids"] = oids;
    a.ipc.call("editLoad", args);
    const bool multi = oids.size() > 1;
    waitProp(a, "editInfo", [&a, oids, multi] {
        const Json &e = editInfo(a);
        if (jbool(e, "loading"))
            return false;
        return jbool(e, "failed") || multi || jstr(e, "oid") == oids[0];
    }, 10000, [&a, cb](bool ok) {
        const Json e = editInfo(a);
        if (!ok) {
            a.fail(TimedOut, "Roon didn't open the editor in time.");
            return;
        }
        if (jbool(e, "failed")) {
            a.ipc.call("editClear");
            a.fail(Failed, "Roon couldn't open the editor.");
            return;
        }
        cb(e);
    });
}

void printUnit(App &a, const std::string &key, const Json &u, size_t w)
{
    std::string label = jstr(u, "label");
    label.resize(std::max(label.size(), w), ' ');
    const std::string kind = jstr(u, "kind");
    const bool list = kind == "strings" || kind == "performers" || kind == "credits";
    std::string value = list ? plain(jget(u, "values")) : plain(jget(u, "value"));
    if (value.empty())
        value = a.dim("(blank)");
    std::string layers;
    if (!list || u.contains("preference")) {
        const std::string pref = jstr(u, "preference");
        if (!pref.empty())
            layers += "  prefers " + std::string(pref == "meta" ? "Roon" : pref == "edit" ? "your edit" : pref == "file" ? "the file" : "best");
    }
    a.out(label + "  " + value + a.dim(layers + "  [" + key + "]"));
    if (!list) {
        if (jbool(u, "hasFile") && !plain(jget(u, "file")).empty() && jstr(u, "preference") != "file")
            a.out(a.dim("    file: " + plain(jget(u, "file"))));
        if (jbool(u, "hasMeta") && !plain(jget(u, "meta")).empty() && jstr(u, "preference") != "meta")
            a.out(a.dim("    Roon: " + plain(jget(u, "meta"))));
        if (jbool(u, "hasEdit") && !plain(jget(u, "edit")).empty() && jstr(u, "preference") != "edit")
            a.out(a.dim("    your edit: " + plain(jget(u, "edit"))));
        if (u.contains("choices")) {
            std::string c;
            for (const auto &x : u["choices"])
                c += (c.empty() ? "" : ", ") + plain(x);
            a.out(a.dim("    choices: " + c));
        }
    } else if (jstr(u, "kind") == "credits" || jstr(u, "kind") == "performers") {
        for (const auto &x : jget(u, "file"))
            if (std::find(u["values"].begin(), u["values"].end(), x) == u["values"].end())
                a.out(a.dim("    file only: " + plain(x)));
    }
}

void printEditor(App &a, const Json &e)
{
    if (a.o.json) {
        a.printJson(e);
        return;
    }
    if (jbool(e, "multi")) {
        a.out(a.bold(sanitize(jstr(e, "title"))) + "  " + sanitize(jstr(jget(e, "header"), "title")) + "  " + a.dim("(" + jstr(e, "mode") + " mode)"));
        if (jstr(e, "mode") == "many") {
            a.out(a.dim("1000 or more items: only the metadata preferences (--pref) and the options (hide, rescan, ...) apply."));
            return;
        }
        size_t w = 0;
        for (auto it = jget(e, "fields").begin(); it != jget(e, "fields").end(); ++it)
            w = std::max(w, it.key().size());
        for (auto it = jget(e, "fields").begin(); it != jget(e, "fields").end(); ++it) {
            const Json &f = it.value();
            std::string k = it.key();
            k.resize(w, ' ');
            if (f.contains("adds"))
                a.out(k + "  " + plain(jget(f, "values")) + a.dim("  (--add / --remove)"));
            else
                a.out(k + "  " + (jbool(f, "mixed") ? std::string("Mixed") : plain(jget(f, "value")).empty() ? a.dim("(blank)") : plain(jget(f, "value"))));
        }
        if (jget(e, "importDate").is_object())
            a.out(a.dim("Import date can be set from file creation or modification time (edit import-date)."));
        return;
    }
    a.out(a.bold(sanitize(jstr(jget(e, "header"), "title"))) + (jstr(jget(e, "header"), "performedBy").empty() ? "" : "  " + sanitize(jstr(jget(e, "header"), "performedBy"))));
    size_t w = 0;
    for (const auto &k : jget(e, "order"))
        w = std::max(w, jstr(jget(e, k.get<std::string>()), "label").size());
    for (const auto &k : jget(e, "order")) {
        const std::string key = k.get<std::string>();
        const Json &u = jget(e, key);
        if (u.is_object() && u.contains("label"))
            printUnit(a, key, u, w);
    }
    if (const Json &imgs = jget(e, "images"); imgs.is_array() && !imgs.empty()) {
        a.out(a.bold("Images"));
        for (const auto &i : imgs)
            a.out("  " + fitCols(jstr(i, "oid"), 10) + plain(i));
    }
    if (const Json &d = jget(e, "discs"); d.is_array() && !d.empty()) {
        a.out(a.bold("Discs") + "  " + sanitize(jstr(e, "discStatus")));
        for (const auto &x : d)
            a.out("  Disc " + std::to_string(base::jint(x, "mediaNumber")) + "  " + fitCols(sanitize(jstr(x, "displayTitle")), 30) + std::to_string(base::jint(x, "trackCount")) + " tracks  "
                  + sanitize(jstr(x, "releaseDate")) + (jbool(x, "identified") ? "  identified as " + sanitize(jstr(x, "memberAlbumTitle")) : "  Not identified"));
    }
    if (const Json &r = jget(e, "revert"); r.is_array() && !r.empty()) {
        std::string s;
        for (const auto &x : r)
            s += (s.empty() ? "" : ", ") + jstr(x, "key");
        a.out(a.dim("Revert edits: " + s + "  (loom edit revert)"));
    }
    if (const Json &o = jget(e, "albumOptions"); o.is_object())
        a.out(a.dim(std::string("Options: ") + (jbool(o, "identify") ? "identify (loom edit identify)  " : "") + (jbool(o, "missingTracks") ? "missing or extra tracks (loom edit regroup)" : "")));
}

// ---- loom edit fields KIND OID... ---------------------------------------------------------------------------------

void editFields(ExtCtx &c)
{
    App &a = c.a;
    const std::string kind = c.pos[0];
    if (!isKind(kind)) {
        a.fail(Usage, "KIND is album, track, artist, composer or work");
        return;
    }
    loadEditor(a, kind, std::vector<std::string>(c.pos.begin() + 1, c.pos.end()), [&a](const Json &e) {
        printEditor(a, e);
        a.ipc.call("editClear");
        a.done(Ok);
    });
}

// ---- loom edit change KIND OID... KEY=VALUE ... ------------------------------------------------------------------------

struct Assign {
    std::string key, text;
    bool hasValue = true;
};

const std::string *unitKey(const Json &e, const std::string &name, std::string *found)
{
    const std::string l = lower(name);
    const Json &src = jbool(e, "multi") ? jget(e, "fields") : e;
    if (jbool(e, "multi")) {
        for (auto it = src.begin(); it != src.end(); ++it)
            if (lower(it.key()) == l) {
                *found = it.key();
                return found;
            }
        return nullptr;
    }
    for (const auto &k : jget(e, "order")) {
        const std::string key = k.get<std::string>();
        if (lower(key) == l || lower(jstr(jget(e, key), "label")) == l) {
            *found = key;
            return found;
        }
    }
    return nullptr;
}

bool sameElement(const std::string &listKind, const Json &x, const Json &y)
{
    if (listKind == "strings")
        return x.is_string() && y.is_string() && lower(x.get<std::string>()) == lower(y.get<std::string>());
    auto person = [](const Json &p) { return p.is_object() && p.contains("performer") ? p["performer"] : p; };
    const Json px = person(x), py = person(y);
    const bool who = (!jstr(px, "id").empty() && jstr(px, "id") == jstr(py, "id")) || (!jstr(px, "name").empty() && lower(jstr(px, "name")) == lower(jstr(py, "name")));
    if (listKind == "credits")
        return who && lower(jstr(x, "role")) == lower(jstr(y, "role"));
    return who;
}

// One list element typed on the command line. strings: text. performers: id:123 or a name (a new artist). credits: NAME:ROLE or id:123:ROLE.
bool parseElement(const std::string &listKind, const std::string &t, Json *out, std::string *err)
{
    if (listKind == "strings") {
        *out = t;
        return true;
    }
    auto person = [](const std::string &p) { return p.starts_with("id:") ? Json{{"id", p.substr(3)}} : Json{{"name", p}}; };
    if (listKind == "performers") {
        *out = person(t);
        return true;
    }
    const size_t k = t.rfind(':');
    if (k == std::string::npos || k + 1 >= t.size()) {
        *err = "a credit is NAME:ROLE or id:ARTIST_ID:ROLE";
        return false;
    }
    *out = Json{{"performer", person(t.substr(0, k))}, {"role", t.substr(k + 1)}};
    return true;
}

std::string absolutePath(const std::string &p)
{
    std::error_code ec;
    return std::filesystem::absolute(p, ec).lexically_normal().string();
}

void editChange(ExtCtx &c)
{
    App &a = c.a;
    const std::string kind = c.pos[0];
    if (!isKind(kind)) {
        a.fail(Usage, "KIND is album, track, artist, composer or work");
        return;
    }
    std::vector<std::string> oids;
    std::vector<Assign> sets;
    for (size_t i = 1; i < c.pos.size(); ++i) {
        const size_t eq = c.pos[i].find('=');
        if (eq == std::string::npos && !c.pos[i].empty() && std::all_of(c.pos[i].begin(), c.pos[i].end(), [](unsigned char ch) { return std::isdigit(ch); }))
            oids.push_back(c.pos[i]);
        else if (eq == std::string::npos)
            sets.push_back({c.pos[i], "", false});
        else
            sets.push_back({c.pos[i].substr(0, eq), c.pos[i].substr(eq + 1), true});
    }
    if (oids.empty()) {
        a.fail(Usage, "needs the oid of what to edit (`loom edit change KIND OID... KEY=VALUE`)");
        return;
    }
    const std::string pref = a.o.value("pref", "edit");
    if (pref != "edit" && pref != "meta" && pref != "file" && pref != "base") {
        a.fail(Usage, "--pref is edit, meta, file or base (Prefer your edit, Roon, the file, or the best)");
        return;
    }
    loadEditor(a, kind, oids, [&a, kind, oids, sets, pref](const Json &e) {
        const bool multi = jbool(e, "multi");
        Json fields = Json::object(), prefs = Json::object();
        std::map<std::string, std::vector<std::pair<char, std::string>>> listOps;   // key -> (+/-/=, text)
        auto fail = [&a](int code, const std::string &m) {
            a.ipc.call("editClear");
            a.fail(code, m);
        };
        auto resolve = [&](const std::string &name, std::string *key) {
            if (unitKey(e, name, key))
                return true;
            if (multi && pref != "edit") {   // the multi editor's Metadata preference rows are not fields (title, trackNumber, ...)
                *key = name;
                return true;
            }
            fail(Usage, "this editor has no field '" + name + "' (loom edit fields shows them)");
            return false;
        };
        for (const Assign &s : sets) {
            std::string key;
            if (!resolve(s.key, &key))
                return;
            const Json u = multi ? jget(jget(e, "fields"), key) : jget(e, key);
            const std::string uk = multi ? (u.contains("adds") ? "multilist" : "value") : jstr(u, "kind");
            if (multi && u.is_null()) {   // a preference row only
                prefs[key] = pref;
                continue;
            }
            if (uk == "multilist" || uk == "strings" || uk == "performers" || uk == "credits") {
                listOps[key].push_back({'=', s.text});
                continue;
            }
            if (!s.hasValue || (pref != "edit" && s.text.empty())) {
                if (multi)
                    prefs[key] = pref;
                else
                    fields[key] = Json{{"pref", pref}};
                continue;
            }
            Json v;
            if (uk == "bool" || (multi && jget(u, "value").is_boolean())) {
                bool on = false;
                if (!parseSwitch(s.text, &on)) {
                    fail(Usage, jstr(u, "label") + " needs on or off");
                    return;
                }
                v = on;
            } else if (uk == "int" || (multi && jget(u, "value").is_number_integer())) {
                const auto n = base::parseInt32(s.text);
                if (!n) {
                    fail(Usage, key + " needs a whole number");
                    return;
                }
                v = *n;
            } else if (uk == "image") {
                if (s.text.starts_with("image:")) {
                    fields[key] = Json{{"pref", "edit"}, {"value", Json{{"oid", s.text.substr(6)}}}};
                    continue;
                }
                std::string path = s.text.starts_with("@") ? s.text.substr(1) : s.text;
                path = absolutePath(path);
                std::error_code ec;
                if (!std::filesystem::is_regular_file(path, ec)) {
                    fail(Failed, "no such image file: " + path);
                    return;
                }
                fields[key] = Json{{"pref", "edit"}, {"upload", Json{{"path", path}}}};
                continue;
            } else if (uk == "grouping") {
                if (lower(s.text) == "off" || lower(s.text) == "disable") {
                    fields[key] = Json{{"pref", "edit"}};   // "Disable multi-part compositions on this album"
                    continue;
                }
                const size_t slash = s.text.find('/');
                v = Json{{"trackCount", base::parseInt32(s.text.substr(0, slash)).value_or(0)},
                         {"performanceCount", slash == std::string::npos ? 0 : base::parseInt32(s.text.substr(slash + 1)).value_or(0)}};
            } else {
                v = s.text;
            }
            if (multi)
                fields[key] = v;
            else
                fields[key] = Json{{"pref", pref}, {"value", v}};
        }
        for (const char *which : {"add", "remove"})
            for (const std::string &t : a.o.all(which)) {
                const size_t eq = t.find('=');
                if (eq == std::string::npos) {
                    fail(Usage, std::string("--") + which + " takes KEY=ELEMENT");
                    return;
                }
                std::string key;
                if (!resolve(t.substr(0, eq), &key))
                    return;
                listOps[key].push_back({which[0] == 'a' ? '+' : '-', t.substr(eq + 1)});
            }
        for (const auto &[key, ops] : listOps) {
            const Json u = multi ? jget(jget(e, "fields"), key) : jget(e, key);
            const std::string lk = multi ? (key == "credits" ? "credits" : key == "mainPerformers" ? "performers" : "strings") : jstr(u, "kind");
            Json cur = jget(u, "values").is_array() ? u["values"] : Json::array();
            Json adds = Json::array(), removes = Json::array();
            for (const auto &[op, text] : ops) {
                if (op == '=') {
                    // KEY=a,b,c: the whole set (split at commas, not for credits' roles)
                    cur = Json::array();
                    for (const std::string &part : base::split(text, ','))
                        if (!part.empty()) {
                            Json el;
                            std::string err;
                            if (!parseElement(lk, base::trimmed(part), &el, &err)) {
                                fail(Usage, key + ": " + err);
                                return;
                            }
                            cur.push_back(el);
                            adds.push_back(el);
                        }
                    continue;
                }
                Json el;
                std::string err;
                if (!parseElement(lk, text, &el, &err)) {
                    fail(Usage, key + ": " + err);
                    return;
                }
                if (op == '+') {
                    adds.push_back(el);
                    cur.push_back(el);
                } else {
                    removes.push_back(el);
                    Json keep = Json::array();
                    bool any = false;
                    for (const auto &x : cur)
                        if (sameElement(lk, x, el))
                            any = true;
                        else
                            keep.push_back(x);
                    if (!any) {
                        fail(Failed, "'" + text + "' is not in " + key + ".");
                        return;
                    }
                    cur = keep;
                }
            }
            if (multi)
                fields[key] = Json{{"adds", adds}, {"removes", removes}};
            else {
                fields[key] = Json{{"values", cur}};
                if (pref != "edit" && key == "labels")
                    fields[key]["pref"] = pref;
            }
        }
        if (fields.empty() && prefs.empty()) {
            fail(Usage, "nothing to change (KEY=VALUE, --add KEY=ELEMENT, --remove KEY=ELEMENT)");
            return;
        }
        Json args = Json{{"kind", kind}, {"fields", fields}};
        if (oids.size() == 1)
            args["oid"] = oids[0];
        else
            args["oids"] = oids;
        if (!prefs.empty())
            args["prefs"] = prefs;
        a.ipc.call("editSave", args);
        // The reload of the editor is the answer; a refusal comes as a message.
        auto over = std::make_shared<bool>(false);
        waitProp(a, "editInfo", [&a] { return !jbool(editInfo(a), "loading"); }, 8000, [&a, over](bool ok) {
            if (*over)
                return;
            *over = true;
            a.ipc.call("editClear");
            finishWith(a, true, ok ? "Saved." : "Sent; Roon did not reload the editor.");
        });
        a.awaitMessage(8000, [&a, over](const std::string &m) {
            if (*over || m.empty())
                return;
            if (failureWords(m)) {
                *over = true;
                a.ipc.call("editClear");
                finishWith(a, false, m);
            }
        });
    });
}

// ---- loom edit revert KIND OID... [FIELD...] --yes ------------------------------------------------------------------

void editRevert(ExtCtx &c)
{
    App &a = c.a;
    const std::string kind = c.pos[0];
    if (!isKind(kind)) {
        a.fail(Usage, "KIND is album, track, artist, composer or work");
        return;
    }
    std::vector<std::string> oids, names;
    for (size_t i = 1; i < c.pos.size(); ++i)
        (!c.pos[i].empty() && std::all_of(c.pos[i].begin(), c.pos[i].end(), [](unsigned char ch) { return std::isdigit(ch); }) ? oids : names).push_back(c.pos[i]);
    if (oids.empty()) {
        a.fail(Usage, "needs the oid of what to revert");
        return;
    }
    if (!a.o.flag("yes")) {
        a.fail(Failed, "Are you sure you want to revert this metadata back to its original state? Be careful -- this can permanently undo the edits you've made in Roon. Run it again with --yes to go ahead; nothing was sent.");
        return;
    }
    loadEditor(a, kind, {oids[0]}, [&a, kind, oids, names](const Json &e) {
        Json keys = Json::array();
        const Json &rev = jget(e, "revert");
        if (names.empty()) {
            for (const auto &r : rev)
                keys.push_back(jstr(r, "key"));
        } else {
            for (const std::string &n : names) {
                bool found = false;
                for (const auto &r : rev)
                    if (lower(jstr(r, "key")) == lower(n) || lower(jstr(r, "label")) == lower(n)) {
                        keys.push_back(jstr(r, "key"));
                        found = true;
                    }
                if (!found) {
                    a.ipc.call("editClear");
                    a.fail(Usage, "'" + n + "' is not a field that can be reverted here.");
                    return;
                }
            }
        }
        Json args = Json{{"kind", kind}, {"fields", keys}};
        if (oids.size() == 1)
            args["oid"] = oids[0];
        else
            args["oids"] = oids;
        a.ipc.call("editRevert", args);
        a.ipc.call("editClear");
        finishWithMessage(a);
    });
}

// ---- loom edit disc ALBUM_OID N [--set title=T] ... ------------------------------------------------------------------------
// Disc metadata (box sets): title, release date, artwork from a file; link identify:ALBUM_LINKID | deny | revert.

void editDisc(ExtCtx &c)
{
    App &a = c.a;
    const auto n = base::parseInt32(c.pos[1]);
    if (!n) {
        a.fail(Usage, "N is the disc number");
        return;
    }
    Json disc = Json{{"mediaNumber", *n}};
    const std::string pref = a.o.value("pref", "edit");
    for (const std::string &t : a.o.all("set")) {
        const size_t eq = t.find('=');
        const std::string k = lower(t.substr(0, eq)), v = eq == std::string::npos ? "" : t.substr(eq + 1);
        if (k == "title" || k == "releasedate" || k == "date")
            disc[k == "title" ? "title" : "releaseDate"] = pref == "edit" ? Json{{"pref", "edit"}, {"value", v}} : Json{{"pref", pref}};
        else if (k == "artwork") {
            std::string p = absolutePath(v.starts_with("@") ? v.substr(1) : v);
            std::error_code ec;
            if (pref == "edit" && !std::filesystem::is_regular_file(p, ec)) {
                a.fail(Failed, "no such image file: " + p);
                return;
            }
            disc["artwork"] = pref == "edit" ? Json{{"pref", "edit"}, {"upload", Json{{"path", p}}}} : Json{{"pref", pref}};
        } else if (k == "link") {
            if (v.starts_with("identify:")) {
                disc["link"] = "identify";
                disc["memberAlbumId"] = v.substr(9);
            } else if (v == "deny" || v == "revert") {
                disc["link"] = v;
            } else {
                a.fail(Usage, "link is identify:LINK_ID, deny or revert");
                return;
            }
        } else {
            a.fail(Usage, "disc fields: title, date, artwork, link");
            return;
        }
    }
    if (disc.size() == 1) {
        a.fail(Usage, "nothing to change (--set title=..., date=..., artwork=PATH, link=identify:ID|deny|revert)");
        return;
    }
    loadEditor(a, "album", {c.pos[0]}, [&a, disc, oid = c.pos[0]](const Json &) {
        a.ipc.call("editSave", Json{{"kind", "album"}, {"oid", oid}, {"fields", Json::object()}, {"discs", Json::array({disc})}});
        waitProp(a, "editInfo", [&a] { return !jbool(editInfo(a), "loading"); }, 8000, [&a](bool ok) {
            a.ipc.call("editClear");
            finishWith(a, true, ok ? "Saved." : "Sent; Roon did not reload the editor.");
        });
    });
}

// ---- loom edit import-date TRACK_OID creation|modification|YYYY-MM-DDTHH:MM:SS ----------------------------------------------

void editImportDate(ExtCtx &c)
{
    App &a = c.a;
    const std::string v = c.pos[1];
    loadEditor(a, "track", {c.pos[0]}, [&a, v, oid = c.pos[0]](const Json &) {
        Json args = Json{{"kind", "track"}, {"oid", oid}, {"fields", Json::object()}};
        if (v == "creation" || v == "modification")
            args["importDate"] = v;
        else
            args["fields"] = Json{{"importDate", Json{{"pref", "edit"}, {"value", v}}}};
        a.ipc.call("editSave", args);
        waitProp(a, "editInfo", [&a] { return !jbool(editInfo(a), "loading"); }, 8000, [&a](bool ok) {
            a.ipc.call("editClear");
            finishWith(a, true, ok ? "Saved." : "Sent; Roon did not reload the editor.");
        });
    });
}

// ---- loom edit pick KIND [FILTER]: the editors' pickers ("Choose artist", roles, genres, places, countries, labels) ---------

void editPick(ExtCtx &c)
{
    App &a = c.a;
    const std::string kind = c.pos[0];
    static const char *kinds[] = {"artists", "roles", "genres", "places", "countries", "labels"};
    if (std::find(std::begin(kinds), std::end(kinds), kind) == std::end(kinds)) {
        a.fail(Usage, "KIND is artists, roles, genres, places, countries or labels");
        return;
    }
    a.ipc.call("editPicker", Json{{"kind", kind}, {"filter", c.pos.size() > 1 ? c.pos[1] : ""}});
    waitProp(a, "editPicker", [&a, kind] { const Json &p = a.store.prop("editPicker"); return jstr(p, "kind") == kind && !jbool(p, "loading"); }, 8000, [&a](bool ok) {
        const Json p = a.store.prop("editPicker");
        a.ipc.call("editPickerClear");
        if (!ok) {
            a.fail(TimedOut, "Roon didn't answer in time.");
            return;
        }
        Json rows = Json::array();
        if (p.contains("model")) {
            if (const client2::Model *m = a.store.findModel(jstr(p, "model")))
                for (int i = 0; i < m->count(); ++i)
                    rows.push_back(m->row(i));
        } else {
            rows = jget(p, "items");
        }
        if (a.o.values.count("limit")) {
            const size_t lim = size_t(base::parseInt32(a.o.value("limit")).value_or(0));
            Json cut = Json::array();
            for (size_t i = 0; i < lim && i < rows.size(); ++i)
                cut.push_back(rows[i]);
            rows = cut;
        }
        if (a.o.json) {
            a.printJson(Json{{"total", base::jint(p, "total")}, {"items", rows}});
            a.done(Ok);
            return;
        }
        if (rows.empty())
            a.out(a.dim("Nothing found."));
        for (const auto &r : rows) {
            const std::string id = !jstr(r, "oid").empty() ? jstr(r, "oid") : jstr(r, "key");
            a.out(fitCols(id, 12) + sanitize(!jstr(r, "name").empty() ? jstr(r, "name") : jstr(r, "title")) + (jstr(r, "type").empty() ? "" : "  " + a.dim(jstr(r, "type"))));
        }
        a.done(Ok);
    });
}

} // namespace

void extEdit(std::vector<ExtVerb> &out)
{
    static const ExtVerb table[] = {
        {"edit", "fields", "KIND OID...", "Show every field of the metadata editor (album, track, artist, composer, work; two or more OIDs open the multi editor).", "ED-073 ED-093 ED-098 ED-105 ED-106 ED-107 ED-108 ED-111 ED-113", 2, editFields},
        {"edit", "change", "KIND OID... KEY=VALUE... [--pref edit|meta|file|base] [--add KEY=ELEMENT] [--remove KEY=ELEMENT]", "Change editor fields and save. KEY is the [key] or label of `edit fields`; --pref goes back to Roon's data, the file or the best (Prefer Roon / file / best). Lists (genres, labels, credits, mainPerformers, composers): KEY=a,b,c sets them, --add / --remove change them (credits are NAME:ROLE or id:ID:ROLE, artists id:ID or a new name). Artwork: mainImage=PATH or image:IMAGE_OID.", "ED-076 ED-077 ED-079 ED-081 ED-082 ED-085 ED-087 ED-088 ED-099 ED-100 ED-101 ED-103 ED-105 ED-106 ED-108 ED-109 ED-111 ED-113 ED-114 ED-115 ED-120 ED-121 ED-122 ED-123 ED-124", 2, editChange},
        {"edit", "revert", "KIND OID... [FIELD...] --yes", "Revert edits (all the fields Roon lists under Revert edits, or the named ones).", "ED-090 ED-092 ED-104 ED-110 ED-112", 2, editRevert},
        {"edit", "disc", "ALBUM_OID N --set title=T --set date=D --set artwork=PATH --set link=identify:ID|deny|revert", "Edit one disc of a box set: title, date, artwork, or the album it is identified as.", "ED-089 ED-125 ED-126 ED-127", 2, editDisc},
        {"edit", "import-date", "TRACK_OID creation|modification|YYYY-MM-DDTHH:MM:SS", "Set a track's import date from its file or by hand.", "ED-102", 2, editImportDate},
        {"edit", "picker", "artists|roles|genres|places|countries|labels [FILTER]", "List what the editors' pickers offer (Choose artist, Choose role, parent genres, places, countries, labels).", "ED-121 ED-122 ED-123 ED-114", 1, editPick},
    };
    for (const ExtVerb &v : table)
        out.push_back(v);
}

} // namespace loom::cli
