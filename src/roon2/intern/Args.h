// Method arguments and by-value structs.
// Ported from roon-internal-api/src/proto/{serializer,structs}.ts and
// catalog/signature.ts (MIT).
#pragma once

#include "Value.h"
#include "Wire.h"

#include <string>
#include <utility>
#include <vector>

namespace loom::intern2 {

class Remoting;

// Struct members to encode: short (or full) member name -> value. Text is std::string, a
// pre-serialized member (a nested struct, a list body) is Bytes, an object ref is its oid.
using Fields = std::vector<std::pair<std::string, Value>>;

// Positional argument block: each non-callback parameter in order.
class Args {
public:
    Args &sooid(std::string_view v) { m_w.sooid(v); return *this; }
    Args &guid(std::string_view v) { m_w.guid(v); return *this; }   // System.Guid: 16 raw bytes, .NET order
    Args &ref(uint64_t oid) { m_w.flexLong(oid); return *this; }   // 0 = null
    Args &enumValue(int v) { m_w.flexInt(v); return *this; }
    Args &str(std::string_view v) { m_w.string(v); return *this; }
    Args &nullStr() { m_w.nullString(); return *this; }
    Args &boolean(bool v) { m_w.boolean(v); return *this; }
    Args &integer(int32_t v) { m_w.integer(v); return *this; }
    Args &int64(uint64_t v) { m_w.flexLong(v); return *this; }
    Args &f64(double v) { m_w.f64(v); return *this; }
    Args &bytes(std::string_view v) { m_w.byteArray(v); return *this; }
    Args &nullBytes() { m_w.nullByteArray(); return *this; }   // what a null QByteArray wrote
    Args &raw(std::string_view v) { m_w.raw(v); return *this; }
    // IEnumerable<T>: flexInt(bodyLen) + flexInt(count) + elements
    // (validated byte-for-byte against the official client's FavoriteOrBan).
    Args &collection(const std::vector<Bytes> &elements);
    Args &refCollection(const std::vector<uint64_t> &oids);

    const Bytes &data() const { return m_w.data(); }

private:
    BinaryWriter m_w;
};

struct StructMember {
    std::string fullName;    // "string Sooloos.Broker.Api.SearchParameters::Terms"
    std::string shortName;   // "Terms"
    int propType = 0;
};

// The 296 schemas generated from Roon.Broker.Api.dll by the reference project (compiled in).
const std::vector<StructMember> *structSchema(const std::string &typeName);

// Serialize a member value by PropType (Nullable* get their presence framing).
Bytes serializeValue(int propType, const Value &v);

// Inline value struct: flexLong(1) + flexInt(typeId) + flexInt(len) + sparse fields.
// Fields are keyed by short or full member name; the type gets DEFTYPE'd once
// with its full canonical schema.
Bytes buildStruct(Remoting &remoting, const std::string &typeName, const Fields &fields);
// A by-value struct the Core sent (ObjectGraph's decoded map), encoded back: the members it
// carries, in schema order, object refs as oids. For calls that take back what they were given
// (Library::RemoveRecent(RecentItem)).
Bytes rebuildStruct(Remoting &remoting, const std::string &typeName, const ValueMap &decoded);

// Transport::PlaySwim's SwimParameters the way the official client's play_genres / play_tags /
// play_composers fill them (Roon.Client.Models.brooexposure_BROKERZone): the seed list in
// seedMember (e.g. "Genres", pre-serialized), BrokerId (16 bytes, left out otherwise),
// Priority Now, PreplayTrackFromSeed, IncludeHidden (the client's Show hidden setting), and by how:
// "now" -> LimitToSeed; "shuffle" -> LimitToSeed + LimitToLibrary; "radio" -> neither.
Bytes swimParameters(Remoting &remoting, const std::string &seedMember, const Bytes &seed, const Bytes &brokerId,
                     const std::string &how, bool includeHidden);

// One EditOptionalRef<T> the way Roon.Client.Models.EditRefUnit.Save(EditOptionalRef<T>) fills it:
// nothing when unchanged; metadata -> PreferLocalValue false + ClearEdits; custom -> ClearEdits +
// EditValue (value: a ref oid for GenreLite, 0 = null; a string, invalid = null) + ClearBaseValue.
struct OptionalRefSave {
    bool changed = false;
    bool custom = false;
    Value value;
};
Bytes editOptionalRef(Remoting &remoting, const std::string &typeArg, const OptionalRefSave &unit);
// Library::Edit's LibraryEdit{Genres: [GenreEdit{Genre, Parent: EditOptionalRef<GenreLite>,
// Description: EditOptionalRef<string>}]} (Roon.Client.Models.GenreEdit.method_save).
Bytes libraryGenreEdit(Remoting &remoting, const std::string &genre, const OptionalRefSave &parent,
                       const OptionalRefSave &description);

// Wire DEFMETHOD signature, e.g.
// Sooloos.Broker.Api.Library::UnifiedSearch(Sooloos.Broker.Api.SearchParameters, Base.ResultCallback<...>)
std::string formatType(const std::string &t);
std::string methodSignature(const std::string &service, const std::string &method,
                            const std::vector<std::string> &paramTypes);

// Queue::MoveItems(IEnumerable<TransportItem> items, InsertionPoint (After 2, Before 3),
// TransportItem relative_to_item, ResultCallback): deep-roon control.ts queueMove.
inline Bytes queueMoveArgs(uint64_t item, uint64_t relativeTo, bool before)
{
    return Args().refCollection({item}).enumValue(before ? 3 : 2).ref(relativeTo).data();
}
// Playlists::CreatePlaylist(Profile, string name, string description, bool overwrite_on_duplicate_name,
// ResultCallback<Playlist>): an empty playlist, no description, never overwriting one.
inline Bytes createPlaylistArgs(uint64_t profileOid, const std::string &name)
{
    return Args().ref(profileOid).str(name).str(std::string()).boolean(false).data();
}

} // namespace loom::intern2
