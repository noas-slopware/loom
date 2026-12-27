// loomd's code in this process, as the other frontends see it over the socket: props, rows of models, calls.
#pragma once

#include "base/Json.h"
#include "base/Signal.h"
#include "daemon2/Controller.h"
#include "daemon2/DaemonState.h"
#include "daemon2/live/LiveSource2.h"

#include <set>
#include <string>
#include <string_view>

namespace loom::macos9 {

using base::Json;
using daemon2::Model;

class Backend {
public:
    explicit Backend(const std::string &settingsFile);
    ~Backend();
    static Backend &get();

    void start() { m_live.start(); }
    void stop() { m_live.shutdown(); }

    const Json &prop(std::string_view name) const { return state.props.get(name); }
    // list:<name> and shelf:<key> are made on first use. nullptr: not there (yet), see `modelSet` of state.models.
    Model *model(const std::string &id);
    void call(const std::string &method, const Json &args = Json::object());
    void selectZone(const std::string &id) { state.setCurrentZoneId(id); }

    // The names of the props that changed, once per turn of the loop. Zones and what plays come as "zones",
    // "currentZone" and "nowPlaying".
    base::Signal<const std::set<std::string> &> changed;

    daemon2::DaemonState state;

private:
    void note(const std::string &name);

    daemon2::Controller m_controller;
    daemon2::LiveSource2 m_live;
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

    int count() const;
    int total() const;
    bool loading() const;
    Json row(int i) const;   // {} until it has come
    void want(int from, int n);

    base::Signal<> reset;              // everything may differ
    base::Signal<int, int> changed;    // first, last

private:
    void watch(Model *m);

    std::string m_id;
    Model *m_model = nullptr;
    Json m_list = Json::array();
    base::Lifetime m_life, m_watch;   // m_watch: for the model shown now
};

} // namespace loom::macos9
