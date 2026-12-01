#include "Args.h"
#include "ObjectGraph.h"
#include "Remoting.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace loom::intern {

Args &Args::collection(const QList<QByteArray> &elements)
{
    BinaryWriter inner;
    inner.flexInt(elements.size());
    for (const auto &e : elements)
        inner.raw(e);
    m_w.flexInt(inner.size()).raw(inner.data());
    return *this;
}

Args &Args::refCollection(const QList<quint64> &oids)
{
    QList<QByteArray> els;
    els.reserve(oids.size());
    for (quint64 oid : oids)
        els.append(BinaryWriter().flexLong(oid).data());
    return collection(els);
}

namespace {

const QHash<QString, QList<StructMember>> &schemas()
{
    static const QHash<QString, QList<StructMember>> table = [] {
        QHash<QString, QList<StructMember>> t;
        // The generated catalog, then hand-checked types it lacks (see the extra file's comment).
        for (const char *path : {":/loom/intern/struct-schemas.json", ":/loom/intern/struct-schemas-extra.json"}) {
            QFile f{QString::fromLatin1(path)};
            if (!f.open(QIODevice::ReadOnly)) {
                qWarning("duxroon: struct schemas resource %s missing", path);
                continue;
            }
            const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
            for (auto it = root.begin(); it != root.end(); ++it) {
                if (!it.value().isArray())
                    continue;
                QList<StructMember> members;
                for (const QJsonValue &m : it.value().toArray()) {
                    const QJsonArray a = m.toArray();
                    members.append({a.at(0).toString(), a.at(1).toString(), a.at(2).toInt()});
                }
                t.insert(it.key(), members);
            }
        }
        return t;
    }();
    return table;
}

} // namespace

const QList<StructMember> *structSchema(const QString &typeName)
{
    const auto &t = schemas();
    auto it = t.constFind(typeName);
    if (it != t.cend())
        return &*it;
    // A closed one-parameter generic ("Sooloos.Broker.Api.EditOptionalRef<string>"): the catalog only
    // has the open type ("EditOptionalRef`1", members typed T). The Core names the closed type with the
    // argument in <> and puts that name in every member (its own DEFTYPEs, probed 2026-11-26:
    // "string Sooloos.Broker.Api.EditOptionalRefInfo<string>::LocalValue" (String),
    // "Sooloos.Broker.Api.GenreLite Sooloos.Broker.Api.EditOptionalRefInfo<Sooloos.Broker.Api.GenreLite>::LocalValue" (Object)).
    static QHash<QString, QList<StructMember>> closed;
    if (auto c = closed.constFind(typeName); c != closed.cend())
        return &*c;
    const qsizetype lt = typeName.indexOf(QLatin1Char('<'));
    if (lt < 0 || !typeName.endsWith(QLatin1Char('>')))
        return nullptr;
    const QString arg = typeName.mid(lt + 1, typeName.size() - lt - 2);
    if (arg.contains(QLatin1Char(',')))
        return nullptr;   // one type parameter only
    const QString open = typeName.left(lt) + QStringLiteral("`1");
    auto o = t.constFind(open);
    if (o == t.cend())
        return nullptr;
    static const QHash<QString, int> primitive{{QStringLiteral("string"), 20}, {QStringLiteral("int"), 0},
                                               {QStringLiteral("long"), 1}, {QStringLiteral("bool"), 2}};
    QList<StructMember> members;
    for (StructMember m : *o) {
        const qsizetype sp = m.fullName.indexOf(QLatin1Char(' '));
        QString type = m.fullName.left(sp);
        QString owner = m.fullName.mid(sp + 1);
        owner.replace(open + QStringLiteral("::"), typeName + QStringLiteral("::"));
        if (type == QLatin1String("T")) {
            type = arg;
            m.propType = primitive.value(arg, 23);
        } else if (type == QLatin1String("T?") && primitive.contains(arg) && arg != QLatin1String("string")) {
            // EditOptionalVal<bool>::EditValue is "bool?" (NullableBool), <int> "int?", <long> "long?": the
            // Nullable* PropTypes are the primitive's + 10 (the client adapter writes WriteOptionalBoolean).
            type = arg + QLatin1Char('?');
            m.propType = primitive.value(arg) + 10;
        }
        m.fullName = type + QLatin1Char(' ') + owner;
        members.append(m);
    }
    return &*closed.insert(typeName, members);
}

QByteArray serializeValue(int propType, const QVariant &v)
{
    BinaryWriter w;
    if (propType >= 10 && propType <= 19) {
        if (propType == 12)   // NullableBool: 0/1, 2 = null
            return w.optionalBoolean(v.isValid() ? std::optional<bool>(v.toBool()) : std::nullopt).data();
        if (propType == 14) { // NullableSooid: length -1 = null
            if (!v.isValid())
                return w.integer(-1).data();
            return w.sooid(v.toByteArray()).data();
        }
        if (!v.isValid())
            return w.boolean(false).data();
        w.boolean(true).raw(serializeValue(propType - 10, v));
        return w.data();
    }
    switch (propType) {
    case 0: w.integer(v.toInt()); break;                 // Int
    case 1: w.flexLong(v.toULongLong()); break;          // Long
    case 2: w.boolean(v.toBool()); break;                // Bool
    case 3: w.guid(v.toByteArray()); break;              // Guid
    case 4: w.sooid(v.toByteArray()); break;             // Sooid
    case 5: w.f64(v.toDouble()); break;                  // Double
    case 6: w.f32(v.toFloat()); break;                   // Float
    case 7: w.integer(v.toInt()); break;                 // Char
    case 8: w.flexLong(v.toULongLong()); break;          // DateTime (raw int64)
    case 9: w.flexInt(v.toInt()); break;                 // Enum
    case 20:                                             // String
        if (v.isValid() && !v.isNull()) w.string(v.toString()); else w.nullString();
        break;
    case 21:                                             // ByteArray
    case 22: w.byteArray(v.toByteArray()); break;        // Message
    case 23:                                             // Object: a ref (oid) or pre-serialized bytes
        if (v.metaType() == QMetaType::fromType<QByteArray>()) w.raw(v.toByteArray()); else w.flexLong(v.toULongLong());
        break;
    case 24: w.raw(v.toByteArray()); break;              // LengthPrefixed: caller pre-serialized
    default: break;
    }
    return w.data();
}

QByteArray buildStruct(Remoting &remoting, const QString &typeName, const QList<std::pair<QString, QVariant>> &fields)
{
    const QList<StructMember> *members = structSchema(typeName);
    if (!members) {
        qWarning("duxroon: no schema for %s", qPrintable(typeName));
        return {};
    }
    QList<TypeMemberDecl> decl;
    decl.reserve(members->size());
    for (const auto &m : *members)
        decl.append({m.fullName, m.propType});
    const int typeId = remoting.defineType(typeName, decl);

    BinaryWriter fw;
    for (const auto &[name, value] : fields) {
        qsizetype idx = -1;
        for (qsizetype i = 0; i < members->size(); ++i) {
            if (members->at(i).shortName == name || members->at(i).fullName == name) {
                idx = i;
                break;
            }
        }
        if (idx < 0) {
            qWarning("duxroon: unknown member %s for %s", qPrintable(name), qPrintable(typeName));
            continue;
        }
        fw.flexInt(idx + 1).raw(serializeValue(members->at(idx).propType, value));
    }
    fw.flexInt(0);
    BinaryWriter out;
    out.flexLong(1).flexInt(typeId).flexInt(fw.size()).raw(fw.data());
    return out.data();
}

QByteArray swimParameters(Remoting &remoting, const QString &seedMember, const QByteArray &seed,
                          const QByteArray &brokerId, const QString &how, bool includeHidden)
{
    QList<std::pair<QString, QVariant>> f;
    if (brokerId.size() == 16)   // BinaryWriter::guid only asserts the length
        f.append({QStringLiteral("BrokerId"), brokerId});
    f.append({QStringLiteral("Priority"), 0});   // SwimPriority.Now
    f.append({seedMember, seed});
    f.append({QStringLiteral("LimitToSeed"), how != QLatin1String("radio")});
    f.append({QStringLiteral("LimitToLibrary"), how == QLatin1String("shuffle")});
    f.append({QStringLiteral("PreplayTrackFromSeed"), true});
    f.append({QStringLiteral("IncludeHidden"), includeHidden});   // RootBase.ShowHidden (General > Show hidden)
    return buildStruct(remoting, QStringLiteral("Sooloos.Broker.Api.SwimParameters"), f);
}

QByteArray editOptionalRef(Remoting &remoting, const QString &typeArg, const OptionalRefSave &unit)
{
    QList<std::pair<QString, QVariant>> f;
    if (unit.changed) {
        if (!unit.custom)
            f.append({QStringLiteral("PreferLocalValue"), false});
        f.append({QStringLiteral("ClearEdits"), true});
        if (unit.custom) {
            f.append({QStringLiteral("EditValue"), unit.value});
            f.append({QStringLiteral("ClearBaseValue"), true});
        }
    }
    return buildStruct(remoting, QStringLiteral("Sooloos.Broker.Api.EditOptionalRef<%1>").arg(typeArg), f);
}

QByteArray libraryGenreEdit(Remoting &remoting, const QString &genre, const OptionalRefSave &parent,
                            const OptionalRefSave &description)
{
    const QByteArray edit = buildStruct(remoting, QStringLiteral("Sooloos.Broker.Api.GenreEdit"), {
        {QStringLiteral("Genre"), genre},
        {QStringLiteral("Parent"), editOptionalRef(remoting, QStringLiteral("Sooloos.Broker.Api.GenreLite"), parent)},
        {QStringLiteral("Description"), editOptionalRef(remoting, QStringLiteral("string"), description)},
    });
    // IList<GenreEdit> member (Object): int(bodyLen) + flexInt(count) + the inline structs.
    BinaryWriter inner;
    inner.flexInt(1).raw(edit);
    BinaryWriter list;
    list.integer(inner.size()).raw(inner.data());
    return buildStruct(remoting, QStringLiteral("Sooloos.Broker.Api.LibraryEdit"), {{QStringLiteral("Genres"), list.data()}});
}

namespace {

const QString kApiNs = QStringLiteral("Sooloos.Broker.Api.");

QStringList splitGeneric(const QString &s)
{
    QStringList out;
    int depth = 0;
    QString cur;
    for (QChar ch : s) {
        if (ch == QLatin1Char('<')) ++depth;
        else if (ch == QLatin1Char('>')) --depth;
        if (ch == QLatin1Char(',') && depth == 0) {
            out.append(cur.trimmed());
            cur.clear();
        } else {
            cur.append(ch);
        }
    }
    if (!cur.trimmed().isEmpty())
        out.append(cur.trimmed());
    return out;
}

} // namespace

QByteArray rebuildStruct(Remoting &remoting, const QString &typeName, const QVariantMap &decoded)
{
    const QList<StructMember> *members = structSchema(typeName);
    if (!members)
        return buildStruct(remoting, typeName, {});   // warns
    QList<std::pair<QString, QVariant>> fields;
    for (const StructMember &m : *members) {
        const QVariant v = decoded.value(m.shortName);
        if (!v.isValid())
            continue;
        fields.append({m.shortName, v.metaType() == QMetaType::fromType<ObjRef>() ? QVariant::fromValue(v.value<ObjRef>().oid) : v});
    }
    return buildStruct(remoting, typeName, fields);
}

QString formatType(const QString &tIn)
{
    static const QSet<QString> keywords = {
        QStringLiteral("string"), QStringLiteral("bool"), QStringLiteral("double"), QStringLiteral("long"),
        QStringLiteral("int"), QStringLiteral("float"), QStringLiteral("char"), QStringLiteral("short"),
        QStringLiteral("object"), QStringLiteral("void"),
    };
    static const QHash<QString, QString> explicitNames = {
        {QStringLiteral("Sooid"), QStringLiteral("System.Sooid")},
        {QStringLiteral("Guid"), QStringLiteral("System.Guid")},
        {QStringLiteral("DateTime"), QStringLiteral("System.DateTime")},
        {QStringLiteral("TimeSpan"), QStringLiteral("System.TimeSpan")},
        {QStringLiteral("ResultCallback"), QStringLiteral("Base.ResultCallback")},
        {QStringLiteral("ResultPromise"), QStringLiteral("Base.ResultPromise")},
    };
    static const QHash<QString, QString> genericNs = {
        {QStringLiteral("IEnumerable"), QStringLiteral("System.Collections.Generic.IEnumerable")},
        {QStringLiteral("IList"), QStringLiteral("System.Collections.Generic.IList")},
        {QStringLiteral("IReadOnlyList"), QStringLiteral("System.Collections.Generic.IReadOnlyList")},
        {QStringLiteral("ICollection"), QStringLiteral("System.Collections.Generic.ICollection")},
        {QStringLiteral("List"), QStringLiteral("System.Collections.Generic.List")},
        {QStringLiteral("IDictionary"), QStringLiteral("System.Collections.Generic.IDictionary")},
        {QStringLiteral("Dictionary"), QStringLiteral("System.Collections.Generic.Dictionary")},
        {QStringLiteral("Nullable"), QStringLiteral("System.Nullable")},
    };
    static const QRegularExpression genericRe(QStringLiteral("^([A-Za-z0-9_]+)<(.+)>$"));

    const QString t = tIn.trimmed();
    if (t.endsWith(QLatin1Char('?')))
        return formatType(t.chopped(1)) + QLatin1Char('?');
    if (t.endsWith(QLatin1String("[]"))) {
        const QString inner = t.chopped(2).trimmed();
        if (inner == QLatin1String("byte"))
            return QStringLiteral("System.Byte[]");
        return formatType(inner) + QLatin1String("[]");
    }
    if (const auto m = genericRe.match(t); m.hasMatch()) {
        const QString outer = m.captured(1);
        QStringList args;
        for (const QString &a : splitGeneric(m.captured(2)))
            args.append(formatType(a));
        const QString joined = args.join(QLatin1String(", "));
        if (outer == QLatin1String("ResultCallback"))
            return QStringLiteral("Base.ResultCallback<%1>").arg(joined);
        if (outer == QLatin1String("ResultPromise"))
            return QStringLiteral("Base.ResultPromise<%1>").arg(joined);
        if (genericNs.contains(outer))
            return QStringLiteral("%1<%2>").arg(genericNs.value(outer), joined);
        return QStringLiteral("%1%2<%3>").arg(kApiNs, outer, joined);
    }
    if (keywords.contains(t))
        return t;
    if (explicitNames.contains(t))
        return explicitNames.value(t);
    return kApiNs + t;
}

QString methodSignature(const QString &service, const QString &method, const QStringList &paramTypes)
{
    QStringList args;
    args.reserve(paramTypes.size());
    for (const QString &p : paramTypes)
        args.append(formatType(p));
    return QStringLiteral("%1%2::%3(%4)").arg(kApiNs, service, method, args.join(QLatin1String(", ")));
}

} // namespace loom::intern
