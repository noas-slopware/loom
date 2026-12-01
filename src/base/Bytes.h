// Raw bytes, as a type of their own: text is std::string (UTF-8), bytes are Bytes. Bytes is a
// std::string underneath (every string operation works), but overloads can tell the two apart the
// way the Qt code told QByteArray from QString.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace loom::base {

struct Bytes : std::string {
    using std::string::string;
    Bytes() = default;
    Bytes(const std::string &s) : std::string(s) {}
    Bytes(std::string &&s) noexcept : std::string(std::move(s)) {}
    explicit Bytes(std::string_view s) : std::string(s) {}

    const std::string &str() const { return *this; }
    std::string_view view() const { return {data(), size()}; }
    Bytes mid(size_t pos, size_t n = npos) const { return pos >= size() ? Bytes() : Bytes(substr(pos, n)); }
    Bytes left(size_t n) const { return Bytes(substr(0, n)); }
};

inline Bytes operator+(const Bytes &a, const Bytes &b)
{
    Bytes r;
    r.reserve(a.size() + b.size());
    r.append(a);
    r.append(b);
    return r;
}

// Lower-case hex, like QByteArray::toHex().
std::string toHex(std::string_view bytes);
// QByteArray::fromHex(): pairs of hex digits read from the end; anything that isn't a hex digit is skipped.
Bytes fromHex(std::string_view hex);

std::string base64Encode(std::string_view bytes, bool urlSafe = false, bool pad = true);
// Accepts both alphabets, with or without padding; stops at the first invalid character (like QByteArray's
// default AbortOnBase64DecodingErrors it returns what was decoded so far, *ok tells).
Bytes base64Decode(std::string_view text, bool *ok = nullptr);

} // namespace loom::base
