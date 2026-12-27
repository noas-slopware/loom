#include "Args.h"
#include "ObjectGraph.h"
#include "Remoting.h"
#include "SchemaData.h"

#include "base/Json.h"
#include "base/Log.h"
#include "base/Strings.h"

#include <unordered_map>
#include <unordered_set>

namespace loom::intern2 {

using namespace loom::base;

Args &Args::collection(const std::vector<Bytes> &elements)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(elements.size()));
    for (const auto &e : elements)
        inner.raw(e);
    m_w.flexInt(int64_t(inner.size())).raw(inner.data());
    return *this;
}

Args &Args::refCollection(const std::vector<uint64_t> &oids)
{
    std::vector<Bytes> els;
    els.reserve(oids.size());
    for (uint64_t oid : oids)
        els.push_back(BinaryWriter().flexLong(oid).data());
    return collection(els);
}

namespace {

using SchemaTable = std::unordered_map<std::string, std::vector<StructMember>>;

// The compiled-in schemas are 300 KB of JSON for 400 types, and a session uses a few dozen: the text is only looked
// through for where each type's array is, and an array is parsed when its type is asked for.
using SchemaTexts = std::unordered_map<std::string_view, std::string_view>;

// {"<type name>": [[...], ...], ...}: names are plain, without escapes.
void findSchemas(std::string_view json, SchemaTexts &out)
{
    std::string_view key;
    size_t start = 0;
    int depth = 0;
    for (size_t i = 0; i < json.size(); ++i) {
        const char c = json[i];
        if (c == '"') {
            const size_t from = ++i;
            while (i < json.size() && json[i] != '"')
                i += json[i] == '\\' ? 2 : 1;
            if (depth == 1)   // a name (or a comment's text; its next name replaces it)
                key = json.substr(from, i - from);
        } else if (c == '[' || c == '{') {
            if (++depth == 2 && c == '[')
                start = i;
        } else if (c == ']' || c == '}') {
            if (--depth == 1 && c == ']')
                out.insert_or_assign(key, json.substr(start, i + 1 - start));
        }
    }
}

const std::vector<StructMember> *schemaOf(const std::string &typeName)
{
    static const SchemaTexts texts = [] {
        SchemaTexts t;
        // The generated catalog, then hand-checked types it lacks (see the extra file's comment).
        findSchemas(schemadata::structSchemas(), t);
        findSchemas(schemadata::structSchemasExtra(), t);
        return t;
    }();
    static SchemaTable parsed;   // node-based: the pointers handed out stay valid
    if (const auto it = parsed.find(typeName); it != parsed.end())
        return &it->second;
    const auto text = texts.find(typeName);
    if (text == texts.end())
        return nullptr;
    bool ok = false;
    const Json array = parseJson(text->second, &ok);
    if (!ok) {
        logWarning("loom: the compiled-in schema of {} doesn't parse", typeName);
        return nullptr;
    }
    std::vector<StructMember> &members = parsed[typeName];
    for (const Json &m : array)
        members.push_back({jstr(jat(m, 0)), jstr(jat(m, 1)), jint(jat(m, 2))});
    return &members;
}

} // namespace

const std::vector<StructMember> *structSchema(const std::string &typeName)
{
    if (const std::vector<StructMember> *known = schemaOf(typeName))
        return known;
    // A closed one-parameter generic ("Sooloos.Broker.Api.EditOptionalRef<string>"): the catalog only
    // has the open type ("EditOptionalRef`1", members typed T). The Core names the closed type with the
    // argument in <> and puts that name in every member (its own DEFTYPEs, probed 2026-11-26:
    // "string Sooloos.Broker.Api.EditOptionalRefInfo<string>::LocalValue" (String),
    // "Sooloos.Broker.Api.GenreLite Sooloos.Broker.Api.EditOptionalRefInfo<Sooloos.Broker.Api.GenreLite>::LocalValue" (Object)).
    static SchemaTable closed;   // node-based: the pointers handed out stay valid
    if (const auto c = closed.find(typeName); c != closed.end())
        return &c->second;
    const size_t lt = typeName.find('<');
    if (lt == std::string::npos || !typeName.ends_with('>'))
        return nullptr;
    const std::string arg = typeName.substr(lt + 1, typeName.size() - lt - 2);
    if (arg.find(',') != std::string::npos)
        return nullptr;   // one type parameter only
    const std::string open = typeName.substr(0, lt) + "`1";
    const std::vector<StructMember> *generic = schemaOf(open);
    if (!generic)
        return nullptr;
    static const std::unordered_map<std::string, int> primitive{{"string", 20}, {"int", 0}, {"long", 1}, {"bool", 2}};
    std::vector<StructMember> members;
    for (StructMember m : *generic) {
        const size_t sp = m.fullName.find(' ');
        std::string type = m.fullName.substr(0, sp);
        std::string owner = sp == std::string::npos ? m.fullName : m.fullName.substr(sp + 1);
        owner = replaceAll(owner, open + "::", typeName + "::");
        if (type == "T") {
            type = arg;
            const auto p = primitive.find(arg);
            m.propType = p == primitive.end() ? 23 : p->second;
        } else if (type == "T?" && primitive.contains(arg) && arg != "string") {
            // EditOptionalVal<bool>::EditValue is "bool?" (NullableBool), <int> "int?", <long> "long?": the
            // Nullable* PropTypes are the primitive's + 10 (the client adapter writes WriteOptionalBoolean).
            type = arg + '?';
            m.propType = primitive.at(arg) + 10;
        }
        m.fullName = type + ' ' + owner;
        members.push_back(std::move(m));
    }
    return &closed.emplace(typeName, std::move(members)).first->second;
}

Bytes serializeValue(int propType, const Value &v)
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
    case 6: w.f32(float(v.toDouble())); break;           // Float
    case 7: w.integer(v.toInt()); break;                 // Char
    case 8: w.flexLong(v.toULongLong()); break;          // DateTime (raw int64)
    case 9: w.flexInt(v.toInt()); break;                 // Enum
    case 20:                                             // String
        if (v.isValid()) w.string(v.toString()); else w.nullString();
        break;
    case 21:                                             // ByteArray
    case 22:                                             // Message: an invalid value was a null QByteArray
        if (v.isValid()) w.byteArray(v.toByteArray()); else w.nullByteArray();
        break;
    case 23:                                             // Object: a ref (oid) or pre-serialized bytes
        if (v.isBytes()) w.raw(v.toByteArray()); else w.flexLong(v.toULongLong());
        break;
    case 24: w.raw(v.toByteArray()); break;              // LengthPrefixed: caller pre-serialized
    default: break;
    }
    return w.data();
}

Bytes buildStruct(Remoting &remoting, const std::string &typeName, const Fields &fields)
{
    const std::vector<StructMember> *members = structSchema(typeName);
    if (!members) {
        logWarning("duxroon: no schema for {}", typeName);
        return {};
    }
    std::vector<TypeMemberDecl> decl;
    decl.reserve(members->size());
    for (const auto &m : *members)
        decl.push_back({m.fullName, m.propType});
    const int typeId = remoting.defineType(typeName, decl);

    BinaryWriter fw;
    for (const auto &[name, value] : fields) {
        size_t idx = SIZE_MAX;
        for (size_t i = 0; i < members->size(); ++i) {
            if ((*members)[i].shortName == name || (*members)[i].fullName == name) {
                idx = i;
                break;
            }
        }
        if (idx == SIZE_MAX) {
            logWarning("duxroon: unknown member {} for {}", name, typeName);
            continue;
        }
        fw.flexInt(int64_t(idx + 1)).raw(serializeValue((*members)[idx].propType, value));
    }
    fw.flexInt(0);
    BinaryWriter out;
    out.flexLong(1).flexInt(typeId).flexInt(int64_t(fw.size())).raw(fw.data());
    return out.data();
}

Bytes swimParameters(Remoting &remoting, const std::string &seedMember, const Bytes &seed, const Bytes &brokerId,
                     const std::string &how, bool includeHidden)
{
    Fields f;
    if (brokerId.size() == 16)   // BinaryWriter::guid only logs on a bad length
        f.push_back({"BrokerId", brokerId});
    f.push_back({"Priority", 0});   // SwimPriority.Now
    f.push_back({seedMember, seed});
    f.push_back({"LimitToSeed", how != "radio"});
    f.push_back({"LimitToLibrary", how == "shuffle"});
    f.push_back({"PreplayTrackFromSeed", true});
    f.push_back({"IncludeHidden", includeHidden});   // RootBase.ShowHidden (General > Show hidden)
    return buildStruct(remoting, "Sooloos.Broker.Api.SwimParameters", f);
}

Bytes editOptionalRef(Remoting &remoting, const std::string &typeArg, const OptionalRefSave &unit)
{
    Fields f;
    if (unit.changed) {
        if (!unit.custom)
            f.push_back({"PreferLocalValue", false});
        f.push_back({"ClearEdits", true});
        if (unit.custom) {
            f.push_back({"EditValue", unit.value});
            f.push_back({"ClearBaseValue", true});
        }
    }
    return buildStruct(remoting, "Sooloos.Broker.Api.EditOptionalRef<" + typeArg + ">", f);
}

Bytes libraryGenreEdit(Remoting &remoting, const std::string &genre, const OptionalRefSave &parent,
                       const OptionalRefSave &description)
{
    const Bytes edit = buildStruct(remoting, "Sooloos.Broker.Api.GenreEdit",
                                   {
                                       {"Genre", genre},
                                       {"Parent", editOptionalRef(remoting, "Sooloos.Broker.Api.GenreLite", parent)},
                                       {"Description", editOptionalRef(remoting, "string", description)},
                                   });
    // IList<GenreEdit> member (Object): int(bodyLen) + flexInt(count) + the inline structs.
    BinaryWriter inner;
    inner.flexInt(1).raw(edit);
    BinaryWriter list;
    list.integer(int64_t(inner.size())).raw(inner.data());
    return buildStruct(remoting, "Sooloos.Broker.Api.LibraryEdit", {{"Genres", list.data()}});
}

namespace {

const std::string kApiNs = "Sooloos.Broker.Api.";

std::vector<std::string> splitGeneric(const std::string &s)
{
    std::vector<std::string> out;
    int depth = 0;
    std::string cur;
    for (char ch : s) {
        if (ch == '<') ++depth;
        else if (ch == '>') --depth;
        if (ch == ',' && depth == 0) {
            out.push_back(trimmed(cur));
            cur.clear();
        } else {
            cur += ch;
        }
    }
    if (!trimmed(cur).empty())
        out.push_back(trimmed(cur));
    return out;
}

bool isIdentChar(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

} // namespace

Bytes rebuildStruct(Remoting &remoting, const std::string &typeName, const ValueMap &decoded)
{
    const std::vector<StructMember> *members = structSchema(typeName);
    if (!members)
        return buildStruct(remoting, typeName, {});   // warns
    Fields fields;
    for (const StructMember &m : *members) {
        const auto it = decoded.find(m.shortName);
        if (it == decoded.end() || !it->second.isValid())
            continue;
        const Value &v = it->second;
        fields.push_back({m.shortName, v.isRef() ? Value(v.refOid()) : v});
    }
    return buildStruct(remoting, typeName, fields);
}

std::string formatType(const std::string &tIn)
{
    static const std::unordered_set<std::string> keywords = {"string", "bool",  "double", "long",   "int",
                                                             "float",  "char",  "short",  "object", "void"};
    static const std::unordered_map<std::string, std::string> explicitNames = {
        {"Sooid", "System.Sooid"},       {"Guid", "System.Guid"},
        {"DateTime", "System.DateTime"}, {"TimeSpan", "System.TimeSpan"}, {"System.Object", "System.Object"},
        {"ResultCallback", "Base.ResultCallback"}, {"ResultPromise", "Base.ResultPromise"},
    };
    static const std::unordered_map<std::string, std::string> genericNs = {
        {"IEnumerable", "System.Collections.Generic.IEnumerable"},
        {"IList", "System.Collections.Generic.IList"},
        {"IReadOnlyList", "System.Collections.Generic.IReadOnlyList"},
        {"ICollection", "System.Collections.Generic.ICollection"},
        {"List", "System.Collections.Generic.List"},
        {"IDictionary", "System.Collections.Generic.IDictionary"},
        {"Dictionary", "System.Collections.Generic.Dictionary"},
        {"Nullable", "System.Nullable"},
        {"Tuple", "System.Tuple"},
    };

    const std::string t = trimmed(tIn);
    if (t.ends_with('?'))
        return formatType(t.substr(0, t.size() - 1)) + '?';
    if (t.ends_with("[]")) {
        const std::string inner = trimmed(t.substr(0, t.size() - 2));
        if (inner == "byte")
            return "System.Byte[]";
        return formatType(inner) + "[]";
    }
    // ^([A-Za-z0-9_]+)<(.+)>$
    if (const size_t lt = t.find('<'); lt != std::string::npos && lt > 0 && t.ends_with('>') && t.size() > lt + 2
        && std::all_of(t.begin(), t.begin() + ptrdiff_t(lt), isIdentChar)) {
        const std::string outer = t.substr(0, lt);
        std::vector<std::string> args;
        for (const std::string &a : splitGeneric(t.substr(lt + 1, t.size() - lt - 2)))
            args.push_back(formatType(a));
        const std::string joined = join(args, ", ");
        if (outer == "ResultCallback")
            return "Base.ResultCallback<" + joined + ">";
        if (outer == "ResultPromise")
            return "Base.ResultPromise<" + joined + ">";
        if (const auto g = genericNs.find(outer); g != genericNs.end())
            return g->second + "<" + joined + ">";
        return kApiNs + outer + "<" + joined + ">";
    }
    if (keywords.contains(t))
        return t;
    if (const auto e = explicitNames.find(t); e != explicitNames.end())
        return e->second;
    return kApiNs + t;
}

std::string methodSignature(const std::string &service, const std::string &method,
                            const std::vector<std::string> &paramTypes)
{
    std::vector<std::string> args;
    args.reserve(paramTypes.size());
    for (const std::string &p : paramTypes)
        args.push_back(formatType(p));
    return kApiNs + service + "::" + method + "(" + join(args, ", ") + ")";
}

} // namespace loom::intern2
