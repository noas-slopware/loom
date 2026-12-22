// Persistent daemon state: one JSON object in $XDG_STATE_HOME/arc/state.json (dir 0700, file
// 0600, written atomically). Holds tokens, the grant keypair, Core keypairs and ids, so it never
// leaves this machine.
#pragma once

#include "base/Json.h"

#include <string>

namespace arc {

using loom::base::Json;

class Store {
public:
    explicit Store(std::string dir);
    Json &data() { return m_data; }
    const Json &data() const { return m_data; }
    Json &operator[](const char *key) { return m_data[key]; }
    bool save();
    const std::string &dir() const { return m_dir; }
    // Another file in the same directory (sync-<core>.json ...), same modes.
    bool saveFile(const std::string &name, const Json &j) const;
    Json loadFile(const std::string &name) const;

private:
    std::string m_dir;
    std::string m_path;
    Json m_data = Json::object();
};

} // namespace arc
