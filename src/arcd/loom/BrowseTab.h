// One of an object's own lists (/browse/artist/*, /browse/composition/*): the Core's groups of ids in the order asked for,
// the objects read as they are shown, and the view's text, Library and Favorites, which arcd filters itself.
#pragma once

#include "LoomApi.h"
#include "Markers.h"

#include "arc/Library.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace arc::loomapi {

class BrowseTab {
public:
    // type: "album", "track" (a group is one performance) or "composition". step: how many show first and more at a time, 0: all.
    BrowseTab(LoomApi &api, Library &library, Markers &markers, std::string type, size_t step);

    loom::base::Signal<> changed;

    void clear();                                          // another object's page: nothing stays, a late answer is dropped
    bool setView(const Json &view);                        // true: the Core has to be asked again (load)
    void load(const std::string &list, const Json &args);
    void more();

    const Json &view() const { return m_view; }
    const Json &groups() const { return m_groups; }        // as the Core sent them
    const Json &info() const { return m_info; }            // its filterInfo
    std::vector<Json> shown() const;                       // the groups the view leaves
    size_t limit() const { return m_limit; }
    bool loading() const { return m_loading; }
    bool loaded() const { return m_loaded; }
    const std::string &error() const { return m_error; }
    Json object(const std::string &id) const;
    bool asked(const std::string &id) const { return m_objects.contains(id); }   // read, or unknown to the Core
    // A performance as loomd's recordings rows, {} while its tracks are still loading.
    Json recordingRow(const Json &group, const std::string &sort) const;

    static std::string idOf(const Json &item);

private:
    bool filters() const;
    void fetchShown();

    LoomApi &m_api;
    Library &m_library;
    Markers &m_markers;
    std::string m_type;
    size_t m_step, m_limit;
    std::string m_list;   // the last load
    Json m_args;
    Json m_view = Json::object(), m_groups = Json::array(), m_info = Json::object();
    std::map<std::string, Json> m_objects;
    uint64_t m_seq = 0;
    bool m_loading = false, m_loaded = false;
    std::string m_error;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
