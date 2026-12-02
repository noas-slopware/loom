// The metadata wizard (album Options: "Identify album") and "Identify disc". loomd holds the session
// (prop `identify`); this renders its three phases (autofind, search, reorder) and sends the identify* commands.
#include "App.h"

#include "base/Strings.h"

namespace loom::tui {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::sanitize;

namespace {
std::string albumLine(const Json &a)
{
    std::string s = sanitize(jstr(a, "title"));
    if (!jstr(a, "performedBy").empty())
        s += " - " + sanitize(jstr(a, "performedBy"));
    return s;
}

std::string mmss(double v)
{
    const int sec = int(v);
    char b[24];
    snprintf(b, sizeof b, "%d:%02d", sec / 60, sec % 60);
    return b;
}

std::string cellText(const Json &v)
{
    if (v.is_null())
        return "";
    return v.is_string() ? sanitize(v.get<std::string>()) : sanitize(v.dump());
}
} // namespace

void App::openIdentify(const std::string &albumOid)
{
    auto chosen = std::make_shared<std::string>();
    auto phase = std::make_shared<std::string>();
    m_identifyDepth = m_panels.size() + 1;
    m_ipc.call("identifyStart", Json{{"oid", albumOid}});
    pushPanel("Identify album", [this, albumOid, chosen, phase](std::vector<PRow> &rows) {
        const Json &p = m_store.prop("identify");
        const std::string mode = jstr(p, "mode");
        if (*phase != mode) {   // a new page of the wizard starts at its top
            *phase = mode;
            m_panels.back()->st = ListState{};
        }
        if (!p.is_object() || mode.empty() || mode == "disc" || jstr(jget(p, "album"), "oid") != albumOid) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        const std::string status = jstr(p, "status"), error = sanitize(jstr(p, "error"));
        const Json &list = jget(p, "list");
        const bool matched = jget(p, "sourceAlbumIds").is_array() && !jget(p, "sourceAlbumIds").empty();
        auto pickList = [&](const Json &l) {
            for (const auto &a : l) {
                const std::string oid = jstr(a, "oid");
                std::string line = albumLine(a);
                PRow r = pToggle(line, *chosen == oid, [chosen, oid] { *chosen = oid; });
                r.right = jint(a, "year") ? std::to_string(jint(a, "year")) : "";
                rows.push_back(r);
            }
        };
        auto next = [&] {
            PRow n = pItem("Next", "", [this, chosen] { m_ipc.call("identifyChoose", Json{{"oid", *chosen}}); });
            n.enabled = !chosen->empty();
            rows.push_back(n);
        };
        if (mode == "autofind") {
            if (status == "InProgress" && !list.is_array() && error.empty()) {
                rows.push_back(pHead("Automatically detecting your album"));
                return;
            }
            if (!error.empty()) {
                rows.push_back(pText("Error while trying to detect your album: " + error));
                rows.back().err = true;
            }
            if (list.is_array() && !list.empty()) {
                rows.push_back(pHead("Please check if your album is below. If so, select it to continue."));
                pickList(list);
                next();
            }
            rows.push_back(pItem("Manually search for album", "", [this, p] { m_ipc.call("identifySearch", Json{{"album", jstr(p, "albumHint")}, {"artist", jstr(p, "artistHint")}}); }));
            if (matched)
                rows.push_back(pItem("Use basic File information", "", [this] { m_ipc.call("identifyRevertToTags"); }));
        } else if (mode == "search") {
            rows.push_back(pHead("Manually search for your album"));
            rows.push_back(pText("Give us some clues to help find your album.", true));
            rows.push_back(pField("Artist", sanitize(jstr(p, "artistHint")), [this, p] {
                openPrompt("Artist", jstr(p, "artistHint"), [this, p](const std::string &t) { m_ipc.call("identifySearch", Json{{"album", jstr(p, "albumHint")}, {"artist", base::trimmed(t)}}); });
            }));
            rows.push_back(pField("Album", sanitize(jstr(p, "albumHint")), [this, p] {
                openPrompt("Album", jstr(p, "albumHint"), [this, p](const std::string &t) { m_ipc.call("identifySearch", Json{{"album", base::trimmed(t)}, {"artist", jstr(p, "artistHint")}}); });
            }));
            const bool tags = jbool(p, "useFileTags");
            rows.push_back(pToggle("Use file tag info", tags, [this, tags] { m_ipc.call("identifyUseFileTags", Json{{"on", !tags}}); }));
            rows.push_back(pItem("Search", "", [this, p] { m_ipc.call("identifySearch", Json{{"album", jstr(p, "albumHint")}, {"artist", jstr(p, "artistHint")}}); }));
            if (status == "InProgress" && jstr(p, "searchStatus") == "Good")
                rows.push_back(pText("Searching…", true));
            if (!error.empty()) {
                rows.push_back(pText(error));
                rows.back().err = true;
            }
            if (list.is_array() && !list.empty()) {
                rows.push_back(pHead("Artist - Album / Release year"));
                pickList(list);
                next();
            }
            if (jbool(p, "hasAutoFind"))
                rows.push_back(pItem("Back", "", [this] { m_ipc.call("identifyBack"); }));
            if (matched)
                rows.push_back(pItem("Use basic File information", "", [this] { m_ipc.call("identifyRevertToTags"); }));
        } else {   // reorder
            const Json &eds = jget(p, "editions");
            if (!eds.is_array() || eds.empty()) {
                if (status == "InProgress") {
                    rows.push_back(pText("Loading…", true));
                } else {
                    rows.push_back(pText(error.empty() ? "No results found." : error));
                    rows.back().err = true;
                }
                rows.push_back(pItem("Back", "", [this] { m_ipc.call("identifyBack"); }));
                return;
            }
            const int sel = jint(p, "selected"), n = int(eds.size());
            const Json &ed = eds[size_t(std::min(std::max(sel, 0), n - 1))];
            rows.push_back(pHead(sanitize(jstr(p, "header"))));
            rows.push_back(pText(sanitize(jstr(ed, "releaseTitle")) + (jstr(ed, "performedBy").empty() ? "" : " - " + sanitize(jstr(ed, "performedBy")))));
            std::string sub;
            for (const char *k : {"releaseDate", "labels", "format"})
                if (!cellText(jget(ed, k)).empty())
                    sub += (sub.empty() ? "" : "  ") + cellText(jget(ed, k));
            if (!sub.empty())
                rows.push_back(pText(sub, true));
            if (n > 1) {
                rows.push_back(pText(std::to_string(sel + 1) + " of " + std::to_string(n), true));
                if (sel > 0)
                    rows.push_back(pItem("Previous edition", "", [this, sel] { m_ipc.call("identifyEdition", Json{{"index", sel - 1}}); }));
                if (sel + 1 < n)
                    rows.push_back(pItem("Next edition", "", [this, sel] { m_ipc.call("identifyEdition", Json{{"index", sel + 1}}); }));
            }
            rows.push_back(pHead("Let's make sure everything is in order"));
            rows.push_back(pText("Match your files with the correct metadata track", true));
            const Json &rs = jget(p, "rows");
            const int count = int(rs.size());
            for (int i = 0; i < count; ++i) {
                const Json &r = rs[size_t(i)];
                const Json &track = jget(r, "track"), &file = jget(r, "file"), &edit = jget(r, "editable");
                std::string left;
                if (track.is_object())
                    left = cellText(jget(track, "mediaNumber")) + "-" + cellText(jget(track, "trackNumber")) + " " + sanitize(jstr(track, "title"));
                else
                    left = (cellText(jget(edit, "mediaNumber")).empty() ? "?" : cellText(jget(edit, "mediaNumber"))) + "-" + (cellText(jget(edit, "trackNumber")).empty() ? "?" : cellText(jget(edit, "trackNumber"))) + " "
                           + (jstr(edit, "title").empty() ? "Untitled" : sanitize(jstr(edit, "title")));
                const std::string right = file.is_object() ? sanitize(jstr(file, "filename")) + "  " + mmss(base::jdouble(file, "length")) : "No matching file.";
                PRow row = pItem(left, right, [this, i, count, track, edit, file] {
                    std::vector<MenuItem> items;
                    items.push_back({"Move file up", 'u', [this, i] { m_ipc.call("identifyMoveFile", Json{{"from", i}, {"to", i - 1}}); }, file.is_object() && i > 0});
                    items.push_back({"Move file down", 'd', [this, i, count] { m_ipc.call("identifyMoveFile", Json{{"from", i}, {"to", i + 1}}); }, file.is_object() && i + 1 < count});
                    if (!track.is_object())
                        items.push_back({"Edit row…", 'e', [this, i, edit] {
                            openPrompt("Disc", cellText(jget(edit, "mediaNumber")), [this, i, edit](const std::string &d) {
                                openPrompt("Track", cellText(jget(edit, "trackNumber")), [this, i, edit, d](const std::string &t) {
                                    openPrompt("Title", sanitize(jstr(edit, "title")), [this, i, d, t](const std::string &title) {
                                        Json a = Json{{"row", i}, {"title", base::trimmed(title)}};
                                        if (auto v = base::parseInt32(base::trimmed(d)))
                                            a["mediaNumber"] = *v;
                                        if (auto v = base::parseInt32(base::trimmed(t)))
                                            a["trackNumber"] = *v;
                                        m_ipc.call("identifyEditRow", a);
                                    });
                                });
                            });
                        }});
                    if (file.is_object())
                        items.push_back({"File information", 'f', [this, file] { showMessage(sanitize(jstr(file, "path").empty() ? jstr(file, "filename") : jstr(file, "path")), 12000); }});
                    openMenu("Match files", std::move(items));
                });
                row.err = jbool(r, "badLength");
                rows.push_back(row);
            }
            addWrapped(rows, "If you have files on the right side that don't match with anything on the left side, adding a row can help you fix up the album.", true);
            rows.push_back(pItem("Add row", "", [this] { m_ipc.call("identifyAddRow"); }));
            if (!jstr(p, "mismatchText").empty()) {
                addWrapped(rows, jstr(p, "mismatchText"));
                rows.back().err = true;
            }
            if (!error.empty()) {
                rows.push_back(pText(error));
                rows.back().err = true;
            }
            PRow save = pItem("Save", jbool(p, "saving") ? "Saving…" : "", [this] { m_ipc.call("identifySave"); });
            save.enabled = !jbool(p, "saving");
            rows.push_back(save);
            rows.push_back(pItem("None of these look right", "", [this] { m_ipc.call("identifyBack"); }));
        }
    }, "Enter: choose   Esc: close", [this] {
        m_identifyDepth = 0;
        m_ipc.call("identifyClear");
    });
}

void App::openDiscIdentify(const std::string &albumOid, int media, int count)
{
    m_identifyDepth = m_panels.size() + 1;
    m_ipc.call("discIdentifyStart", Json{{"mediaNumber", media}});
    auto choose = [this, albumOid, media](const std::string &linkId, bool isSet) {
        Json disc{{"mediaNumber", media}, {"link", isSet ? "deny" : "identify"}};
        if (!isSet)
            disc["memberAlbumId"] = linkId;
        m_ipc.call("editSave", Json{{"kind", "album"}, {"oid", albumOid}, {"fields", Json::object()}, {"discs", Json::array({disc})}});
        popPanel();
    };
    pushPanel("Identify disc " + std::to_string(media) + " of " + std::to_string(count), [this, media, choose](std::vector<PRow> &rows) {
        const Json &p = m_store.prop("identify");
        if (jstr(p, "mode") != "disc" || jint(p, "mediaNumber") != media) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        addWrapped(rows, jstr(p, "text"));
        addWrapped(rows, "Fills in this disc's title, year and artwork from the album you pick.", true);
        auto search = [this](const std::string &album, const std::string &artist) { m_ipc.call("discIdentifySearch", Json{{"album", album}, {"artist", artist}}); };
        rows.push_back(pField("Artist", sanitize(jstr(p, "artistHint")), [this, p, search] {
            openPrompt("Artist", jstr(p, "artistHint"), [p, search](const std::string &t) { search(jstr(p, "albumHint"), base::trimmed(t)); });
        }));
        rows.push_back(pField("Album", sanitize(jstr(p, "albumHint")), [this, p, search] {
            openPrompt("Album", jstr(p, "albumHint"), [p, search](const std::string &t) { search(base::trimmed(t), jstr(p, "artistHint")); });
        }));
        const bool tags = jbool(p, "useFileTags");
        rows.push_back(pToggle("Use file tag info", tags, [this, tags] { m_ipc.call("discIdentifyUseFileTags", Json{{"on", !tags}}); }));
        const bool results = jbool(p, "showingResults");
        if (results)
            rows.push_back(pItem("Back to suggestions", "", [this] { m_ipc.call("discIdentifyBack"); }));
        const std::string phase = results ? jstr(p, "searchPhase") : jstr(p, "phase");
        if (phase == "Loading" || phase.empty()) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        rows.push_back(pHead(results ? "Search results" : "Suggested from this disc's track layout"));
        std::string note;
        if (results) {
            note = jstr(p, "error");
            if (note == "No albums found. Try fewer words.")
                note += " Search by artist and album above, or leave the disc as \"Disc " + std::to_string(media) + "\".";
        } else if (phase == "Failed") {
            note = "Couldn't look up suggestions";
        } else if (jbool(p, "noSuggestions")) {
            note = "No albums match this disc's track layout";
        }
        if (!note.empty()) {
            if (note.back() != '.' && note.back() != '!' && note.back() != '?')
                note += ".";
            rows.push_back(pText(sanitize(note), true));
        }
        for (const auto &a : jget(p, results ? "results" : "suggestions")) {
            if (jbool(a, "isSet")) {
                rows.push_back(pItem(sanitize(jstr(jget(p, "album"), "title")), "", [choose] { choose("", true); }));
                addWrapped(rows, "This is the set you are editing. Choosing it leaves the disc as \"Disc " + std::to_string(media) + "\".", true, 2);
                continue;
            }
            const std::string link = jstr(a, "linkId");
            PRow r = pItem(albumLine(a), jint(a, "year") ? std::to_string(jint(a, "year")) : "", [choose, link] { choose(link, false); });
            r.enabled = !jbool(a, "linkedElsewhere");
            rows.push_back(r);
            if (jbool(a, "linkedElsewhere"))
                rows.push_back(pText("  Already linked to another disc in this set.", true));
        }
        rows.push_back(pItem("Edit manually instead", "", [this] { popPanel(); }));
    }, "Enter: choose   Esc: cancel", [this] {
        m_identifyDepth = 0;
        m_ipc.call("identifyClear");
    });
}

} // namespace loom::tui
