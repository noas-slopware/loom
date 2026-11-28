// Method arguments and by-value structs.
// Ported from roon-internal-api/src/proto/{serializer,structs}.ts and
// catalog/signature.ts (MIT).
#pragma once

#include "Wire.h"

#include <QList>
#include <QString>
#include <QVariant>

namespace loom::intern {

class Remoting;

// Positional argument block: each non-callback parameter in order.
class Args {
public:
    Args &sooid(const QByteArray &v) { m_w.sooid(v); return *this; }
    Args &guid(const QByteArray &v) { m_w.guid(v); return *this; }   // System.Guid: 16 raw bytes, .NET order
    Args &ref(quint64 oid) { m_w.flexLong(oid); return *this; }   // 0 = null
    Args &enumValue(int v) { m_w.flexInt(v); return *this; }
    Args &str(const QString &v) { m_w.string(v); return *this; }
    Args &nullStr() { m_w.nullString(); return *this; }
    Args &boolean(bool v) { m_w.boolean(v); return *this; }
    Args &integer(qint32 v) { m_w.integer(v); return *this; }
    Args &int64(quint64 v) { m_w.flexLong(v); return *this; }
    Args &f64(double v) { m_w.f64(v); return *this; }
    Args &bytes(const QByteArray &v) { m_w.byteArray(v); return *this; }
    Args &raw(const QByteArray &v) { m_w.raw(v); return *this; }
    // IEnumerable<T>: flexInt(bodyLen) + flexInt(count) + elements
    // (validated byte-for-byte against the official client's FavoriteOrBan).
    Args &collection(const QList<QByteArray> &elements);
    Args &refCollection(const QList<quint64> &oids);

    const QByteArray &data() const { return m_w.data(); }

private:
    BinaryWriter m_w;
};

struct StructMember {
    QString fullName;    // "string Sooloos.Broker.Api.SearchParameters::Terms"
    QString shortName;   // "Terms"
    int propType = 0;
};

// The 296 schemas generated from Roon.Broker.Api.dll by the reference project.
const QList<StructMember> *structSchema(const QString &typeName);

// Serialize a member value by PropType (Nullable* get their presence framing).
QByteArray serializeValue(int propType, const QVariant &v);

// Inline value struct: flexLong(1) + flexInt(typeId) + flexInt(len) + sparse fields.
// Fields are keyed by short or full member name; the type gets DEFTYPE'd once
// with its full canonical schema.
QByteArray buildStruct(Remoting &remoting, const QString &typeName, const QList<std::pair<QString, QVariant>> &fields);
// A by-value struct the Core sent (ObjectGraph's decoded map), encoded back: the members it
// carries, in schema order, object refs as oids. For calls that take back what they were given
// (Library::RemoveRecent(RecentItem)).
QByteArray rebuildStruct(Remoting &remoting, const QString &typeName, const QVariantMap &decoded);

// Transport::PlaySwim's SwimParameters the way the official client's play_genres / play_tags /
// play_composers fill them (Roon.Client.Models.brooexposure_BROKERZone): the seed list in
// seedMember (e.g. "Genres", pre-serialized), BrokerId (16 bytes, left out otherwise),
// Priority Now, PreplayTrackFromSeed, IncludeHidden (the client's Show hidden setting), and by how:
// "now" -> LimitToSeed; "shuffle" -> LimitToSeed + LimitToLibrary; "radio" -> neither.
QByteArray swimParameters(Remoting &remoting, const QString &seedMember, const QByteArray &seed,
                          const QByteArray &brokerId, const QString &how, bool includeHidden);

// One EditOptionalRef<T> the way Roon.Client.Models.EditRefUnit.Save(EditOptionalRef<T>) fills it:
// nothing when unchanged; metadata -> PreferLocalValue false + ClearEdits; custom -> ClearEdits +
// EditValue (value: a ref oid for GenreLite, 0 = null; a string, invalid = null) + ClearBaseValue.
struct OptionalRefSave {
    bool changed = false;
    bool custom = false;
    QVariant value;
};
QByteArray editOptionalRef(Remoting &remoting, const QString &typeArg, const OptionalRefSave &unit);
// Library::Edit's LibraryEdit{Genres: [GenreEdit{Genre, Parent: EditOptionalRef<GenreLite>,
// Description: EditOptionalRef<string>}]} (Roon.Client.Models.GenreEdit.method_save).
QByteArray libraryGenreEdit(Remoting &remoting, const QString &genre, const OptionalRefSave &parent,
                            const OptionalRefSave &description);

// Wire DEFMETHOD signature, e.g.
// Sooloos.Broker.Api.Library::UnifiedSearch(Sooloos.Broker.Api.SearchParameters, Base.ResultCallback<...>)
QString formatType(const QString &t);
QString methodSignature(const QString &service, const QString &method, const QStringList &paramTypes);

// Queue::MoveItems(IEnumerable<TransportItem> items, InsertionPoint (After 2, Before 3),
// TransportItem relative_to_item, ResultCallback): deep-roon control.ts queueMove.
inline QByteArray queueMoveArgs(quint64 item, quint64 relativeTo, bool before)
{
    return Args().refCollection({item}).enumValue(before ? 3 : 2).ref(relativeTo).data();
}
// Playlists::CreatePlaylist(Profile, string name, string description, bool overwrite_on_duplicate_name,
// ResultCallback<Playlist>): an empty playlist, no description, never overwriting one.
inline QByteArray createPlaylistArgs(quint64 profileOid, const QString &name)
{
    return Args().ref(profileOid).str(name).str(QString()).boolean(false).data();
}

} // namespace loom::intern
