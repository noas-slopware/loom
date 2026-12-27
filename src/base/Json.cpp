#include "Json.h"

#include "Strings.h"

#include <cmath>
#include <limits>

namespace loom::base {

namespace {
const Json &nullJson()
{
    static const Json n;
    return n;
}

int64_t roundToInt64(double d)
{
    if (std::isnan(d))
        return 0;
    if (d >= 9.2233720368547758e18)
        return std::numeric_limits<int64_t>::max();
    if (d <= -9.2233720368547758e18)
        return std::numeric_limits<int64_t>::min();
    return std::llround(d);
}

bool stringToBool(std::string_view s)
{
    return !(s.empty() || s == "0" || equalsIgnoreCaseAscii(s, "false"));
}
} // namespace

const Json &jget(const Json &obj, std::string_view key)
{
    if (!obj.is_object())
        return nullJson();
    const auto it = obj.find(key);
    return it == obj.end() ? nullJson() : *it;
}

bool jhas(const Json &obj, std::string_view key)
{
    return obj.is_object() && obj.find(key) != obj.end();
}

const Json &jat(const Json &arr, size_t i)
{
    if (!arr.is_array() || i >= arr.size())
        return nullJson();
    return arr[i];
}

std::string jstr(const Json &v)
{
    switch (v.type()) {
    case Json::value_t::string: return v.get_ref<const std::string &>();
    case Json::value_t::boolean: return v.get<bool>() ? "true" : "false";
    case Json::value_t::number_integer: return std::to_string(v.get<int64_t>());
    case Json::value_t::number_unsigned: return std::to_string(v.get<uint64_t>());
    case Json::value_t::number_float: return formatDouble(v.get<double>());
    case Json::value_t::binary: {
        const auto &b = v.get_binary();
        return utf8Sanitized(std::string_view(reinterpret_cast<const char *>(b.data()), b.size()));
    }
    default: return {};
    }
}

int64_t jint64(const Json &v)
{
    switch (v.type()) {
    case Json::value_t::number_integer: return v.get<int64_t>();
    case Json::value_t::number_unsigned: return int64_t(v.get<uint64_t>());
    case Json::value_t::number_float: return roundToInt64(v.get<double>());
    case Json::value_t::boolean: return v.get<bool>() ? 1 : 0;
    case Json::value_t::string: return parseInt64(v.get_ref<const std::string &>()).value_or(0);
    default: return 0;
    }
}

int jint(const Json &v)
{
    if (v.is_string())
        return parseInt32(v.get_ref<const std::string &>()).value_or(0);
    if (v.is_number_float()) {
        const double d = v.get<double>();
        return std::isnan(d) ? 0 : int(std::lround(d));
    }
    return int(jint64(v));
}

uint64_t juint64(const Json &v)
{
    switch (v.type()) {
    case Json::value_t::number_integer: return uint64_t(v.get<int64_t>());
    case Json::value_t::number_unsigned: return v.get<uint64_t>();
    case Json::value_t::number_float: return uint64_t(roundToInt64(v.get<double>()));
    case Json::value_t::boolean: return v.get<bool>() ? 1 : 0;
    case Json::value_t::string: return parseUInt64(v.get_ref<const std::string &>()).value_or(0);
    default: return 0;
    }
}

double jdouble(const Json &v)
{
    switch (v.type()) {
    case Json::value_t::number_integer: return double(v.get<int64_t>());
    case Json::value_t::number_unsigned: return double(v.get<uint64_t>());
    case Json::value_t::number_float: return v.get<double>();
    case Json::value_t::boolean: return v.get<bool>() ? 1 : 0;
    case Json::value_t::string: return parseDouble(v.get_ref<const std::string &>()).value_or(0);
    default: return 0;
    }
}

bool jbool(const Json &v)
{
    switch (v.type()) {
    case Json::value_t::boolean: return v.get<bool>();
    case Json::value_t::number_integer: return v.get<int64_t>() != 0;
    case Json::value_t::number_unsigned: return v.get<uint64_t>() != 0;
    case Json::value_t::number_float: return v.get<double>() != 0;
    case Json::value_t::string: return stringToBool(v.get_ref<const std::string &>());
    default: return false;
    }
}

std::vector<std::string> jstringList(const Json &v)
{
    std::vector<std::string> out;
    if (v.is_array()) {
        out.reserve(v.size());
        for (const Json &x : v)
            out.push_back(jstr(x));
    } else if (v.is_string()) {
        out.push_back(v.get_ref<const std::string &>());
    }
    return out;
}

std::string jstrOr(const Json &obj, std::string_view key, std::string_view def)
{
    return jhas(obj, key) ? jstr(jget(obj, key)) : std::string(def);
}

bool jboolOr(const Json &obj, std::string_view key, bool def)
{
    return jhas(obj, key) ? jbool(jget(obj, key)) : def;
}

int64_t jint64Or(const Json &obj, std::string_view key, int64_t def)
{
    return jhas(obj, key) ? jint64(jget(obj, key)) : def;
}

std::string jstrictStr(const Json &obj, std::string_view key, std::string_view def)
{
    const Json &v = jget(obj, key);
    return v.is_string() ? v.get<std::string>() : std::string(def);
}

std::string dumpJson(const Json &v, int indent)
{
    try {
        return v.dump(indent, ' ', false, Json::error_handler_t::replace);
    } catch (...) {
        return "null";
    }
}

std::string dumpJsonIndented(const Json &v)
{
    if ((v.is_object() || v.is_array()) && v.empty())
        return v.is_object() ? "{\n}\n" : "[\n]\n";
    return dumpJson(v, 4) + "\n";
}

Json parseJson(std::string_view text, bool *ok)
{
    Json j = Json::parse(text.begin(), text.end(), nullptr, false);
    const bool good = !j.is_discarded();
    if (ok)
        *ok = good;
    if (!good)
        return {};
    return j;   // moved: `good ? j : Json()` would copy the whole document
}

Json parseJsonObject(std::string_view text)
{
    Json j = parseJson(text);
    if (!j.is_object())
        return Json::object();
    return j;
}

} // namespace loom::base
