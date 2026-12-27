// Roon's Focus (the library browsers' filter panel): columns of values to include or exclude, ranges, the
// applied chips, and the smart playlist made from the view.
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
}

Json App::focusView(const std::string &page) const
{
    Json v = page == "albums" ? m_store.prop("albumsView") : jget(m_store.prop("browserViews"), page);
    return v.is_object() ? v : Json::object();
}

void App::focusApply(const std::string &page, Json focus)
{
    Json v = focusView(page);
    v["focus"] = focus;
    if (page == "albums")
        m_ipc.setProp("albumsView", v);
    else
        m_ipc.call("browserView", Json{{"page", page}, {"view", v}});
    (page == "albums" ? m_albums : page == "artists" ? m_artists : page == "tracks" ? m_tracks : page == "composers" ? m_composers : m_works) = {};
}

void App::openFocus()
{
    const std::string page = libPage(m_libTab);
    m_ipc.call("watchFocus", Json{{"page", page}, {"on", true}});
    pushPanel("Focus: " + std::string(m_libTab == 0 ? "Albums" : m_libTab == 1 ? "Artists" : m_libTab == 2 ? "Tracks" : m_libTab == 3 ? "Composers" : "Compositions"), [this, page](std::vector<PRow> &rows) {
        const Json &cols = m_store.prop("focusColumns");
        const Json applied = jget(focusView(page), "focus");
        if (!m_smartEdit.oid.empty() && m_smartEdit.page == page) {   // LB-109: the Focus of an existing smart playlist
            rows.push_back(pItem("Save Focus to \"" + sanitize(m_smartEdit.name) + "\"", "", [this, page] {
                m_ipc.call("updateSmartPlaylist", Json{{"oid", m_smartEdit.oid}, {"page", page}});
                showMessage("Saved the Focus of " + m_smartEdit.name + ".", 4000);
                m_smartEdit = {};
            }));
            rows.push_back(pItem("Stop editing the Focus", "", [this] { m_smartEdit = {}; }));
        }
        rows.push_back(pItem("Clear Focus", applied.is_array() && !applied.empty() ? std::to_string(applied.size()) + " applied" : "", [this, page] { focusApply(page, Json::array()); }));
        if (feature("smartPlaylists"))
            rows.push_back(pItem("Create Smart Playlist…", "", [this, page] {
            openPrompt("Smart playlist name", "", [this, page](const std::string &n) {
                Json a = Json{{"name", base::trimmed(n)}};
                if (page == "tracks")
                    a["page"] = "tracks";   // loomd builds the criteria from the open browser's view
                m_ipc.call("createSmartPlaylist", a);
            });
        }));
        if (!cols.is_array() || cols.empty()) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        std::string group;
        for (const auto &c : cols) {
            const std::string cid = jstr(c, "id");
            if (jstr(c, "group") != group) {
                group = jstr(c, "group");
                if (!group.empty())
                    rows.push_back(pHead(sanitize(group)));
            }
            rows.push_back(pHead(s(c, "title") + (jbool(c, "multi") ? "" : "  (one)")));
            const Json &all = jget(c, "all").is_array() && !jget(c, "all").empty() ? jget(c, "all") : jget(c, "values");
            if (!all.is_array() || all.empty()) {
                if (jstr(c, "more") == "remote") {
                    rows.push_back(pItem("View more…", "", [this, cid] {
                        m_ipc.call("focusMore", Json{{"column", cid}});
                        openFocusMore(cid);
                    }));
                } else {
                    rows.push_back(pText(s(c, "empty").empty() ? "Nothing to show" : s(c, "empty"), true));
                }
                continue;
            }
            int shown = 0;
            for (const auto &v : all) {
                if (++shown > 8 && jstr(c, "more") != "")
                    break;
                const Json val = v;
                const std::string vid = jstr(v, "id");
                if (jstr(v, "kind") == "range") {
                    rows.push_back(pField(s(v, "text"), std::to_string(jint(v, "rangeMin")) + " to " + std::to_string(jint(v, "rangeMax")), [this, page, cid, val] {
                        openPrompt(sanitize(jstr(val, "text")) + " minimum", std::to_string(jint(val, "rangeMin")), [this, page, cid, val](const std::string &a) {
                            openPrompt(sanitize(jstr(val, "text")) + " maximum", std::to_string(jint(val, "rangeMax")), [this, page, cid, a](const std::string &b) {
                                Json f = Json::array();
                                for (const auto &x : jget(focusView(page), "focus"))
                                    if (jstr(x, "column") != cid)
                                        f.push_back(x);
                                f.push_back(Json{{"column", cid}, {"min", base::parseInt32(base::trimmed(a)).value_or(0)}, {"max", base::parseInt32(base::trimmed(b)).value_or(0)}});
                                focusApply(page, f);
                            });
                        });
                    }));
                    continue;
                }
                bool on = false, ex = false;
                for (const auto &x : applied)
                    if (jstr(x, "column") == cid && jstr(x, "id") == vid) {
                        on = true;
                        ex = jbool(x, "exclude");
                    }
                PRow r = pToggle(s(v, "text") + (ex ? "  (excluded)" : ""), on, [this, page, cid, vid, val, on, multi = jbool(c, "multi")] {
                    Json f = Json::array();
                    for (const auto &x : jget(focusView(page), "focus"))
                        if (!(jstr(x, "column") == cid && (jstr(x, "id") == vid || !multi)))
                            f.push_back(x);
                    if (!on)
                        f.push_back(Json{{"column", cid}, {"id", vid}, {"text", jstr(val, "text")}, {"exclude", false}});
                    focusApply(page, f);
                });
                r.right = jint(v, "count") ? std::to_string(jint(v, "count")) : std::string();
                r.alt = [this, page, cid, vid, val] {
                    Json f = Json::array();
                    for (const auto &x : jget(focusView(page), "focus"))
                        if (!(jstr(x, "column") == cid && jstr(x, "id") == vid))
                            f.push_back(x);
                    f.push_back(Json{{"column", cid}, {"id", vid}, {"text", jstr(val, "text")}, {"exclude", true}});
                    focusApply(page, f);
                };
                rows.push_back(r);
            }
            if (jstr(c, "more") == "remote")
                rows.push_back(pItem("View more…", "", [this, cid] {
                    m_ipc.call("focusMore", Json{{"column", cid}});
                    openFocusMore(cid);
                }));
        }
    }, "Enter / Space: include   M: exclude   Esc: close", [this, page] { m_ipc.call("watchFocus", Json{{"page", page}, {"on", false}}); });
}

void App::openFocusMore(const std::string &cid)
{
    const std::string page = libPage(m_libTab);
    pushPanel("Focus: " + cid, [this, page, cid](std::vector<PRow> &rows) {
        const Json &fm = m_store.prop("focusMore");
        const Json &vals = jget(fm, "rows");
        const bool here = jstr(fm, "column") == cid;
        if (!here || !vals.is_array() || vals.empty()) {
            rows.push_back(pText(!here || jbool(fm, "loading") ? "Loading…" : "Nothing to show", true));
            return;
        }
        for (const auto &v : vals) {
            const Json val = v;
            const std::string vid = jstr(v, "id");
            rows.push_back(pItem(s(v, "text"), std::to_string(jint(v, "count")), [this, page, cid, vid, val] {
                Json f = jget(focusView(page), "focus");
                if (!f.is_array())
                    f = Json::array();
                f.push_back(Json{{"column", cid}, {"id", vid}, {"text", jstr(val, "text")}, {"exclude", false}});
                focusApply(page, f);
                popPanel();
            }));
        }
    }, "Enter: add to the Focus   Esc: back");
}

} // namespace loom::tui
