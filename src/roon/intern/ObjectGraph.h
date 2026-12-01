// Generic decoder for the Core's object stream (DEFTYPE/PUSHOBJ/PUSHSTUB/UPDATEOBJ).
// Ported from roon-internal-api/src/proto/objects.ts (MIT), itself a port of
// RemotingClientV2.OnPushObj/OnPushStub/OnUpdateObj and PropertyMapping.
#pragma once

#include "Frame.h"
#include "Wire.h"

#include <QHash>
#include <QSet>
#include <QObject>
#include <QVariant>

namespace loom::intern {

enum class PropType : int {
    Int, Long, Bool, Guid, Sooid, Double, Float, Char, DateTime, Enum,
    NullableInt, NullableLong, NullableBool, NullableGuid, NullableSooid,
    NullableDouble, NullableFloat, NullableChar, NullableDateTime, NullableEnum,
    String, ByteArray, Message, Object, LengthPrefixed,
};

// A by-reference value: another object in the graph.
struct ObjRef {
    quint64 oid = 0;
    bool operator==(const ObjRef &o) const { return oid == o.oid; }
};

struct TypeDef {
    int id = 0;
    QString name;
    QList<QString> memberNames;      // short names ("Title"), wire order
    QList<QString> memberFullNames;  // as declared ("string Sooloos.Broker.Api.X::Title")
    QList<PropType> memberTypes;
    bool isDataList = false;
    bool isQuery = false;
    PropType elementCodec = PropType::Object;
};

struct RoonObject {
    quint64 oid = 0;
    int typeId = 0;
    QString typeName;                // "Sooloos.Broker.Api.Zone"
    QVariantHash fields;             // short member name -> value
    bool isCollection = false;
    int count = -1;                  // collections: declared count
    QVariantList items;              // collections: decoded items (ObjRef or values)
    bool loaded = false;             // false for stubs that never got populated

    QVariant field(const QString &name) const { return fields.value(name); }
    QString str(const QString &name) const { return fields.value(name).toString(); }
    quint64 ref(const QString &name) const;   // 0 when absent or not a ref
};

class ObjectGraph : public QObject {
    Q_OBJECT
public:
    explicit ObjectGraph(QObject *parent = nullptr);

    // Returns true if the frame was a type/object frame.
    bool ingest(const Frame &frame);

    const RoonObject *object(quint64 oid) const;
    QList<const RoonObject *> byType(const QString &shortName) const;   // "Zone" matches "*.Zone"
    const RoonObject *first(const QString &shortName) const;
    QList<const RoonObject *> resolveItems(const RoonObject *collection) const;
    qsizetype objectCount() const { return m_objects.size(); }
    qsizetype typeCount() const { return m_types.size(); }
    const TypeDef *type(int id) const;

    // Decode a method return value that uses the Object (GetObject) encoding.
    QVariant decodeReturnValue(const QByteArray &payload) const;
    // Decode an IList<T> return: flexInt(bodyLen) + flexInt(count) + count Object values
    // (seen on the wire for Tidal::GetGenres).
    QVariantList decodeListReturn(const QByteArray &payload) const;
    // A LengthPrefixed list body of inline value structs: flexInt(count) + count Object values.
    QVariantList decodeInlineList(const QByteArray &body, PropType element = PropType::Object) const;

    // Drop objects the client released (GCOBJS bookkeeping lives in Session).
    void forget(const QList<quint64> &oids);

    // Every object reachable from roots through refs in fields, items and inline values.
    QSet<quint64> reachableFrom(const QList<quint64> &roots) const;
    QList<quint64> allOids() const { return m_objects.keys(); }

    QString eventName(int eventId) const { return m_eventNames.value(eventId); }

signals:
    void typeDefined(int typeId, const QString &name);
    void objectChanged(quint64 oid, const QString &typeName, bool created);
    void flushed();          // FLUSH: end of a batch of pushes
    void flushResumed();
    // EVENT: oid that fired, its DEFEVENT name ("Sooloos.Broker.Api.VirtualAlbumLiteQuery::Page"),
    // and the raw argument bytes after (oid, eventId).
    void eventReceived(quint64 oid, const QString &name, const QByteArray &args);

private:
    void defineType(BinaryReader &r);
    void pushObj(BinaryReader &r, bool populate);
    QVariant readValue(BinaryReader &r, PropType t) const;

    QHash<int, TypeDef> m_types;
    QHash<quint64, RoonObject> m_objects;
    QHash<int, QString> m_eventNames;
};

} // namespace loom::intern

Q_DECLARE_METATYPE(loom::intern::ObjRef)
