#include "IniSettings.h"

#include "Log.h"
#include "Strings.h"
#include "System.h"

#include <algorithm>
#include <map>
#include <mutex>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifndef LOOM_OS9
#include <sys/file.h>
#include <thread>
#endif

namespace loom::base {

// ---- UTF-16 --------------------------------------------------------------------------------------

std::u16string toUtf16(std::string_view utf8)
{
    std::u16string out;
    out.reserve(utf8.size());
    size_t i = 0;
    while (i < utf8.size()) {
        const char32_t cp = utf8Next(utf8, i);
        if (cp >= 0x10000) {
            const char32_t v = cp - 0x10000;
            out += char16_t(0xd800 + (v >> 10));
            out += char16_t(0xdc00 + (v & 0x3ff));
        } else {
            out += char16_t(cp);
        }
    }
    return out;
}

std::string fromUtf16(std::u16string_view s)
{
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        char32_t c = s[i];
        if (c >= 0xd800 && c <= 0xdbff && i + 1 < s.size() && s[i + 1] >= 0xdc00 && s[i + 1] <= 0xdfff) {
            c = 0x10000 + ((c - 0xd800) << 10) + (s[i + 1] - 0xdc00);
            ++i;
        } else if (c >= 0xd800 && c <= 0xdfff) {
            c = 0xfffd;
        }
        appendUtf8(out, c);
    }
    return out;
}

std::string normalizedSettingsKey(std::string_view key)
{
    std::string out;
    out.reserve(key.size());
    for (char c : key) {
        if (c == '/' && (out.empty() || out.back() == '/'))
            continue;
        out += c;
    }
    if (!out.empty() && out.back() == '/')
        out.pop_back();
    return out;
}

namespace {

using U16 = std::u16string;
using U16View = std::u16string_view;

constexpr char kHexUpper[] = "0123456789ABCDEF";

bool startsWith(U16View s, std::u16string_view p) { return s.substr(0, p.size()) == p; }

U16 latin1ToU16(std::string_view bytes)
{
    U16 out;
    out.reserve(bytes.size());
    for (unsigned char c : bytes)
        out += char16_t(c);
    return out;
}

Bytes u16ToLatin1(U16View s)
{
    Bytes out;
    out.reserve(s.size());
    for (char16_t c : s)
        out += c > 0xff ? '?' : char(c);   // QString::toLatin1
    return out;
}

bool isHexDigitU(char32_t c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

// ---- qsettings.cpp: keys -------------------------------------------------------------------------

void iniEscapedKey(U16View key, std::string &result)
{
    for (char16_t ch : key) {
        if (ch == '/') {
            result += '\\';
        } else if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_'
                   || ch == '-' || ch == '.') {
            result += char(ch);
        } else if (ch <= 0xff) {
            result += '%';
            result += kHexUpper[ch / 16];
            result += kHexUpper[ch % 16];
        } else {
            result += "%U";
            char hex[4];
            uint32_t v = ch;
            for (int i = 3; i >= 0; --i) {
                hex[i] = kHexUpper[v % 16];
                v >>= 4;
            }
            result.append(hex, 4);
        }
    }
}

void iniUnescapedKey(std::string_view key, U16 &result)
{
    const U16 decoded = toUtf16(key);
    const size_t size = decoded.size();
    size_t i = 0;
    while (i < size) {
        char16_t ch = decoded[i];
        if (ch == '\\') {
            result += u'/';
            ++i;
            continue;
        }
        if (ch != '%' || i == size - 1) {
            result += ch;
            ++i;
            continue;
        }
        int numDigits = 2;
        size_t firstDigitPos = i + 1;
        if (decoded[i + 1] == 'U') {
            ++firstDigitPos;
            numDigits = 4;
        }
        if (firstDigitPos + size_t(numDigits) > size) {
            result += u'%';
            ++i;
            continue;
        }
        uint32_t v = 0;
        bool ok = true;
        for (size_t k = firstDigitPos; k < firstDigitPos + size_t(numDigits); ++k) {
            const char16_t d = decoded[k];
            int n;
            if (d >= '0' && d <= '9') n = d - '0';
            else if (d >= 'a' && d <= 'f') n = d - 'a' + 10;
            else if (d >= 'A' && d <= 'F') n = d - 'A' + 10;
            else { ok = false; break; }
            v = v * 16 + uint32_t(n);
        }
        if (!ok) {
            result += u'%';
            ++i;
            continue;
        }
        result += char16_t(v);
        i = firstDigitPos + size_t(numDigits);
    }
}

// ---- qsettings.cpp: values -----------------------------------------------------------------------

void iniEscapedString(U16View str, std::string &result)
{
    bool needsQuotes = false;
    bool escapeNextIfDigit = false;
    const bool useCodec = !(startsWith(str, u"@ByteArray(") || startsWith(str, u"@Variant(") || startsWith(str, u"@DateTime("));
    const size_t startPos = result.size();
    for (size_t i = 0; i < str.size(); ++i) {
        const char16_t ch = str[i];
        if (ch == ';' || ch == ',' || ch == '=')
            needsQuotes = true;
        if (escapeNextIfDigit && isHexDigitU(ch)) {
            result += "\\x";
            result += std::format("{:x}", unsigned(ch));
            continue;
        }
        escapeNextIfDigit = false;
        switch (ch) {
        case 0:
            result += "\\0";
            escapeNextIfDigit = true;
            break;
        case '\a': result += "\\a"; break;
        case '\b': result += "\\b"; break;
        case '\f': result += "\\f"; break;
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        case '\v': result += "\\v"; break;
        case '"':
        case '\\':
            result += '\\';
            result += char(ch);
            break;
        default:
            if (ch <= 0x1f || (ch >= 0x7f && !useCodec)) {
                result += "\\x";
                result += std::format("{:x}", unsigned(ch));
                escapeNextIfDigit = true;
            } else if (useCodec) {
                if (ch < 0x80) {
                    result += char(ch);
                } else if (ch >= 0xd800 && ch <= 0xdbff && i + 1 < str.size() && str[i + 1] >= 0xdc00 && str[i + 1] <= 0xdfff) {
                    appendUtf8(result, 0x10000 + ((char32_t(ch) - 0xd800) << 10) + (str[i + 1] - 0xdc00));
                    ++i;
                } else if (ch >= 0xd800 && ch <= 0xdfff) {
                    appendUtf8(result, 0xfffd);
                } else {
                    appendUtf8(result, ch);
                }
            } else {
                result += char(ch);
            }
        }
    }
    if (needsQuotes || (startPos < result.size() && (result[startPos] == ' ' || result.back() == ' '))) {
        result.insert(startPos, 1, '"');
        result += '"';
    }
}

void iniEscapedStringList(const std::vector<U16> &strs, std::string &result)
{
    if (strs.empty()) {
        result += "@Invalid()";
        return;
    }
    for (size_t i = 0; i < strs.size(); ++i) {
        if (i)
            result += ", ";
        iniEscapedString(strs[i], result);
    }
}

void iniChopTrailingSpaces(U16 &str, size_t limit)
{
    size_t n = str.size();
    while (n > limit && (str[n - 1] == ' ' || str[n - 1] == '\t'))
        str.resize(--n);
}

// Returns true when the value was a list (stringListResult), else the value is in stringResult.
bool iniUnescapedStringList(std::string_view str, U16 &stringResult, std::vector<U16> &stringListResult)
{
    static const char escapeCodes[][2] = {{'a', '\a'}, {'b', '\b'}, {'f', '\f'}, {'n', '\n'}, {'r', '\r'}, {'t', '\t'},
                                          {'v', '\v'}, {'"', '"'},  {'?', '?'},  {'\'', '\''}, {'\\', '\\'}};
    bool isStringList = false;
    bool inQuotedString = false;
    bool currentValueIsQuoted = false;
    char16_t escapeVal = 0;
    size_t i = 0;
    char ch;
    size_t chopLimit = 0;

StSkipSpaces:
    while (i < str.size() && ((ch = str[i]) == ' ' || ch == '\t'))
        ++i;
    // fallthrough

StNormal:
    chopLimit = stringResult.size();
    while (i < str.size()) {
        switch (str[i]) {
        case '\\': {
            ++i;
            if (i >= str.size())
                goto end;
            ch = str[i++];
            for (const auto &code : escapeCodes) {
                if (ch == code[0]) {
                    stringResult += char16_t(static_cast<unsigned char>(code[1]));
                    goto StNormal;
                }
            }
            if (ch == 'x') {
                escapeVal = 0;
                if (i >= str.size())
                    goto end;
                ch = str[i];
                if (isHexDigitU(static_cast<unsigned char>(ch)))
                    goto StHexEscape;
            } else if (ch >= '0' && ch <= '7') {
                escapeVal = char16_t(ch - '0');
                goto StOctEscape;
            } else if (ch == '\n' || ch == '\r') {
                if (i < str.size()) {
                    const char ch2 = str[i];
                    if ((ch2 == '\n' || ch2 == '\r') && ch2 != ch)
                        ++i;
                }
            } else {
                // the character is skipped
            }
            chopLimit = stringResult.size();
            break;
        }
        case '"':
            ++i;
            currentValueIsQuoted = true;
            inQuotedString = !inQuotedString;
            if (!inQuotedString)
                goto StSkipSpaces;
            break;
        case ',':
            if (!inQuotedString) {
                if (!currentValueIsQuoted)
                    iniChopTrailingSpaces(stringResult, chopLimit);
                if (!isStringList) {
                    isStringList = true;
                    stringListResult.clear();
                }
                stringListResult.push_back(stringResult);
                stringResult.clear();
                currentValueIsQuoted = false;
                ++i;
                goto StSkipSpaces;
            }
            [[fallthrough]];
        default: {
            size_t j = i + 1;
            while (j < str.size()) {
                ch = str[j];
                if (ch == '\\' || ch == '"' || ch == ',')
                    break;
                ++j;
            }
            stringResult += toUtf16(str.substr(i, j - i));
            i = j;
        }
        }
    }
    if (!currentValueIsQuoted)
        iniChopTrailingSpaces(stringResult, chopLimit);
    goto end;

StHexEscape:
    if (i >= str.size()) {
        stringResult += escapeVal;
        goto end;
    }
    ch = str[i];
    if (ch >= 'a')
        ch = char(ch - ('a' - 'A'));
    if ((ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F')) {
        escapeVal = char16_t(escapeVal << 4);
        escapeVal = char16_t(escapeVal + (ch <= '9' ? ch - '0' : ch - 'A' + 10));
        ++i;
        goto StHexEscape;
    } else {
        stringResult += escapeVal;
        goto StNormal;
    }

StOctEscape:
    if (i >= str.size()) {
        stringResult += escapeVal;
        goto end;
    }
    ch = str[i];
    if (ch >= '0' && ch <= '7') {
        escapeVal = char16_t(escapeVal << 3);
        escapeVal = char16_t(escapeVal + (ch - '0'));
        ++i;
        goto StOctEscape;
    } else {
        stringResult += escapeVal;
        goto StNormal;
    }

end:
    if (isStringList)
        stringListResult.push_back(stringResult);
    return isStringList;
}

// QSettingsPrivate::stringToVariant, minus QDataStream: typed values Qt would deserialize
// (@Variant, @DateTime, @Rect, @Size, @Point) are kept raw and written back as they came.
IniValue stringToValue(const U16 &s)
{
    IniValue v;
    if (!s.empty() && s[0] == '@') {
        if (s.back() == ')') {
            if (startsWith(s, u"@ByteArray(")) {
                v.kind = IniValue::Kind::ByteArray;
                v.text = s.substr(11, s.size() - 12);
                return v;
            }
            if (startsWith(s, u"@String(")) {
                v.kind = IniValue::Kind::String;
                v.text = s.substr(8, s.size() - 9);
                return v;
            }
            if (startsWith(s, u"@Variant(") || startsWith(s, u"@DateTime(") || startsWith(s, u"@Rect(")
                || startsWith(s, u"@Size(") || startsWith(s, u"@Point(")) {
                v.kind = IniValue::Kind::Raw;
                v.text = s;
                return v;
            }
            if (s == u"@Invalid()")
                return v;
        }
        if (startsWith(s, u"@@")) {
            v.kind = IniValue::Kind::String;
            v.text = s.substr(1);
            return v;
        }
    }
    v.kind = IniValue::Kind::String;
    v.text = s;
    return v;
}

// QSettingsPrivate::variantToString for the kinds a single value can be.
U16 valueToString(const IniValue &v)
{
    switch (v.kind) {
    case IniValue::Kind::Invalid: return u"@Invalid()";
    case IniValue::Kind::ByteArray: return u"@ByteArray(" + v.text + u")";
    case IniValue::Kind::Raw: return v.text;
    case IniValue::Kind::String:
        if (v.text.find(char16_t(0)) != U16::npos)
            return u"@String(" + v.text + u")";
        if (!v.text.empty() && v.text[0] == '@')
            return u"@" + v.text;
        return v.text;
    case IniValue::Kind::StringList: return {};
    }
    return {};
}

// ---- qsettings.cpp: readIniLine ------------------------------------------------------------------

bool isIniSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }
bool isIniSpecial(char c) { return c == '\n' || c == '\r' || c == '"' || c == ';' || c == '=' || c == '\\'; }

bool readIniLine(std::string_view data, size_t &dataPos, size_t &lineStart, size_t &lineLen, ptrdiff_t &equalsPos)
{
    const size_t dataLen = data.size();
    bool inQuotes = false;
    equalsPos = -1;
    lineStart = dataPos;
    while (lineStart < dataLen && isIniSpace(data[lineStart]))
        ++lineStart;
    size_t i = lineStart;
    while (i < dataLen) {
        char ch = data[i];
        while (!isIniSpecial(ch)) {
            if (++i == dataLen)
                goto out;
            ch = data[i];
        }
        ++i;
        if (ch == '=') {
            if (!inQuotes && equalsPos == -1)
                equalsPos = ptrdiff_t(i - 1);
        } else if (ch == '\n' || ch == '\r') {
            if (i == lineStart + 1) {
                ++lineStart;
            } else if (!inQuotes) {
                --i;
                goto out;
            }
        } else if (ch == '\\') {
            if (i < dataLen) {
                const char c1 = data[i++];
                if (i < dataLen) {
                    const char c2 = data[i];
                    if ((c1 == '\n' && c2 == '\r') || (c1 == '\r' && c2 == '\n'))
                        ++i;
                }
            }
        } else if (ch == '"') {
            inQuotes = !inQuotes;
        } else {   // ';'
            if (i == lineStart + 1) {
                while (i < dataLen && (((ch = data[i]) != '\n') && ch != '\r'))
                    ++i;
                while (i < dataLen && isIniSpace(data[i]))
                    ++i;
                lineStart = i;
            } else if (!inQuotes) {
                --i;
                goto out;
            }
        }
    }
out:
    dataPos = i;
    lineLen = i - lineStart;
    return lineLen > 0;
}

// ---- QLockFile-compatible lock -------------------------------------------------------------------

#ifdef LOOM_OS9
// Loom is one program there and the only one to touch the file.
class IniLock {
public:
    explicit IniLock(std::string) {}
    bool lock() { return true; }
};
#else
std::string hostName()
{
    char buf[256] = {};
    gethostname(buf, sizeof buf - 1);
    return buf;
}

// The basename of a process's executable, as QLockFile compares it ("" when unknown).
std::string processName(pid_t pid)
{
    char buf[4096];
    const std::string link = std::format("/proc/{}/exe", pid);
    const ssize_t n = ::readlink(link.c_str(), buf, sizeof buf - 1);
    if (n <= 0)
        return {};
    std::string path(buf, size_t(n));
    if (path.ends_with(" (deleted)"))
        path.resize(path.size() - 10);
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

// QLockFile-compatible "<file>.lock" (checked against Qt 6.12's QSettings: it treats a lock as
// stale when the holder's pid is dead, or alive but running a program of another name, so the
// application line must be our real executable name).
class IniLock {
public:
    explicit IniLock(std::string path) : m_path(std::move(path)) {}
    ~IniLock() { unlock(); }

    bool lock()
    {
        using namespace std::chrono;
        const auto deadline = steady_clock::now() + seconds(35);
        for (;;) {
            const int fd = ::open(m_path.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
            if (fd >= 0) {
                std::string machineId;
                if (auto m = readFile("/etc/machine-id"))
                    machineId = std::string(trimmedAscii(*m));
                // Exactly what Qt 6.12 writes (strace'd): pid, executable name (not the application
                // name), host name, machine id, boot id.
                std::string bootId;
                if (auto b = readFile("/proc/sys/kernel/random/boot_id"))
                    bootId = std::string(trimmedAscii(*b));
                const std::string info = std::format("{}\n{}\n{}\n{}\n{}\n", getpid(), processName(getpid()), hostName(),
                                                     machineId, bootId);
                (void)!::write(fd, info.data(), info.size());
                flock(fd, LOCK_EX | LOCK_NB);
                fdatasync(fd);
                m_fd = fd;
                return true;
            }
            if (errno != EEXIST)
                return false;
            if (isStale())
                ::unlink(m_path.c_str());
            else if (steady_clock::now() > deadline)
                return false;
            else
                std::this_thread::sleep_for(milliseconds(50));
        }
    }

    void unlock()
    {
        if (m_fd < 0)
            return;
        ::unlink(m_path.c_str());
        ::close(m_fd);
        m_fd = -1;
    }

private:
    bool isStale() const
    {
        struct stat st {};
        if (::stat(m_path.c_str(), &st) < 0)
            return false;   // gone meanwhile: retry
        const auto content = readFile(m_path);
        if (content) {
            const auto lines = split(*content, '\n');
            if (lines.size() >= 3 && lines[2] == hostName()) {
                const auto pid = parseInt64(lines[0]);
                if (pid && *pid > 0 && ::kill(pid_t(*pid), 0) < 0 && errno == ESRCH)
                    return true;   // its owner is dead
                // Alive but another program (the pid was reused): stale, as QLockFile decides.
                const std::string name = pid && *pid > 0 ? processName(pid_t(*pid)) : std::string();
                if (!name.empty() && name != lines[1])
                    return true;
            }
        }
        // QLockFile's default stale time (QSettings uses it): 30 s.
        return time(nullptr) - st.st_mtime > 30;
    }

    std::string m_path;
    int m_fd = -1;
};
#endif // LOOM_OS9

} // namespace

// ---- IniValue ------------------------------------------------------------------------------------

IniValue IniValue::string(std::string_view utf8)
{
    IniValue v;
    v.kind = Kind::String;
    v.text = toUtf16(utf8);
    return v;
}

IniValue IniValue::stringList(const std::vector<std::string> &utf8Items)
{
    IniValue v;
    v.kind = Kind::StringList;
    for (const std::string &s : utf8Items)
        v.items.push_back(valueToString(IniValue::string(s)));
    return v;
}

IniValue IniValue::bytes(std::string_view bytes)
{
    IniValue v;
    v.kind = Kind::ByteArray;
    v.text = latin1ToU16(bytes);
    return v;
}

std::string IniValue::toString() const
{
    switch (kind) {
    case Kind::String:
    case Kind::Raw: return fromUtf16(text);
    case Kind::ByteArray: return utf8Sanitized(u16ToLatin1(text));
    case Kind::StringList: return {};   // QVariant(QStringList).toString() is empty
    case Kind::Invalid: return {};
    }
    return {};
}

Bytes IniValue::toBytes() const
{
    if (kind == Kind::ByteArray)
        return u16ToLatin1(text);
    return Bytes(toString());
}

std::vector<std::string> IniValue::toStringList() const
{
    if (kind == Kind::StringList) {
        std::vector<std::string> out;
        for (const U16 &item : items)
            out.push_back(stringToValue(item).toString());
        return out;
    }
    if (kind == Kind::Invalid)
        return {};
    return {toString()};
}

Json IniValue::toJson() const
{
    switch (kind) {
    case Kind::Invalid: return nullptr;
    case Kind::StringList: {
        Json a = Json::array();
        for (const std::string &s : toStringList())
            a.push_back(s);
        return a;
    }
    case Kind::ByteArray: return std::string(toBytes());
    default: return toString();
    }
}

// ---- codec ---------------------------------------------------------------------------------------

IniSettings::Map IniSettings::parse(std::string_view data, bool *okOut)
{
    Map map;
    bool ok = true;
    if (data.substr(0, 3) == "\xef\xbb\xbf")
        data.remove_prefix(3);
    U16 section;   // "" or "name/"
    size_t dataPos = 0, lineStart = 0, lineLen = 0;
    ptrdiff_t equalsPos = -1;
    while (readIniLine(data, dataPos, lineStart, lineLen, equalsPos)) {
        const std::string_view line = data.substr(lineStart, lineLen);
        if (line.front() == '[') {
            size_t idx = line.find(']');
            if (idx == std::string_view::npos) {
                ok = false;
                idx = lineLen;
            }
            const std::string_view name = trimmedAscii(line.substr(1, idx - 1));
            if (equalsIgnoreCaseAscii(name, "general")) {
                section.clear();
            } else {
                section.clear();
                if (equalsIgnoreCaseAscii(name, "%general"))
                    section = latin1ToU16(name.substr(1));
                else
                    iniUnescapedKey(name, section);
                section += u'/';
            }
            continue;
        }
        if (equalsPos == -1) {
            if (line.front() != ';')
                ok = false;
            continue;
        }
        const size_t eq = size_t(equalsPos) - lineStart;
        const std::string_view key = trimmedAscii(line.substr(0, eq));
        const std::string_view value = line.substr(eq + 1);
        U16 strKey = section;
        iniUnescapedKey(key, strKey);
        U16 strValue;
        std::vector<U16> list;
        if (iniUnescapedStringList(value, strValue, list)) {
            IniValue v;
            v.kind = IniValue::Kind::StringList;
            v.items = std::move(list);
            map[strKey] = std::move(v);
        } else {
            map[strKey] = stringToValue(strValue);
        }
    }
    if (okOut)
        *okOut = ok;
    return map;
}

std::string IniSettings::serialize(const Map &map)
{
    // Section = everything before the first '/', keys sorted within it (QMap<QString> order).
    std::map<U16, std::map<U16, const IniValue *>> sections;
    for (const auto &[fullKey, value] : map) {
        const size_t slash = fullKey.find(u'/');
        if (slash == U16::npos)
            sections[U16()][fullKey] = &value;
        else
            sections[fullKey.substr(0, slash)][fullKey.substr(slash + 1)] = &value;
    }
    std::string out;
    bool first = true;
    for (const auto &[name, keys] : sections) {
        std::string real;
        iniEscapedKey(name, real);
        if (real.empty())
            real = "[General]";
        else if (equalsIgnoreCaseAscii(real, "general"))
            real = "[%General]";
        else
            real = '[' + real + ']';
        if (!first)
            out += '\n';
        first = false;
        out += real;
        out += '\n';
        for (const auto &[key, value] : keys) {
            iniEscapedKey(key, out);
            out += '=';
            if (value->kind == IniValue::Kind::StringList)
                iniEscapedStringList(value->items, out);
            else
                iniEscapedString(valueToString(*value), out);
            out += '\n';
        }
    }
    return out;
}

// ---- IniSettings ---------------------------------------------------------------------------------

// One parsed copy per file per process, like QSettings' shared cache: an IniSettings is made for
// every read, and loomd2 reads settings on hot paths (row mappers, zone updates). The copy is
// reused while the file's identity, size and mtime are unchanged (writers rename a new file in,
// so a change of inode also counts).
namespace {
struct CachedFile {
    dev_t dev = 0;
    ino_t ino = 0;
    off_t size = 0;
    timespec mtime{};
    std::shared_ptr<const IniSettings::Map> map;
};
std::mutex g_cacheMutex;
std::map<std::string, CachedFile> g_cache;

bool sameStat(const CachedFile &c, const struct stat &st)
{
    return c.dev == st.st_dev && c.ino == st.st_ino && c.size == st.st_size && c.mtime.tv_sec == st.st_mtim.tv_sec
        && c.mtime.tv_nsec == st.st_mtim.tv_nsec;
}

void remember(const std::string &path, const struct stat &st, std::shared_ptr<const IniSettings::Map> map)
{
    std::lock_guard lock(g_cacheMutex);
    g_cache[path] = CachedFile{st.st_dev, st.st_ino, st.st_size, st.st_mtim, std::move(map)};
}
} // namespace

IniSettings::IniSettings(std::string path) : m_path(std::move(path))
{
    reload();
}

IniSettings::~IniSettings()
{
    if (hasPendingChanges() && !sync())
        logWarning("Settings not saved: {}", m_error);
}

bool IniSettings::reload()
{
    struct stat before {};
    const bool haveStat = ::stat(m_path.c_str(), &before) == 0;
    if (haveStat) {
        std::lock_guard lock(g_cacheMutex);
        auto it = g_cache.find(m_path);
        if (it != g_cache.end() && sameStat(it->second, before)) {
            m_original = it->second.map;
            return true;
        }
    }
    const auto data = readFile(m_path);
    if (!data) {
        // Only a missing file is an empty one; any other read error keeps what we had, so a
        // following sync can't rewrite the file from nothing.
        if (errno != ENOENT) {
            m_error = std::format("cannot read {}: {}", m_path, std::strerror(errno));
            return false;
        }
        m_original = std::make_shared<Map>();
        return true;
    }
    bool ok = true;
    m_original = std::make_shared<const Map>(parse(*data, &ok));
    if (!ok)
        logWarning("loom: {}: format errors, read what could be read", m_path);
    // Cache only when the file didn't change while it was read.
    struct stat after {};
    if (haveStat && ::stat(m_path.c_str(), &after) == 0 && after.st_ino == before.st_ino && after.st_size == before.st_size
        && after.st_mtim.tv_sec == before.st_mtim.tv_sec && after.st_mtim.tv_nsec == before.st_mtim.tv_nsec)
        remember(m_path, after, m_original);
    return true;
}

IniSettings::Map IniSettings::merged() const
{
    Map m = *m_original;
    for (const U16 &k : m_removed)
        m.erase(k);
    for (const auto &[k, v] : m_added)
        m[k] = v;
    return m;
}

std::optional<IniValue> IniSettings::rawValue(std::string_view key) const
{
    const U16 k = toUtf16(normalizedSettingsKey(key));
    if (const auto a = m_added.find(k); a != m_added.end())
        return a->second;
    if (std::find(m_removed.begin(), m_removed.end(), k) != m_removed.end())
        return std::nullopt;
    if (const auto o = m_original->find(k); o != m_original->end())
        return o->second;
    return std::nullopt;
}

bool IniSettings::contains(std::string_view key) const
{
    return rawValue(key).has_value();
}

Json IniSettings::value(std::string_view key, const Json &defaultValue) const
{
    const auto v = rawValue(key);
    return v ? v->toJson() : defaultValue;
}

std::string IniSettings::stringValue(std::string_view key, std::string_view def) const
{
    const auto v = rawValue(key);
    return v ? v->toString() : std::string(def);
}

bool IniSettings::boolValue(std::string_view key, bool def) const
{
    const auto v = rawValue(key);
    if (!v)
        return def;
    if (v->kind == IniValue::Kind::StringList)
        return false;
    return jbool(Json(v->toString()));
}

int64_t IniSettings::intValue(std::string_view key, int64_t def) const
{
    const auto v = rawValue(key);
    if (!v)
        return def;
    return jint64(Json(v->toString()));
}

Bytes IniSettings::bytesValue(std::string_view key) const
{
    const auto v = rawValue(key);
    return v ? v->toBytes() : Bytes();
}

void IniSettings::setRawValue(std::string_view key, IniValue value)
{
    const std::string nk = normalizedSettingsKey(key);
    if (nk.empty())
        return;
    const U16 k = toUtf16(nk);
    std::erase(m_removed, k);
    m_added[k] = std::move(value);
}

void IniSettings::setValue(std::string_view key, const Json &v)
{
    switch (v.type()) {
    case Json::value_t::null:
    case Json::value_t::discarded: setRawValue(key, IniValue()); break;
    case Json::value_t::boolean:
    case Json::value_t::number_integer:
    case Json::value_t::number_unsigned:
    case Json::value_t::number_float:
    case Json::value_t::string: setRawValue(key, IniValue::string(jstr(v))); break;
    case Json::value_t::array: {
        std::vector<std::string> items;
        for (const Json &x : v)
            items.push_back(x.is_structured() ? dumpJson(x) : jstr(x));
        setRawValue(key, IniValue::stringList(items));
        break;
    }
    case Json::value_t::object: setBytes(key, dumpJson(v)); break;
    case Json::value_t::binary: {
        const auto &b = v.get_binary();
        setBytes(key, std::string_view(reinterpret_cast<const char *>(b.data()), b.size()));
        break;
    }
    }
}

void IniSettings::remove(std::string_view key)
{
    const U16 k = toUtf16(normalizedSettingsKey(key));
    const U16 prefix = k.empty() ? U16() : k + u'/';
    auto matches = [&](const U16 &x) { return k.empty() || x == k || startsWith(x, prefix); };
    for (auto it = m_added.begin(); it != m_added.end();)
        it = matches(it->first) ? m_added.erase(it) : std::next(it);
    for (const auto &[x, _] : *m_original)
        if (matches(x) && std::find(m_removed.begin(), m_removed.end(), x) == m_removed.end())
            m_removed.push_back(x);
}

std::vector<std::string> IniSettings::allKeys() const
{
    std::vector<std::string> out;
    for (const auto &[k, _] : merged())
        out.push_back(fromUtf16(k));
    return out;
}

std::vector<std::string> IniSettings::childKeys(std::string_view group) const
{
    const U16 g = toUtf16(normalizedSettingsKey(group));
    const U16 prefix = g.empty() ? U16() : g + u'/';
    std::vector<std::string> out;
    for (const auto &[k, _] : merged()) {
        if (!startsWith(k, prefix))
            continue;
        const U16 rest = k.substr(prefix.size());
        if (rest.find(u'/') == U16::npos)
            out.push_back(fromUtf16(rest));
    }
    return out;
}

std::vector<std::string> IniSettings::childGroups(std::string_view group) const
{
    const U16 g = toUtf16(normalizedSettingsKey(group));
    const U16 prefix = g.empty() ? U16() : g + u'/';
    std::vector<std::string> out;
    for (const auto &[k, _] : merged()) {
        if (!startsWith(k, prefix))
            continue;
        const U16 rest = k.substr(prefix.size());
        const size_t slash = rest.find(u'/');
        if (slash == U16::npos)
            continue;
        const std::string name = fromUtf16(rest.substr(0, slash));
        if (out.empty() || out.back() != name)
            if (std::find(out.begin(), out.end(), name) == out.end())
                out.push_back(name);
    }
    return out;
}

bool IniSettings::sync()
{
    m_error.clear();
    if (!hasPendingChanges())
        return reload();
    const std::string dir = dirName(m_path);
    if (!mkpath(dir, 0755)) {
        m_error = std::format("cannot create {}: {}", dir, std::strerror(errno));
        return false;
    }
    IniLock lock(m_path + ".lock");
    if (!lock.lock()) {
        m_error = "cannot lock " + m_path + ".lock";
        return false;
    }
    // Another writer (a Qt frontend) may have changed the file since we read it. If it can't be
    // read now, writing would drop its contents: keep the pending changes and fail.
    if (!reload())
        return false;
    const Map next = merged();
    const std::string text = serialize(next);
    std::string err;
    if (!writeFileAtomic(m_path, text, std::nullopt, &err)) {
        m_error = m_path + ": " + err;
        return false;
    }
    m_original = std::make_shared<const Map>(next);
    m_added.clear();
    m_removed.clear();
    // Cache what a fresh read of the file gives (Qt reads a one-item list back as a string, ...).
    if (struct stat st {}; ::stat(m_path.c_str(), &st) == 0)
        remember(m_path, st, std::make_shared<const Map>(parse(text)));
    return true;
}

} // namespace loom::base
