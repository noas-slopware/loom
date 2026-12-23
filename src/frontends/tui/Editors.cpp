// Metadata editors: one generic editor over loomd's `editInfo` (album, track, artist, composer, composition, and the
// multi editor), Revert edits, the Options of albums and tracks, the playlist and tag editors and the history editor.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::tui {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::sanitize;

namespace {
std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }

std::string show(const Json &v)
{
    if (v.is_null())
        return "";
    if (v.is_string())
        return sanitize(v.get<std::string>());
    if (v.is_boolean())
        return v.get<bool>() ? "Yes" : "No";
    return sanitize(v.dump());
}

std::string names(const Json &list)
{
    std::string out;
    for (const auto &x : list) {
        const std::string n = x.is_string() ? x.get<std::string>() : jget(x, "performer").is_object() ? jstr(jget(x, "performer"), "name") + (jstr(x, "role").empty() ? "" : " (" + jstr(x, "role") + ")") : jstr(x, "name");
        out += (out.empty() ? "" : ", ") + sanitize(n);
    }
    return out;
}
} // namespace

void App::openEditor(const std::string &kind, const std::string &oid)
{
    if (kind == "album" || kind == "track" || kind == "artist" || kind == "composer" || kind == "work" || kind == "queue") {
        const std::string k = kind == "queue" ? "track" : kind;
        m_ipc.call("editLoad", Json{{"kind", k}, {"oid", oid}});
        openEditorPanel(k, {oid}, false);
    } else if (kind == "playlist") {
        openPlaylistEditor(oid);
    } else if (kind == "tag") {
        openTagEditor(oid);
    } else if (kind == "genre") {
        openGenreEditor(oid, "");
    } else if (kind == "station") {
        openStationEditor(jstr(m_menuHint, "stationKey"));
    } else {
        showMessage("Nothing to edit here.");
    }
}

void App::openMultiEditor(const std::string &kind, const std::vector<std::string> &oids)
{
    Json os = Json::array();
    for (const auto &o : oids)
        os.push_back(o);
    m_ipc.call("editLoad", Json{{"kind", kind}, {"oids", os}});
    if (oids.size() >= 1000)   // Roon's "many" mode: only the preferences and Options
        openManyEditor(kind, oids);
    else
        openEditorPanel(kind, oids, true);
}

void App::openEditorPanel(const std::string &kind, const std::vector<std::string> &oids, bool multi)
{
    auto pending = std::make_shared<Json>(Json::object());   // key -> {pref, value} / {values}
    auto saved = std::make_shared<bool>(false);
    pushPanel(multi ? (kind == "album" ? "Edit albums" : "Edit tracks") : (kind == "album" ? "Album editor" : kind == "track" ? "Track editor" : kind == "work" ? "Composition editor" : "Edit " + kind),
              [this, kind, oids, multi, pending, saved](std::vector<PRow> &rows) {
        const Json &ei = m_store.prop("editInfo");
        if (jbool(ei, "failed")) {
            rows.push_back(pText("Roon couldn't load this for editing."));
            rows.back().err = true;
            return;
        }
        if (jbool(ei, "loading") || !ei.is_object() || jstr(ei, "kind") != kind) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        rows.push_back(pHead(s(jget(ei, "header"), "title")));
        if (!s(jget(ei, "header"), "performedBy").empty())
            rows.push_back(pText(s(jget(ei, "header"), "performedBy"), true));
        auto doSave = [this, kind, oids, multi, pending, saved] {
            Json a = Json{{"kind", kind}, {"fields", *pending}};
            if (multi) {
                Json os = Json::array();
                for (const auto &o : oids)
                    os.push_back(o);
                a["oids"] = os;
            } else {
                a["oid"] = oids[0];
            }
            m_ipc.call("editSave", a);
            *saved = true;
            m_ipc.call("editClear");
            popPanel();
        };
        PRow save = pItem("Save", pending->empty() ? "" : std::to_string(pending->size()) + " changes", doSave);
        save.enabled = !pending->empty();
        rows.push_back(save);
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
        // Fields.
        if (multi) {
            for (const auto &[key, f] : jget(ei, "fields").items()) {
                const std::string k = key;
                const Json cur = pending->contains(k) ? (*pending)[k]["value"] : jget(f, "value");
                const bool mixed = !pending->contains(k) && jbool(f, "mixed");
                if (jget(f, "value").is_boolean() || (pending->contains(k) && cur.is_boolean()))
                    rows.push_back(pToggle(sanitize(k), cur.is_boolean() && cur.get<bool>(), [pending, k, cur] { (*pending)[k] = Json{{"pref", "edit"}, {"value", !(cur.is_boolean() && cur.get<bool>())}}; }));
                else
                    rows.push_back(pField(sanitize(k), mixed ? std::string("Mixed") : show(cur), [this, pending, k, cur] {
                        openPrompt(sanitize(k), cur.is_string() ? cur.get<std::string>() : std::string(), [pending, k](const std::string &t) { (*pending)[k] = Json{{"pref", "edit"}, {"value", base::trimmed(t)}}; });
                    }));
                if (mixed)
                    rows.back().right += "";
            }
        } else {
            for (const auto &kk : jget(ei, "order")) {
                const std::string key = kk.get<std::string>();
                const Json &u = jget(ei, key);
                if (!u.is_object())
                    continue;
                addEditorField(rows, key, u, pending);
            }
        }
        if (!multi && kind == "album" && jget(ei, "discs").is_array() && !jget(ei, "discs").empty()) {
            rows.push_back(pField("Disc metadata", s(ei, "discStatus"), nullptr));
            rows.push_back(pItem("Edit discs", s(ei, "discText"), [this, oids] { openDiscList(oids[0]); }));
        }
        // Revert, Options.
        rows.push_back(pHead("More"));
        rows.push_back(pItem("Revert edits…", "", [this, kind, oids, multi, ei] { openRevertEdits(kind, oids, multi, ei); }));
        rows.push_back(pItem("Options", "", [this, kind, oids] { openEditorOptions(kind, oids); }));
    }, "Enter: change   M: Prefer Roon / Prefer file   Esc: cancel", [this, saved] {
        if (!*saved)
            m_ipc.call("editClear");
    }, [this, pending](const InputEvent &e, Panel &) {
        // The leave guard: Esc with unsaved edits asks first.
        if ((e.key == KeyEscape || e.key == 'q') && !pending->empty()) {
            confirm("Discard your changes? (y/n)", [this, pending] {
                pending->clear();
                popPanel();
            });
            return true;
        }
        return false;
    });
}

void App::addEditorField(std::vector<PRow> &rows, const std::string &key, const Json &u, const std::shared_ptr<Json> &pending)
{
    const std::string kind = jstr(u, "kind"), label = s(u, "label");
    const bool changed = pending->contains(key);
    const std::string layer = changed ? "edited" : jstr(u, "preference") == "file" ? "file" : jstr(u, "preference") == "meta" ? "Roon" : jstr(u, "preference") == "edit" ? "edited" : jstr(u, "preference") == "base" ? "best" : "";
    auto layerMenu = [this, key, u, pending] {
        std::vector<MenuItem> items;
        if (jbool(u, "hasMeta"))
            items.push_back({"Prefer Roon", 0, [pending, key] { (*pending)[key] = Json{{"pref", "meta"}}; }});
        if (jbool(u, "hasFile"))
            items.push_back({"Prefer file", 0, [pending, key] { (*pending)[key] = Json{{"pref", "file"}}; }});
        if (jbool(u, "canBase"))
            items.push_back({"Prefer best", 0, [pending, key] { (*pending)[key] = Json{{"pref", "base"}}; }});
        if (jbool(u, "hasEdit") && !jget(u, "edit").is_null())
            items.push_back({"Clear my edit", 0, [pending, key] { (*pending)[key] = Json{{"pref", "edit"}, {"value", nullptr}}; }});
        if (items.empty())
            showMessage("Only one source for this field.");
        else
            openMenu("Metadata preference: " + sanitize(jstr(u, "label")), std::move(items));
    };
    auto cur = [&]() -> Json { return changed && (*pending)[key].contains("value") ? (*pending)[key]["value"] : jget(u, "value"); };
    if (kind == "string" || kind == "date" || kind == "int" || kind == "datetime") {
        const Json v = cur();
        PRow r = pField(label + (jbool(u, "required") ? " *" : ""), show(v) + (layer.empty() ? "" : "   [" + layer + "]"), [this, key, pending, v, label, kind] {
            openPrompt(label + (kind == "date" ? " (YYYY, YYYY-MM or YYYY-MM-DD)" : ""), show(v), [pending, key, kind](const std::string &t) {
                const std::string x = base::trimmed(t);
                (*pending)[key] = Json{{"pref", "edit"}, {"value", kind == "int" ? Json(base::parseInt32(x).value_or(0)) : Json(x)}};
            });
        });
        r.alt = layerMenu;
        rows.push_back(r);
    } else if (kind == "bool") {
        const Json v = cur();
        PRow r = pToggle(label, v.is_boolean() && v.get<bool>(), [pending, key, v] { (*pending)[key] = Json{{"pref", "edit"}, {"value", !(v.is_boolean() && v.get<bool>())}}; });
        r.alt = layerMenu;
        rows.push_back(r);
    } else if (kind == "enum") {
        const Json v = cur();
        PRow r = pField(label, show(v), [this, key, pending, u] {
            std::vector<MenuItem> items;
            for (const auto &c : jget(u, "choices")) {
                const std::string ch = c.get<std::string>();
                items.push_back({sanitize(ch), 0, [pending, key, ch] { (*pending)[key] = Json{{"pref", "edit"}, {"value", ch}}; }});
            }
            openMenu(sanitize(jstr(u, "label")), std::move(items));
        });
        r.alt = layerMenu;
        rows.push_back(r);
    } else if (kind == "strings" || kind == "performers" || kind == "credits") {
        Json values = changed && (*pending)[key].contains("values") ? (*pending)[key]["values"] : jget(u, "values");
        if (!values.is_array() || (values.empty() && jget(u, "base").is_array()))
            values = jget(u, "base").is_array() ? jget(u, "base") : Json::array();
        rows.push_back(pHead(label + (changed ? "  (edited)" : "")));
        for (size_t i = 0; i < values.size(); ++i) {
            const size_t idx = i;
            const Json v = values[i];
            rows.push_back(pItem("    " + names(Json::array({v})), "Remove", [pending, key, values, idx] {
                Json next = Json::array();
                for (size_t j = 0; j < values.size(); ++j)
                    if (j != idx)
                        next.push_back(values[j]);
                (*pending)[key] = Json{{"values", next}};
            }));
        }
        rows.push_back(pItem("    Add " + (kind == "strings" ? std::string("a value") : kind == "credits" ? std::string("a credit") : std::string("an artist")) + "…", "", [this, key, kind, pending, values] {
            if (kind == "strings") {
                openPrompt("Value", "", [key, pending, values](const std::string &t) {
                    const std::string x = base::trimmed(t);
                    if (x.empty())
                        return;
                    Json next = values;
                    next.push_back(x);
                    (*pending)[key] = Json{{"values", next}};
                });
                return;
            }
            // Roon's artist picker (Filter, matches, Create artist), then for a credit the role picker.
            openArtistPicker("Choose artist", [this, key, kind, pending, values](const Json &perf) {
                const Json performer = sanitize(jstr(perf, "id")).empty() ? Json{{"name", jstr(perf, "name")}} : Json{{"id", jstr(perf, "id")}, {"name", jstr(perf, "name")}};
                if (kind == "performers") {
                    Json next = values;
                    next.push_back(performer);
                    (*pending)[key] = Json{{"values", next}};
                    return;
                }
                openRolePicker([key, pending, values, performer](const std::string &role) {
                    Json next = values;
                    next.push_back(Json{{"performer", performer}, {"role", role}});
                    (*pending)[key] = Json{{"values", next}};
                });
            });
        }));
    } else if (kind == "image") {
        const Json &v = jget(u, "value").is_object() ? jget(u, "value") : jget(u, "base");
        rows.push_back(pField(label, std::to_string(jint(v, "width")) + "x" + std::to_string(jint(v, "height")) + (layer.empty() ? "" : "   [" + layer + "]"), nullptr));
        rows.push_back(pItem("    Add an image…", "", [this, key, pending] {
            openPrompt("Image file (PNG or JPEG)", "", [pending, key](const std::string &p) { (*pending)[key] = Json{{"pref", "edit"}, {"upload", Json{{"path", base::trimmed(p)}}}}; });
        }));
        if (jbool(u, "canBase"))
            rows.push_back(pItem("    Prefer best", "", [pending, key] { (*pending)[key] = Json{{"pref", "base"}}; }));
    } else if (kind == "grouping") {
        const Json &g = jget(u, "value").is_object() ? jget(u, "value") : jget(u, "base");
        rows.push_back(pField(label, std::to_string(jint(g, "trackCount")) + " tracks, " + std::to_string(jint(g, "performanceCount")) + " performances", nullptr));
        rows.push_back(pItem("    Disable multi-part compositions on this album", "", [pending, key] { (*pending)[key] = Json{{"pref", "edit"}}; }));
    }
}

void App::openRevertEdits(const std::string &kind, const std::vector<std::string> &oids, bool multi, const Json &ei)
{
    auto sel = std::make_shared<std::set<std::string>>();
    const Json revert = jget(ei, "revert");
    pushPanel("Revert edits", [this, sel, revert, kind, oids, multi](std::vector<PRow> &rows) {
        addWrapped(rows, "Are you sure you want to revert this metadata back to its original state? Be careful -- this can permanently undo the edits you've made in Roon.", true);
        rows.push_back(pItem("Select all", "", [sel, revert] {
            for (const auto &r : revert)
                sel->insert(jstr(r, "key"));
        }));
        for (const auto &r : revert) {
            const std::string k = jstr(r, "key");
            rows.push_back(pToggle(s(r, "label"), sel->count(k) > 0, [sel, k] {
                if (!sel->erase(k))
                    sel->insert(k);
            }));
        }
        PRow go = pItem("Revert", "", [this, sel, kind, oids, multi] {
            Json f = Json::array();
            for (const auto &k : *sel)
                f.push_back(k);
            Json a = Json{{"kind", kind}, {"fields", f}};
            if (multi || oids.size() > 1) {
                Json os = Json::array();
                for (const auto &o : oids)
                    os.push_back(o);
                a["oids"] = os;
            } else {
                a["oid"] = oids[0];
            }
            m_ipc.call("editRevert", a);
            popPanel();
        });
        go.enabled = !sel->empty();
        rows.push_back(go);
    }, "Enter / Space: choose   Esc: back");
}

void App::openEditorOptions(const std::string &kind, const std::vector<std::string> &oids)
{
    Json os = Json::array();
    for (const auto &o : oids)
        os.push_back(o);
    const bool album = kind == "album";
    pushPanel("Options", [this, kind, os, album, oids](std::vector<PRow> &rows) {
        const Json &ei = m_store.prop("editInfo");
        const bool hidden = jbool(jget(ei, "hidden"), "value");
        const std::string one = album ? "album" : "track";
        rows.push_back(pHead("Visibility in Roon"));
        rows.push_back(pItem(hidden ? "Unhide " + one + "s" : "Hide " + one + "s", "", [this, kind, os, hidden] { m_ipc.call("libHide", Json{{"kind", kind}, {"oids", os}, {"hide", !hidden}}); }));
        addWrapped(rows, hidden ? (album ? "Unhides albums you've previously hidden in Roon. To see all hidden albums, visit Settings." : "Unhides tracks you've previously hidden in Roon. To see all hidden tracks, visit Settings.")
                                : (album ? "Sets these albums as hidden. By default, hidden albums are not shown in Roon, although this can be changed from Settings." : "Sets these tracks as hidden. Hidden tracks are not shown in Roon by default, although this can be changed from Settings."), true);
        rows.push_back(pHead("Your file"));
        rows.push_back(pItem(std::string("Rescan ") + one + "s", "", [this, kind, os] { m_ipc.call("libReScan", Json{{"kind", kind}, {"oids", os}}); }));
        rows.push_back(pItem(std::string("Re-identify ") + one + "s", "", [this, kind, os] { m_ipc.call("libReIdentify", Json{{"kind", kind}, {"oids", os}}); }));
        rows.push_back(pItem(std::string("Re-analyze ") + one + "s", "", [this, kind, os] { m_ipc.call("libReAnalyze", Json{{"kind", kind}, {"oids", os}}); }));
        if (album && oids.size() > 1)
            rows.push_back(pItem("Group alternate versions", "", [this, os] { m_ipc.call("versionsGroup", Json{{"oids", os}}); }));
        if (album && oids.size() == 1) {
            rows.push_back(pHead("Identify album"));
            addWrapped(rows, "Search Roon's database to find a better match for This album.", true);
            rows.push_back(pItem("Identify album", "", [this, oids] { openIdentify(oids[0]); }));
            rows.push_back(pHead("Missing or extra tracks"));
            addWrapped(rows, "It's possible that some tracks were separated from This album during identification. Don't worry, you can easily find those tracks and group them all together.", true);
            rows.push_back(pItem("Group tracks", "", [this, os] { openAlbumizer(Json{{"albums", os}}); }));
        } else if (album) {
            rows.push_back(pHead("Merge albums"));
            addWrapped(rows, "Merges the selected albums into one new album.", true);
            rows.push_back(pItem("Merge albums", "", [this, os, oids] {
                if (oids.size() > 150)
                    showMessage("Warning: Please try this action with 150 or fewer albums at a time.", 6000);
                else
                    openAlbumizer(Json{{"albums", os}});
            }));
        } else {
            rows.push_back(pHead(oids.size() == 1 ? "Group track" : "Group tracks"));
            addWrapped(rows, "Opens the track grouping editor, where you can confirm the track list and create a new album.", true);
            rows.push_back(pItem(oids.size() == 1 ? "Group track" : "Group tracks", "", [this, os] { openAlbumizer(Json{{"tracks", os}}); }));
        }
        rows.push_back(pHead("Delete"));
        rows.push_back(pItem(std::string("Delete ") + one + "s", "", [this, kind, os, oids] {
            if (oids.size() == 1)
                m_ipc.call("previewDelete", Json{{"kind", kind}, {"oid", oids[0]}});
            else
                m_ipc.call("previewDelete", Json{{"kind", kind}, {"oids", os}});
        }));
    }, "Enter: choose   Esc: back");
}

// --- playlist and tag editors ------------------------------------------------------------------------------------------------

void App::openPlaylistEditor(const std::string &oid)
{
    m_ipc.call("playlistExtras", Json{{"oid", oid}});
    pushPanel("Edit playlist", [this, oid](std::vector<PRow> &rows) {
        const Json &px = m_store.prop("playlistExtras");
        const Json &pi = m_store.prop("playlistInfo");
        rows.push_back(pHead(s(pi, "title")));
        if (jbool(px, "readOnly")) {
            if (!s(px, "readOnlyNote").empty())
                addWrapped(rows, jstr(px, "readOnlyNote"), true);
            rows.push_back(pItem("Save a local copy", "", [this, oid] { m_ipc.call("clonePlaylistToLocal", Json{{"oid", oid}}); }));
        } else {
            rows.push_back(pField("Rename playlist", s(pi, "title"), [this, oid, t = jstr(pi, "title")] {
                openPrompt("Rename playlist", t, [this, oid](const std::string &n) { m_ipc.call("renamePlaylist", Json{{"oid", oid}, {"name", base::trimmed(n)}}); });
            }));
            if (feature("playlistTools"))
                rows.push_back(pItem("Owner", "", [this, oid] {
                std::vector<MenuItem> items;
                items.push_back({"Shared (visible to all profiles)", 0, [this, oid] { m_ipc.call("setPlaylistOwner", Json{{"oid", oid}, {"profileOid", ""}}); }});
                for (const auto &p : m_store.prop("profiles")) {
                    const std::string po = jstr(p, "oid").empty() ? jstr(p, "id") : jstr(p, "oid");
                    items.push_back({sanitize(jstr(p, "name")), 0, [this, oid, po] { m_ipc.call("setPlaylistOwner", Json{{"oid", oid}, {"profileOid", po}}); }});
                }
                openMenu("Owner", std::move(items));
            }));
            if (jbool(px, "supportsCover") && feature("playlistTools")) {
                rows.push_back(pItem(jbool(px, "hasCustomCover") ? "Change image" : "Add image", "", [this, oid] {
                    openPrompt("Image file (PNG or JPEG)", "", [this, oid](const std::string &p) { m_ipc.call("playlistCover", Json{{"oid", oid}, {"path", base::trimmed(p)}}); });
                }));
                if (jbool(px, "hasCustomCover"))
                    rows.push_back(pItem("Remove image", "", [this, oid] { m_ipc.call("playlistCover", Json{{"oid", oid}, {"remove", true}}); }));
                if (!s(px, "coverError").empty()) {
                    rows.push_back(pText(s(px, "coverError")));
                    rows.back().err = true;
                }
            }
            rows.push_back(pItem("Move…", "", [this, oid] {
                std::vector<MenuItem> items;
                items.push_back({"Top level", 0, [this, oid] { m_ipc.call("movePlaylist", Json{{"oid", oid}, {"folderId", ""}}); }});
                for (const auto &f : m_store.prop("playlistFolders"))
                    if (jbool(f, "custom") || jbool(f, "isRoonFolder")) {
                        const std::string fid = jstr(f, "id");
                        items.push_back({sanitize(jstr(f, "name")), 0, [this, oid, fid] { m_ipc.call("movePlaylist", Json{{"oid", oid}, {"folderId", fid}}); }});
                    }
                openMenu("Move playlist to", std::move(items));
            }));
        }
        rows.push_back(pItem("Delete playlist", "", [this, oid] {
            confirm("Delete playlist? (y/n)", [this, oid] {
                m_ipc.call("deletePlaylist", Json{{"oid", oid}});
                closePanels();
            });
        }));
    }, "Enter: change   Esc: close");
}

void App::openTagEditor(const std::string &oid)
{
    pushPanel("Edit tag", [this, oid](std::vector<PRow> &rows) {
        const Json &ti = m_store.prop("tagInfo");
        rows.push_back(pField("Rename tag", s(ti, "name"), [this, oid, n = jstr(ti, "name")] {
            openPrompt("Rename tag", n, [this, oid](const std::string &v) { m_ipc.call("renameTag", Json{{"oid", oid}, {"name", base::trimmed(v)}}); });
        }));
        if (feature("playlistTools"))
            rows.push_back(pItem("Owner", jbool(ti, "shared") ? "Shared" : s(ti, "ownerName"), [this, oid] {
            std::vector<MenuItem> items;
            items.push_back({"Shared (visible to all profiles)", 0, [this, oid] { m_ipc.call("setTagOwner", Json{{"oid", oid}, {"profileOid", ""}}); }});
            for (const auto &p : m_store.prop("profiles")) {
                const std::string po = jstr(p, "oid").empty() ? jstr(p, "id") : jstr(p, "oid");
                items.push_back({sanitize(jstr(p, "name")), 0, [this, oid, po] { m_ipc.call("setTagOwner", Json{{"oid", oid}, {"profileOid", po}}); }});
            }
            openMenu("Owner", std::move(items));
        }));
        rows.push_back(pItem("Delete tag", "", [this, oid] {
            confirm("Delete the tag? (y/n)", [this, oid] {
                m_ipc.call("deleteTag", Json{{"oid", oid}});
                closePanels();
            });
        }));
    }, "Enter: change   Esc: close");
}

// --- history editor ---------------------------------------------------------------------------------------------------------------

void App::openHistoryEditor(const std::vector<std::string> &plays)
{
    Json ps = Json::array();
    for (const auto &p : plays)
        ps.push_back(p);
    pushPanel("History editor", [this, ps](std::vector<PRow> &rows) {
        rows.push_back(pHead(ps.size() == 1 ? "Editing 1 play" : "Editing " + std::to_string(ps.size()) + " plays"));
        rows.push_back(pItem("Move plays to another profile", "Move plays", [this, ps] {
            std::vector<MenuItem> items;
            for (const auto &p : m_store.prop("profiles")) {
                const std::string po = jstr(p, "oid").empty() ? jstr(p, "id") : jstr(p, "oid");
                items.push_back({sanitize(jstr(p, "name")), 0, [this, ps, po] {
                                     m_ipc.call("historyMove", Json{{"plays", ps}, {"profile", po}});
                                     showMessage(ps.size() == 1 ? "Moved 1 play" : "Moved " + std::to_string(ps.size()) + " plays", 3000);
                                     popPanel();
                                 }});
            }
            openMenu(ps.size() == 1 ? "Move 1 play" : "Move " + std::to_string(ps.size()) + " plays", std::move(items));
        }));
        rows.push_back(pItem("Remove plays from your history", "Delete plays", [this, ps] {
            confirm("Delete history: are you sure you want to remove " + std::string(ps.size() == 1 ? "1 item" : std::to_string(ps.size()) + " items") + " from your play history? (y/n)", [this, ps] {
                m_ipc.call("historyDelete", Json{{"plays", ps}});
                clearMarks();
                popPanel();
            });
        }));
    }, "Enter: choose   Esc: back");
}

} // namespace loom::tui
