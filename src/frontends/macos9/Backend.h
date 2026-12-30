// loomd's code in this process, as the other frontends see it over the socket: props, rows of models, calls.
#pragma once

#include "base/Json.h"
#include "base/Signal.h"
#include "daemon2/Controller.h"
#include "daemon2/DaemonState.h"
#include "daemon2/RaatEndpointManager2.h"
#include "daemon2/live/LiveSource2.h"

#include <set>
#include <string>
#include <string_view>

namespace loom::macos9 {

using base::Json;
using daemon2::Model;

// daemon2::asArray without the copy: a discography is megabytes.
inline const Json &asArray(const Json &v)
{
    static const Json none = Json::array();
    return v.is_array() ? v : none;
}
inline Json asArray(Json &&v) { return v.is_array() ? std::move(v) : Json::array(); }

class Backend {
public:
    explicit Backend(const std::string &settingsFile);
    ~Backend();
    static Backend &get();

    void start()
    {
        m_raat.startIfEnabled();
        m_live.start();
    }
    void stop()
    {
        m_raat.stop();
        m_live.shutdown();
    }

    const Json &prop(std::string_view name) const { return state.props.get(name); }
    // list:<name> and shelf:<key> are made on first use. nullptr: not there (yet), see `modelSet` of state.models.
    Model *model(const std::string &id);
    void call(const std::string &method, const Json &args = Json::object());
    void setTagsView(const Json &view) { m_controller.setTagsView(view); }
    void setFolderView(const Json &view) { m_controller.setFolderView(view); }
    void selectZone(const std::string &id) { state.setCurrentZoneId(id); }

    // The names of the props that changed, once per turn of the loop. Zones and what plays come as "zones",
    // "currentZone" and "nowPlaying".
    base::Signal<const std::set<std::string> &> changed;

    daemon2::DaemonState state;

private:
    void note(const std::string &name);

    daemon2::Controller m_controller;
    daemon2::LiveSource2 m_live;
    daemon2::RaatEndpointManager2 m_raat;   // this Mac as a zone
    std::set<std::string> m_changed;
    base::Lifetime m_life;
};

// The rows a view shows: a model's, wherever it comes from and however often it is replaced, or a fixed list.
class Rows {
public:
    Rows();
    Rows(const Rows &) = delete;
    Rows &operator=(const Rows &) = delete;

    void setModel(const std::string &id);
    void setList(Json list);
    void filter(const std::string &words);   // only rows with these words; for models that have all of their rows
    const std::string &filter() const { return m_words; }

    int count() const;
    int total() const;
    bool loading() const;
    std::string message(const std::string &empty) const;   // in place of rows; none before there is a server to ask
    Json row(int i) const;   // {} until it has come
    int place(int i) const { return m_words.empty() ? i : m_found[size_t(i)]; }   // among all of them
    void want(int from, int n);

    base::Signal<> replacing;          // a list is about to be another one
    base::Signal<> reset;              // everything may differ
    base::Signal<int, int> changed;    // first, last

private:
    void watch(Model *m);
    void sift();
    int all() const;
    Json at(int i) const;

    std::string m_id, m_words;
    std::vector<int> m_found;   // places of the rows that match
    Model *m_model = nullptr;
    Json m_list = Json::array();
    base::Lifetime m_life, m_watch;   // m_watch: for the model shown now
};

// People as Roon sends them. Parts without a page that aren't just a name are its own text between names (" / ", " feat. "):
// then the line brings its separators along.
bool joiner(const Json &person);
const char *between(const Json &people);

} // namespace loom::macos9
