#include "Bytes.h"

namespace loom::base {

namespace {
int hexValue(unsigned char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
int b64Value(unsigned char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}
} // namespace

std::string toHex(std::string_view bytes)
{
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.resize(bytes.size() * 2);
    for (size_t i = 0; i < bytes.size(); ++i) {
        const auto b = static_cast<unsigned char>(bytes[i]);
        out[2 * i] = digits[b >> 4];
        out[2 * i + 1] = digits[b & 0xf];
    }
    return out;
}

Bytes fromHex(std::string_view hex)
{
    // QByteArray::fromHex: walk from the end, skip non-digits, an odd leading digit is a low nibble.
    std::string res((hex.size() + 1) / 2, '\0');
    size_t pos = res.size();
    bool oddDigit = true;
    for (size_t i = hex.size(); i-- > 0;) {
        const int v = hexValue(static_cast<unsigned char>(hex[i]));
        if (v < 0)
            continue;
        if (oddDigit) {
            --pos;
            res[pos] = char(v);
            oddDigit = false;
        } else {
            res[pos] = char(static_cast<unsigned char>(res[pos]) | (v << 4));
            oddDigit = true;
        }
    }
    return Bytes(res.substr(pos));
}

std::string base64Encode(std::string_view in, bool urlSafe, bool pad)
{
    const char *alphabet = urlSafe ? "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"
                                   : "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((in.size() + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < in.size(); i += 3) {
        const uint32_t n = (uint32_t(uint8_t(in[i])) << 16) | (uint32_t(uint8_t(in[i + 1])) << 8) | uint8_t(in[i + 2]);
        out += alphabet[(n >> 18) & 63];
        out += alphabet[(n >> 12) & 63];
        out += alphabet[(n >> 6) & 63];
        out += alphabet[n & 63];
    }
    const size_t rest = in.size() - i;
    if (rest == 1) {
        const uint32_t n = uint32_t(uint8_t(in[i])) << 16;
        out += alphabet[(n >> 18) & 63];
        out += alphabet[(n >> 12) & 63];
        if (pad)
            out += "==";
    } else if (rest == 2) {
        const uint32_t n = (uint32_t(uint8_t(in[i])) << 16) | (uint32_t(uint8_t(in[i + 1])) << 8);
        out += alphabet[(n >> 18) & 63];
        out += alphabet[(n >> 12) & 63];
        out += alphabet[(n >> 6) & 63];
        if (pad)
            out += '=';
    }
    return out;
}

Bytes base64Decode(std::string_view text, bool *ok)
{
    // QByteArray::fromBase64 without AbortOnBase64DecodingErrors: characters outside both alphabets
    // are skipped, '=' ends the data.
    Bytes out;
    out.reserve(text.size() * 3 / 4);
    uint32_t buf = 0;
    int bits = 0;
    bool clean = true;
    for (unsigned char c : text) {
        if (c == '=')
            break;
        const int v = b64Value(c);
        if (v < 0) {
            clean = false;
            continue;
        }
        buf = (buf << 6) | uint32_t(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += char((buf >> bits) & 0xff);
        }
    }
    if (ok)
        *ok = clean;
    return out;
}

} // namespace loom::base
