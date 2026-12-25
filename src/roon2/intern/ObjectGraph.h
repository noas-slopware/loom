// Generic decoder for the Core's object stream (DEFTYPE/PUSHOBJ/PUSHSTUB/UPDATEOBJ).
// Ported from roon-internal-api/src/proto/objects.ts (MIT), itself a port of
// RemotingClientV2.OnPushObj/OnPushStub/OnUpdateObj and PropertyMapping.
#pragma once

#include <utility>

#include "Frame.h"
#include "Value.h"
#include "Wire.h"

#include "base/Signal.h"

#include <string>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace loom::intern2 {

enum class PropType : int {
    Int, Long, Bool, Guid, Sooid, Double, Float, Char, DateTime, Enum,
    NullableInt, NullableLong, NullableBool, NullableGuid, NullableSooid,
    NullableDouble, NullableFloat, NullableChar, NullableDateTime, NullableEnum,
    String, ByteArray, Message, Object, LengthPrefixed,
};

struct TypeDef {
    int id = 0;
    std::string name;
    std::vector<std::string> memberNames;       // short names ("Title"), wire order
    std::vector<std::string> memberFullNames;   // as declared ("string Sooloos.Broker.Api.X::Title")
    std::vector<PropType> memberTypes;
    bool isDataList = false;
    bool isQuery = false;
    // DataDictionary<string, string> (ClientData.Data, Message.UserData): the proxy's Populate reads integer(count) +
    // (string key, string value) pairs, the whole dictionary every time. Kept as `items` of {Key, Value} maps.
    bool isStringDictionary = false;
    PropType elementCodec = PropType::Object;
    // The plain (not nullable) bool, enum and number members: what an absent one reads as (RoonObject::field).
    std::unordered_map<std::string, Value> defaults;
};

struct RoonObject {
    uint64_t oid = 0;
    int typeId = 0;
    const TypeDef *type = nullptr;                     // set once populated
    std::string typeName;                              // "Sooloos.Broker.Api.Zone"
    std::unordered_map<std::string, Value> fields;     // short member name -> value
    bool isCollection = false;
    int count = -1;                                    // collections: declared count
    ValueList items;                                   // collections: decoded items (ObjRef or values)
    bool loaded = false;                               // false for stubs that never got populated

    // The Core leaves members at their default out, and Roon's proxies reset to the default before they read: an absent
    // plain bool, enum or number is false / 0. Invalid means a null (nullable members, strings, refs), a stub, or a member
    // the type doesn't have; an absent id (Int64) stays invalid too, since 0 is no id.
    const Value &field(const std::string &name) const;
    std::string str(const std::string &name) const { return field(name).toString(); }
    uint64_t ref(const std::string &name) const { return field(name).refOid(); }   // 0 when absent or not a ref
};

class ObjectGraph {
public:
    ObjectGraph() = default;
    ObjectGraph(const ObjectGraph &) = delete;
    ObjectGraph &operator=(const ObjectGraph &) = delete;

    // Returns true if the frame was a type/object frame.
    bool ingest(const Frame &frame);

    // Pointers stay valid until the object is forgotten (node-based map).
    const RoonObject *object(uint64_t oid) const;
    std::vector<const RoonObject *> byType(const std::string &shortName) const;   // "Zone" matches "*.Zone"
    // The first object of a type. Qt's QHash gave an arbitrary one; this gives the lowest oid,
    // so the pick is the same every run.
    const RoonObject *first(const std::string &shortName) const;
    // Every object whose type name ends with ".<shortName>" (or is it), in oid order.
    std::vector<const RoonObject *> objectsOfType(const std::string &shortName) const;
    std::vector<const RoonObject *> resolveItems(const RoonObject *collection) const;
    size_t objectCount() const { return m_objects.size(); }
    size_t typeCount() const { return m_types.size(); }
    const TypeDef *type(int id) const;

    // Decode a method return value that uses the Object (GetObject) encoding.
    Value decodeReturnValue(const Bytes &payload) const;
    // Decode an IList<T> return: flexInt(bodyLen) + flexInt(count) + count Object values
    // (seen on the wire for Tidal::GetGenres).
    ValueList decodeListReturn(const Bytes &payload) const;
    // A LengthPrefixed list body of inline value structs: flexInt(count) + count Object values.
    ValueList decodeInlineList(const Bytes &body, PropType element = PropType::Object) const;
    // A LengthPrefixed IList<Tuple<string, string>> body (ExtendedTrackInfo.FileTagsMulti, TrackExportInfo.FileTags):
    // flexInt(count), then per tuple an integer the client skips and the two strings in line (the generated adapters,
    // e.g. Roon_Broker_Api_TrackExportInfo_Adapter.cs case 7). No marker or type id: decodeInlineList does not apply.
    static std::vector<std::pair<std::string, std::string>> decodeStringPairs(const Bytes &body);

    // Drop objects the client released (GCOBJS bookkeeping lives in Session).
    void forget(const std::vector<uint64_t> &oids);

    // Every object reachable from roots through refs in fields, items and inline values.
    std::unordered_set<uint64_t> reachableFrom(const std::vector<uint64_t> &roots) const;
    std::vector<uint64_t> allOids() const;

    std::string eventName(int eventId) const;

    loom::base::Signal<int, const std::string &> typeDefined;
    loom::base::Signal<uint64_t, const std::string &, bool> objectChanged;   // oid, typeName, created
    loom::base::Signal<> flushed;          // FLUSH: end of a batch of pushes
    loom::base::Signal<> flushResumed;
    // EVENT: oid that fired, its DEFEVENT name ("Sooloos.Broker.Api.VirtualAlbumLiteQuery::Page"),
    // and the raw argument bytes after (oid, eventId).
    loom::base::Signal<uint64_t, const std::string &, const Bytes &> eventReceived;

private:
    void defineType(BinaryReader &r);
    void pushObj(BinaryReader &r, bool populate);
    Value readValue(BinaryReader &r, PropType t) const;

    std::unordered_map<int, TypeDef> m_types;
    std::unordered_map<uint64_t, RoonObject> m_objects;
    // Type name -> oids of that type. byType()/first() match a short name against the few hundred
    // distinct type names instead of every object (tens of thousands with a library loaded).
    std::unordered_map<std::string, std::set<uint64_t>> m_oidsByType;
    std::unordered_map<int, std::string> m_eventNames;
};

} // namespace loom::intern2
