#include "Crypto.h"

#include <openssl/evp.h>
#include <sodium.h>
#include <zlib.h>

namespace arc::crypto {

using loom::base::base64Encode;
using loom::base::toHex;

namespace {
const unsigned char *u(std::string_view s) { return reinterpret_cast<const unsigned char *>(s.data()); }
unsigned char *u(Bytes &s) { return reinterpret_cast<unsigned char *>(s.data()); }

Bytes digest(const EVP_MD *md, std::string_view data)
{
    unsigned char out[EVP_MAX_MD_SIZE];
    unsigned int n = 0;
    EVP_Digest(data.data(), data.size(), out, &n, md, nullptr);
    return Bytes(reinterpret_cast<const char *>(out), n);
}
} // namespace

bool init() { return sodium_init() >= 0; }

Bytes sha1(std::string_view data) { return digest(EVP_sha1(), data); }
Bytes sha256(std::string_view data) { return digest(EVP_sha256(), data); }

KeyPair boxKeypair()
{
    KeyPair kp;
    kp.pk.resize(crypto_box_PUBLICKEYBYTES);
    kp.sk.resize(crypto_box_SECRETKEYBYTES);
    crypto_box_keypair(u(kp.pk), u(kp.sk));
    return kp;
}

Bytes seal(std::string_view message, std::string_view pk)
{
    Bytes out(message.size() + crypto_box_SEALBYTES, '\0');
    if (pk.size() != crypto_box_PUBLICKEYBYTES)
        return {};
    crypto_box_seal(u(out), u(message), message.size(), u(pk));
    return out;
}

std::optional<Bytes> sealOpen(std::string_view sealed, std::string_view pk, std::string_view sk)
{
    if (sealed.size() < crypto_box_SEALBYTES || pk.size() != 32 || sk.size() != 32)
        return std::nullopt;
    Bytes out(sealed.size() - crypto_box_SEALBYTES, '\0');
    if (crypto_box_seal_open(u(out), u(sealed), sealed.size(), u(pk), u(sk)) != 0)
        return std::nullopt;
    return out;
}

std::optional<Bytes> boxOpenEasy(std::string_view nc, std::string_view pk, std::string_view sk)
{
    if (nc.size() < crypto_box_NONCEBYTES + crypto_box_MACBYTES || pk.size() != 32 || sk.size() != 32)
        return std::nullopt;
    const std::string_view nonce = nc.substr(0, crypto_box_NONCEBYTES);
    const std::string_view c = nc.substr(crypto_box_NONCEBYTES);
    Bytes out(c.size() - crypto_box_MACBYTES, '\0');
    if (crypto_box_open_easy(u(out), u(c), c.size(), u(nonce), u(pk), u(sk)) != 0)
        return std::nullopt;
    return out;
}

Bytes boxEasy(std::string_view message, std::string_view pk, std::string_view sk)
{
    Bytes out(crypto_box_NONCEBYTES + crypto_box_MACBYTES + message.size(), '\0');
    randombytes_buf(out.data(), crypto_box_NONCEBYTES);
    if (crypto_box_easy(u(out) + crypto_box_NONCEBYTES, u(message), message.size(), u(out), u(pk), u(sk)) != 0)
        return {};   // a public key that is no key
    return out;
}

Bytes auth(std::string_view message, std::string_view key)
{
    Bytes out(crypto_auth_BYTES, '\0');
    if (key.size() != crypto_auth_KEYBYTES)
        return {};
    crypto_auth(u(out), u(message), message.size(), u(key));
    return out;
}

std::string signingString(std::string_view method, std::string_view body, std::string_view contentType,
                          std::string_view date, std::string_view pathAndQuery)
{
    std::string s;
    s.append(method).append("\n").append(toHex(sha1(body))).append("\n");
    s.append(contentType).append("\n").append(date).append("\n").append(pathAndQuery);
    return s;
}

std::string authorization(std::string_view keyId, std::string_view token, std::string_view signKey,
                          std::string_view toSign)
{
    std::string h = "ROONv1 ";
    h.append(keyId).append(":").append(token).append(":").append(base64Encode(auth(toSign, signKey)));
    return h;
}

std::string httpDate(std::time_t t)
{
    std::tm tm {};
    gmtime_r(&t, &tm);
    static const char *days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    char buf[64];
    snprintf(buf, sizeof buf, "%s, %02d %s %04d %02d:%02d:%02d GMT", days[tm.tm_wday], tm.tm_mday, months[tm.tm_mon],
             tm.tm_year + 1900, tm.tm_hour, tm.tm_min, tm.tm_sec);
    return buf;
}

std::string pkceChallenge(std::string_view verifier) { return base64Encode(sha256(verifier), true, false); }

std::optional<Bytes> gunzip(std::string_view data)
{
    z_stream zs {};
    if (inflateInit2(&zs, 15 + 32) != Z_OK)   // gzip or zlib header
        return std::nullopt;
    Bytes out;
    zs.next_in = const_cast<Bytef *>(u(data));
    zs.avail_in = uInt(data.size());
    char buf[65536];
    int r = Z_OK;
    while (r != Z_STREAM_END) {
        zs.next_out = reinterpret_cast<Bytef *>(buf);
        zs.avail_out = sizeof buf;
        r = inflate(&zs, Z_NO_FLUSH);
        if (r != Z_OK && r != Z_STREAM_END) {
            inflateEnd(&zs);
            return std::nullopt;
        }
        out.append(buf, sizeof buf - zs.avail_out);
        if (r == Z_OK && zs.avail_in == 0 && zs.avail_out != 0) {   // truncated input
            inflateEnd(&zs);
            return std::nullopt;
        }
    }
    inflateEnd(&zs);
    return out;
}

Bytes gzip(std::string_view data)
{
    z_stream zs {};
    deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY);
    Bytes out(deflateBound(&zs, data.size()) + 32, '\0');
    zs.next_in = const_cast<Bytef *>(u(data));
    zs.avail_in = uInt(data.size());
    zs.next_out = u(out);
    zs.avail_out = uInt(out.size());
    deflate(&zs, Z_FINISH);
    out.resize(zs.total_out);
    deflateEnd(&zs);
    return out;
}

} // namespace arc::crypto
