// IPC v1 constants and the Qt-compatible pieces loomd's wire depends on: socket names
// (src/core/IpcProtocol.h), one JSON line per message written like QJsonDocument::Compact, and
// QJsonValue's strict conversions, which DaemonServer / PublicLink apply to request and Core
// fields (unlike QVariant's, a wrong type gives the default: "50" is no int, 3.5 is no int).
#pragma once

#include "base/Json.h"

#include <string>
#include <string_view>

namespace loom::daemon2 {

using loom::base::Json;

namespace ipc {

inline constexpr int kProtocolVersion = 1;

// Names without a directory live in /tmp (never $TMPDIR: every frontend must find the same socket).
std::string socketPath(const std::string &name);
// $LOOM_DAEMON_SOCKET (trimmed) or /tmp/codes.noa.Loomd-<uid>.
std::string daemonSocketName();
// One message: compact JSON, byte for byte what QJsonDocument writes, plus '\n'.
std::string encodeMessage(const Json &obj);

} // namespace ipc

// QJsonValue::toInt(def): an integer that fits, or a double holding an integral value that fits; else def.
int qjInt(const Json &v, int def = 0);
// QJsonValue::toDouble(def): any number; else def.
double qjDouble(const Json &v, double def = 0);
// QJsonValue::toBool(def): only a JSON bool; else def.
bool qjBool(const Json &v, bool def = false);
// QJsonValue::toString(def): only a JSON string; else def.
std::string qjString(const Json &v, std::string_view def = {});
// QJsonValue::toObject() / toArray(): the value when it has that type, else empty.
Json qjObject(const Json &v);
Json qjArray(const Json &v);

// Member forms (QJsonObject::value(key).toX()).
inline int qjInt(const Json &o, std::string_view key, int def) { return qjInt(loom::base::jget(o, key), def); }
inline double qjDouble(const Json &o, std::string_view key, double def) { return qjDouble(loom::base::jget(o, key), def); }
inline bool qjBool(const Json &o, std::string_view key, bool def) { return qjBool(loom::base::jget(o, key), def); }
inline std::string qjString(const Json &o, std::string_view key, std::string_view def) { return qjString(loom::base::jget(o, key), def); }

// QVariantMap::value(key) with a missing key distinguished from null: the member or an empty object.
inline Json member(const Json &o, std::string_view key) { return loom::base::jget(o, key); }
// QVariant::toMap() / toList() on a JSON-born value: the object / array, else empty.
inline Json asObject(const Json &v) { return v.is_object() ? v : Json::object(); }
inline Json asArray(const Json &v) { return v.is_array() ? v : Json::array(); }

} // namespace loom::daemon2
