// Roon's Sooloos.Msg messages in their FSE binary form: what a SENDMSG carries (the ConnectRequest
// loomd replays) and what the Core answers to it (ConnectResponse, InvalidVersionResponse,
// UpdatesChangedResponse). Format from the Core's FSE.dll (FSE.BinaryWriter / BinaryReader) and
// Messaging.dll (FSEMessageWriter, FSEMessageHelper.EncodeBinaryMessage):
//   int32 BE 1 (header), then elements: [length 1-4 bytes] [type byte] [name: len byte + UTF-8, or
//   0x80|index into a 128-entry most-recently-used list of earlier names, or 0 for none] [payload].
//   The message itself is an element list named after its type; EncodeBinaryMessage closes it twice.
//   Payloads: String / ByteStream / Sooid int32 BE length + bytes, Int32 / Int64 BE, Guid .NET byte
//   order, Double little-endian, Boolean none (type 134 true, 135 false), ElementList nested up to an
//   EndOfElementList (length 5, type 3, no name), Document a uint32 version + nested.
#pragma once

#include "base/Bytes.h"
#include "base/Json.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace loom::intern2 {

using loom::base::Bytes;
using loom::base::Json;

// The message as {"_type": "<Sooloos.Msg... type name>", <field>: value, ...}: strings, numbers,
// booleans, guids as "xxxxxxxx-xxxx-..." text, byte streams and sooids as lower-case hex, nested
// objects as objects. nullopt for anything that isn't one.
std::optional<Json> decodeFseMessage(const Bytes &body);

// A message with string fields only (the update requests have none), as EncodeBinaryMessage writes it.
Bytes encodeFseMessage(const std::string &typeName, const std::vector<std::pair<std::string, std::string>> &stringFields = {});

} // namespace loom::intern2
