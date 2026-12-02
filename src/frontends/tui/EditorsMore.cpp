// More editors: the album's disc list and disc editor (box sets), the genre editor with its parent genre picker,
// and the "many" mode of the multi editor (1000 or more items: only the metadata preferences and Options).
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
std::string unitText(const Json &d, const char *k)
{
    const Json &u = jget(d, k);
    const Json &v = u.is_object() ? jget(u, "value") : u;
    return v.is_string() ? sanitize(v.get<std::string>()) : v.is_number() ? std::to_string(v.get<int64_t>()) : std::string();
}

std::string mmss(int sec)
{
    char b[24];
    snprintf(b, sizeof b, "%d:%02d", sec / 60, sec % 60);
    return b;
}
} // namespace

// ED-125: the album editor's "Disc metadata" row opens this list; each disc opens its editor (ED-126).
void App::openDiscList(const std::string &oid)
{
    auto filter = std::make_shared<std::string>();
    pushPanel("Discs", [this, oid, filter](std::vector<PRow> &rows) {
        const Json &ei = m_store.prop("editInfo");
        rows.push_back(pHead(sanitize(jstr(jget(ei, "header"), "title")) + (jstr(jget(ei, "header"), "performedBy").empty() ? "" : " · " + sanitize(jstr(jget(ei, "header"), "performedBy")))));
        rows.push_back(pText(sanitize(jstr(ei, "discStatus")), true));
        rows.push_back(pField("Filter", *filter, [this, filter] { openPrompt("Filter", *filter, [filter](const std::string &t) { *filter = base::trimmed(t); }); }));
        const Json &discs = jget(ei, "discs");
        bool perDisc = false;
        for (const auto &d : discs)
            perDisc = perDisc || jbool(d, "identified") || !jstr(d, "title").empty();
        if (!perDisc && discs.is_array() && !discs.empty())
            addWrapped(rows, "Roon has no per-disc details for this set yet. Open a disc to add a title, year or artwork, or to identify it.", true);
        const int count = int(discs.size());
        int shown = 0;
        const std::string q = base::toLowerAscii(*filter);
        for (const auto &d : discs) {
            const int n = jint(d, "mediaNumber");
            const std::string t = jstr(d, "displayTitle").empty() ? "Disc " + std::to_string(n) : sanitize(jstr(d, "displayTitle"));
            if (!q.empty() && base::toLowerAscii(t).find(q) == std::string::npos)
                continue;
            ++shown;
            const std::string year = jstr(d, "releaseDate").empty() ? "—" : jstr(d, "releaseDate").substr(0, 4);
            const std::string linked = jbool(d, "identified") ? (jstr(d, "memberAlbumTitle").empty() ? "An album in Roon" : sanitize(jstr(d, "memberAlbumTitle"))) : "Not identified";
            rows.push_back(pItem(std::to_string(n) + "  " + t, std::to_string(jint(d, "trackCount")) + " tracks  " + year + "  " + mmss(jint(d, "lengthSeconds")) + "  " + linked,
                                 [this, oid, d, count] { openDiscEditor(oid, d, count); }));
        }
        if (!shown && !q.empty())
            rows.push_back(pText("No discs match \"" + sanitize(*filter) + "\"", true));
        rows.push_back(pItem("Done", "", [this] { popPanel(); }));
    }, "Enter: edit disc   Esc: back");
}

void App::openDiscEditor(const std::string &oid, const Json &disc, int count)
{
    const int n = jint(disc, "mediaNumber");
    const std::string loadedTitle = unitText(disc, "title").empty() ? sanitize(jstr(disc, "title")) : unitText(disc, "title");
    const std::string loadedYear = (unitText(disc, "releaseDate").empty() ? sanitize(jstr(disc, "releaseDate")) : unitText(disc, "releaseDate")).substr(0, 4);
    const std::string artPref = jstr(jget(disc, "artwork"), "preference");
    struct St {
        std::string title, year, art, upload;
        std::set<std::string> revert;
    };
    auto st = std::make_shared<St>();
    st->title = loadedTitle;
    st->year = loadedYear;
    st->art = artPref == "meta" ? "meta" : artPref == "file" ? "file" : artPref == "edit" ? "edit" : "base";
    const std::string loadedArt = st->art;
    pushPanel("Disc " + std::to_string(n), [this, oid, n, count, disc, st, loadedTitle, loadedYear, loadedArt](std::vector<PRow> &rows) {
        const bool identified = jbool(disc, "identified");
        if (identified) {
            rows.push_back(pField("Identified as", jstr(disc, "memberAlbumTitle").empty() ? "An album in Roon" : sanitize(jstr(disc, "memberAlbumTitle")), nullptr));
        } else {
            rows.push_back(pField("Not identified", "", nullptr));
            rows.push_back(pText("Match this disc to an album to fill in title, year and artwork.", true));
        }
        rows.push_back(pItem("Identify disc…", "", [this, oid, n, count] { openDiscIdentify(oid, n, count); }));
        rows.push_back(pHead("Or edit manually"));
        rows.push_back(pField("Disc title", st->title, [this, st] { openPrompt("Disc title", st->title, [st](const std::string &t) { st->title = base::trimmed(t); }); }));
        rows.push_back(pField("Release date", st->year, [this, st] { openPrompt("Release date (year)", st->year, [st](const std::string &t) { st->year = base::trimmed(t); }); }));
        static const std::vector<std::pair<std::string, std::string>> arts = {{"Prefer best", "base"}, {"Prefer Roon", "meta"}, {"Prefer file", "file"}, {"Edit", "edit"}};
        std::string artLabel;
        for (const auto &a : arts)
            if (a.second == st->art)
                artLabel = a.first;
        rows.push_back(pField("Disc artwork", artLabel + (st->upload.empty() ? "" : "  (" + sanitize(st->upload) + ")"), [this, st] {
            std::vector<MenuItem> items;
            for (const auto &a : arts)
                items.push_back({a.first, 0, [st, v = a.second] { st->art = v; }});
            items.push_back({"Add image…", 'a', [this, st] {
                openPrompt("Image file (PNG or JPEG)", st->upload, [st](const std::string &p) {
                    st->upload = base::trimmed(p);
                    st->art = "edit";
                });
            }});
            openMenu("Disc artwork", std::move(items));
        }));
        rows.push_back(pHead("Revert edits..."));
        if (identified && !jstr(disc, "memberAlbumTitle").empty())
            addWrapped(rows, "Reverting the title also removes the link to " + jstr(disc, "memberAlbumTitle") + ", and the year and artwork that came from it.", true);
        for (const char *k : {"Title", "Year", "Artwork"}) {
            const std::string key = k;
            rows.push_back(pToggle(k, st->revert.count(key) > 0, [st, key] {
                if (!st->revert.erase(key))
                    st->revert.insert(key);
            }));
        }
        rows.push_back(pItem("Save", "", [this, oid, n, st, loadedTitle, loadedYear, loadedArt] {
            Json de{{"mediaNumber", n}};
            if (st->revert.count("Title"))
                de["title"] = Json{{"pref", "meta"}}, de["link"] = "revert";
            else if (st->title != loadedTitle)
                de["title"] = Json{{"pref", "edit"}, {"value", st->title}};
            if (st->revert.count("Year"))
                de["releaseDate"] = Json{{"pref", "meta"}};
            else if (st->year != loadedYear)
                de["releaseDate"] = Json{{"pref", "edit"}, {"value", st->year}};
            if (st->revert.count("Artwork"))
                de["artwork"] = Json{{"pref", "base"}};
            else if (!st->upload.empty())
                de["artwork"] = Json{{"pref", "edit"}, {"upload", Json{{"path", st->upload}}}};
            else if (st->art != loadedArt)
                de["artwork"] = Json{{"pref", st->art}};
            m_ipc.call("editSave", Json{{"kind", "album"}, {"oid", oid}, {"fields", Json::object()}, {"discs", Json::array({de})}});
            popPanel();
        }));
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
    }, "Enter: change   Esc: back");
}

// ED-114: Roon's genre tree with its filter; fn(oid, name), oid "" for "Make top-level genre".
void App::openParentGenrePicker(const std::string &self, std::function<void(const std::string &, const std::string &)> fn)
{
    auto filter = std::make_shared<std::string>();
    m_ipc.call("editPicker", Json{{"kind", "genres"}, {"filter", ""}});
    pushPanel("Parent genre", [this, self, fn, filter](std::vector<PRow> &rows) {
        const Json &p = m_store.prop("editPicker");
        rows.push_back(pHead("Filter Roon genres"));
        rows.push_back(pField("Genre", *filter, [this, filter] {
            openPrompt("Filter Roon genres", *filter, [this, filter](const std::string &t) {
                *filter = base::trimmed(t);
                m_ipc.call("editPicker", Json{{"kind", "genres"}, {"filter", *filter}});
            });
        }));
        rows.push_back(pItem("Make top-level genre", "", [this, fn] {
            popPanel();
            fn("", "");
        }));
        if (jstr(p, "kind") != "genres" || jbool(p, "loading")) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        const Json &items = jget(p, "items");
        std::map<std::string, std::string> parents, names;
        for (const auto &it : items) {
            parents[jstr(it, "oid")] = jstr(it, "parent");
            names[jstr(it, "oid")] = jstr(it, "name");
        }
        for (const auto &it : items) {
            const std::string oid = jstr(it, "oid"), name = sanitize(jstr(it, "name"));
            rows.push_back(pItem(std::string(size_t(std::min(jint(it, "level"), 6)) * 2, ' ') + name, "", [this, oid, name, self, fn, parents, names]() mutable {
                for (std::string at = oid; !at.empty(); at = parents[at])
                    if (names[at] == self) {
                        showMessage("Error: A genre's parent can not be set to itself or one of its subgenres.", 6000);
                        return;
                    }
                popPanel();
                fn(oid, name);
            }));
        }
    }, "Enter: choose   Esc: back", [this] { m_ipc.call("editPickerClear"); });
}

// ED-113: "Genres editor": parent genre (Prefer Roon / Edit + Choose genre) and description.
void App::openGenreEditor(const std::string &oid, const std::string &name)
{
    struct St {
        bool parentCustom = false, descCustom = false, init = false;
        std::string parentOid, parentName, desc;
    };
    auto st = std::make_shared<St>();
    m_ipc.call("loadGenreEdit", name.empty() ? Json{{"oid", oid}} : Json{{"name", name}});
    pushPanel("Genres editor", [this, st](std::vector<PRow> &rows) {
        const Json &g = m_store.prop("genreEdit");
        if (jbool(g, "failed")) {
            rows.push_back(pText("Roon didn't send the editor for this genre."));
            rows.back().err = true;
            return;
        }
        if (!g.is_object() || g.empty() || jbool(g, "loading") || !g.contains("parentCustom")) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        if (!st->init) {
            st->init = true;
            st->parentCustom = jbool(g, "parentCustom");
            st->parentOid = jstr(g, "parentEditOid") == "0" ? "" : jstr(g, "parentEditOid");
            st->parentName = sanitize(jstr(g, "parentEdit"));
            st->descCustom = jbool(g, "descriptionCustom");
            st->desc = jstr(g, "descriptionEdit");
        }
        rows.push_back(pHead(sanitize(jstr(g, "name"))));
        rows.push_back(pHead("Parent genre"));
        const std::string shown = st->parentCustom ? st->parentName : sanitize(jstr(g, "parentMeta"));
        rows.push_back(pField("Parent genre", shown.empty() ? "Top-level genre" : shown, nullptr));
        rows.push_back(pToggle("Edit (otherwise Prefer Roon?)", st->parentCustom, [st] { st->parentCustom = !st->parentCustom; }));
        if (st->parentCustom)
            rows.push_back(pItem("Choose genre", "", [this, st, g] {
                openParentGenrePicker(jstr(g, "name"), [st](const std::string &o, const std::string &n) {
                    st->parentOid = o;
                    st->parentName = n;
                });
            }));
        rows.push_back(pHead("Description"));
        std::string text = st->descCustom ? sanitize(st->desc) : sanitize(jstr(g, "descriptionMeta"));
        if (text.size() > 160)
            text = text.substr(0, 160) + " (...)";
        if (text.empty())
            text = "No value";
        addWrapped(rows, text, text == "No value");
        rows.push_back(pToggle("Edit (otherwise Prefer Roon?)", st->descCustom, [st] { st->descCustom = !st->descCustom; }));
        rows.push_back(pItem("Copy", "", [this, st, g] {
            copyText(st->descCustom ? st->desc : jstr(g, "descriptionMeta"));
            showMessage("Copied to clipboard");
        }));
        if (st->descCustom)
            rows.push_back(pItem("Edit description", "", [this, st] { openPrompt("Description", st->desc, [st](const std::string &t) { st->desc = t; }); }));
        rows.push_back(pItem("Save", "", [this, st] {
            m_ipc.call("saveGenreEdit", Json{{"parentCustom", st->parentCustom}, {"parentOid", st->parentOid}, {"descriptionCustom", st->descCustom}, {"description", st->desc}});
            popPanel();
        }));
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
    }, "Enter: change   Esc: back");
}

// ED-107: 1000 or more items: only "Metadata preference" and Options (Roon opens straight on Options).
void App::openManyEditor(const std::string &kind, const std::vector<std::string> &oids)
{
    Json os = Json::array();
    for (const auto &o : oids)
        os.push_back(o);
    auto prefs = std::make_shared<Json>(Json::object());
    pushPanel(kind == "album" ? "Edit albums" : "Edit tracks", [this, kind, oids, os, prefs](std::vector<PRow> &rows) {
        const Json &ei = m_store.prop("editInfo");
        rows.push_back(pHead(sanitize(jstr(jget(ei, "header"), "title"))));
        rows.push_back(pItem("Options", "", [this, kind, oids] { openEditorOptions(kind, oids); }));
        rows.push_back(pHead("Metadata preference"));
        addWrapped(rows, "Set preference for all of them: Prefer Roon or Prefer file.", true);
        static const std::vector<std::pair<std::string, std::string>> trackKeys = {{"title", "Title"}, {"mediaNumber", "Media number"}, {"trackNumber", "Track number"}, {"live", "Live"},
                                                                                   {"performanceLocation", "Recording location"}, {"performanceStartDate", "Recording start date"}, {"performanceEndDate", "Recording end date"}};
        static const std::vector<std::pair<std::string, std::string>> albumKeys = {{"title", "Title"}, {"performedBy", "Album artist"}, {"originalReleaseDate", "Original release date"}, {"releaseDate", "Release date"},
                                                                                   {"compilation", "Compilation"}, {"labels", "Labels"}, {"country", "Release country"}, {"productCode", "Product code"}, {"catalogNumber", "Catalog number"}};
        for (const auto &[key, label] : kind == "album" ? albumKeys : trackKeys) {
            const std::string k = key;
            const std::string cur = prefs->contains(k) ? (*prefs)[k].get<std::string>() : "";
            rows.push_back(pField(label, cur == "meta" ? "Prefer Roon" : cur == "file" ? "Prefer file" : "unchanged", [this, k, label, prefs] {
                openMenu("Set preference for " + label, {{"Prefer Roon", 0, [prefs, k] { (*prefs)[k] = "meta"; }}, {"Prefer file", 0, [prefs, k] { (*prefs)[k] = "file"; }},
                                                         {"Leave as it is", 0, [prefs, k] { prefs->erase(k); }}});
            }));
        }
        PRow save = pItem("Save", prefs->empty() ? "" : std::to_string(prefs->size()) + " changes", [this, kind, os, prefs] {
            m_ipc.call("editSave", Json{{"kind", kind}, {"oids", os}, {"fields", Json::object()}, {"prefs", *prefs}});
            m_ipc.call("editClear");
            popPanel();
        });
        save.enabled = !prefs->empty();
        rows.push_back(save);
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
    }, "Enter: change   Esc: back", [this] { m_ipc.call("editClear"); });
}

// DT-86: Roon's artist picker: Filter, the matching performers (`artistPicker {filter}`), "Create artist".
void App::openArtistPicker(const std::string &title, std::function<void(const Json &)> chosen)
{
    auto filter = std::make_shared<std::string>();
    m_ipc.call("artistPicker", Json{{"filter", ""}});
    pushPanel(title, [this, filter, chosen](std::vector<PRow> &rows) {
        const Json &p = m_store.prop("artistPicker");
        rows.push_back(pField("Filter", *filter, [this, filter] {
            openPrompt("Filter", *filter, [this, filter](const std::string &t) {
                *filter = base::trimmed(t);
                m_ipc.call("artistPicker", Json{{"filter", *filter}});
            });
        }));
        rows.push_back(pItem("Create artist…", "", [this, chosen] {
            openPrompt("Name of the new artist", "", [this, chosen](const std::string &n) {
                const std::string name = base::trimmed(n);
                if (name.empty()) {
                    showMessage("Invalid artist name");
                    return;
                }
                popPanel();
                chosen(Json{{"name", name}});
            });
        }));
        const Json &list = jget(p, "rows");
        if (!list.is_array() || list.empty()) {
            rows.push_back(pText(jbool(p, "loading") ? "Loading…" : filter->empty() ? "Type a name to find an artist." : "No artists found.", true));
            return;
        }
        for (const auto &r : list) {
            const Json perf{{"oid", jstr(r, "oid")}, {"id", jstr(r, "key")}, {"name", jstr(r, "name")}};
            rows.push_back(pItem(sanitize(jstr(r, "name")), sanitize(jstr(r, "subtitle")), [this, chosen, perf] {
                popPanel();
                chosen(perf);
            }));
        }
    }, "Enter: choose   Esc: back", [this] { m_ipc.call("artistPickerClear"); });
}

// Roon's role picker: "Choose role", a filter, or a role of your own.
void App::openRolePicker(std::function<void(const std::string &)> chosen)
{
    auto filter = std::make_shared<std::string>();
    m_ipc.call("editPicker", Json{{"kind", "roles"}, {"filter", ""}});
    pushPanel("Choose role", [this, filter, chosen](std::vector<PRow> &rows) {
        const Json &p = m_store.prop("editPicker");
        rows.push_back(pField("Filter", *filter, [this, filter] {
            openPrompt("Filter", *filter, [this, filter](const std::string &t) {
                *filter = base::trimmed(t);
                m_ipc.call("editPicker", Json{{"kind", "roles"}, {"filter", *filter}});
            });
        }));
        if (jstr(p, "kind") != "roles") {
            rows.push_back(pText("Loading…", true));
            return;
        }
        for (const auto &r : jget(p, "items")) {
            const std::string name = jstr(r, "name");
            rows.push_back(pItem(sanitize(name), "", [this, chosen, name] {
                popPanel();
                chosen(name);
            }));
        }
    }, "Enter: choose   Esc: back", [this] { m_ipc.call("editPickerClear"); });
}

} // namespace loom::tui
