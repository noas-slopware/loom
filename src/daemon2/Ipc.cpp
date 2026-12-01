#include "Ipc.h"

#include "base/JsonWriter.h"
#include "base/Strings.h"

#include <climits>
#include <cmath>
#include <unistd.h>

namespace loom::daemon2 {

using namespace loom::base;

namespace ipc {

std::string socketPath(const std::string &name)
{
    return name.starts_with('/') ? name : "/tmp/" + name;
}

std::string daemonSocketName()
{
    const std::string env = trimmed(envString("LOOM_DAEMON_SOCKET"));
    if (!env.empty())
        return socketPath(env);
    return socketPath("codes.noa.Loomd-" + std::to_string(getuid()));
}

std::string encodeMessage(const Json &obj)
{
    return dumpJsonQtCompact(obj) + '\n';
}

} // namespace ipc

int qjInt(const Json &v, int def)
{
    switch (v.type()) {
    case Json::value_t::number_integer: {
        const int64_t n = v.get<int64_t>();
        return n >= INT_MIN && n <= INT_MAX ? int(n) : def;
    }
    case Json::value_t::number_unsigned: {
        const uint64_t n = v.get<uint64_t>();
        return n <= uint64_t(INT_MAX) ? int(n) : def;
    }
    case Json::value_t::number_float: {
        const double d = v.get<double>();
        if (std::isfinite(d) && d == std::trunc(d) && d >= double(INT_MIN) && d <= double(INT_MAX))
            return int(d);
        return def;
    }
    default:
        return def;
    }
}

double qjDouble(const Json &v, double def)
{
    switch (v.type()) {
    case Json::value_t::number_integer: return double(v.get<int64_t>());
    case Json::value_t::number_unsigned: return double(v.get<uint64_t>());
    case Json::value_t::number_float: return v.get<double>();
    default: return def;
    }
}

bool qjBool(const Json &v, bool def)
{
    return v.is_boolean() ? v.get<bool>() : def;
}

std::string qjString(const Json &v, std::string_view def)
{
    return v.is_string() ? v.get<std::string>() : std::string(def);
}

Json qjObject(const Json &v)
{
    return v.is_object() ? v : Json::object();
}

Json qjArray(const Json &v)
{
    return v.is_array() ? v : Json::array();
}

} // namespace loom::daemon2
