#include "JsonWriter.h"

#include "Strings.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace loom::base {

namespace {

constexpr double kMaxSafeInteger = 9007199254740992.0;   // 2^53

void writeString(std::string &out, std::string_view raw)
{
    const std::string s = isValidUtf8(raw) ? std::string(raw) : utf8Sanitized(raw);
    static const char hex[] = "0123456789abcdef";
    out += '"';
    for (const char ch : s) {
        const auto u = static_cast<unsigned char>(ch);
        if (u >= 0x20 && u != '"' && u != '\\') {
            out += ch;
            continue;
        }
        out += '\\';
        switch (u) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case 0x08: out += 'b'; break;
        case 0x0c: out += 'f'; break;
        case 0x0a: out += 'n'; break;
        case 0x0d: out += 'r'; break;
        case 0x09: out += 't'; break;
        default:
            out += "u00";
            out += hex[u >> 4];
            out += hex[u & 0xf];
        }
    }
    out += '"';
}

void writeDouble(std::string &out, double d)
{
    if (!std::isfinite(d)) {
        out += "null";
        return;
    }
    // qjsonwriter.cpp: an integral value that a double holds exactly goes out as an integer.
    if (d == std::floor(d) && std::fabs(d) <= kMaxSafeInteger) {
        out += std::to_string(int64_t(d));
        return;
    }
    out += formatDouble(d);
}

void write(std::string &out, const Json &v);

// Object members in QString order.
std::vector<const std::pair<const std::string, Json> *> members(const Json &v)
{
    std::vector<const std::pair<const std::string, Json> *> items;
    items.reserve(v.size());
    bool plain = true;   // keys whose byte order already is UTF-16 order (no U+E000.. vs U+10000.. mix)
    for (const auto &kv : v.get_ref<const Json::object_t &>()) {
        items.push_back(&kv);
        for (const char c : kv.first)
            if (static_cast<unsigned char>(c) >= 0xee)
                plain = false;
    }
    if (!plain)
        std::stable_sort(items.begin(), items.end(), [](const auto *a, const auto *b) { return compareUtf16(a->first, b->first) < 0; });
    return items;
}

// QJsonDocument::Indented: 4 spaces a level, "key": value, empty containers still open a line.
void writeIndented(std::string &out, const Json &v, int indent)
{
    const std::string pad(size_t(4 * indent), ' ');
    const std::string inner(size_t(4 * (indent + 1)), ' ');
    if (v.is_object()) {
        out += "{\n";
        const auto items = members(v);
        for (size_t i = 0; i < items.size(); ++i) {
            out += inner;
            writeString(out, items[i]->first);
            out += ": ";
            writeIndented(out, items[i]->second, indent + 1);
            out += i + 1 < items.size() ? ",\n" : "\n";
        }
        out += pad + "}";
    } else if (v.is_array()) {
        out += "[\n";
        for (size_t i = 0; i < v.size(); ++i) {
            out += inner;
            writeIndented(out, v[i], indent + 1);
            out += i + 1 < v.size() ? ",\n" : "\n";
        }
        out += pad + "]";
    } else {
        write(out, v);
    }
}

void write(std::string &out, const Json &v)
{
    switch (v.type()) {
    case Json::value_t::null:
    case Json::value_t::discarded:
        out += "null";
        return;
    case Json::value_t::boolean:
        out += v.get<bool>() ? "true" : "false";
        return;
    case Json::value_t::number_integer:
        out += std::to_string(v.get<int64_t>());
        return;
    case Json::value_t::number_unsigned: {
        const uint64_t u = v.get<uint64_t>();
        // QJsonValue holds qint64 integers; anything larger became a double.
        if (u <= uint64_t(INT64_MAX))
            out += std::to_string(u);
        else
            writeDouble(out, double(u));
        return;
    }
    case Json::value_t::number_float:
        writeDouble(out, v.get<double>());
        return;
    case Json::value_t::string:
        writeString(out, v.get_ref<const std::string &>());
        return;
    case Json::value_t::binary: {
        // QVariant(QByteArray) -> QJsonValue: the bytes as (Latin-1-free) UTF-8 text.
        const auto &b = v.get_binary();
        writeString(out, std::string_view(reinterpret_cast<const char *>(b.data()), b.size()));
        return;
    }
    case Json::value_t::array: {
        out += '[';
        bool first = true;
        for (const Json &e : v) {
            if (!first)
                out += ',';
            first = false;
            write(out, e);
        }
        out += ']';
        return;
    }
    case Json::value_t::object: {
        out += '{';
        bool first = true;
        for (const auto *kv : members(v)) {
            if (!first)
                out += ',';
            first = false;
            writeString(out, kv->first);
            out += ':';
            write(out, kv->second);
        }
        out += '}';
        return;
    }
    }
}

} // namespace

std::string dumpJsonQtCompact(const Json &v)
{
    std::string out;
    write(out, v);
    return out;
}

std::string dumpJsonQtIndented(const Json &v)
{
    std::string out;
    writeIndented(out, v, 0);
    return out + "\n";
}

void normalizeQtNumbers(Json &v)
{
    switch (v.type()) {
    case Json::value_t::number_float: {
        const double d = v.get<double>();
        if (std::isfinite(d) && d == std::trunc(d) && d >= -9223372036854775808.0 && d < 9223372036854775808.0)
            v = int64_t(d);
        return;
    }
    case Json::value_t::number_unsigned: {
        const uint64_t u = v.get<uint64_t>();
        if (u > uint64_t(INT64_MAX))
            v = double(u);
        else
            v = int64_t(u);
        return;
    }
    case Json::value_t::array:
    case Json::value_t::object:
        for (Json &x : v)
            normalizeQtNumbers(x);
        return;
    default:
        return;
    }
}

Json parseJsonQt(std::string_view text, bool *ok)
{
    Json j = parseJson(text, ok);
    normalizeQtNumbers(j);
    return j;
}

} // namespace loom::base
