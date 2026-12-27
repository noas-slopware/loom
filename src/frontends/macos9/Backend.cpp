#include "Backend.h"

#include "daemon2/Calls2.h"

#include <algorithm>

namespace loom::macos9 {

namespace {
Backend *g_backend;
}

Backend::Backend(const std::string &settingsFile) : state(settingsFile), m_controller(state), m_live(state, m_controller)
{
    g_backend = this;
    state.applicationVersion = LOOM_VERSION;
    state.props.changed.connect(m_life, [this](const std::string &name) { note(name); });
    state.zonesChanged.connect(m_life, [this] { note("zones"); });
    state.currentZoneChanged.connect(m_life, [this] { note("currentZone"); });
    state.nowPlayingChanged.connect(m_life, [this] { note("nowPlaying"); });
}

Backend::~Backend()
{
    m_life.reset();
    g_backend = nullptr;
}

Backend &Backend::get() { return *g_backend; }

void Backend::note(const std::string &name)
{
    if (m_changed.empty())
        state.loop().invokeLater([this] {
            std::set<std::string> names;
            names.swap(m_changed);
            changed.emit(names);
        }, m_life.guard());
    m_changed.insert(name);
}

Model *Backend::model(const std::string &id)
{
    if (Model *m = state.models.model(id))
        return m;
    if (id.starts_with("list:"))
        return state.models.listModel(id.substr(5));
    if (id.starts_with("shelf:"))
        return state.models.shelfModel(id.substr(6));
    return nullptr;
}

void Backend::call(const std::string &method, const Json &args) { daemon2::callMethod(state, m_controller, method, args); }

Rows::Rows()
{
    Backend::get().state.models.modelSet.connect(m_life, [this](const std::string &id, Model *m) {
        if (!m_id.empty() && id == m_id && m != m_model) {
            watch(m);
            reset.emit();
        }
    });
}

void Rows::setModel(const std::string &id)
{
    m_id = id;
    m_list = Json::array();
    watch(Backend::get().model(id));
    reset.emit();
}

void Rows::setList(Json list)
{
    m_id.clear();
    watch(nullptr);
    m_list = list.is_array() ? std::move(list) : Json::array();
    reset.emit();
}

void Rows::watch(Model *m)
{
    m_watch.reset();
    m_model = m;
    if (!m)
        return;
    m->modelReset.connect(m_watch, [this] { reset.emit(); });
    m->rowsInserted.connect(m_watch, [this] { reset.emit(); });
    m->rowsRemoved.connect(m_watch, [this] { reset.emit(); });
    m->loadingChanged.connect(m_watch, [this] { changed.emit(0, -1); });
    m->totalChanged.connect(m_watch, [this] { changed.emit(0, -1); });
    m->dataChanged.connect(m_watch, [this](int first, int last) { changed.emit(first, last); });
    m->destroyed.connect(m_watch, [this] { m_model = nullptr; });
}

int Rows::count() const { return m_model ? m_model->count() : int(m_list.size()); }
int Rows::total() const { return m_model ? m_model->total() : int(m_list.size()); }
bool Rows::loading() const { return m_model ? m_model->loading() : !m_id.empty(); }

Json Rows::row(int i) const
{
    if (i < 0 || i >= count())
        return Json::object();
    return m_model ? m_model->get(i) : m_list[size_t(i)];
}

void Rows::want(int from, int n)
{
    from = std::max(0, from);
    if (m_model && n > 0)
        m_model->ensureRange(from, std::min(n, count() - from));
}

} // namespace loom::macos9
