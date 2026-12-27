// QSettings(IniFormat) without Qt, byte-compatible with the files Qt writes (Loom.conf is shared
// with the Qt frontends, which keep writing it).
//
// The codec follows qsettings.cpp (Qt 6.12) step for step, checked against a Qt oracle:
//   - values: iniEscapedString / iniUnescapedStringList (quotes when ; , = or edge spaces, \a\b\f\n
//     \r\t\v \" \\, \0 and \xNN escapes with the "escape the next hex digit" rule, UTF-8 for text,
//     \xNN for every byte >= 0x7f inside @ByteArray/@Variant/@DateTime)
//   - typed values: @ByteArray(...), @String(...) (text with NUL), @Invalid(), @@ (a leading @),
//     @Variant(...) / @DateTime(...) / @Rect(...) / @Size(...) / @Point(...) read and kept raw
//   - string lists: "a, b, c", each item escaped; empty list = @Invalid(); one item = a plain value
//   - keys: iniEscapedKey ('/' -> '\', [A-Za-z0-9_.-] kept, %XX, %UXXXX), groups as [sections],
//     top-level keys in [General], a group named General as [%General]
//   - order: on Linux Qt forgets file order (QT_QSETTINGS_ALWAYS_CASE_SENSITIVE_AND_FORGET_ORIGINAL_
//     KEY_ORDER): sections and keys both sorted case-sensitively in UTF-16 order, a blank line
//     between sections
//   - saving: QLockFile-compatible "<file>.lock", re-read the file, apply only this object's
//     pending set/remove (another process's changes survive), write a temp file, fdatasync,
//     rename; the file keeps its mode
#pragma once

#include "Bytes.h"
#include "Json.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace loom::base {

struct IniValue {
    enum class Kind { Invalid, String, StringList, ByteArray, Raw };
    Kind kind = Kind::Invalid;
    // String: the text. ByteArray: Latin-1 chars, one per byte. Raw: the whole "@Variant(...)" text.
    std::u16string text;
    // StringList: each item in its written form ("@@x" for "@x", "@ByteArray(..)", ...).
    std::vector<std::u16string> items;

    bool operator==(const IniValue &) const = default;

    static IniValue string(std::string_view utf8);
    static IniValue stringList(const std::vector<std::string> &utf8Items);
    static IniValue bytes(std::string_view bytes);

    // QVariant::toString() of what QSettings would hand back.
    std::string toString() const;
    Bytes toBytes() const;   // QVariant::toByteArray(): bytes as-is, text as UTF-8
    std::vector<std::string> toStringList() const;
    Json toJson() const;     // null, string, array of strings; bytes and raw values as strings
};

class IniSettings {
public:
    using Map = std::map<std::u16string, IniValue>;

    // Reads `path` now (a missing file is an empty map).
    explicit IniSettings(std::string path);
    // QSettings' destructor syncs.
    ~IniSettings();
    IniSettings(const IniSettings &) = delete;
    IniSettings &operator=(const IniSettings &) = delete;

    const std::string &fileName() const { return m_path; }

    // QSettings::value(key, default): QVariant -> Json (see IniValue::toJson).
    Json value(std::string_view key, const Json &defaultValue = nullptr) const;
    std::optional<IniValue> rawValue(std::string_view key) const;
    // Typed shortcuts with QVariant's conversions ("true" -> true, "42" -> 42).
    std::string stringValue(std::string_view key, std::string_view def = {}) const;
    bool boolValue(std::string_view key, bool def = false) const;
    int64_t intValue(std::string_view key, int64_t def = 0) const;
    Bytes bytesValue(std::string_view key) const;
    bool contains(std::string_view key) const;

    // Json -> what QSettings writes for the matching QVariant: null @Invalid(), bool "true",
    // numbers as QString::number, strings as text, arrays as a string list, objects (no QVariant
    // equivalent the daemon stores) as @ByteArray(compact JSON), binary as @ByteArray.
    void setValue(std::string_view key, const Json &value);
    void setRawValue(std::string_view key, IniValue value);
    void setBytes(std::string_view key, std::string_view bytes) { setRawValue(key, IniValue::bytes(bytes)); }
    // QSettings::remove: the key and every key below it as a group ("" = everything).
    void remove(std::string_view key);

    std::vector<std::string> allKeys() const;
    std::vector<std::string> childKeys(std::string_view group = {}) const;
    std::vector<std::string> childGroups(std::string_view group = {}) const;

    // Write pending changes (lock, re-read, merge, write, unlock); with nothing pending it just
    // re-reads. false on an I/O or lock error (errorString()).
    bool sync();
    bool hasPendingChanges() const { return !m_added.empty() || !m_removed.empty(); }
    std::string errorString() const { return m_error; }

    // The codec on its own.
    static Map parse(std::string_view data, bool *ok = nullptr);
    static std::string serialize(const Map &map);

private:
    Map merged() const;
    bool reload();

    std::string m_path;
    std::shared_ptr<const Map> m_original = std::make_shared<Map>();   // as last read from disk; shared with the cache
    Map m_added;                       // set since the last sync
    std::vector<std::u16string> m_removed;
    std::string m_error;
};

// UTF-8 <-> UTF-16 for the codec (lone surrogates become U+FFFD on the way back).
std::u16string toUtf16(std::string_view utf8);
std::string fromUtf16(std::u16string_view utf16);
// QSettings key normalization: no leading/trailing '/', no '//' runs.
std::string normalizedSettingsKey(std::string_view key);

} // namespace loom::base
