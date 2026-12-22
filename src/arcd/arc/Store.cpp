#include "Store.h"

#include "base/Log.h"
#include "base/System.h"

#include <sys/stat.h>

namespace arc {

using namespace loom::base;

Store::Store(std::string dir) : m_dir(std::move(dir)), m_path(m_dir + "/state.json")
{
    mkpath(m_dir, 0700);
    ::chmod(m_dir.c_str(), 0700);
    const Json j = loadFile("state.json");
    if (j.is_object())
        m_data = j;
}

bool Store::save() { return saveFile("state.json", m_data); }

bool Store::saveFile(const std::string &name, const Json &j) const
{
    std::string err;
    if (!writeFileAtomic(m_dir + "/" + name, dumpJson(j, 1), mode_t(0600), &err)) {
        logWarning("arcd: cannot write {}/{}: {}", m_dir, name, err);
        return false;
    }
    return true;
}

Json Store::loadFile(const std::string &name) const
{
    auto d = readFile(m_dir + "/" + name);
    if (!d)
        return Json::object();
    bool ok = false;
    Json j = parseJson(*d, &ok);
    return ok && j.is_object() ? j : Json::object();
}

} // namespace arc
