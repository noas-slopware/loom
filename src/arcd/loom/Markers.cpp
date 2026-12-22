#include "Markers.h"

namespace arc::loomapi {

using namespace loom::base;

Markers::Markers(LoomApi &api) : m_api(api)
{
    api.follow({"markers", "profileId"}, [this] { load(); });
    api.follow({"albumRatings"}, [this] { changed.emit(); });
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

int Markers::rating(const std::string &albumId) const
{
    const Json &r = jget(m_api.arc("albumRatings"), albumId);
    return r.is_number() ? r.get<int>() : -1;
}

void Markers::mark(Json &row, const std::string &type, const std::string &id) const
{
    row["favorite"] = has("favorite", type, id);
    row["banned"] = has("banned", type, id);
    row["listenLater"] = has("listenLater", type, id);
    // A streaming object is in the library when it has the marker; what is the Core's own always is.
    if (!jstr(row, "service").empty() || jbool(row, "isTidal") || jbool(row, "isQobuz") || jbool(row, "isKkbox"))
        row["inLibrary"] = has("library", type, id);
    if (type != "album")
        return;
    if (const int mine = rating(id); mine >= 0 || jbool(row, "ratingMine")) {
        row["rating"] = mine;
        row["ratingMine"] = mine >= 0;
    }
}

} // namespace arc::loomapi
