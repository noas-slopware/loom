#include "Markers.h"

namespace arc::loomapi {

using namespace loom::base;

Markers::Markers(LoomApi &api) : m_api(api)
{
    api.follow({"markers", "profileId"}, [this] { load(); });
    api.followModel("listenLater", [this] { load(); });
}

void Markers::load()
{
    std::set<std::string> marks;
    const std::string profile = jstr(m_api.arc("profileId"));
    for (const Json &m : m_api.arc("markers"))
        if (const std::string p = jstr(m, "profileId"); p.empty() || p == profile)   // library markers belong to everyone
            marks.insert(jstr(m, "marker") + " " + jstr(m, "objectType") + " " + jstr(m, "objectId"));
    for (const Json &l : m_api.arcRows("listenLater"))
        if (jstr(l, "status") != "played")
            marks.insert("listenLater " + jstr(l, "objectType") + " " + jstr(l, "objectId"));
    if (marks == m_marks)
        return;
    m_marks = std::move(marks);
    changed.emit();
}

bool Markers::has(const std::string &marker, const std::string &type, const std::string &id) const
{
    return m_marks.contains(marker + " " + type + " " + id);
}

void Markers::mark(Json &row, const std::string &type, const std::string &id) const
{
    row["favorite"] = has("favorite", type, id);
    row["banned"] = has("banned", type, id);
    row["listenLater"] = has("listenLater", type, id);
}

} // namespace arc::loomapi
