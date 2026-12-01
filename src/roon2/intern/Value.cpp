#include "Value.h"

#include "base/Strings.h"

#include <cmath>
#include <limits>

namespace loom::intern2 {

using namespace loom::base;

namespace {

const Value &invalidValue()
{
    static const Value v;
    return v;
}
const ValueMap &emptyMap()
{
    static const ValueMap m;
    return m;
}
const ValueList &emptyList()
{
    static const ValueList l;
    return l;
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

bool textToBool(std::string_view s)
{
    return !(s.empty() || s == "0" || equalsIgnoreCaseAscii(s, "false"));
}

} // namespace

bool Value::toBool() const
{
    switch (type()) {
    case Type::Bool: return std::get<bool>(m_v);
    case Type::Int: return std::get<int64_t>(m_v) != 0;
    case Type::UInt: return std::get<uint64_t>(m_v) != 0;
    case Type::Double: return std::get<double>(m_v) != 0;
    case Type::String: return textToBool(std::get<std::string>(m_v));
    case Type::Bytes: return textToBool(std::get<Bytes>(m_v));
    default: return false;
    }
}

int64_t Value::toLongLong() const
{
    switch (type()) {
    case Type::Bool: return std::get<bool>(m_v) ? 1 : 0;
    case Type::Int: return std::get<int64_t>(m_v);
    case Type::UInt: return int64_t(std::get<uint64_t>(m_v));
    case Type::Double: return roundToInt64(std::get<double>(m_v));
    case Type::String: return parseInt64(std::get<std::string>(m_v)).value_or(0);
    case Type::Bytes: return parseInt64(std::get<Bytes>(m_v)).value_or(0);
    default: return 0;
    }
}

int Value::toInt() const
{
    switch (type()) {
    case Type::String: return parseInt32(std::get<std::string>(m_v)).value_or(0);
    case Type::Bytes: return parseInt32(std::get<Bytes>(m_v)).value_or(0);
    case Type::Double: {
        const double d = std::get<double>(m_v);
        return std::isnan(d) ? 0 : int(std::lround(d));
    }
    default: return int(toLongLong());
    }
}

uint64_t Value::toULongLong() const
{
    switch (type()) {
    case Type::Bool: return std::get<bool>(m_v) ? 1 : 0;
    case Type::Int: return uint64_t(std::get<int64_t>(m_v));
    case Type::UInt: return std::get<uint64_t>(m_v);
    case Type::Double: return uint64_t(roundToInt64(std::get<double>(m_v)));
    case Type::String: return parseUInt64(std::get<std::string>(m_v)).value_or(0);
    case Type::Bytes: return parseUInt64(std::get<Bytes>(m_v)).value_or(0);
    default: return 0;
    }
}

double Value::toDouble() const
{
    switch (type()) {
    case Type::Bool: return std::get<bool>(m_v) ? 1 : 0;
    case Type::Int: return double(std::get<int64_t>(m_v));
    case Type::UInt: return double(std::get<uint64_t>(m_v));
    case Type::Double: return std::get<double>(m_v);
    case Type::String: return parseDouble(std::get<std::string>(m_v)).value_or(0);
    case Type::Bytes: return parseDouble(std::get<Bytes>(m_v)).value_or(0);
    default: return 0;
    }
}

std::string Value::toString() const
{
    switch (type()) {
    case Type::Bool: return std::get<bool>(m_v) ? "true" : "false";
    case Type::Int: return std::to_string(std::get<int64_t>(m_v));
    case Type::UInt: return std::to_string(std::get<uint64_t>(m_v));
    case Type::Double: return formatDouble(std::get<double>(m_v));
    case Type::String: return std::get<std::string>(m_v);
    case Type::Bytes: return utf8Sanitized(std::get<Bytes>(m_v));
    default: return {};
    }
}

Bytes Value::toByteArray() const
{
    switch (type()) {
    case Type::Bytes: return std::get<Bytes>(m_v);
    case Type::String: return Bytes(std::get<std::string>(m_v));
    case Type::Bool:
    case Type::Int:
    case Type::UInt:
    case Type::Double: return Bytes(toString());
    default: return {};
    }
}

std::vector<std::string> Value::toStringList() const
{
    std::vector<std::string> out;
    if (isList()) {
        for (const Value &v : listRef())
            out.push_back(v.toString());
    } else if (isString() || isBytes()) {
        out.push_back(toString());
    }
    return out;
}

const ValueMap &Value::mapRef() const
{
    return isMap() ? *std::get<std::shared_ptr<const ValueMap>>(m_v) : emptyMap();
}

const ValueList &Value::listRef() const
{
    return isList() ? *std::get<std::shared_ptr<const ValueList>>(m_v) : emptyList();
}

ValueMap Value::toMap() const { return mapRef(); }
ValueList Value::toList() const { return listRef(); }

uint64_t Value::refOid() const
{
    return isRef() ? std::get<ObjRef>(m_v).oid : 0;
}

const Value &Value::get(std::string_view key) const
{
    if (!isMap())
        return invalidValue();
    const ValueMap &m = mapRef();
    const auto it = m.find(std::string(key));
    return it == m.end() ? invalidValue() : it->second;
}

bool Value::contains(std::string_view key) const
{
    return isMap() && mapRef().count(std::string(key)) > 0;
}

bool Value::operator==(const Value &o) const
{
    const auto numeric = [](Type t) { return t == Type::Bool || t == Type::Int || t == Type::UInt || t == Type::Double; };
    if (type() != o.type()) {
        if (!numeric(type()) || !numeric(o.type()))
            return false;
        if (type() == Type::Double || o.type() == Type::Double)
            return toDouble() == o.toDouble();
        // A negative int never equals an unsigned value, however its bits read.
        const bool neg = type() == Type::Int && toLongLong() < 0, oneg = o.type() == Type::Int && o.toLongLong() < 0;
        if (neg || oneg)
            return neg && oneg ? toLongLong() == o.toLongLong()
                               : (neg ? o.type() != Type::UInt && toLongLong() == o.toLongLong()
                                      : type() != Type::UInt && toLongLong() == o.toLongLong());
        return toULongLong() == o.toULongLong();
    }
    switch (type()) {
    case Type::Invalid: return true;
    case Type::Map: return mapRef() == o.mapRef();
    case Type::List: return listRef() == o.listRef();
    default: return m_v == o.m_v;
    }
}

Json Value::toJson() const
{
    switch (type()) {
    case Type::Invalid: return nullptr;
    case Type::Bool: return std::get<bool>(m_v);
    case Type::Int: return std::get<int64_t>(m_v);
    case Type::UInt: return std::get<uint64_t>(m_v);
    case Type::Double: return std::get<double>(m_v);
    case Type::String: return std::get<std::string>(m_v);
    case Type::Bytes: return std::string(std::get<Bytes>(m_v));
    case Type::Ref: return nullptr;   // QJsonValue::fromVariant of an ObjRef (a custom type): null
    case Type::Map: {
        Json o = Json::object();
        for (const auto &[k, v] : mapRef())
            o[k] = v.toJson();
        return o;
    }
    case Type::List: {
        Json a = Json::array();
        for (const Value &v : listRef())
            a.push_back(v.toJson());
        return a;
    }
    }
    return nullptr;
}

Value Value::fromJson(const Json &j)
{
    switch (j.type()) {
    case Json::value_t::boolean: return j.get<bool>();
    case Json::value_t::number_integer: return j.get<int64_t>();
    case Json::value_t::number_unsigned: return j.get<uint64_t>();
    case Json::value_t::number_float: return j.get<double>();
    case Json::value_t::string: return j.get<std::string>();
    case Json::value_t::array: {
        ValueList l;
        l.reserve(j.size());
        for (const Json &x : j)
            l.push_back(fromJson(x));
        return l;
    }
    case Json::value_t::object: {
        ValueMap m;
        for (auto it = j.begin(); it != j.end(); ++it)
            m.emplace(it.key(), fromJson(it.value()));
        return m;
    }
    case Json::value_t::binary: {
        const auto &b = j.get_binary();
        return Bytes(std::string(reinterpret_cast<const char *>(b.data()), b.size()));
    }
    default: return {};
    }
}

} // namespace loom::intern2
