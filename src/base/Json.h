// The daemon's prop / IPC value: nlohmann::json (std::map keys, sorted like QVariantMap), plus a
// forgiving accessor layer with QVariant's conversion rules. Nothing here throws or asserts:
//   missing key / wrong type        -> 0, "", false, empty list
//   "14675" asked as a number       -> 14675 (QString::toLongLong; "3.7" -> 0 like Qt)
//   3.7 asked as an int             -> 4 (QVariant rounds doubles)
//   numbers / bools asked as string -> "14675", "0.25", "true"
//   "false" / "0" / "" as bool      -> false, any other string -> true
#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace loom::base {

using Json = nlohmann::json;

// Member access that never throws: a null Json when obj isn't an object or lacks the key.
const Json &jget(const Json &obj, std::string_view key);
bool jhas(const Json &obj, std::string_view key);
// Array element, null when out of range or not an array.
const Json &jat(const Json &arr, size_t i);

std::string jstr(const Json &v);
int64_t jint64(const Json &v);
int jint(const Json &v);
uint64_t juint64(const Json &v);
double jdouble(const Json &v);
bool jbool(const Json &v);
// QVariant::toStringList(): an array's elements as strings, a lone string as a one-element list.
std::vector<std::string> jstringList(const Json &v);

inline std::string jstr(const Json &obj, std::string_view key) { return jstr(jget(obj, key)); }
inline int64_t jint64(const Json &obj, std::string_view key) { return jint64(jget(obj, key)); }
inline int jint(const Json &obj, std::string_view key) { return jint(jget(obj, key)); }
inline uint64_t juint64(const Json &obj, std::string_view key) { return juint64(jget(obj, key)); }
inline double jdouble(const Json &obj, std::string_view key) { return jdouble(jget(obj, key)); }
inline bool jbool(const Json &obj, std::string_view key) { return jbool(jget(obj, key)); }

// QVariantMap::value(key, default): the default only when the key is missing.
std::string jstrOr(const Json &obj, std::string_view key, std::string_view def);
bool jboolOr(const Json &obj, std::string_view key, bool def);
int64_t jint64Or(const Json &obj, std::string_view key, int64_t def);
// QJsonValue::toString(default): the default unless the member is a JSON string.
std::string jstrictStr(const Json &obj, std::string_view key, std::string_view def = {});

// Serialize without ever throwing: invalid UTF-8 becomes U+FFFD. indent -1 = compact.
std::string dumpJson(const Json &v, int indent = -1);
// QJsonDocument::toJson() (indented, 4 spaces, trailing newline).
std::string dumpJsonIndented(const Json &v);
// Parse without throwing; a discarded value becomes null and *ok false.
Json parseJson(std::string_view text, bool *ok = nullptr);
// QJsonDocument::fromJson(text).object(): an empty object unless the text is a JSON object.
Json parseJsonObject(std::string_view text);

} // namespace loom::base
