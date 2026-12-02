// The track grouping editor (Roon's `win_albumizer`): "Group tracks", "Missing or extra tracks", "Merge albums".
// loomd keeps the session; this renders the `albumizer` prop and only sends the albumizer* commands.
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
Json oidArray(const std::set<std::string> &s)
{
    Json a = Json::array();
    for (const auto &o : s)
        a.push_back(o);
    return a;
}

std::string plural(int n, const char *one, const char *many) { return std::to_string(n) + " " + (n == 1 ? one : many); }

std::string mmss(int sec)
{
    char b[24];
    snprintf(b, sizeof b, "%d:%02d", sec / 60, sec % 60);
    return b;
}

const Json *discNamed(const Json &p, int media)
{
    for (const auto &d : jget(p, "discs"))
        if (jint(d, "mediaNumber") == media)
            return &d;
    return nullptr;
}
} // namespace

struct AzMarks {
    std::set<int> discs;
    std::set<std::string> tracks;
};

// start: {albums: [...]} or {tracks: [...]}
void App::openAlbumizer(const Json &start)
{
    auto marks = std::make_shared<AzMarks>();
    m_ipc.call("albumizerStart", start);
    pushPanel("Edit track grouping", [this, marks](std::vector<PRow> &rows) {
        const Json &p = m_store.prop("albumizer");
        if (jbool(p, "failed")) {
            rows.push_back(pText("Roon couldn't read these tracks.", false));
            rows.back().err = true;
            return;
        }
        if (!p.is_object() || p.empty() || jbool(p, "loading") || !jget(p, "discs").is_array()) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        const int cur = jint(p, "currentDisc");
        if (const Json &c = jget(p, "confirmFixDuplicates"); c.is_object()) {
            rows.push_back(pHead("Organize discs"));
            addWrapped(rows, jstr(c, "text"));
            addWrapped(rows, jstr(c, "text2"), true);
            rows.push_back(pItem(jstr(c, "organize"), "", [this] { m_ipc.call("albumizerOrganize"); }));
            rows.push_back(pItem(jstr(c, "skip"), "", [this, cur] { m_ipc.call("albumizerSelectDisc", Json{{"disc", cur}}); }));
            return;
        }
        if (const Json &c = jget(p, "confirmSave"); c.is_object()) {
            rows.push_back(pHead(sanitize(jstr(c, "title"))));
            addWrapped(rows, jstr(c, "text"));
            rows.push_back(pItem("Yes", "", [this] { m_ipc.call("albumizerSave", Json{{"confirmDuplicates", true}}); }));
            rows.push_back(pItem("No", "", [this, cur] { m_ipc.call("albumizerSelectDisc", Json{{"disc", cur}}); }));
            return;
        }
        // Save and cancel.
        PRow save = pItem(sanitize(jstr(p, "saveLabel")), jbool(p, "saving") ? "Saving…" : "", [this, p] {
            if (const Json &w = jget(p, "renumberWarning"); w.is_object()) {
                std::vector<MenuItem> items;
                items.push_back({sanitize(jstr(w, "title")), 0, nullptr, true, true});
                for (const std::string &l : wrap(jstr(w, "text"), m_screen.cols() - 12))
                    if (!l.empty())
                        items.push_back({l, 0, nullptr, true, true});
                items.push_back({jstr(w, "renumberAndSave").empty() ? "Re-number and save" : jstr(w, "renumberAndSave"), 'r', [this] { m_ipc.call("albumizerSave", Json{{"renumber", true}}); }});
                items.push_back({"Save", 's', [this] { m_ipc.call("albumizerSave"); }});
                items.push_back({"Cancel", 'c', [] {}});
                openMenu("Edit track grouping", std::move(items));
            } else {
                m_ipc.call("albumizerSave");
            }
        });
        save.enabled = !jget(p, "discs").empty() && !jbool(p, "saving");
        rows.push_back(save);
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
        if (!jstr(p, "summary").empty())
            rows.push_back(pText(sanitize(jstr(p, "summary")), true));
        if (!jstr(p, "warning").empty()) {
            rows.push_back(pText(sanitize(jstr(p, "warning"))));
            rows.back().err = true;
        }
        // Discs.
        rows.push_back(pHead("Edit discs"));
        const int discCount = int(jget(p, "discs").size());
        auto removeDiscs = [this, marks](std::set<int> which) {
            const int n = int(which.size());
            confirm(std::string(n == 1 ? "Remove disc?" : "Remove discs?") + " This will remove " + plural(n, "disc", "discs") + " from this album. Are you sure? (y/n)", [this, which, marks] {
                Json d = Json::array();
                for (int x : which)
                    d.push_back(x);
                m_ipc.call("albumizerRemoveDiscs", Json{{"discs", d}});
                marks->discs.clear();
            });
        };
        for (const auto &d : jget(p, "discs")) {
            const int media = jint(d, "mediaNumber");
            std::string right = plural(jint(d, "trackCount"), "track", "tracks") + "  " + mmss(jint(d, "lengthSeconds"));
            std::string mk;
            for (const auto &m : jget(d, "markers"))
                mk += (mk.empty() ? "" : ", ") + sanitize(m.get<std::string>());
            const int idx = int(rows.size());
            (void)idx;
            const bool marked = marks->discs.count(media) > 0;
            PRow r = pItem(std::string(marked ? "[x] " : "    ") + sanitize(jstr(d, "title")) + (mk.empty() ? "" : "   " + mk), right, [this, media] { m_ipc.call("albumizerSelectDisc", Json{{"disc", media}}); },
                           [this, media, marks, p, discCount, removeDiscs] {
                std::vector<MenuItem> items;
                items.push_back({marks->discs.count(media) ? "Unmark disc" : "Mark disc (to merge or delete)", 'm', [marks, media] {
                    if (!marks->discs.erase(media))
                        marks->discs.insert(media);
                }});
                const int pos = [&] {
                    int i = 0;
                    for (const auto &d2 : jget(p, "discs")) {
                        if (jint(d2, "mediaNumber") == media)
                            return i;
                        ++i;
                    }
                    return 0;
                }();
                items.push_back({"Move disc up", 'u', [this, pos] { m_ipc.call("albumizerMoveDisc", Json{{"from", pos}, {"to", pos - 1}}); }, pos > 0});
                items.push_back({"Move disc down", 'd', [this, pos] { m_ipc.call("albumizerMoveDisc", Json{{"from", pos}, {"to", pos + 1}}); }, pos + 1 < discCount});
                items.push_back({"Set disc number…", 'n', [this, media] {
                    openPrompt("Disc number", std::to_string(media), [this, media](const std::string &t) {
                        const int n = base::parseInt32(base::trimmed(t)).value_or(0);
                        if (n > 0)
                            m_ipc.call("albumizerSetDisc", Json{{"disc", media}, {"mediaNumber", n}});
                    });
                }});
                std::set<int> which = marks->discs;
                which.insert(media);
                items.push_back({which.size() > 1 ? "Merge " + std::to_string(which.size()) + " discs…" : "Merge…", 'g', [this, which, p, marks] {
                    int tracks = 0;
                    for (int w : which)
                        if (const Json *dd = discNamed(p, w))
                            tracks += jint(*dd, "trackCount");
                    std::vector<MenuItem> t;
                    t.push_back({plural(tracks, "track", "tracks") + " will be merged into:", 0, nullptr, true, true});
                    for (const auto &d3 : jget(p, "discs")) {
                        const int target = jint(d3, "mediaNumber");
                        Json from = Json::array();
                        for (int w : which)
                            if (w != target)
                                from.push_back(w);
                        t.push_back({sanitize(jstr(d3, "title")), 0, [this, from, target, marks] {
                            m_ipc.call("albumizerMergeDiscs", Json{{"discs", from}, {"to", target}});
                            marks->discs.clear();
                        }, !from.empty()});
                    }
                    openMenu("Merge discs", std::move(t));
                }, discCount > 1});
                items.push_back({"Sort tracks", 's', [this, media] { m_ipc.call("albumizerSortTracks", Json{{"disc", media}}); }});
                items.push_back({which.size() > 1 ? "Remove discs" : "Remove disc", 'x', [removeDiscs, which] { removeDiscs(which); }});
                openMenu("Disc " + std::to_string(media), std::move(items));
            });
            rows.push_back(r);
        }
        if (jbool(p, "canRenumberDiscs"))
            rows.push_back(pItem("Re-number discs", "", [this, discCount] {
                confirm("Re-number discs? This will re-number the discs from 1 to " + std::to_string(discCount) + " according to the current order on the screen. Are you sure? (y/n)",
                        [this] { m_ipc.call("albumizerRenumberDiscs"); });
            }));
        if (jbool(p, "canSortDiscs"))
            rows.push_back(pItem("Sort discs", "", [this] { m_ipc.call("albumizerSortDiscs"); }));
        rows.push_back(pItem("Organize discs", "", [this] { m_ipc.call("albumizerOrganize"); }));
        if (marks->discs.size() > 1)
            rows.push_back(pItem("Delete " + std::to_string(marks->discs.size()) + " marked discs", "", [removeDiscs, marks] { removeDiscs(marks->discs); }));
        if (jbool(p, "supportsFileSearch"))
            rows.push_back(pItem("Find missing tracks", "", [this] { openAlbumizerFind(); }));
        if (jbool(p, "isEdited"))
            rows.push_back(pItem("Revert changes", "", [this, marks] {
                confirm("Revert changes? This will revert all changes made on this screen. (y/n)", [this, marks] {
                    m_ipc.call("albumizerRevert");
                    marks->discs.clear();
                    marks->tracks.clear();
                });
            }));
        // Tracks of the current disc.
        const Json *cd = discNamed(p, cur);
        if (!cd)
            return;
        rows.push_back(pHead("Edit tracks - " + sanitize(jstr(*cd, "title"))));
        if (jbool(*cd, "canRenumberTracks"))
            rows.push_back(pItem("Re-number tracks", "", [this, cur, cd = *cd] {
                confirm("Re-number tracks? This will re-number the tracks on disc " + std::to_string(cur) + " from 1 to " + std::to_string(jint(cd, "trackCount")) + " according to the current order on the screen. Are you sure? (y/n)",
                        [this, cur] { m_ipc.call("albumizerRenumberTracks", Json{{"disc", cur}}); });
            }));
        if (jbool(*cd, "canSortTracks"))
            rows.push_back(pItem("Sort tracks", "", [this, cur] { m_ipc.call("albumizerSortTracks", Json{{"disc", cur}}); }));
        if (!marks->tracks.empty()) {
            const std::set<std::string> which = marks->tracks;
            rows.push_back(pItem("Move " + plural(int(which.size()), "marked track", "marked tracks") + " to a disc…", "", [this, which, p, marks] {
                std::vector<MenuItem> t;
                t.push_back({plural(int(which.size()), "track", "tracks") + (which.size() == 1 ? " will be moved:" : " will be moved:"), 0, nullptr, true, true});
                for (const auto &d : jget(p, "discs")) {
                    const int n = jint(d, "mediaNumber");
                    t.push_back({"Move to disc " + std::to_string(n), 0, [this, which, n, marks] {
                        m_ipc.call("albumizerMoveTracks", Json{{"tracks", oidArray(which)}, {"to", n}});
                        marks->tracks.clear();
                    }});
                }
                t.push_back({"Move tracks to new disc", 'n', [this, which, marks] {
                    openPrompt("New disc number", "", [this, which, marks](const std::string &s) {
                        const int n = base::parseInt32(base::trimmed(s)).value_or(0);
                        if (n > 0) {
                            m_ipc.call("albumizerMoveTracks", Json{{"tracks", oidArray(which)}, {"to", n}});
                            marks->tracks.clear();
                        }
                    });
                }});
                openMenu("Move to disc", std::move(t));
            }));
            rows.push_back(pItem("Delete " + plural(int(which.size()), "marked track", "marked tracks"), "", [this, which, marks] {
                const int n = int(which.size());
                confirm(std::string(n == 1 ? "Remove track?" : "Remove tracks?") + " This will remove " + plural(n, "track", "tracks") + " from this album. Are you sure? (y/n)", [this, which, marks] {
                    m_ipc.call("albumizerRemoveTracks", Json{{"tracks", oidArray(which)}});
                    marks->tracks.clear();
                });
            }));
        }
        int pos = 0;
        const int tn = int(jget(*cd, "tracks").size());
        for (const auto &t : jget(*cd, "tracks")) {
            const std::string oid = jstr(t, "oid");
            const int i = pos++;
            char num[16];
            snprintf(num, sizeof num, "%02d", jint(t, "trackNumber"));
            std::string line = std::string(num) + " " + sanitize(jstr(t, "title"));
            if (!jstr(t, "artist").empty())
                line += " - " + sanitize(jstr(t, "artist"));
            if (jbool(t, "duplicate"))
                line += "  (duplicate)";
            PRow r = pToggle(line, marks->tracks.count(oid) > 0, [marks, oid] {
                if (!marks->tracks.erase(oid))
                    marks->tracks.insert(oid);
            });
            r.right = sanitize(jstr(t, "duration"));
            r.err = jbool(t, "duplicate");
            r.alt = [this, oid, i, tn, cur, t, marks] {
                std::vector<MenuItem> items;
                items.push_back({"Move track up", 'u', [this, i, cur] { m_ipc.call("albumizerMoveTrack", Json{{"disc", cur}, {"from", i}, {"to", i - 1}}); }, i > 0});
                items.push_back({"Move track down", 'd', [this, i, cur, tn] { m_ipc.call("albumizerMoveTrack", Json{{"disc", cur}, {"from", i}, {"to", i + 1}}); }, i + 1 < tn});
                items.push_back({"Set track number…", 'n', [this, oid, t] {
                    openPrompt("Track number", std::to_string(jint(t, "trackNumber")), [this, oid](const std::string &s) {
                        const int n = base::parseInt32(base::trimmed(s)).value_or(0);
                        if (n > 0)
                            m_ipc.call("albumizerSetTrack", Json{{"track", oid}, {"trackNumber", n}});
                    });
                }});
                items.push_back({"Set disc number…", 'c', [this, oid, t] {
                    openPrompt("Disc number", std::to_string(jint(t, "mediaNumber")), [this, oid](const std::string &s) {
                        const int n = base::parseInt32(base::trimmed(s)).value_or(0);
                        if (n > 0)
                            m_ipc.call("albumizerSetTrack", Json{{"track", oid}, {"mediaNumber", n}});
                    });
                }});
                items.push_back({"File information", 'f', [this, t] {
                    showMessage("Disc " + std::to_string(jint(t, "fileMediaNumber")) + ", track " + std::to_string(jint(t, "fileTrackNumber")) + "  " + sanitize(jstr(t, "album")) + "  " + sanitize(jstr(t, "path")), 12000);
                }});
                items.push_back({"Remove track", 'x', [this, oid] {
                    confirm("Remove track? This will remove 1 track from this album. Are you sure? (y/n)", [this, oid] { m_ipc.call("albumizerRemoveTracks", Json{{"tracks", Json::array({oid})}}); });
                }});
                openMenu(sanitize(jstr(t, "title")), std::move(items));
            };
            rows.push_back(r);
        }
    }, "Enter: select disc / mark track   M: menu   Esc: close", [this] { m_ipc.call("albumizerClear"); });
}

// "Find missing tracks": search the library (Library::FileSearch), mark the results, add them to the album.
void App::openAlbumizerFind()
{
    auto marks = std::make_shared<std::set<std::string>>();
    auto text = std::make_shared<std::string>();
    pushPanel("Find missing tracks", [this, marks, text](std::vector<PRow> &rows) {
        const Json &p = m_store.prop("albumizer");
        const Json &f = jget(p, "findMissing");
        addWrapped(rows, "Search tracks in your library by file name, artist, album, and track tags. This search can take a few seconds, so please be patient.", true);
        rows.push_back(pField("Search for tracks in your library", *text, [this, text, marks] {
            openPrompt("Search for tracks in your library", *text, [this, text, marks](const std::string &t) {
                *text = base::trimmed(t);
                marks->clear();
                if (!text->empty())
                    m_ipc.call("albumizerFindMissing", Json{{"text", *text}});
            });
        }));
        if (jbool(f, "loading")) {
            rows.push_back(pText("Searching…", true));
            return;
        }
        if (jbool(f, "failed")) {
            rows.push_back(pText("Search could not be completed."));
            rows.back().err = true;
            return;
        }
        if (!jstr(f, "countText").empty())
            rows.push_back(pText(sanitize(jstr(f, "countText")), true));
        PRow add = pItem(marks->empty() ? "Add tracks to album" : "Add " + plural(int(marks->size()), "track", "tracks") + " to album", "", [this, marks] { openAlbumizerAddTracks(*marks); });
        add.enabled = !marks->empty();
        rows.push_back(add);
        for (const auto &r : jget(f, "results")) {
            const std::string oid = jstr(r, "track");
            rows.push_back(pToggle(sanitize(jstr(r, "number")) + "  " + sanitize(jstr(r, "title")) + " - " + sanitize(jstr(r, "artist")), marks->count(oid) > 0, [marks, oid] {
                if (!marks->erase(oid))
                    marks->insert(oid);
            }));
            rows.back().right = sanitize(jstr(r, "album"));
        }
    }, "Enter: search / mark   Esc: close");
}

void App::openAlbumizerAddTracks(const std::set<std::string> &tracks)
{
    const Json &p = m_store.prop("albumizer");
    auto add = [this, tracks](int disc) {
        Json a = Json{{"tracks", oidArray(tracks)}};
        if (disc > 0)
            a["mediaNumber"] = disc;
        m_ipc.call("albumizerAddTracks", a);
        popPanel();   // the search page
    };
    std::vector<MenuItem> items;
    items.push_back({"Add " + plural(int(tracks.size()), "track", "tracks"), 0, nullptr, true, true});
    items.push_back({"Keep original disc numbers", 'k', [add] { add(0); }});
    for (const auto &d : jget(p, "discs"))
        items.push_back({"Add tracks to disc " + std::to_string(jint(d, "mediaNumber")), 0, [add, n = jint(d, "mediaNumber")] { add(n); }});
    items.push_back({"Add tracks to new disc…", 'n', [this, add] {
        openPrompt("New disc number", "", [add](const std::string &s) {
            const int n = base::parseInt32(base::trimmed(s)).value_or(0);
            if (n > 0)
                add(n);
        });
    }});
    openMenu("Add tracks", std::move(items));
}

} // namespace loom::tui
