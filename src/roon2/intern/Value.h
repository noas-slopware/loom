// The object graph's value type: what QVariant held in the Qt port. Graph values are not JSON:
// they keep object refs, raw bytes (distinct from text), inline structs (maps with "$type") and
// the full uint64 range. Conversion to JSON happens only at the prop boundary (toJson()).
//
// Conversions follow QVariant (Qt 6) so ported code reads the same:
//   toBool    bool; numbers != 0; text/bytes: not "", "0" or "false" (any case); else false
//   toInt     numbers (doubles rounded, wider ints truncated); text/bytes parsed as base-10 int,
//             surrounding whitespace allowed ("3.7" -> 0); refs, maps, lists -> 0
//   toLongLong / toULongLong the same at 64 bits (negative ints wrap into uint64 like Qt)
//   toDouble  numbers; text/bytes parsed
//   toString  text; bytes as UTF-8 (invalid -> U+FFFD); numbers formatted like QString::number;
//             bools "true"/"false"; refs, maps, lists, invalid -> ""
//   toByteArray bytes; text as UTF-8; numbers/bools as their text
//   operator== same kind and value; numbers (bool included) compare numerically across kinds
#pragma once

#include "base/Bytes.h"
#include "base/Json.h"

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace loom::intern2 {

using loom::base::Bytes;
using loom::base::Json;

// A by-reference value: another object in the graph.
struct ObjRef {
    uint64_t oid = 0;
    bool operator==(const ObjRef &o) const = default;
};

class Value;
using ValueMap = std::map<std::string, Value>;   // sorted like QVariantMap
using ValueList = std::vector<Value>;

class Value {
public:
    enum class Type { Invalid, Bool, Int, UInt, Double, String, Bytes, Ref, Map, List };

    Value() = default;
    Value(bool v) : m_v(v) {}
    Value(int v) : m_v(int64_t(v)) {}
    Value(long v) : m_v(int64_t(v)) {}
    Value(long long v) : m_v(int64_t(v)) {}
    Value(unsigned v) : m_v(uint64_t(v)) {}
    Value(unsigned long v) : m_v(uint64_t(v)) {}
    Value(unsigned long long v) : m_v(uint64_t(v)) {}
    Value(double v) : m_v(v) {}
    Value(float v) : m_v(double(v)) {}
    Value(const char *s) : m_v(std::string(s ? s : "")) {}
    Value(std::string s) : m_v(std::move(s)) {}
    Value(std::string_view s) : m_v(std::string(s)) {}
    Value(Bytes b) : m_v(std::move(b)) {}
    Value(ObjRef r) : m_v(r) {}
    Value(ValueMap m) : m_v(std::make_shared<const ValueMap>(std::move(m))) {}
    Value(ValueList l) : m_v(std::make_shared<const ValueList>(std::move(l))) {}

    Type type() const { return Type(m_v.index()); }
    bool isValid() const { return type() != Type::Invalid; }
    bool isNull() const { return !isValid(); }
    bool isBool() const { return type() == Type::Bool; }
    bool isString() const { return type() == Type::String; }
    bool isBytes() const { return type() == Type::Bytes; }
    bool isRef() const { return type() == Type::Ref; }
    bool isMap() const { return type() == Type::Map; }
    bool isList() const { return type() == Type::List; }
    bool isNumber() const { return type() == Type::Int || type() == Type::UInt || type() == Type::Double; }

    bool toBool() const;
    int toInt() const;
    int64_t toLongLong() const;
    uint64_t toULongLong() const;
    double toDouble() const;
    std::string toString() const;
    Bytes toByteArray() const;
    std::vector<std::string> toStringList() const;
    // Copies like QVariant::toMap()/toList(); mapRef()/listRef() don't.
    ValueMap toMap() const;
    ValueList toList() const;
    const ValueMap &mapRef() const;
    const ValueList &listRef() const;
    // The oid of a Ref, 0 otherwise.
    uint64_t refOid() const;

    // Map member (QVariantMap::value): an invalid Value when absent or not a map.
    const Value &operator[](std::string_view key) const { return get(key); }
    const Value &get(std::string_view key) const;
    bool contains(std::string_view key) const;

    bool operator==(const Value &o) const;

    // The prop boundary: invalid -> null, bytes -> string (UTF-8, invalid sequences replaced when
    // dumped), refs -> null (QJsonValue::fromVariant
    // of the ObjRef custom type; checked against Qt 6.12), maps -> objects, lists -> arrays.
    Json toJson() const;
    // JSON from IPC -> Value: null invalid, numbers Int/UInt/Double, objects maps, binary bytes.
    static Value fromJson(const Json &j);

private:
    std::variant<std::monostate, bool, int64_t, uint64_t, double, std::string, Bytes, ObjRef,
                 std::shared_ptr<const ValueMap>, std::shared_ptr<const ValueList>>
        m_v;
};

} // namespace loom::intern2
