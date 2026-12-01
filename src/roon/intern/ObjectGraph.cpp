#include "ObjectGraph.h"
#include "Wire.h"

#include <QRegularExpression>

namespace loom::intern {

namespace {

QString shortMemberName(const QString &full)
{
    const qsizetype i = full.lastIndexOf(QLatin1String("::"));
    return i >= 0 ? full.mid(i + 2) : full;
}

bool typeEndsWith(const QString &typeName, const QString &shortName)
{
    if (typeName == shortName)
        return true;
    return typeName.size() > shortName.size() && typeName.endsWith(shortName)
        && typeName.at(typeName.size() - shortName.size() - 1) == QLatin1Char('.');
}

} // namespace

quint64 RoonObject::ref(const QString &name) const
{
    const QVariant v = fields.value(name);
    if (v.canConvert<ObjRef>() && v.metaType() == QMetaType::fromType<ObjRef>())
        return v.value<ObjRef>().oid;
    return 0;
}

ObjectGraph::ObjectGraph(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<ObjRef>();
}

bool ObjectGraph::ingest(const Frame &frame)
{
    if (frame.isResponse)
        return false;
    BinaryReader r(frame.body);
    switch (frame.cmd) {
    case SrvDefType: defineType(r); return true;
    case SrvPushObj: pushObj(r, true); return true;
    case SrvPushStub: pushObj(r, false); return true;
    case SrvUpdateObj: pushObj(r, true); return true;
    case SrvFlush: emit flushed(); return true;
    case SrvFlushResume: emit flushResumed(); return true;
    case SrvDefEvent: {
        const int id = int(r.flexInt());
        const QString name = r.string().value_or(QString());
        if (r.ok())
            m_eventNames.insert(id, name);
        return true;
    }
    case SrvEvent: {
        const quint64 oid = r.flexLong();
        const int id = int(r.flexInt());
        if (r.ok())
            emit eventReceived(oid, m_eventNames.value(id), frame.body.mid(r.pos()));
        return true;
    }
    default: return false;
    }
}

void ObjectGraph::defineType(BinaryReader &r)
{
    TypeDef def;
    def.id = int(r.flexInt());
    def.name = r.string().value_or(QString());
    const quint32 count = r.flexInt();
    for (quint32 i = 0; i < count && r.ok(); ++i) {
        const QString full = r.string().value_or(QString());
        def.memberFullNames.append(full);
        def.memberNames.append(shortMemberName(full));
        def.memberTypes.append(PropType(r.integer()));
    }
    if (!r.ok())
        return;

    static const QRegularExpression dataListRe(QStringLiteral("(?:^|\\.)DataList<(.+)>$"));
    static const QRegularExpression queryRe(QStringLiteral("(^|\\.)(Query|VirtualQuery)<|\\.Query$"));
    if (const auto m = dataListRe.match(def.name); m.hasMatch()) {
        def.isDataList = true;
        const QString el = m.captured(1);
        // DataList<T>_Proxy.Populate reads count, then T values.
        static const QHash<QString, PropType> prims = {
            {QStringLiteral("string"), PropType::String}, {QStringLiteral("int"), PropType::Int},
            {QStringLiteral("long"), PropType::Long}, {QStringLiteral("double"), PropType::Double},
            {QStringLiteral("float"), PropType::Float}, {QStringLiteral("System.DateTime"), PropType::DateTime},
        };
        // These enum adapters use ReadInteger in the installed API.
        static const QStringList integerEnums = {
            QStringLiteral("DsdStrategy"), QStringLiteral("MediaSource"), QStringLiteral("TidalStreamFormat"),
            QStringLiteral("QobuzStreamFormat"), QStringLiteral("KKBoxStreamFormat"), QStringLiteral("NugsStreamFormat"),
        };
        if (prims.contains(el))
            def.elementCodec = prims.value(el);
        else if (std::ranges::any_of(integerEnums, [&](const QString &e) {
                     return el == QLatin1String("Sooloos.Broker.Api.") + e || el == QLatin1String("Roon.Broker.Api.") + e;
                 }))
            def.elementCodec = PropType::Int;
        else
            def.elementCodec = PropType::Object;
    } else if (queryRe.match(def.name).hasMatch()) {
        def.isQuery = true;
    }
    m_types.insert(def.id, def);
    emit typeDefined(def.id, def.name);
}

void ObjectGraph::pushObj(BinaryReader &r, bool populate)
{
    const quint64 oid = r.flexLong();
    const int typeId = int(r.flexInt());
    if (!r.ok())
        return;
    const auto defIt = m_types.constFind(typeId);
    const TypeDef *def = defIt != m_types.cend() ? &*defIt : nullptr;

    RoonObject incoming;
    incoming.oid = oid;
    incoming.typeId = typeId;
    incoming.typeName = def ? def->name : QStringLiteral("#%1").arg(typeId);
    incoming.isCollection = def && (def->isDataList || def->isQuery);

    if (populate && def) {
        incoming.loaded = true;
        if (def->isDataList) {
            const qint32 count = r.integer();
            // A missing count must not look like a complete empty list.
            incoming.count = r.ok() ? count : -1;
            for (qint32 i = 0; i < count && !r.atEnd(); ++i) {
                QVariant v = readValue(r, def->elementCodec);
                if (!r.ok())
                    break;   // don't invent a ref from a truncated varint
                incoming.items.append(v);
            }
        } else if (def->isQuery) {
            // Query<T>: built-in count at wire index 1 (no DEFTYPE members), 0 ends it,
            // then `count` items inline, when the body still has bytes.
            qint32 count = 0;
            for (;;) {
                const quint32 idx = r.flexInt();
                if (!r.ok() || idx == 0)
                    break;
                if (idx == 1)
                    count = r.integer();
                else
                    break;
            }
            for (qint32 i = 0; i < count && !r.atEnd(); ++i) {
                QVariant v = readValue(r, PropType::Object);
                if (!r.ok())
                    break;
                incoming.items.append(v);
            }
            incoming.count = count;
        } else {
            // Sparse fields: 1-based member index (0 terminates), then the value.
            for (;;) {
                const quint32 idx = r.flexInt();
                if (!r.ok() || idx == 0)
                    break;
                if (idx > quint32(def->memberTypes.size()))
                    break;   // unknown index: can't skip what we can't size
                QVariant v = readValue(r, def->memberTypes.at(idx - 1));
                if (!r.ok())
                    break;
                incoming.fields.insert(def->memberNames.at(idx - 1), v);
            }
        }
    }

    auto it = m_objects.find(oid);
    const bool created = it == m_objects.end();
    if (created) {
        m_objects.insert(oid, std::move(incoming));
    } else if (populate) {
        // A later populate replaces the object: the official proxies' Populate(initial: false)
        // calls Reset() (every field back to its default) before reading, and the Core sends whole
        // objects sparsely, so a field that went false/0/null is simply absent. Merging here kept
        // stale values (MUSE AutoApply/IsBypassFilters stayed true after the Core turned them off).
        it->typeId = incoming.typeId;
        it->typeName = incoming.typeName;
        it->isCollection = incoming.isCollection;
        it->loaded = it->loaded || incoming.loaded;
        it->fields = std::move(incoming.fields);
        if (incoming.isCollection) {
            it->count = incoming.count;
            it->items = std::move(incoming.items);
        }
    } else {
        return;   // PUSHSTUB on a known object adds a reference, nothing else
    }
    emit objectChanged(oid, m_objects.value(oid).typeName, created);
}

QVariant ObjectGraph::readValue(BinaryReader &r, PropType t) const
{
    switch (t) {
    case PropType::Int:
    case PropType::Char:
    case PropType::Enum: return r.integer();
    case PropType::Long: return qulonglong(r.flexLong());
    case PropType::DateTime: return qulonglong(r.flexLong());   // raw .NET DateTime.ToBinary
    case PropType::Bool: return r.boolean();
    case PropType::Guid: return r.guid();
    case PropType::Sooid: return r.sooid();
    case PropType::Double: return r.f64();
    case PropType::Float: return r.f32();
    case PropType::NullableInt:
    case PropType::NullableChar:
    case PropType::NullableEnum: return r.boolean() ? QVariant(r.integer()) : QVariant();
    case PropType::NullableLong:
    case PropType::NullableDateTime: return r.boolean() ? QVariant(qulonglong(r.flexLong())) : QVariant();
    case PropType::NullableBool: {
        const quint8 b = r.byte();
        return b == 0 ? QVariant(false) : b == 1 ? QVariant(true) : QVariant();
    }
    case PropType::NullableGuid: return r.boolean() ? QVariant(r.guid()) : QVariant();
    case PropType::NullableSooid: {
        const qint32 len = r.integer();
        return len < 0 ? QVariant() : QVariant(r.bytes(len));
    }
    case PropType::NullableDouble: return r.boolean() ? QVariant(r.f64()) : QVariant();
    case PropType::NullableFloat: return r.boolean() ? QVariant(r.f32()) : QVariant();
    case PropType::String: {
        auto s = r.string();
        return s ? QVariant(*s) : QVariant();
    }
    case PropType::ByteArray:
    case PropType::Message: {
        auto b = r.byteArray();
        return b ? QVariant(*b) : QVariant();
    }
    case PropType::Object: {
        const quint64 marker = r.flexLong();
        if (marker == 0)
            return {};
        if (marker != 1)
            return QVariant::fromValue(ObjRef{marker});
        // Inline value object: typeId, len, then len bytes of sparse fields.
        const int tid = r.integer();
        const qint32 len = r.integer();
        const QByteArray sub = r.bytes(len);
        const auto defIt = m_types.constFind(tid);
        if (defIt == m_types.cend())
            return QVariantMap{{QStringLiteral("$inline"), tid}};
        BinaryReader sr(sub);
        QVariantMap obj;
        obj.insert(QStringLiteral("$type"), defIt->name);
        for (;;) {
            const quint32 idx = sr.flexInt();
            if (!sr.ok() || idx == 0 || idx > quint32(defIt->memberTypes.size()))
                break;
            QVariant v = readValue(sr, defIt->memberTypes.at(idx - 1));
            if (!sr.ok())
                break;
            obj.insert(defIt->memberNames.at(idx - 1), v);
        }
        return obj;
    }
    case PropType::LengthPrefixed: {
        const qint32 len = r.integer();
        return r.bytes(len);
    }
    }
    r.bytes(-1);   // unknown type: poison the reader
    return {};
}

QVariantList ObjectGraph::decodeInlineList(const QByteArray &body, PropType element) const
{
    QVariantList out;
    if (body.isEmpty())
        return out;
    BinaryReader r(body);
    const quint32 n = r.flexInt();
    for (quint32 i = 0; i < n && r.ok(); ++i) {
        QVariant v = readValue(r, element);
        if (!r.ok())
            break;
        out.append(v);
    }
    return out;
}

const RoonObject *ObjectGraph::object(quint64 oid) const
{
    auto it = m_objects.constFind(oid);
    return it == m_objects.cend() ? nullptr : &*it;
}

QList<const RoonObject *> ObjectGraph::byType(const QString &shortName) const
{
    QList<const RoonObject *> out;
    for (const auto &o : m_objects)
        if (typeEndsWith(o.typeName, shortName))
            out.append(&o);
    return out;
}

const RoonObject *ObjectGraph::first(const QString &shortName) const
{
    for (const auto &o : m_objects)
        if (typeEndsWith(o.typeName, shortName))
            return &o;
    return nullptr;
}

QList<const RoonObject *> ObjectGraph::resolveItems(const RoonObject *collection) const
{
    QList<const RoonObject *> out;
    if (!collection)
        return out;
    for (const QVariant &v : collection->items) {
        if (v.metaType() == QMetaType::fromType<ObjRef>())
            if (const RoonObject *o = object(v.value<ObjRef>().oid))
                out.append(o);
    }
    return out;
}

const TypeDef *ObjectGraph::type(int id) const
{
    auto it = m_types.constFind(id);
    return it == m_types.cend() ? nullptr : &*it;
}

QVariant ObjectGraph::decodeReturnValue(const QByteArray &payload) const
{
    BinaryReader r(payload);
    return readValue(r, PropType::Object);
}

QSet<quint64> ObjectGraph::reachableFrom(const QList<quint64> &roots) const
{
    QSet<quint64> seen;
    QList<quint64> stack = roots;
    std::function<void(const QVariant &)> visitValue = [&](const QVariant &v) {
        if (v.metaType() == QMetaType::fromType<ObjRef>()) {
            const quint64 oid = v.value<ObjRef>().oid;
            if (!seen.contains(oid))
                stack.append(oid);
        } else if (v.metaType() == QMetaType::fromType<QVariantMap>()) {
            const QVariantMap m = v.toMap();
            for (const QVariant &x : m)
                visitValue(x);
        } else if (v.metaType() == QMetaType::fromType<QVariantList>()) {
            for (const QVariant &x : v.toList())
                visitValue(x);
        }
    };
    while (!stack.isEmpty()) {
        const quint64 oid = stack.takeLast();
        if (seen.contains(oid))
            continue;
        seen.insert(oid);
        const RoonObject *o = object(oid);
        if (!o)
            continue;
        for (const QVariant &v : o->fields)
            visitValue(v);
        for (const QVariant &v : o->items)
            visitValue(v);
    }
    return seen;
}

QVariantList ObjectGraph::decodeListReturn(const QByteArray &payload) const
{
    QVariantList out;
    BinaryReader r(payload);
    r.flexInt();   // body length
    const quint32 n = r.flexInt();
    for (quint32 i = 0; i < n && r.ok() && !r.atEnd(); ++i) {
        QVariant v = readValue(r, PropType::Object);
        if (!r.ok())
            break;
        out.append(v);
    }
    return out;
}

void ObjectGraph::forget(const QList<quint64> &oids)
{
    for (quint64 oid : oids)
        m_objects.remove(oid);
}

} // namespace loom::intern
