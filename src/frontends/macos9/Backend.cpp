#include "Backend.h"

#include "base/Strings.h"

#include "daemon2/Calls2.h"

#include <algorithm>

namespace loom::macos9 {

namespace {
Backend *g_backend;
}

Backend::Backend(const std::string &settingsFile) : state(settingsFile), m_controller(state), m_live(state, m_controller), m_raat(state)
{
    m_live.setDiscographyWindow(32);   // a row of covers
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
    if (!list.is_array())
        list = Json::array();
    if (m_id.empty() && list == m_list) {   // something else about them may differ
        changed.emit(0, -1);
        return;
    }
    replacing.emit();
    m_id.clear();
    m_list = std::move(list);
    watch(nullptr);
    reset.emit();
}

void Rows::watch(Model *m)
{
    m_watch.reset();
    m_model = m;
    sift();
    if (!m)
        return;
    const auto anew = [this] {
        sift();
        reset.emit();
    };
    m->modelReset.connect(m_watch, anew);
    m->rowsInserted.connect(m_watch, anew);
    m->rowsRemoved.connect(m_watch, anew);
    m->loadingChanged.connect(m_watch, [this] { changed.emit(0, -1); });
    m->totalChanged.connect(m_watch, [this, anew] { m_words.empty() ? changed.emit(0, -1) : anew(); });
    m->dataChanged.connect(m_watch, [this, anew](int first, int last) {
        if (m_words.empty())
            changed.emit(first, last);
        else
            anew();
    });
    m->destroyed.connect(m_watch, [this] { m_model = nullptr; });
}
void Rows::filter(const std::string &words)
{
    const std::string w = base::toLowerAscii(base::trimmed(words));
    if (w == m_words)
        return;
    m_words = w;
    sift();
    reset.emit();
}
void Rows::sift()
{
    m_found.clear();
    if (m_words.empty())
        return;
    for (int i = 0; i < all(); ++i) {
        const Json r = at(i);
        for (const char *key : {"title", "name", "subtitle", "artist", "album", "albumTitle", "composer", "path", "partName", "workTitle"})
            if (base::toLowerAscii(base::jstr(r, key)).find(m_words) != std::string::npos) {
                m_found.push_back(i);
                break;
            }
    }
}
int Rows::all() const { return m_model ? m_model->count() : int(m_list.size()); }
Json Rows::at(int i) const { return m_model ? m_model->get(i) : m_list[size_t(i)]; }
int Rows::count() const { return m_words.empty() ? all() : int(m_found.size()); }
int Rows::total() const { return m_words.empty() && m_model ? m_model->total() : count(); }
std::string Rows::message(const std::string &empty) const
{
    return loading() ? "Loading…" : !m_id.empty() && base::jstr(Backend::get().prop("internalLink")) != "connected" ? "" : empty;
}

bool Rows::loading() const { return m_model ? m_model->loading() : !m_id.empty(); }
Json Rows::row(int i) const
{
    if (i < 0 || i >= count())
        return Json::object();
    return at(place(i));
}
void Rows::want(int from, int n)
{
    from = std::max(0, from);
    n = std::min(n, count() - from);
    if (m_model && n > 0 && m_words.empty())
        m_model->ensureRange(from, n);
}

bool joiner(const Json &p) { return p.is_object() && base::jstr(p, "key").empty() && base::jstr(p, "oid").empty() && !base::jbool(p, "nameOnly"); }
const char *between(const Json &people) { return people.is_array() && std::any_of(people.begin(), people.end(), joiner) ? "" : ", "; }

} // namespace loom::macos9
