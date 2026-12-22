// libsodium and hashing pieces of the ARC protocol (docs/arc-protocol.md sections 2.3, 2.4, 3).
#pragma once

#include "base/Bytes.h"

#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <string_view>

namespace arc::crypto {

using loom::base::Bytes;

// Call once before anything else; false when libsodium fails to initialise.
bool init();

Bytes sha1(std::string_view data);
Bytes sha256(std::string_view data);

struct KeyPair {
    Bytes pk, sk;   // 32 bytes each
};
KeyPair boxKeypair();

// crypto_box_seal to `pk`: 48 bytes of overhead.
Bytes seal(std::string_view message, std::string_view pk);
std::optional<Bytes> sealOpen(std::string_view sealed, std::string_view pk, std::string_view sk);
// nonce(24) || crypto_box_easy ciphertext, as the cloud sends keypair fields and the entitlement.
std::optional<Bytes> boxOpenEasy(std::string_view nonceAndCipher, std::string_view pk, std::string_view sk);
// The sending side, for tests and the mock: random nonce, returns nonce || cipher.
Bytes boxEasy(std::string_view message, std::string_view pk, std::string_view sk);
// crypto_auth (HMAC-SHA-512-256), 32-byte key.
Bytes auth(std::string_view message, std::string_view key);

// ROONv1 string to sign: METHOD \n sha1hex(body) \n content-type \n date \n path[?query].
std::string signingString(std::string_view method, std::string_view body, std::string_view contentType,
                          std::string_view date, std::string_view pathAndQuery);
// "ROONv1 <keyId>:<token>:<base64(mac)>".
std::string authorization(std::string_view keyId, std::string_view token, std::string_view signKey,
                          std::string_view toSign);
// RFC 1123 date in GMT ("Fri, 11 Dec 2026 08:31:47 GMT").
std::string httpDate(std::time_t t);

// SSO: challenge = URL-safe base64(SHA-256(verifier)) without padding.
std::string pkceChallenge(std::string_view verifier);

// gzip / zlib inflate; nullopt on corrupt data.
std::optional<Bytes> gunzip(std::string_view data);
Bytes gzip(std::string_view data);   // tests

} // namespace arc::crypto
