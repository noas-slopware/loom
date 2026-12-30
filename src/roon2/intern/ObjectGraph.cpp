#include "ObjectGraph.h"

#include "base/Loop.h"
#include "Wire.h"

#include <algorithm>
#include <format>
#include <functional>

namespace loom::intern2 {

namespace {

uint32_t g_revision;   // of the last push

const Value &invalid()
{
    static const Value v;
    return v;
}

std::string shortMemberName(const std::string &full)
{
    const size_t i = full.rfind("::");
    return i != std::string::npos ? full.substr(i + 2) : full;
}

bool typeEndsWith(const std::string &typeName, const std::string &shortName)
{
    if (typeName == shortName)
        return true;
    return typeName.size() > shortName.size() && typeName.ends_with(shortName)
        && typeName[typeName.size() - shortName.size() - 1] == '.';
}

bool atSegmentStart(const std::string &s, size_t p) { return p == 0 || s[p - 1] == '.'; }

// (?:^|\.)DataList<(.+)>$ : the element type, or nullopt.
std::optional<std::string> dataListElement(const std::string &name)
{
    if (!name.ends_with('>'))
        return std::nullopt;
    constexpr std::string_view kTag = "DataList<";
    for (size_t p = name.find(kTag); p != std::string::npos; p = name.find(kTag, p + 1)) {
        if (!atSegmentStart(name, p))
            continue;
        const size_t start = p + kTag.size();
        if (name.size() - 1 > start)   // (.+) needs at least one character
            return name.substr(start, name.size() - 1 - start);
    }
    return std::nullopt;
}

// "System.Collections.Generic.IList<Sooloos.Broker.Api.ChannelStream> Sooloos.Broker.Api.Channel::Streams"
bool isListOfObjects(const std::string &declaration)
{
    return declaration.starts_with("System.Collections.Generic.IList<Sooloos.");
}

// (^|\.)(Query|VirtualQuery)<|\.Query$
bool isQueryType(const std::string &name)
{
    if (name.ends_with(".Query"))
        return true;
    for (std::string_view tag : {std::string_view("Query<"), std::string_view("VirtualQuery<")})
        for (size_t p = name.find(tag); p != std::string::npos; p = name.find(tag, p + 1))
            if (atSegmentStart(name, p))
                return true;
    return false;
}

} // namespace

const Value &RoonObject::field(std::string_view name) const
{
    if (const Value *v = fields.get(name))
        return *v;
    if (type)
        if (const Value *v = type->defaults.get(name))
            return *v;
    return invalid();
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
    case SrvFlush: flushed.emit(); return true;
    case SrvFlushResume: flushResumed.emit(); return true;
    case SrvDefEvent: {
        const int id = int(r.flexInt());
        const std::string name = r.string().value_or(std::string());
        if (r.ok())
            m_eventNames[id] = name;
        return true;
    }
    case SrvEvent: {
        const uint64_t oid = r.flexLong();
        const int id = int(r.flexInt());
        if (r.ok())
            eventReceived.emit(oid, eventName(id), frame.body.mid(size_t(r.pos())));
        return true;
    }
    default: return false;
    }
}

void ObjectGraph::defineType(BinaryReader &r)
{
    TypeDef def;
    def.id = int(r.flexInt());
    def.name = r.string().value_or(std::string());
    const uint32_t count = r.flexInt();
    for (uint32_t i = 0; i < count && r.ok(); ++i) {
        const std::string full = r.string().value_or(std::string());
        def.memberFullNames.push_back(full);
        def.memberNames.push_back(shortMemberName(full));
        def.memberKeys.emplace_back(def.memberNames.back());
        def.memberTypes.push_back(PropType(r.integer()));
        if (def.memberTypes.back() == PropType::LengthPrefixed && isListOfObjects(full))
            def.packedLists.push_back(def.memberNames.back());
        switch (def.memberTypes.back()) {
        case PropType::Bool: def.defaults[def.memberNames.back()] = Value(false); break;
        case PropType::Int:
        case PropType::Enum: def.defaults[def.memberNames.back()] = Value(int32_t(0)); break;
        case PropType::Double:
        case PropType::Float: def.defaults[def.memberNames.back()] = Value(0.0); break;
        default: break;
        }
    }
    if (!r.ok())
        return;

    if (const auto el = dataListElement(def.name)) {
        def.isDataList = true;
        // DataList<T>_Proxy.Populate reads count, then T values.
        static const std::unordered_map<std::string, PropType> prims = {
            {"string", PropType::String}, {"int", PropType::Int},       {"long", PropType::Long},
            {"double", PropType::Double}, {"float", PropType::Float}, {"System.DateTime", PropType::DateTime},
        };
        // These enum adapters use ReadInteger in the installed API.
        static const char *const integerEnums[] = {"DsdStrategy", "MediaSource", "TidalStreamFormat",
                                                   "QobuzStreamFormat", "KKBoxStreamFormat", "NugsStreamFormat"};
        if (const auto p = prims.find(*el); p != prims.end())
            def.elementCodec = p->second;
        else if (std::ranges::any_of(integerEnums, [&](const char *e) {
                     return *el == std::string("Sooloos.Broker.Api.") + e || *el == std::string("Roon.Broker.Api.") + e;
                 }))
            def.elementCodec = PropType::Int;
        else
            def.elementCodec = PropType::Object;
    } else if (isQueryType(def.name)) {
        def.isQuery = true;
    } else if (def.name.ends_with(".DataDictionary<string, string>")) {
        def.isStringDictionary = true;
    }
    const int id = def.id;
    const std::string name = def.name;
    m_types[id] = std::move(def);
    typeDefined.emit(id, name);
}

void ObjectGraph::pushObj(BinaryReader &r, bool populate)
{
    const uint64_t oid = r.flexLong();
    const int typeId = int(r.flexInt());
    if (!r.ok())
        return;
    const auto defIt = m_types.find(typeId);
    const TypeDef *def = defIt != m_types.end() ? &defIt->second : nullptr;

    RoonObject incoming;
    incoming.oid = oid;
    incoming.typeId = typeId;
    incoming.typeName = Name(def ? def->name : std::format("#{}", typeId));
    incoming.revision = ++g_revision;
    incoming.isCollection = def && (def->isDataList || def->isQuery || def->isStringDictionary);

    if (populate && def) {
        incoming.loaded = true;
        incoming.type = def;   // node-based map: stays put
        if (def->isDataList) {
            const int32_t count = r.integer();
            // A missing count must not look like a complete empty list.
            incoming.count = r.ok() ? count : -1;
            if (r.ok() && count > 0)   // the count is only a claim: no more than a page's worth up front
                incoming.items.reserve(size_t(std::min<int32_t>(count, 1024)));
            for (int32_t i = 0; i < count && !r.atEnd(); ++i) {
                Value v = readValue(r, def->elementCodec);
                if (!r.ok())
                    break;   // don't invent a ref from a truncated varint
                incoming.items.push_back(std::move(v));
            }
        } else if (def->isStringDictionary) {
            const int32_t count = r.integer();
            incoming.count = r.ok() ? count : -1;
            for (int32_t i = 0; i < count && r.ok() && !r.atEnd(); ++i) {
                const std::string key = r.string().value_or(std::string());
                const std::string value = r.string().value_or(std::string());
                if (!r.ok())
                    break;
                incoming.items.push_back(Value(ValueMap{{"Key", Value(key)}, {"Value", Value(value)}}));
            }
        } else if (def->isQuery) {
            // Query<T>: built-in count at wire index 1 (no DEFTYPE members), 0 ends it,
            // then `count` items inline, when the body still has bytes.
            int32_t count = 0;
            for (;;) {
                const uint32_t idx = r.flexInt();
                if (!r.ok() || idx == 0)
                    break;
                if (idx == 1)
                    count = r.integer();
                else
                    break;
            }
            for (int32_t i = 0; i < count && !r.atEnd(); ++i) {
                Value v = readValue(r, PropType::Object);
                if (!r.ok())
                    break;
                incoming.items.push_back(std::move(v));
            }
            incoming.count = count;
        } else {
            // Sparse fields: 1-based member index (0 terminates), then the value.
            uint32_t last = 0;
            for (;;) {
                const uint32_t idx = r.flexInt();
                if (!r.ok() || idx == 0)
                    break;
                if (idx > uint32_t(def->memberTypes.size()))
                    break;   // unknown index: can't skip what we can't size
                Value v = readValue(r, def->memberTypes[idx - 1]);
                if (!r.ok())
                    break;
                if (idx > last)   // they come in order
                    m_reading.append(def->memberKeys[idx - 1], std::move(v));
                else
                    m_reading[def->memberNames[idx - 1]] = std::move(v);
                last = std::max(last, idx);
            }
            incoming.fields.take(m_reading);
        }
    }

    auto it = m_objects.find(oid);
    const bool created = it == m_objects.end();
    const Name typeName = incoming.typeName;
    if (created) {
        addToType(typeName, oid);
        m_objects.emplace(oid, std::move(incoming));
    } else if (populate) {
        // A later populate replaces the object: the official proxies' Populate(initial: false)
        // calls Reset() (every field back to its default) before reading, and the Core sends whole
        // objects sparsely, so a field that went false/0/null is simply absent. Merging here kept
        // stale values (MUSE AutoApply/IsBypassFilters stayed true after the Core turned them off).
        RoonObject &o = it->second;
        if (o.typeName != incoming.typeName) {
            removeFromType(o.typeName, oid);
            addToType(typeName, oid);
        }
        o.revision = incoming.revision;
        o.typeId = incoming.typeId;
        o.type = incoming.type;
        o.typeName = incoming.typeName;
        o.isCollection = incoming.isCollection;
        o.loaded = o.loaded || incoming.loaded;
        o.fields = std::move(incoming.fields);
        if (incoming.isCollection) {
            o.count = incoming.count;
            o.items = std::move(incoming.items);
        }
    } else {
        return;   // PUSHSTUB on a known object adds a reference, nothing else
    }
    if (m_marking) {   // it may refer to others now
        m_objects.find(oid)->second.mark = 0;
        m_toMark.push_back(oid);
    }
    objectChanged.emit(oid, typeName.str(), created);
}

void ObjectGraph::addToType(Name type, uint64_t oid)
{
    std::vector<uint64_t> &oids = m_oidsByType[type.id()];
    if (oids.empty())
        m_typeNames[type.id()] = type;
    if (oids.empty() || oids.back() < oid)
        oids.push_back(oid);   // the Core counts up
    else if (const auto at = std::ranges::lower_bound(oids, oid); *at != oid)
        oids.insert(at, oid);
}

void ObjectGraph::removeFromType(Name type, uint64_t oid)
{
    const auto t = m_oidsByType.find(type.id());
    if (t == m_oidsByType.end())
        return;
    if (const auto at = std::ranges::lower_bound(t->second, oid); at != t->second.end() && *at == oid)
        t->second.erase(at);
    if (t->second.empty()) {
        m_oidsByType.erase(t);
        m_typeNames.erase(type.id());
    }
}

Value ObjectGraph::readValue(BinaryReader &r, PropType t) const
{
    switch (t) {
    case PropType::Int:
    case PropType::Char:
    case PropType::Enum: return r.integer();
    case PropType::Long: return r.flexLong();
    case PropType::DateTime: return r.flexLong();   // raw .NET DateTime.ToBinary
    case PropType::Bool: return r.boolean();
    case PropType::Guid: return r.guid();
    case PropType::Sooid: return r.sooid();
    case PropType::Double: return r.f64();
    case PropType::Float: return r.f32();
    case PropType::NullableInt:
    case PropType::NullableChar:
    case PropType::NullableEnum: return r.boolean() ? Value(r.integer()) : Value();
    case PropType::NullableLong:
    case PropType::NullableDateTime: return r.boolean() ? Value(r.flexLong()) : Value();
    case PropType::NullableBool: {
        const uint8_t b = r.byte();
        return b == 0 ? Value(false) : b == 1 ? Value(true) : Value();
    }
    case PropType::NullableGuid: return r.boolean() ? Value(r.guid()) : Value();
    case PropType::NullableSooid: {
        const int32_t len = r.integer();
        return len < 0 ? Value() : Value(r.bytes(len));
    }
    case PropType::NullableDouble: return r.boolean() ? Value(r.f64()) : Value();
    case PropType::NullableFloat: return r.boolean() ? Value(r.f32()) : Value();
    case PropType::String: {
        auto s = r.string();
        return s ? Value(std::move(*s)) : Value();
    }
    case PropType::ByteArray:
    case PropType::Message: {
        auto b = r.byteArray();
        return b ? Value(std::move(*b)) : Value();
    }
    case PropType::Object: {
        const uint64_t marker = r.flexLong();
        if (marker == 0)
            return {};
        if (marker != 1)
            return ObjRef{marker};
        // Inline value object: typeId, len, then len bytes of sparse fields.
        const int tid = r.integer();
        const int32_t len = r.integer();
        const Bytes sub = r.bytes(len);
        const auto defIt = m_types.find(tid);
        if (defIt == m_types.end())
            return ValueMap{{"$inline", tid}};
        const TypeDef &def = defIt->second;
        BinaryReader sr(sub);
        // An [Inline] list (AlbumLite.Genres, AlbumLite.Labels) has the body its proxy's Populate reads: count, then the values.
        if (def.isDataList) {
            const int32_t count = sr.integer();
            ValueList items;
            for (int32_t i = 0; i < count && !sr.atEnd(); ++i) {
                Value v = readValue(sr, def.elementCodec);
                if (!sr.ok())
                    break;
                items.push_back(std::move(v));
            }
            return items;
        }
        ValueMap obj;
        obj.emplace("$type", def.name);
        for (;;) {
            const uint32_t idx = sr.flexInt();
            if (!sr.ok() || idx == 0 || idx > uint32_t(def.memberTypes.size()))
                break;
            Value v = readValue(sr, def.memberTypes[idx - 1]);
            if (!sr.ok())
                break;
            obj[def.memberNames[idx - 1]] = std::move(v);
        }
        return obj;
    }
    case PropType::LengthPrefixed: {
        const int32_t len = r.integer();
        return r.bytes(len);
    }
    }
    r.bytes(-1);   // unknown type: poison the reader
    return {};
}

ValueList ObjectGraph::decodeInlineList(const Bytes &body, PropType element) const
{
    ValueList out;
    if (body.empty())
        return out;
    BinaryReader r(body);
    const uint32_t n = r.flexInt();
    for (uint32_t i = 0; i < n && r.ok(); ++i) {
        Value v = readValue(r, element);
        if (!r.ok())
            break;
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<std::pair<std::string, std::string>> ObjectGraph::decodeStringPairs(const Bytes &body)
{
    std::vector<std::pair<std::string, std::string>> out;
    if (body.empty())
        return out;
    BinaryReader r(body);
    const uint32_t n = r.flexInt();
    for (uint32_t i = 0; i < n && r.ok(); ++i) {
        r.integer();   // RemotingUtils.ReadInteger, unused by the adapter
        std::optional<std::string> k = r.string();
        std::optional<std::string> v = r.string();
        if (!r.ok())
            break;
        out.emplace_back(k.value_or(std::string()), v.value_or(std::string()));
    }
    return out;
}

const ValueList &ObjectGraph::listItems(const Value &v) const
{
    static const ValueList none;
    if (v.isList())
        return v.listRef();
    const RoonObject *list = object(v.refOid());
    return list ? list->items : none;
}

const RoonObject *ObjectGraph::object(uint64_t oid) const
{
    const auto it = m_objects.find(oid);
    const RoonObject *o = it == m_objects.end() ? nullptr : &it->second;
    if (m_reads)
        m_reads->push_back({oid, o ? o->revision : 0});
    return o;
}

std::vector<const RoonObject *> ObjectGraph::byType(const std::string &shortName) const
{
    if (m_reads)
        m_reads->push_back({0, 1});   // depends on which objects there are: never current
    std::vector<const RoonObject *> out;
    for (const auto &[type, oids] : m_oidsByType)
        if (typeEndsWith(m_typeNames.at(type), shortName))
            for (uint64_t oid : oids)
                if (const RoonObject *o = object(oid))
                    out.push_back(o);
    // Qt's QHash order was arbitrary; oid order makes every run agree.
    std::ranges::sort(out, {}, &RoonObject::oid);
    return out;
}

std::vector<const RoonObject *> ObjectGraph::objectsOfType(const std::string &shortName) const
{
    if (m_reads)
        m_reads->push_back({0, 1});   // depends on which objects there are: never current
    std::vector<const RoonObject *> out;
    for (const auto &[type, oids] : m_oidsByType)
        if (typeEndsWith(m_typeNames.at(type), shortName))
            for (uint64_t oid : oids)
                if (const RoonObject *o = object(oid))
                    out.push_back(o);
    return out;
}

const RoonObject *ObjectGraph::first(const std::string &shortName) const
{
    if (m_reads)
        m_reads->push_back({0, 1});   // depends on which objects there are: never current
    uint64_t best = 0;
    bool found = false;
    for (const auto &[type, oids] : m_oidsByType)
        if (!oids.empty() && typeEndsWith(m_typeNames.at(type), shortName) && (!found || oids.front() < best)) {
            best = oids.front();
            found = true;
        }
    return found ? object(best) : nullptr;
}

std::vector<const RoonObject *> ObjectGraph::resolveItems(const RoonObject *collection) const
{
    std::vector<const RoonObject *> out;
    if (!collection)
        return out;
    for (const Value &v : collection->items)
        if (v.isRef())
            if (const RoonObject *o = object(v.refOid()))
                out.push_back(o);
    return out;
}

const TypeDef *ObjectGraph::type(int id) const
{
    const auto it = m_types.find(id);
    return it == m_types.end() ? nullptr : &it->second;
}

std::string ObjectGraph::eventName(int eventId) const
{
    const auto it = m_eventNames.find(eventId);
    return it == m_eventNames.end() ? std::string() : it->second;
}

Value ObjectGraph::decodeReturnValue(const Bytes &payload) const
{
    BinaryReader r(payload);
    return readValue(r, PropType::Object);
}

std::unordered_set<uint64_t> ObjectGraph::reachableFrom(const std::vector<uint64_t> &roots, const std::function<bool(const RoonObject &)> &leaf) const
{
    std::unordered_set<uint64_t> seen;
    std::vector<uint64_t> stack = roots;
    std::function<void(const Value &)> visitValue = [&](const Value &v) {
        if (v.isRef()) {
            const uint64_t oid = v.refOid();
            if (!seen.contains(oid))
                stack.push_back(oid);
        } else if (v.isMap()) {
            for (const auto &[k, x] : v.mapRef())
                visitValue(x);
        } else if (v.isList()) {
            for (const Value &x : v.listRef())
                visitValue(x);
        }
    };
    while (!stack.empty()) {
        const uint64_t oid = stack.back();
        stack.pop_back();
        if (seen.contains(oid))
            continue;
        seen.insert(oid);
        const RoonObject *o = object(oid);
        if (!o || (leaf && leaf(*o)))
            continue;
        for (const auto &[k, v] : o->fields)
            visitValue(v);
        if (o->type)
            for (const std::string &name : o->type->packedLists)
                for (const Value &v : decodeInlineList(o->field(name).toByteArray()))
                    visitValue(v);
        for (const Value &v : o->items)
            visitValue(v);
    }
    return seen;
}

void ObjectGraph::startMarking(std::vector<uint64_t> roots)
{
    if (++m_mark == 0)   // 0 is "never"
        ++m_mark;
    m_marking = true;
    m_toMark = std::move(roots);
}

void ObjectGraph::markAlso(uint64_t oid)
{
    if (m_marking)
        m_toMark.push_back(oid);
}

bool ObjectGraph::mark(uint64_t untilUsec)
{
    const std::function<void(const Value &)> visit = [&](const Value &v) {
        if (v.isRef()) {
            m_toMark.push_back(v.refOid());
        } else if (v.isMap()) {
            for (const auto &[k, x] : v.mapRef())
                visit(x);
        } else if (v.isList()) {
            for (const Value &x : v.listRef())
                visit(x);
        }
    };
    int n = 0;
    while (!m_toMark.empty()) {
        if (++n % 64 == 0 && loom::base::Loop::nowUsec() >= untilUsec)
            return false;
        const uint64_t oid = m_toMark.back();
        m_toMark.pop_back();
        const auto it = m_objects.find(oid);
        if (it == m_objects.end() || it->second.mark == m_mark)
            continue;
        it->second.mark = m_mark;
        for (const auto &[k, v] : it->second.fields)
            visit(v);
        if (it->second.type)
            for (const std::string &name : it->second.type->packedLists)
                for (const Value &v : decodeInlineList(it->second.field(name).toByteArray()))
                    visit(v);
        for (const Value &v : it->second.items)
            visit(v);
    }
    return true;
}

std::map<uint32_t, std::vector<ObjectGraph::Read>> ObjectGraph::unmarked()
{
    std::map<uint32_t, std::vector<Read>> out;
    for (const auto &[oid, o] : m_objects)
        if (o.mark != m_mark)
            out[o.typeName.id()].push_back({oid, o.revision});
    stopMarking();
    return out;
}

void ObjectGraph::stopMarking()
{
    m_marking = false;
    m_toMark = {};
}

std::vector<uint64_t> ObjectGraph::unchanged(const std::vector<Read> &reads) const
{
    std::vector<uint64_t> out;
    out.reserve(reads.size());
    for (const Read &r : reads)
        if (const auto it = m_objects.find(r.oid); it != m_objects.end() && it->second.revision == r.revision)
            out.push_back(r.oid);
    return out;
}

ObjectGraph::ReadLog::ReadLog(const ObjectGraph &graph, std::vector<Read> *into)
    : m_graph(graph), m_into(into), m_outer(graph.m_reads)
{
    m_into->clear();
    m_graph.m_reads = m_into;
}

ObjectGraph::ReadLog::~ReadLog()
{
    std::ranges::sort(*m_into);
    m_into->erase(std::ranges::unique(*m_into).begin(), m_into->end());
    m_into->shrink_to_fit();
    m_graph.m_reads = m_outer;
    if (m_outer)
        m_outer->insert(m_outer->end(), m_into->begin(), m_into->end());
}

bool ObjectGraph::current(const std::vector<Read> &reads) const
{
    return std::ranges::all_of(reads, [this](const Read &r) {
        const auto it = m_objects.find(r.oid);
        return (it == m_objects.end() ? 0 : it->second.revision) == r.revision;
    });
}

std::vector<uint64_t> ObjectGraph::allOids() const
{
    std::vector<uint64_t> out;
    out.reserve(m_objects.size());
    for (const auto &[oid, o] : m_objects)
        out.push_back(oid);
    return out;
}

ValueList ObjectGraph::decodeListReturn(const Bytes &payload, PropType element) const
{
    ValueList out;
    BinaryReader r(payload);
    r.flexInt();   // body length
    const uint32_t n = r.flexInt();
    for (uint32_t i = 0; i < n && r.ok() && !r.atEnd(); ++i) {
        Value v = readValue(r, element);
        if (!r.ok())
            break;
        out.push_back(std::move(v));
    }
    return out;
}

void ObjectGraph::forget(const std::vector<uint64_t> &oids)
{
    std::unordered_map<uint32_t, size_t> gone;   // a sweep drops thousands of one type: those lists are cleaned once
    for (uint64_t oid : oids) {
        const auto it = m_objects.find(oid);
        if (it == m_objects.end())
            continue;
        ++gone[it->second.typeName.id()];
        m_objects.erase(it);
    }
    for (const auto &[type, n] : gone) {
        const auto t = m_oidsByType.find(type);
        if (t == m_oidsByType.end())
            continue;
        if (n < t->second.size())
            std::erase_if(t->second, [this](uint64_t oid) { return !m_objects.contains(oid); });
        else
            t->second.clear();
        if (t->second.empty()) {
            m_oidsByType.erase(t);
            m_typeNames.erase(type);
        }
    }
}

} // namespace loom::intern2
