# Roon ARC protocol: implementer's spec

Notes on the protocol between the Roon ARC app, the Roon Core and Roon's cloud: the reference for this repo's own clients (a C++23 Linux daemon and a Kotlin Android app). Unofficial, not affiliated with Roon Labs.
Reference versions: Roon Core 2.76 build 1732, ARC app `com.roon.onthego` 1.88.451 (earlyaccess).

## 0. Sources and conventions

| Tag | Meaning |
|---|---|
| **[cap]** | seen on the wire: a capture at the libsodium boundary of the real ARC app talking to a real Core. |
| **[core]** | learned by studying the Core. |
| **[app]** | learned by studying the ARC app. |
| **[inf]** | inferred, not proven by code or capture. |
| **[impl]** | how this repo's clients do it (a choice within what the protocol allows, not a protocol fact). |
| **[probe]** | checked by a test client against a real Core and the real Roon cloud (section 10). |
| **[live]** | checked directly against a live Core. |

What the capture is and is not:

- The capture saw `crypto_box_seal`, `crypto_box_seal_open`, `crypto_box_open_easy` and `crypto_auth`. It held no keypair, entitlement, login or discover exchange (the app was already running), so those steps are [app]/[core] unless sections 9 and 10 confirm them.
- The capture has **no URLs, HTTP headers or fragment headers**. Core routes and fragment types are attributed by body shape and timing. Cloud paths are known only from the signed strings (2.3).
- Example values below are trimmed. Token/secret values are never reproduced; placeholders are `<...>`.

Identifiers used in examples: Core id `00000000-1111-4222-8333-444444444444`, profile id `11111111-2222-4333-8444-555555555555`, ARC zone id `arc:22222222-3333-4444-8555-666666666666`.

---

## 1. Overview and sequence

Three parties: Roon cloud (account, entitlements, discovery, keypairs, playback URIs), the Core (HTTPS API at `/mobile/1/api`, app-layer sealed boxes), the client's own audio engine.

| # | Step | Wire | Status |
|---|---|---|---|
| 1 | Login: browser SSO with PKCE-like challenge, `roonarc://` redirect, code exchange | `go.roonlabs.com` -> `account.roon.app/api/token` | [app] |
| 2 | Account token | `POST accounts5.roonlabs.com/accounts/3/login` | [app] |
| 3 | ARC entitlement grant (client keypair, entitlement box) | `POST auth.roonlabs.net/1/auth/arcv2?format=json` | [app] |
| 4 | Core discovery | `GET roonservice.roonlabs.net/2/arc/discover?refresh=true` (signed) | [app] |
| 5 | Keypair for the chosen Core | `GET roonservice.roonlabs.net/2/arc/{coreId}/keypair` (signed) | [app]; `{coreId}` [inf] |
| 6 | Open keypair fields with `crypto_box_open_easy` (embedded keys) | local | [app] |
| 7 | Endpoint pick: try `localEndpoints` then `publicEndpoints`, probe with `/hello` | Core `POST /hello` | hello body [cap]; ordering [app] |
| 8 | Hello heartbeat about every 10 s | Core `POST /hello` | [cap] |
| 9 | Profiles, pages, objects | Core `GET /profiles`, `POST /pages/*`, `/metadata`, `/focus/*` | pages/focus/metadata [cap]; profiles [core] |
| 10 | Continue-listening offer | Core `POST /continue_listening/select` | [cap] |
| 11 | Play: playback info (Core) and playback URIs (cloud) in parallel | Core `GET /playback/info/{trackId}?quality=`; cloud `POST /2/arc/{coreId}/playbackuri` | [cap] |
| 12 | Report own session | Core `POST /continue_listening/report` | [cap] |
| 13 | Sync (recents, markers, play history, downloads) | Core `POST /sync` | [cap] |
| 14 | Analytics (optional, skip) | `POST events.roonlabs.net/1/events/push` (signed) | [cap] |

Call order in the capture (abridged): `continue_listening/select` -> `hello` -> `pages/albumbrowser` v3 -> `focus/albumbrowser` -> `sync` -> `metadata` -> `pages/album` -> `sync` -> cloud `playbackuri` + `playback/info` -> `select` -> `report` (playing) -> `playbackuri` + `playback/info` (next track prefetch) -> `sync` with a `recent` mutation -> `report` (paused) -> `select`.

---

## 2. Cloud

### 2.1 Hosts

| Base | Use | Source |
|---|---|---|
| `https://go.roonlabs.com/Roon/account-login` | SSO entry | [app] |
| `https://account.roon.app/` | SSO token exchange (`/api/token`, `/api/logout`) | [app] |
| `https://accounts5.roonlabs.com/` | `accounts/3/*` | [app] |
| `https://auth.roonlabs.net/` | `1/auth/arcv2` | [app] |
| `https://roonservice.roonlabs.net/2/` | `arc/*` (discover, keypair, playbackuri, relay pass, support upload) | [app]; path prefix `/2/arc/` [cap] |
| `https://roonservice.roonlabs.net/` | `/2/arc/sync` (DSP/EQ preset sync) | [app]; host [inf] |
| `https://messaging.roonlabs.net/2/api` | inbox messages | [app] |
| `https://bits.roonlabs.net/1/q/` | feature flags | [app] |
| `https://events.roonlabs.net/1` | analytics `/events/push` | [app]; path `/1/events/push` [cap] |

The Core's own cloud (`roonmobile.roonlabs.net/1/cores/...`) is the Core-side counterpart. A client never calls it.

### 2.2 Endpoints a client needs

| Method | URL | Request | Response | Status |
|---|---|---|---|---|
| GET | `account.roon.app/api/token?code=<code>&verifier=<verifier>` | none | `LoginInformation {v, userid, groups[], access_token, logout_token, confirmed{}}` | [app] |
| POST | `accounts5.roonlabs.com/accounts/3/login` | form `token=<access_token>`, `Content-Type: application/x-www-form-urlencoded;charset=utf-8` | `LoginResult {status, token?, userid?, expiration?, email?}` | [app] |
| POST | `accounts5.roonlabs.com/accounts/3/userinfo` | form `token=` | `{status, user{email, firstname, lastname}}` | [app] |
| GET | `accounts5.roonlabs.com/accounts/3/autharc?token=` | | `{status}`: `"Success"` or `"Unauthorized"` (revocation check) | [app] |
| POST | `accounts5.roonlabs.com/accounts/3/logout` | form `token=` | | [app] |
| POST | `auth.roonlabs.net/1/auth/arcv2?format=json` | **ROONv1-signed with an empty session token**; JSON `{product:"RoonARC", mobileId, token, userId, publicKey}` | `{mobileAppEntitlement, servicesEntitlement, refreshTime}` | [probe] 10 (unsigned = 403) |
| GET | `roonservice.roonlabs.net/2/arc/discover?refresh=true` | signed | `{cores:[DiscoveredRoonCore]}` (2.5) | [app] |
| GET | `roonservice.roonlabs.net/2/arc/{coreId}/keypair` | signed | `KeypairResponse` (3.1) | [app]; id = coreId [inf, strong: same segment as playbackuri, and the app keys stored credentials by `serverId`] |
| POST | `roonservice.roonlabs.net/2/arc/{coreId}/playbackuri` | signed, JSON `{mobileId, trackId, quality, deviceTakeover}` | `{status, playbackUris:[str]}` | method, path, content type [cap]; body fields [app] `ConnectivityPlaybackUri.getPlaybackUri`; response [app] `_$PlaybackUriResponseFromJson` |
| POST | `roonservice.roonlabs.net/2/arc/roon-arc-link-relay-pass` | `{endpointId}` | `{roonArcLink?, relayPass}` | [app]. Not needed (ArcLink is only a probe) |

Not needed by these clients: messaging, bits, events, device-map, push-manager, support upload, bug reporting, `/2/arc/sync` (unless syncing ARC DSP presets).

`mobileId` = Android ID on the real app [app]. A non-Android client sends any stable per-install id [inf].
`trackId` in playbackuri is known before the `/playback/info` reply (the `playbackuri` request is signed before the info reply arrives), so it is most likely `TrackLite.playbackTrackId` [inf]; the body itself is not captured (8.15). `quality` in `lossy|lossyHigh|cd|original`. `deviceTakeover` in `"ask"|"allow"` (KKBOX single-device rule) [app].
playbackuri `status` strings handled by the app: `tidalnotloggedin, qobuznotloggedin, tidalerror, qobuzerror, qobuznotavailableforstreaming, tidalnotavailableforstreaming, kkboxplayingonanotherdevice, kkbox*` [app].

### 2.3 Request signing (`ROONv1`)

Every `arc/*`, events and bits call carries:

```
Roon-Date: <RFC 1123 HTTP date, GMT>            e.g. Thu, 01 Jan 2026 12:00:00 GMT
Authorization: ROONv1 <keyId>:<sessionToken>:<base64(mac)>
```

String to sign, five fields joined by `\n`, no trailing newline [cap]:

```
<METHOD uppercase>\n
<sha1(body) as 40 lowercase hex>\n
<Content-Type header value, exact>\n
<Roon-Date header value, exact>\n
<URL path, starting at "/", including the version prefix>[?<query>]
```

Example (digest replaced by a placeholder):

```
POST
<40 lowercase hex = sha1(request body)>
application/json
Thu, 01 Jan 2026 12:00:00 GMT
/2/arc/00000000-1111-4222-8333-444444444444/playbackuri
```

| Item | Value | Status |
|---|---|---|
| MAC | `crypto_auth` (HMAC-SHA-512-256), 32-byte key, output 32 bytes, standard base64 with padding | [app] `cloudSignatureOf`; primitive [cap] |
| Key | 32-byte constant, a hex literal inside `cloudSignatureOf` in the app. Not reproduced here; section 14 says how a client gets it. | [app] |
| `keyId` | 32-hex literal in `_signedHeaders` (section 14) | [app] |
| `sessionToken` | **the `servicesEntitlement` string from `arcv2`, as is**; `""` for `arcv2` itself | [probe] 10 (entitlement `token` gives 401) |
| Path | URL path only, host excluded (`/2/arc/...`, `/1/events/push`) | [cap] |
| Body hash | SHA-1 of the raw body bytes, lowercase hex | format [cap]; equality with the body not checked (cloud bodies are not in the capture) |
| GET / empty body | content type `""` when absent; SHA-1 of empty input (`da39a3ee5e6b4b0d3255bfef95601890afd80709`) | [app] `interceptRequest` defaults `content-type` to `""`; [inf] for the empty hash |
| Query | appended as `?` + query | [app] (`_signedHeaders`); not captured |

`Roon-Date` must be close to the server clock; the app warns on skew [app] `RoonKeyProtocol._warnOfSkew`.

### 2.4 Login (SSO) step by step

1. `verifier` = random UUID string. `challenge` = **URL-safe** base64(SHA-256(UTF-8 verifier)) with `=` stripped. [probe] 10
2. Open `https://go.roonlabs.com/Roon/account-login?id=e666e25b-59b3-49eb-b035-c5fbefa8a882&challenge=<challenge>` in a browser. [app]
3. Browser ends at `roonarc://...?code=<code>`. Android: register an intent filter for scheme `roonarc`. Linux daemon: register a `x-scheme-handler/roonarc` desktop entry that hands the URL to the daemon (or have the user paste it). [app]; desktop handling [inf]
4. `GET https://account.roon.app/api/token?code=<code>&verifier=<verifier>` -> `access_token`, `userid`, `logout_token`. [app]
5. `POST accounts/3/login` with `token=<access_token>` -> account `token` + `expiration`. [app]
6. Generate an X25519 keypair with `crypto_box_keypair`. Signed (empty session token) `POST 1/auth/arcv2?format=json` `{product:"RoonARC", mobileId, token:<account token>, userId, publicKey:base64(pk)}`. [app]
7. `mobileAppEntitlement`: base64-decode, then `nonce = first crypto_box_NONCEBYTES (24)`, `crypto_box_open_easy(rest, nonce, <embedded cloud pk from openAppEntitlement>, <grant sk>)` -> JSON with an entitlement end time. [app]; key roles [inf]
8. Keep `servicesEntitlement` and `refreshTime`; re-grant before `refreshTime` (bits `roonmobile.connectivity.*_renewal_backoff_*` govern backoff). [app]
9. Revocation: `userinfo` + `autharc` in parallel; `Unauthorized` = sign out. [app]

Storage on the real app: `flutter_secure_storage` keys `RoonCoreConnection_authData`, `RoonCoreConnection_nextRefreshTime` [app]. Use the OS keyring on Linux and EncryptedSharedPreferences/Keystore on Android [inf].

### 2.5 `DiscoveredRoonCore`

[app]; the Core announces the same data to its cloud [core].

```
{ coreId, machineId, name, platform, osVersion, machineVersion, displayVersion, product, deviceType, deviceClass, isDev,
  endpoints[], localEndpoints[], publicEndpoints[], sameNetworkAsDevice, lastPortTestStatus, lastPortTestAt, lastSeen,
  clientData{ accessStatus, accountStatus, machineStatus, loadStatus, updateStatus, currentSyncApiVersion, minSyncApiVersion,
              serverCapabilities{focusSupported, nugsSupported, boxSetsSupported} },
  roonArcLink{endpointId, relayUrl, protocol} }
```

- Endpoint strings: `https://<addr>:<port>/mobile/1/api` (the port is whatever discover says; never assume a fixed one). IPv6 may arrive as `https://[[::1]]:port` and must be normalized to single brackets; Core-side `localEndpoints` are unbracketed IPv6 literals. [app]/[core]
- Enums: `accountStatus {noAccountConfigured, loggedIn, unauthorized, banned, tokenExpired, pendingLogin, unknown}`, `machineStatus {licensed, needsAccount, needsLicense, licenseExpired, needsBump, indeterminate, unauthorized, banned, tokenExpired, accountIssue, unknown}`, `loadStatus {ready, backupInProgress, databaseCorrupt, other}`, `updateStatus {upToDate, checking, downloading, installing, available, pending, error, languageDownloading, languageInstalling, languageError, unknown}`. [app]
- No service `credentials` field is parsed by the app (a search of the app for `credentials|userToken|appSecret|accessToken` finds only its own keypair `Credentials` class). [app]

---

## 3. Crypto

Library: libsodium. Functions the app binds [app]: `crypto_box_keypair, crypto_box_seal, crypto_box_seal_open, crypto_box_open_easy, crypto_auth`. Kotlin: lazysodium-android or a JNI build of libsodium; C++: system libsodium.

### 3.1 Keypair JSON from the cloud

```
{ "keypairId": str,
  "transmitKey": { "publicKey": hex, "validFrom": ts, "validTo": ts },
  "receiveKey":  { "publicKey": hex, "privateKey": hex, "validFrom": ts, "validTo": ts } }
```

- Each key field is hex of `nonce(24) || crypto_box_easy ciphertext`. Open each with `crypto_box_open_easy(c, nonce, <embedded pk>, <embedded sk>)`; both 32-byte constants are hex literals in `openServerKeypair` (section 14). Which literal is the public and which the secret is not proven; try both orders once, the MAC accepts only the right one. [app]
- After opening: 32-byte raw keys, stored re-hex-encoded. [app]
- Validity: the app uses `receiveKey.validTo` as the keypair end (`"its receive key has ended"`), cross-checked with the HTTP `Date` header of the keypair response (`KeypairEndSource`: cloudDate / phoneClock / wholeSpan). [app]
- The Core caches keypairs by `keypairId` only and checks only `receiveKey` validity (its side), never persisted.

### 3.2 Key naming, resolved

Each side receives a keypair JSON under the **same `keypairId`**, and each names the keys by **its own** direction. [app] + [core]; consistent with [cap] (one recipient pk for every seal) but the mapping itself is not proven by the capture.

| Direction | Client's JSON name | Core's JSON name | Private half held by | Used for |
|---|---|---|---|---|
| client -> Core | `transmitKey.publicKey` | `receiveKey.publicKey` (+ `receiveKey.privateKey`) | Core | client `crypto_box_seal` of request bodies; Core `crypto_box_seal_open` |
| Core -> client | `receiveKey.publicKey` (+ `receiveKey.privateKey`) | `transmitKey.publicKey` | client | Core `crypto_box_seal` of responses; client `crypto_box_seal_open` |

From the client's point of view: **seal to `transmitKey.publicKey`, open with `receiveKey.{publicKey,privateKey}`.** "Sealed to the Core's `receiveKey.publicKey`" is the same key under the Core's name.

[cap]: every `seal` in the capture uses the same recipient pk; nothing else was sealed.

### 3.3 Request sealing

| Item | Value | Status |
|---|---|---|
| Primitive | `crypto_box_seal(plaintext, transmitKey.publicKey)`; ciphertext = 32-byte ephemeral pk + box; overhead 48 (`crypto_box_SEALBYTES`) | [cap] (48 confirmed by the open side, see 3.4) |
| Plaintext | UTF-8 JSON, compact, **not gzipped** | [cap] every sealed request is plain JSON |
| Headers | `Content-Type: application/json`, `X-RoonMobile-Keypair-Id: <keypairId>` | [app]/[core] |
| Body-less GET | no body, still send `X-RoonMobile-Keypair-Id` | [cap]: `/playback/info` replies are sealed, which the Core does only when the header was present |
| Missing header on POST | Core answers 500 (not 401) | [core] |

### 3.4 Response opening

**Unary JSON** (`RespondJson`):
- Response headers: `Content-Type: application/json`, `X-RoonMobile-Keypair-Id: <keypairId>`. [core]
- Body: `crypto_box_seal(UTF-8 JSON, client's receiveKey.publicKey)`; **no gzip inside**. [cap]: the `/focus`, `/sync`, `/playback/info` and `/continue_listening/select` replies.
- Transport gzip: the Core gzips the (sealed) body with `Content-Encoding: gzip` only if `Accept-Encoding` contains the exact token `gzip` (`gzip;q=1` does not match). Undo HTTP content-encoding first, then `crypto_box_seal_open`. [core]
- Open: `crypto_box_seal_open(body, receiveKey.publicKey, receiveKey.privateKey)`; plaintext length = body length - 48. [cap]
- Pick the keypair by the response header id; reject replies sealed for an unknown id. [app]
- Plain-text errors (`Respond(status)` / `Respond(status, "msg")`) are never sealed; 400 bodies are the JSON exception message. [core]

**Multipart pages** (`POST /pages/*`, `/metadata`): byte layout [core]; per-part crypto [cap].

```
HTTP/1.1 200 OK
Content-Type: Multipart/Related; boundary=<32 lowercase hex>
Transfer-Encoding: chunked                    (no Content-Length)

--<boundary>                                  stream starts here, no leading CRLF
\r\n<Header>: <value>\r\n...\r\n\r\n<part body>
\r\n--<boundary>                              after every part
...
--                                            final "--<boundary>--", no trailing CRLF
```

- Parse: split on `\r\n--<boundary>`; the first piece is `--<boundary>` itself (empty); strip one leading `\r\n` from each piece; split headers from body at the first `\r\n\r\n`; a piece starting with `--` ends the stream. [core]
- Part headers: `X-Roonlabs-Fragment-Type` always; `X-Roonlabs-Fragment-Id` when the fragment has an id; JSON parts add `Content-Type: application/json` and `X-RoonMobile-Keypair-Id`; **every** part carries `Content-Encoding: gzip`, even empty ones. [core]
- JSON part body = `crypto_box_seal(gzip(UTF-8 JSON), receiveKey.publicKey)`. Decode: `crypto_box_seal_open` -> gunzip -> JSON. [cap] every page and metadata part is gzipped inside (e.g. 2592 B sealed plaintext -> 10887 B JSON). [core] for the order.
- Only open+gunzip parts with `Content-Type: application/json`. Empty-body parts (`Empty`, `page.not_found`, `page.unexpected_error`) have no Content-Type and are not sealed. [core]
- A failing page still ends in a well-formed `--<boundary>--`; missing fragments are the only signal. [core]

### 3.5 HTTP behaviour

- No `User-Agent` requirement (app sends the stack default). [app]
- Keep-alive is fine; responses without length are chunked unless HTTP/1.0 or `Connection: close`. [core]
- Core gate: 503 empty body when the Core is not logged in, licensed and `Ready`. [core]
- Unknown path or wrong method: 404. [core]

---

## 4. Core TLS

| Field | Value | Source |
|---|---|---|
| Listener | `https://<addr>:<port>/mobile/1/api`, port from discover, TLS 1.2/1.3, no client cert, dual-stack | [core] |
| Certificate | bundled `RoonServer/Appliance/broker-cert.pfx`, identical on every Core (byte-identical in 2.75 and 2.76) | [core] |
| Subject | `C=US, ST=NY, L=NYC, O=Roon Labs LLC, CN=RoonBroker`; issuer `CN=RoonCA` (private CA) | [core] |
| Validity | 2021-04-01 to 2023-07-05 (**expired**) | [core] |
| SAN | `DNS:localhost` only | [core] |
| SHA-256 fingerprint | `4F:7E:B8:53:5A:33:D6:50:43:D2:67:1C:93:D4:F0:75:18:E2:EE:70:BB:EF:FD:20:EC:23:DA:02:BA:D3:56:A5` | [live] SHA-256 of the served leaf DER (Python and plain `openssl x509 -fingerprint -sha256`; adding `-ext` to that openssl call prints a different value) against a real Core 2026-12-11; serial `113580C4…28B0` and SHA-1 match the pfx |
| SHA-1 thumbprint | `D0:AB:56:CE:10:94:85:2F:FB:18:8F:38:FB:77:86:0C:3E:F1:C5:30` (the value the Core sends to the port checker as `cert_hash`) | [core] |

Client rule: **disable chain, hostname and expiry validation for Core endpoints and instead require the leaf certificate's SHA-256 over its DER encoding to equal the value above.** Anything else fails the connection.

- C++ (OpenSSL): `SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, cb)` where `cb` returns 1 for depth > 0 and, at depth 0, compares `X509_digest(cert, EVP_sha256(), ...)` with the pin; ignore `X509_V_ERR_CERT_HAS_EXPIRED` / hostname errors only inside that callback. Do not enable hostname checks.
- Kotlin (OkHttp): a custom `X509TrustManager` whose `checkServerTrusted` hashes `chain[0].encoded` with SHA-256 and compares; `hostnameVerifier { _, _ -> true }` for Core hosts only. OkHttp's `CertificatePinner` alone is not enough because default trust runs first and the cert is expired.
- Confidentiality and authenticity do not depend on TLS: every body is sealed to per-install keys from the cloud (3.2). The pin stops trivial MITM of metadata such as URLs.
- Cloud hosts use normal public-CA TLS. (The ARC app even accepts untrusted certs for `*.roonlabs.net`; do not copy that.) [app]
- How the real app validates the Core's cert is not established (8.4).

---

## 5. Core API reference

Base: `<endpoint>` = `https://<addr>:<port>/mobile/1/api`. All POST bodies are sealed JSON (3.3); all JSON replies are sealed (3.4).

### 5.1 Shared request objects

`profileId`: a real profile GUID from `GET /profiles` ([cap]: the same one everywhere). If omitted the Core substitutes `acdd808c-1206-410b-9238-92809c3e9e0c` and 500s when no such profile exists [core]; the app's own default `00000000-0000-0000-0000-000000000000` [app] is never seen on the wire. Always send it.

`browseSettings`, exactly as the app sends it [cap]:

```json
{ "orderAlbumsByDate": "originalReleaseDate",
  "orderArtistsByLastFirstName": false, "orderComposersByLastFirstName": true,
  "orderVariousArtistsAlbumsByAlbumTitle": true, "includeHiddenItems": false,
  "localizationLanguages": ["en"],
  "localizationContentSources": ["rovi-albums:en", "wikipedia:en", "rovi-artists:en", "rovi-compositions:en"],
  "uiLanguage": "en" }
```

`orderAlbumsByDate`: `"releaseDate"` or anything else (= original release date). `localizationContentSources` entries must contain `:` (else 500). Required for every `/pages/*` in practice (null -> 500) [core].

`focusCriteria` [cap]; semantics [core]:

```json
{ "genresMode": 0, "requireGenres": [], "excludeGenres": [],
  "performersMode": 0, "requirePerformers": [], "excludePerformers": [],
  "productionMode": 0, "requireProduction": [], "excludeProduction": [],
  "composersMode": 0, "requireComposers": [], "excludeComposers": [],
  "labelsMode": 0, "requireLabels": [], "excludeLabels": [],
  "requireRatings": [], "excludeRatings": [], "requireSampleRates": [], "excludeSampleRates": [],
  "requireBitsPerSample": [], "excludeBitsPerSample": [], "requireChannelLayout": [], "excludeChannelLayout": [],
  "requireTypes": [], "excludeTypes": [], "requireLocations": [], "excludeLocations": [],
  "requireFormats": [], "excludeFormats": [], "requireMainImageSizes": [], "excludeMainImageSizes": [],
  "requireFavorite": false, "requireTagIds": [], "requireDownloadedIds": [] }
```

- **`*Mode` is an integer: `0` = And, any other = Or** (`FocusHelpers.PopulateCriteriaMode`). [cap]+[core]. They are not `And`/`Or` strings.
- **List values are the QueryInfo's own histogram items sent back**, `{"value": ..., "count": ...}` (`HistogramExtensions.To*Histograms`; ARC sends its `Histogram*` objects) [core]+[app]. The Core uses only the value: a genre's `{"name"}`, a performer's, composer's, production's or location's `{"id"}` (ids as ARC ids, locations by GUID), a string (`requireLabels`, `requireChannelLayout`, `requireTypes`, `requireFormats`, `requireMainImageSizes`, `requireCountries`, ...) or an integer (`requireRatings` in half stars, `requireSampleRates`, `requireBitsPerSample`). `requireTagIds` and `requireDownloadedIds` are plain id strings.
- **Anything else in a list is dropped without an error**, and the page then shows everything: a plain `"Jazz"` filters nothing [core].
- `minDate` and `maxDate` are packed integers, `year << 16 | month << 8 | day` (`NullDate.ToBinary`, `NullDateSerializer.dateTimeToNullDateBinary`); `invertDateRange: true` takes the dates outside [core]+[app].
- Plain integers: `requireInTheMostPlayedN`, `requirePlayedInLastNDays`, `requireImportedInLastNDays` (ARC's spans: 1, 7, 31, 93, 182, 365, 7300 for all time) with their `exclude` forms, `min`/`max` + `TrackCount`, `MediaCount`, `LossyBitRate`, `AlbumCount`, `PerformanceCount` [core]+[app].
- There is no `excludeTagIds` [core].

### 5.2 Ids, images

| Kind | Wire form | Example | Source |
|---|---|---|---|
| Library/streaming objects | `<type>:9:<n>` | album `47:9:903422`, local track `50:9:9631011`, TIDAL album `166:9:37913879`, artist `94:9:327300`, composition `116:9:1000` | [cap] |
| Other sooids | `<type>:<datatype>:<data>` | recent `5:2:<base64>` | [cap] |
| Profile | bare GUID | `11111111-2222-4333-8444-555555555555` | [cap] |
| Image URI | `api:image/<8 letters a-z>.__ROON_IMAGE_SIZE__<.ext>` or `...__ROON_IMAGE_SIZE_ASPECT__...` | `api:image/umlaaaaa.__ROON_IMAGE_SIZE_ASPECT__.jpg` | [cap]; grammar [core] |

Image fetch: replace the token with a scale and `api:` with `<endpoint>/`: `GET <endpoint>/image/umlaaaaa.300sq.jpg`. Scale grammar: `original` | `<n>` | `<n>w|h|sq` | `<a>by<b>_<n>[w|h|sq]` (aspect form only for the `_ASPECT_` token). Unauthenticated, unsealed, supports `ETag`/`If-None-Match`, `Range`. Optional request header `X-Roonlabs-Enable-Quick-And-Dirty-Load: true`. [core]. Scale strings the app actually uses: open (8.6).

### 5.3 Session and profiles

| Route | Request | Response |
|---|---|---|
| `POST /hello` | `{"coreId":"<coreId>"}` | 200 sealed `{}` with header `X-RoonMobile-Keypair-Id`; 401 empty if coreId mismatches. Sent every ~10 s. **The app never opens the reply**: it treats header presence + 2xx as "reachable" [cap] |
| `GET /profiles` | none (send keypair header) | `{"profiles":[{"profileId","name","imageUrl"}]}` (`imageUrl`, not run through `api:`) [core] |

### 5.4 Pages (multipart, 3.4)

Every page: `POST`, body `{profileId, browseSettings, ...}`. Fragment JSON shapes: 5.6. The app understands 206 fragment ids (a trailing `.` marks a prefix).

| Route | Extra request fields | Key fragments |
|---|---|---|
| `/pages/home` | `localTime` (ISO 8601 with offset, req), `whatYouveBeenListeningToPeriod` (`"week"`) | `page.home.{daily_picks, your_daily_mixes, roon_editorial_playlists, recent_listening, what_youve_been_listening_to, genres_for_you, your_recent_artists, local_stations, recently_played_stations, new_releases_for_you, performing_the_music_of, collaborators, tidal_playlists, qobuz_playlists, kkbox_playlists}` |
| `/pages/album` | `albumId` | `object.album`, `object.track` x n, `object.artist` x n, `page.album.{info, tracks, credits, versions, review, reviewv2.<src>:<lang>, discs, recommended_new_releases, recommended_for_you, selected_discography[_in_library], more_from_collaborators, similar_albums, similar_artists, explore_albums}` |
| `/pages/artist` | `artistId` | `object.artist`, `page.artist.*` (5.6) |
| `/pages/composition` | `compositionId` | `object.composition`, `page.composition.*` |
| `/pages/genre` | `genre` (name) | `page.genre.*` |
| `/pages/mix` | `mixId` | `page.mix.{info,items}` |
| `/pages/playlist` | `playlistId` | `page.playlist.{info,items}` |
| `/pages/station` | `stationId` | `page.station.info` |
| `/pages/show` | `albumId` | `page.show.*` |
| `/pages/search` | `q` | `page.search.*` |
| `/pages/instantsearch` | `q`, `cancelKey` | `page.instantsearch.results` |
| `/pages/searchlanding` | | `page.searchlanding.{services,genres_for_you,popular_stations}` |
| `/pages/liveradio` | opt `categoryId`, `requireLanguages[]`, `maxDistance` | `page.liveradio.*` |
| `/pages/{albumbrowser,trackbrowser,artistbrowser,composerbrowser,compositionbrowser}` | `version: 3`, `focusCriteria` | `page.<x>.items.sorted.<key>`, `page.<x>.items.filter`, `page.<x>.focus_query_info`, `page.albumbrowser.items.is_download_supported`, `page.<x>.items.is_classical` |
| `/pages/genrebrowser`, `/pages/stationbrowser` | | `page.<x>.items` |
| `/pages/folderbrowser`; `/pages/folderdetails` | `contentLocation{locationId,relativePath}`, opt `textFilter` | `page.folderbrowser.*`, `page.folderdetails.*` |
| `/pages/landing-page/{tidal,qobuz,kkbox,nugs}`, `/pages/landing-page/tidal/{genre,mood}` | qobuz: opt `filterGenreIds[]`; tidal genre/mood: `genrePath`/`moodPath`, opt `genreName`/`moodName` | `page.{tidal,qobuz,kkbox,nugs}landing.*` |
| `POST /metadata` | `objectIds[]`, `browseSettings` | one `object.<kind>` part per id (`object.unknown` empty for unknown ids) |

Fragment model:
- Data fragments reference objects by id only (`{albumId}`, `{trackId}` ...). The objects themselves arrive as `object.album|track|artist|composition` parts in the same stream; keep a per-request object map. [core]+[cap]
- One album page in the capture carries two identical `AlbumLite` bodies for `47:9:903422`. It has no part headers, so either the Core sends `object.album` twice (it is meant to send each object at most once [core]) or another fragment embeds an AlbumLite. De-duplicate by id either way. [cap]
- An `Empty` fragment (type header, no body) means "no data"; `page.not_found` (id = requested id) means the object is unknown. [core]
- Library browsers: v1 `.items` lists are not used by the app (absent from its fragment list); use `version: 3`. [app]
- Real shapes (trimmed):

```
page.albumbrowser.items.sorted.date:
  {"primarySort":["166:9:3516240","47:9:154535",...],"fallbackSort":[],
   "ascendingIndex":[{"offset":0,"text":"2026"},{"offset":10,"text":"2025"},...],"descendingIndex":[...]}
page.albumbrowser.items.filter:        {"47:9:154535":["<title>","<artist>|<native artist>"], ...}
page.albumbrowser.items.is_download_supported: {"albumIds":["47:9:154535",...]}
page.albumbrowser.focus_query_info:    {"totalCount":120,"genres":[{"value":{"name","localizedName","imageUri","parentGenre"?},"count"}],...}
object.album:  {"albumId":"47:9:903422","albumType":null,"source":"Local","contentSource":"Local","title":"...",
                      "albumArtist":"Various Artists","mainArtistsIds":["99:9:207"],"mainArtists":[PerformerLite],
                      "originalReleaseDate":"20260101","releaseDate":"20260101","imageUri":null,
                      "albumFormat":{"isMixed":false,"format":"Flac","sampleRate":44100,"bitsPerSample":16,"channels":2,...},...}
object.track:  {"trackId":"50:9:9631011","source":"Local","title":"Mock Track","album":{...},"composition":{...},
                      "lengthSeconds":232,"credits":[{"artist":{artistId,name,avatarUri,photoUri},"role":"Primary Artist",
                      "localizedRole":{"name":"Primary Artist"},"type":"MainPerformer"}],"hasLyrics":true,"hasLRC":true,
                      "isDownloadSupported":true,"playbackTrackId":"50:9:9631011","isAvailableForPlayback":true,
                      "locationId":"<guid>","trackNumber":1,"mediaNumber":1,"discImageUri":null,"partName":...}
page.album.info: {"albumId","mainArtistsIds","rating":null,"tags":[],"genres":[],"localizedGenres":[],
                        "releaseCatalogNumber","releaseProductCode","labels":["..."],"isIdentified":true,
                        "albumArtistWithLinks","addedDate":"20260101"}
page.album.tracks: {"tracks":[{"trackId","isTrackHidden","isCompositionInteresting","sectionName","partName",
                          "credits":[{artist:{...,isClassicalComposer,composerPopularity,artistPopularity},role,localizedRole,type}]}]}
page.album.versions: {"libraryGroupVersions":[{"albumId","version","trackCount":12,"formats":["FLAC 44.1kHz 16bit"],
                             "contentSources":["Local"],"isPrimary":true,"contentLocations":[{"location","path":[...]}]}],
                             "libraryOtherVersions":[],"streamingVersions":[]}
page.album.recommended_new_releases: {"albums":[{"albumId":"166:9:...","review":null},...]}
```

### 5.5 Unary JSON routes

| Route | Request | Response |
|---|---|---|
| `POST /focus/{albumbrowser,trackbrowser,artistbrowser,composerbrowser,compositionbrowser}` | `{focusCriteria, profileId, browseSettings}` | QueryInfo object (`totalCount` + histograms `[{value,count}]`) |
| `POST /focus/albumbrowser/{artists,labels}`, `/focus/trackbrowser/artists`, `/focus/artistbrowser/countries`, `/focus/composerbrowser/{countries,birthplaces,deathplaces}`, `/focus/compositionbrowser/{instrumentations,forms,composers}` | + `textFilter` (req string), opt `category` (`performers`/`production`/`composers`) | bare JSON array of histogram items |
| `POST /tracks` | `{trackIds[], browseSettings}` | `{tracks:[TrackLite]}` in request order |
| `POST /albums/{id}`, `/artists/{id}`, `/tracks/{id}` | `{browseSettings}` | lite object |
| `POST /albums/{id}/tracks`, `/playlists/{id}/tracks`, `/mixes/{id}/tracks` | `{browseSettings}` | `{tracks:[TrackLite]}`. **Use POST**: the GET forms 500 (null settings) |
| `GET /tracks/{id}/lyrics`, `/tracks/{id}/lrc` | | `{text,author,publisher}`, `{lrcText,author,publisher}`; 404 when none |
| `GET /compositions/{id}`, `GET /stations/{id}` | | `WorkLite`; station info |
| `POST /folder/tracks` | `contentLocation`, opt `limit`(500), `sortBy`, `order`, `shuffle`, `textFilter` | `{tracks:[TrackLite]}` |
| `POST /browse/artist/{albums,recordings,compositions,shows}`, `/browse/composition/{albums,recordings}` | `artistId`/`compositionId`, opt `ascending`, `ordering`, `discographyVersion`, `requireIsComplete` | `{groups:[...]}` |
| `POST /browse/carlibrary/{albums,artists}` | `surface` (`android_auto`/`carplay`), `sort`, `browseSettings`, opt `offset`,`count`,`focusCriteria` | `{threshold,totalCount,ids[]}` or `{...,chunks[]}` |
| `POST /tidal/{mixes,playlists,albums,tracks}/<category>`, `/tidal/genre/{playlists,albums,tracks}/<path>`, `/qobuz/{albums,playlists,artists,tracks}/<category>`, `/kkbox/{playlists,albums,tracks}/<category>` | `{profileId, browseSettings, filterGenreIds?}` | `{mixes\|playlists\|albums\|tracks\|artists:[...]}`; 503 on unknown category or service failure |
| `GET /shows/venue/<id>`, `/shows/song/<title>`, `/shows/artists/by_year/<y>`, `/shows/by_artist/<id>/in_year/<y>` | | Nugs only; 404 otherwise |
| `POST /search/voice` | `mediaName` (req), opt `mediaType, artistName, albumName, genreNames, moodNames, count, sortOrder, assistant, uiLanguage, browseSettings` | `{items:[...]}` |
| `POST /tracks/match` | `targetStreamingService`, `trackIds[]` | `{matchingResult:{<id>:<id>\|null}}` |
| `POST /radio/session/new` | `zoneId, type(artistRadio\|albumRadio\|trackRadio\|genreRadio\|playArtist), profileId, objectId`, opt `limitToLibrary, preplayTrackFromSeed, filterExplicitContent, browseSettings` | `{sessionId,status,items:[{tracks}],supportsFeedback,description}` |
| `POST /radio/session/<id>/{next,feedback,thumbsup,thumbsdown,pickanother,notifypicked,end}` | per op | `next`: `{items:[{tracks}]}`; others empty |
| `POST /continue_listening/{select,report,dismiss}` | section 7.1 | section 7.1 |
| `POST /sync`, `POST /download/smart` | section 7.2 | |
| `GET /playback/info/<trackId>?quality=<q>[&mode=download]` | | section 6.2 |
| `GET /download/{album,playlist}/<id>/info?quality=<q>`, `POST /download/album/all/info`, `POST /download/library/estimatedsize` | | section 6.7 |
| `GET /contentlocation/{album,track}/<id>` | | `{locationId,relativePath}` |
| `GET /files/<locationId>/<fileKey>` | | raw aux file bytes, unsealed |
| `POST /link/<albumId\|trackId>` | | `text/plain` share URL, unsealed |

### 5.6 Object and fragment schemas

From `MobileApiHelperExtensions` and the page builders [core]; [cap] where marked. `?` = may be null. Dates are `YYYYMMDD` strings unless noted.

Lite objects (`object.*` parts, `/tracks`, `/albums/{id}`, ...):

| Object | Fields |
|---|---|
| `PerformerLite` (`object.artist`) | `artistId, source, name, nativeName, lastFirstName, avatarUri, photoUri, composerPopularity, artistPopularity, isNameOnly` [cap] |
| `WorkLite` (`object.composition`) | `compositionId, source, title, performanceCount, imageUri, composers:[PerformerLite], compositionStartDate, compositionEndDate, instrumentation` [cap] |
| `AlbumLite` (`object.album`) | `albumId, albumType, source, contentSource, title, version, albumArtist, mainArtistsIds[], mainArtists:[PerformerLite], isCompilation, isLive, isBootleg, isPick, containsExplicitContent, originalReleaseDate, releaseDate, imageUri, albumFormat{isMixed, format, sampleRate, bitsPerSample, channels, mqaOriginalSampleRate, lossyBitrate}, loudnessRange, isDownloadSupported, importDate (ISO), isAvailableForPlayback, locationId, isClassical, isComposerRelevant, showData?{performanceDate, venue{name,city,state,country}?, notes[]}` [cap] |
| `TrackLite` (`object.track`) | `trackId, source, contentSource, title, album{albumId, title, albumArtist, mainArtists, imageUri, releaseDate, originalReleaseDate, recordingStartDate, recordingEndDate, isClassical, isComposerRelevant, showData?}, composition?{compositionId, title, compositionStartDate, compositionEndDate, composers[{artistId,name,avatarUri,photoUri}]}, lengthSeconds, credits[{artist{artistId,name,avatarUri,photoUri}, role, localizedRole{name, localizedName?}, type}], hasLyrics, hasLRC, isPick, isLive, containsExplicitContent, performanceId, performanceStartDate, performanceEndDate, performanceLocation, isDownloadSupported, playbackTrackId, isAvailableForPlayback, locationId, trackNumber, mediaNumber, discImageUri, partName` [cap] |
| Playlist | `playlistId, name, type (roon, itunes, tidal, qobuz, kkbox, roonEditorial, smart), curatedBy, imageUris[<=4], coverImageUri, isDownloadSupported, lengthSeconds, itemCount` |
| Channel (station) | `stationId, name, isExplicit, hasAdvertising, location, frequency, band, imageUri` |
| Mix | `mixId, descriptionType ("GenreMix" or "ArtistMix"), genreMixDescription{genreName, touchstones[], imageUris[]} or artistMixDescription{artistName, touchstones[], avatarUri, photoUri}` |
| BrowserGenre | `name, localizedName, imageUri`; Genre: `name, localizedName?, parentGenre?, imageUri?` |
| Tag | `tagId, name, imageUris[<=4], itemCount` |
| PerformerWithExtras | `artistId, biography{text,author}?, touchstones[], albumIds[], trackIds[]` (**albumIds and trackIds are swapped by the Core**) |
| CreditSummary | `artistId, types[], roles[], productionRoles[], performanceRoles[], composerRoles[], localizedRoles[], localizedProductionRoles[], localizedPerformanceRoles[], localizedComposerRoles[], trackIds[]` [cap] |
| RecentItem | `profileId, recentId, time, count, type, <album, track, artist, composition, station, genre, tag, playlist or text>` [cap] |
| FolderItem | `pathName, fileSizeBytes, trackCount, modificationTime, addedTime, contentLocation, type (track, folder, auxFile, skippedFile, unknown), item{...}` |
| Profile (`/profiles`) | `profileId, name, imageUrl` |

Fragment payloads, home (`/pages/home`):

| Fragment | Payload |
|---|---|
| `page.home.daily_picks` | `{generatedForDate, boxes:[{oneBoxType, reason, itemType, seedAlbum{albumId}?, seedArtist{artistId}?, albums[{albumId}], displayAlbums?, displayArtists?, genres?}]}` |
| `page.home.your_daily_mixes` | `{mixes:[Mix]}` |
| `page.home.{roon_editorial,tidal,qobuz,kkbox}_playlists` | `{playlists:[Playlist]}` |
| `page.home.recent_listening` | `{dailyMinutesPlayed[], dates[ISO], weeklyMinutesPlayed[], totalMinutesPlayed, maxDailyMinutesPlayed, maxWeeklyMinutesPlayed}` |
| `page.home.what_youve_been_listening_to` | `{isProfileEmpty, period, validPeriods[], topArtists[{artistId,minutesPlayed}], maxArtistMinutesPlayed, topAlbums[{albumId,minutesPlayed}], maxAlbumMinutesPlayed, genres[{genre:BrowserGenre, minutesPlayed}]}` |
| `page.home.genres_for_you` | `{genres:[{genre, localizedGenre:Genre, artists[{artistId}]}]}` |
| `page.home.your_recent_artists` | `{artists:[{artistId}]}` |
| `page.home.{local_stations,recently_played_stations}` | `{stations:[Channel]}` |
| `page.home.new_releases_for_you` | `{albums:[{albumId, review}]}` |
| `page.home.performing_the_music_of` | `{artist{artistId}, tracks[{trackId}]}` |
| `page.home.collaborators` | `{artists[{artistId}], tracks[{trackId}]}` |

Album (`/pages/album`):

| Fragment | Payload |
|---|---|
| `page.album.info` | `{albumId, mainArtistsIds, rating, tags[{tagId,name}], genres[], localizedGenres[Genre], recordingStartDate, recordingEndDate, releaseCatalogNumber, releaseProductCode, labels[], isIdentified, albumArtistWithLinks, addedDate}` [cap] |
| `page.album.review` | `{text, author}` or Empty |
| `page.album.reviewv2.<src>:<lang>` | `{text, source, language, author, sourceUrl, sourceTitle}` |
| `page.album.tracks` | `{tracks:[{trackId, isTrackHidden, isCompositionInteresting, sectionName, partName, credits[{artist{artistId,name,avatarUri,photoUri,isClassicalComposer,composerPopularity,artistPopularity}, role, localizedRole, type}]}]}` [cap] |
| `page.album.credits` | `{creditedOn[], alsoPerformsOn[], composers[], production[]}` of CreditSummary [cap] |
| `page.album.discs` | `{discs:[{mediaNumber, title, year, releaseDate, imageUri, trackCount, lengthSeconds, openAlbumId}]}` (Empty when < 2 discs) |
| `page.album.versions` | `{libraryGroupVersions, libraryOtherVersions, streamingVersions}` each `[{albumId, version, trackCount, formats[], contentSources[], isPrimary, contentLocations[{location, path[]}]}]` [cap] |
| `page.album.{recommended_for_you, selected_discography_in_library}` | `{albums:[{albumId}]}` |
| `page.album.recommended_new_releases` | `{albums:[{albumId, review}]}` [cap] |
| `page.album.selected_discography` | `{albums, isFallback}` |
| `page.album.more_from_collaborators` | `{albums, artists}` |
| `page.album.similar_albums` | `{albums, similarityType}` |
| `page.album.similar_artists` | `{artists:[PerformerWithExtras]}` |
| `page.album.explore_albums` | `{sections:[{type:"explore_genre_by_period", albums, genre, startYear, endYear} or {type:"selected_albums_from_genre", albums, genre} or {type:"if_you_like_album", albums}]}` |

Artist (`/pages/artist`):

| Fragment | Payload |
|---|---|
| `page.artist.info` | `{artistId, roonArtistId, birthDate, deathDate, birthPlace, deathPlace, genres[], localizedGenres[], isClassicalComposerOnly, isClassical, isInLibrary, type, tags[{tagId,name}]}` |
| `page.artist.around_the_web` | `{refs:[{type, url}]}` |
| `page.artist.biography`, `.biographyv2.<src>:<lang>` | `{text, author}`; v2 as album reviewv2 |
| `page.artist.library_albums` | `{groups:[{type, collaboratorName, items[{albumId, sortKeys{date, popularity, albumTitle}}]}]}` |
| `page.artist.library_compositions` | `{items:[{compositionId}]}` |
| `page.artist.{member_of, relative_of, also_known_as, key_members_of, similar_artists, similar_composers, top_conductors_of, top_performers}` | `{artists:[...]}` |
| `page.artist.relationships` | `{relationships:[{artistId, type}]}` |
| `page.artist.{popular_tracks, popular_tracks_in_library}` | `{tracks:[{trackId}]}` |
| `page.artist.recommended_albums` | `{isComposer, appearsOnAlbumIds[], latestAlbumIds[], recommendedAlbumIds[]}` |
| `page.artist.{latest_live_shows, popular_live_shows}` | `{shows:[{albumId}]}` |
| `page.artist.collaborators` | `{artists, tracks}` |
| `page.artist.new_releases_for_fans_of` | `{albums}` |
| `page.artist.performing_the_music_of` | `{artist, tracks}` |
| `page.artist.notable_compositions` | `{forms:[{form, localizedForm{name, localizedName?, localizedNamePlural?}, compositions[{compositionId}]}]}` |
| `page.artist.artists_born_in` | `{location, isGroupsOnly, artists}` |
| `page.artist.in_their_prime` | `{startYear, endYear, albums}` |

Other pages:

| Fragment | Payload |
|---|---|
| `page.composition.info` | `{compositionId, lengthSeconds, period, form, compositionStartDate, compositionEndDate, isClassical, tags}` |
| `page.composition.description[v2...]` | `{text, author}` / reviewv2 shape |
| `page.composition.parts` | `{parts:[{sequenceNumber, title, firstLine, role, parts[...]}]}` (nested sections) |
| `page.composition.{top_conductors, top_performers, top_ensembles}` | `{artists:[PerformerWithExtras]}` |
| `page.composition.popular_form_by_composer` | `{form, compositions[{compositionId}]}` |
| `page.genre.info` | `{parent, localizedParent, name, localizedName, description, imageUri, subGenres[BrowserGenre]}` |
| `page.genre.{your_albums, new_releases_for_fans_of, recommended_albums}` | `{albums}`; `{your_artists, recommended_artists, top_composers}` `{artists}`; `notable_compositions` `{forms}`; `{popular_stations, local_stations}` `{stations}` |
| `page.mix.info` / `page.mix.items` | `{mix:Mix}` / `{items:[{tracks[{trackId}]}]}` |
| `page.playlist.info` / `page.playlist.items` | `{playlist:Playlist, externalLink, description, genres[]}` / `{items:[{playlistItemId, trackId}]}` |
| `page.station.info` | `{station:Channel, website, keywords[], description, categories[{categoryId, name, imageUri, description}], streams[{streamId, format, uri, isAvailable, isDefault}]}` |
| `page.show.info` / `.tracks` | `{albumId, lengthSeconds, albumArtistWithLinks}` / `{sets:[{setName, trackCount, lengthSeconds, tracks[{trackId}]}]}` |
| `page.search.top_result` | `{album, track, artist, composer, composition, libraryAlbum, libraryTrack, libraryArtist, libraryComposer, libraryComposition}` each `{<x>Id}` or null |
| `page.search.{albums, tracks, artists, composers, compositions}` | `{albums, libraryAlbums}` etc. (id lists, max 20) |
| `page.search.{genres, tags, playlists, stations, show_songs, show_venues}` | `{genres[{name,imageUri}]}`, `{tags}`, `{playlists}`, `{stations}`, `{showSongs[{title}]}`, `{showVenues[{id,name}]}` |
| `page.searchlanding.services` | `{services:["nugs", "tidal", "qobuz", "kkbox"]}` (logged-in only) |
| `page.instantsearch.results` | `{items:[{album or track or artist or composition:{id}} or {genre:BrowserGenre} or {tag} or {playlist}]}` (max 10) |
| `page.liveradio.*` | `category_info {category}`, `recently_played/local_stations/popular_stations/stations {stations}`, `languages {languages[]}`, `categories {categories[]}` |
| `page.stationbrowser.items` / `page.genrebrowser.items` | `{items:[{station:Channel, sortKeys{name}, textFilterKeys[]}]}` / `{items:[{genre:BrowserGenre, sortKeys{name, albumCount}, textFilterKeys[]}]}` |
| `page.<x>browser.items.sorted.<key>` | `{primarySort[id], fallbackSort[id], ascendingIndex[{offset,text}]?, descendingIndex?}` [cap]. Keys: album `date_added, most_played, most_played_ascending, date, album_artist, album_title`; track `album_artist, album_title, track_title, most_played`; artist/composer `name, most_played, most_played_ascending` + `album_count[_ascending]` / `composition_count[_ascending]`; composition `composer_name, date, composition_title` |
| `page.<x>browser.items.filter` | `{<id>:[textFilterKey...]}` [cap] |
| `page.albumbrowser.items.is_download_supported` / `page.{artist,composition}browser.items.is_classical` | `{albumIds[]}` / `{artistIds[]}`, `{compositionIds[]}` [cap] |
| `page.<x>browser.focus_query_info` | same as the `/focus/<x>` reply [cap] |
| `page.folderbrowser.favorites` / `.root_folders` | `{folders:[FolderItem]}` / `{folders:[{name, locationId, relativePath, locationType, pathComponents[]}]}` |
| `page.folderdetails.{info, folders, other, tracksExtraInfo, tracks.sorted.<key>}` | `{currentFolder}`, `{folders}`, `{folders}`, `{<trackId>:{fileName, fileSize, format, sampleRate, bitDepth, channels, loudnessRange}}`, sorted-list shape |
| `page.tidallanding.*` | `{mixes:[Mix]}`, `{tracks:[{trackId}]}`, `{albums:[{albumId}]}`, `{playlists:[Playlist]}`, `explore_genres/moods {genres\|moods:[{name, path, image}]}`, `collection_favorite_artists {artists}` |
| `page.qobuzlanding.*` | `genres {genres[{name,id}]}`; others `{albums}`, `{playlists}`, `{artists}`, `{tracks}` |
| `page.kkboxlanding.*`, `page.nugslanding.*` | `{playlists}`, `{albums}`, `{tracks}`; Nugs `{artists:[{artistId, nugsArtistId, artistName, numShows, numAlbums}]}`, `{shows}`, `{decades:[{decadeText, years[]}]}` |

### 5.7 Never call

| Route | Why |
|---|---|
| `GET /coreupdate` | Triggers `RequestRoonServerUpdate()` on the Core; works even without a keypair. [core] |
| `POST /link/resolve` | Handler never responds; the request hangs. [core] |
| `GET /genres/<name>` | Always 501. [core] |
| `GET /portverify/<guid>` | Cloud port-check echo, not for clients. [core] |
| `GET /albums/{id}/tracks`, `/mixes/{id}/tracks`, `/playlists/{id}/tracks` | 500 (null settings). Use POST. [core] |
| `POST /radio/session/new` with a Roon zone id | Creates the radio session on that **Roon** zone (`Sooid(22, zoneId)`), visible in Roon. Only pass a zone you mean to drive. [core] |

Not dangerous, despite its name: **`POST /continue_listening/select` is read-only.** `Transport.SelectContinueListening` only picks which session to offer the asking zone; playback is `PlayContinueListening`, which no mobile route calls. The app calls `select` repeatedly with its own `arc:` zone id [cap] (before the first report and again right after the pause report).

Requests that can hang: `/focus/*` when the Core query fails (no response is written). Use a client timeout (the app has `Deadlines`; 15 s is a reasonable value [inf]).

---

## 6. Playback

### 6.1 Flow (app) [cap] [app]

1. In parallel: Core `GET /playback/info/<trackId>?quality=<q>` and cloud `POST /2/arc/<coreId>/playbackuri {mobileId, trackId, quality, deviceTakeover}`.
2. If `hlsPlaylist` is non-null: replace every `__PLAYBACK_URI__` with the media URI from `playbackUris`, then play the playlist. Else play the media URI directly.
3. `api:`-prefixed URIs are Core-relative: expand `api:` to `<endpoint>/` (`api:playback/...` -> `https://<addr>:<port>/mobile/1/api/playback/...`). The engine re-expands on endpoint change (`setSchemeExpansion("api", endpoint)`). [app]; join form [inf]
4. Next-track prefetch repeats 1 for the following track while the current one plays (1.7 s after the first pair in the capture).

`/playback/{keypairId}/{hexToken}` is the Core's audio URL. The token is the lowercase hex of `crypto_box_seal("version=1&track=<playbackTrackId>")` for a keypair the Core fetches as type `playback` [core]. **The app does not build it**: no `seal` of a `version=1&track=` string appears anywhere in the capture while two tracks were started, and no Dart code builds one [app]. It comes from the cloud's `playbackUris` [inf, strong]. A self-built token sealed to the client's own api `transmitKey.publicKey` may work only while the Core has that keypair id cached (its cache ignores the type); do not rely on it (8.2).

### 6.2 `GET /playback/info/<trackId>?quality=<q>[&mode=download]`

Response [cap] (local FLAC 44.1/16, `hlsPlaylist:null` so the requested quality was `original` or `cd` per 6.4):

```json
{ "playbackTrackId": "50:9:9631011",
  "noiseStartMs": 364, "noiseEndMs": 228202,
  "trackGainDb": -15.68979813878064, "trackPeakDb": 0.3254561020823555,
  "albumGainDb": -17.55321385514426, "albumPeakDb": 0.3254561020823555,
  "hlsPlaylist": null,
  "sourceSignalPath": [ { "type": "source", "format": "Flac", "content_source": "Local", "quality": "lossless",
                          "bitrate": null, "sample_rate": 44100, "bits_per_sample": 16, "channels": 2,
                          "mqa_original_sample_rate": null, "is_dts": false } ],
  "lossyBitrate": null }
```

| Field | Meaning | Source |
|---|---|---|
| `playbackTrackId` | id the Core serves; equals `TrackLite.playbackTrackId` for local tracks | [cap] |
| `noiseStartMs`/`noiseEndMs` | first/last non-silent ms (local only); use for gapless trimming/crossfade hints [inf] | [cap] |
| `trackGainDb`, `albumGainDb` | loudness-leveling gain in dB to apply | [cap]+[core] |
| `trackPeakDb`, `albumPeakDb` | peak in dBFS (can be > 0); limit gain so `gain + peak <= headroom` [inf] | [cap] |
| `hlsPlaylist` | inline HLS text, only for local tracks that need transcoding and `mode != download` | [core] |
| `sourceSignalPath` | list of steps; after transcoding adds `dsd_to_pcm`, `channel_mixing\|channel_mapping`, `upgrade_bit_depth`, `pcm_sample_rate_conversion`, `truncate`, `encoding` | [core] |
| `lossyBitrate` | local lossy only | [core] |

Streaming tracks (TIDAL/Qobuz/KKBox/Nugs): only `playbackTrackId` + gain/peak (TIDAL `ReplayGain - 5.0`), no `hlsPlaylist`; the Core never serves their audio. [core]
404: unknown or unplayable track.

### 6.3 Direct file vs HLS

| Case | URL | Format |
|---|---|---|
| No transcode | `<endpoint>/playback/<kp>/<hex>` | original file bytes, `Accept-Ranges: bytes`, single-range `206`/`416`, `Content-Type` only for mp3/dsf/dff/m4a/alac/flac/wav/w64/aiff/aif |
| Transcode | playlist lines `__PLAYBACK_URI__/<transcodeId>/<NNNNN>.<ogg\|opus>` -> `<endpoint>/playback/<kp>/<hex>/<transcodeId>/00000.ogg` | segment file, same Range rules; `.ogg`/`.opus` have **no** Content-Type |

Playlist text [core], `\n` line endings:

```
#EXTM3U
#EXT-X-PLAYLIST-TYPE:VOD
#EXT-X-TARGETDURATION:10.000
#EXT-X-VERSION:4
#EXT-X-MEDIA-SEQUENCE:0
#EXT-X-ROONLABS-CACHE-MAX-AGE:3600
#EXT-X-ROON-MEDIA-FORMAT:ogg/flac
#EXTINF:10.000,
__PLAYBACK_URI__/<transcodeId>/00000.ogg
...
#EXT-X-ENDLIST
```

Segments:

| Quality | Codec | Segment | Notes |
|---|---|---|---|
| `original`, `cd` (when transcoding) | Ogg FLAC, 16 bit, 44.1 or 48 kHz, stereo, level 6 | 10.000 s, `NNNNN.ogg` | each segment is an **independent Ogg FLAC stream** (own headers) |
| `lossyHigh` | Ogg Opus 256 kbps, 48 kHz | 9.960 s (478080 samples), `NNNNN.opus` | independent Ogg Opus stream per segment; reset the decoder per segment |
| `lossy` | Ogg Opus 96 kbps, 48 kHz | 9.960 s | same |

- Segments are listed before they exist; a GET blocks until the encoder has written that segment. Transcodes expire 30 min after the last `/playback/info` for the same `(track, quality)`; segment fetches do not extend it. Unknown/expired transcode: 404. [core]
- Measured on a real Core: an album on repeat played for 2 h 20 min on both clients without an error; URLs that had ended were replaced in between. When the default network changes from Wi-Fi to mobile data and back, playback goes on, what is buffered plays out and the next requests use the new network. An old connection may just go silent, so `arcd` asks again on a new one after 20 s without a byte.
- **[impl]** (2026-12-13) Both clients keep a lease per HLS item: a segment opened 20 min or more after the item's last `/playback/info` asks `/playback/info` again first (same track id and quality), which renews the transcode while it lives or starts a new one under new URIs; the segment is then fetched from the new answer's URI at the same index. Without it, repeat one (the same segments read again each loop), a pause over 30 min, a track over 30 min or a next track resolved early stopped on a 404. Android: `SegmentDataSource.Factory.current`; arcd: `Decoder::segmentUri` (`ARC_HLS_RENEW_SECONDS` shortens it for `it_hls_transcode_renewed`, whose mock transcodes live 2 s).
- The playlist is not standard-HLS-friendly (per-segment Ogg streams, custom tags): decode segments yourself (libFLAC/libopusfile on Linux; MediaCodec or bundled libopus/libFLAC on Android; the Android client bundles libFLAC, 15a) rather than handing it to ExoPlayer/GStreamer HLS. [inf]

### 6.4 Quality levels (local tracks, `LibraryApi._NeedsTranscode`) [core]

| `quality` | Transcodes when | Result |
|---|---|---|
| `original` | channels > 2 | FLAC stereo, <=48 kHz, 16 bit; else original file |
| `cd` | channels > 2, or lossless with rate > 48 kHz | FLAC 16 bit 44.1/48 kHz; lossy sources untouched |
| `lossyHigh` | source lossless | Opus 256 kbps; lossy passes through |
| `lossy` | source lossless, or lossy > 135 kbps | Opus 96 kbps |

Missing or unknown `quality` = `original`. App setting enums: `StreamingQualityLevel {lossy, lossyHigh, cd, original}`, mode `auto|manual`, separate cellular setting. [app]

### 6.5 TIDAL / Qobuz / KKBox / Nugs

- The Core publishes live service credentials to the cloud in its announce (`credentials.{tidal,qobuz,kkbox,nugs}`). **The ARC app never parses them** (no such field in `DiscoveredRoonCore`; no `userToken`/`appSecret`/`accessToken` parsing in the app). [app]
- The app gets streaming URIs only from cloud `playbackuri`, whose error statuses are service-specific (`tidalnotloggedin`, `qobuznotavailableforstreaming`, `kkboxplayingonanotherdevice`, ...). So the cloud resolves service playback with the Core's credentials and hands back a URI. [app]; [inf] for what the URI points at.
- URI forms seen in code: `api:` (Core-relative), `hls:` prefix (HLS playlist to fetch; Nugs playlists are fetched separately, HTTP 403 = geo-block). [app]
- The native engine handles HLS AES-128 keys (`fetchEncryptionKey` "with added auth params"), session cookies and relative URLs. [app]
- The app code does not show the app streaming with the announced credentials itself: it has no `maxSoundQuality`, `countryCode`, `userToken`, `appSecret`, tidal.com or qobuz.com strings. [app] Not captured: 8.3.

### 6.6 Downloads (ETDP) [core]

Request: the media URI with `mode=download&quality=<q>` appended (app appends to `api:` URIs) [app]; Core side `GET /playback/<kp>/<hex>?mode=download&quality=<q>`. Local tracks only; non-local -> 406.

Response: `200`, `Content-Type: roon/etdp` (the app refuses anything else), chunked, unsealed, no Range, no transport gzip. Body:

```
repeat:
  byte[4]  type     ASCII "meta" | "data" | "end "      ("end " has a trailing space)
  uint32   size     big-endian
  byte[size] payload
```

Order: one `meta` (UTF-8 JSON), `data` packets (<= 1 MiB each), one `end ` with size 0. Mid-stream errors abort the connection; anything without a final `end ` is incomplete. Resume: the app re-requests and seeks its own file (`openFileAndSeekToPosition`) [app]; the Core has no offset parameter, so a resumed download restarts the stream [inf].

`meta` JSON:

```
{ "track_id": <long>,                              numeric, not "x:9:n"
  "quality": "Original"|"CD"|"LossyHigh"|"Lossy",
  "mime_type": "audio/flac"|...|"audio/ogg"|"audio/opus",
  "file_extension": ".flac"|...|".ogg"|".opus",
  "track_format": {format, quality, bit_rate|bitrate, sample_rate, bits_per_sample, channels, mqa_original_sample_rate, is_dts},
  "track_format_original": {...},
  "signal_path": [...] }                           transcoded downloads only
```

Transcoded downloads are one continuous Ogg FLAC (16 bit, 4096-sample blocks) or Ogg Opus stream, not segmented.

### 6.7 Download info routes [core]

| Route | Response |
|---|---|
| `GET /download/album/<id>/info?quality=<q>`, `GET /download/playlist/<id>/info?quality=<q>` | `{tracks:[{trackId:"x:9:n", estimatedSizeBytes:<double>}]}`; 404 when nothing downloadable |
| `POST /download/album/all/info` `{albumIds[]}` | `{original, cd, lossyHigh, lossy, duration}` |
| `POST /download/library/estimatedsize` (body ignored) | `{original, cd, lossyHigh, lossy}` bytes per second of audio |
| `POST /download/smart` `{profileId, token:<sync token>, downloadQuality, availableStorageBytes}` | `{status:null\|"unknownToken", download:[{objectType,objectId}], remove:[...]}` |

---

## 7. Sessions and sync

### 7.1 Continue listening

`select` [cap] (the reply offers a Roon zone's session or the ARC's own):

```
request:  {"profileId":"<guid>","zoneId":"arc:<uuid>","offersOwn":true}
response: {"session": ContinueListeningSession | null}
```

`report` [cap] (sent when playing and when paused); response `{}`:

```json
{ "profileId": "<guid>",
  "session": { "zoneId": "arc:22222222-3333-4444-8555-666666666666", "zoneName": "ARC",
               "state": "playing", "kind": "tracks",
               "trackIds": ["50:9:9631011", "50:9:2099494", "..."], "index": 0, "seekSeconds": 0,
               "title": "<album title>", "subtitle": "Various Artists", "imageKeys": [],
               "radioSeed": null, "albumId": "47:9:903422",
               "artists": [{"name": "Mina Alder", "imageKey": "api:image/....__ROON_IMAGE_SIZE_ASPECT__.jpg"}],
               "lineArtists": ["Mina Alder", "Mock Artist B", "Mock Artist C"], "radioArtist": null, "line": null,
               "playedCount": 0, "shuffle": false, "loop": "off", "standsFor": "queue",
               "updatedAt": "2026-01-01T12:00:00.000000Z", "startedAt": null },
  "sentAt": "2026-01-01T12:00:00.000048Z" }
```

| Item | Rule | Source |
|---|---|---|
| When | on play start and pause (other triggers open, 8.11); `select` is also called around reports (once before the first report, once after the pause report) | [cap] |
| `zoneId` | must match `arc:[0-9A-Za-z-]{1,64}` or the Core rewrites it to `"arc"`. Use `arc:<stable per-install uuid>` | [core]+[cap] |
| `updatedAt`/`sentAt` | UTC ISO 8601; the Core shifts `updatedAt` by `sentAt` skew and drops sessions older than 48 h | [core] |
| `startedAt` | client sends `null`; the Core fills it (set in a later `select` reply) | [cap] |
| `kind` | `tracks` or `radio` (`radioSeed:{type,objectId}`, `radioArtist`) | [core] |
| `loop` | `off`, `loop`, `loopOne` | [core]+[cap] |
| `standsFor` | client sends `"queue"`; the Core answered `"album"` for the same session | [cap] |
| `line` | client sends `null`; the Core returns `{"form":"with"\|"withMore","names":[...]}` | [cap] |
| `lengthSeconds` | not sent by the app; Core returns 0 | [cap] |

`dismiss`: `{profileId, zoneId?, startedAt?}` -> `{}` [core]. The app sends the **offered** session's own `zoneId` (the Roon zone it came from) and its `startedAt` as UTC ISO, and also remembers `{zoneId, startedAt, dismissedAt}` locally to hide that offer (`ContinueListeningClient.dismiss`, `ContinueListeningStore.saveDismissed/isDismissed`) [app]; the Core hands it to `Transport.DismissContinueListening(profile, zoneId, startedAt)`, which only hides the offer (`API_continue_listening_dismiss`) [core]. Nothing is sent to that zone.

### 7.2 `POST /sync`

Request [cap]:

```json
{ "syncApiVersion": 5, "token": "9:<32 hex>:<seq>",
  "supportsLocations": true, "supportsSmartPlaylists": true, "supportsListenLater": true,
  "supportsShows": true, "clientRendersPlaylistCoverImages": true,
  "mutations": [ ... ], "uiLanguage": "en" }
```

- **`syncApiVersion`: send 5** (the app sends 5; the value comes from the int bit `roonmobile.core_sync.api_version`, read in `coreSyncApiVersion`). The Core accepts 4..8 (`<4` -> `{status:"clientUpdateRequired"}`, `>8` -> `{status:"coreUpdateRequired"}`) and has no other version-specific branch in `MobileSyncManager`. [cap]+[core]
- Token: `"9:<guid-n>:<seq>"`. Omit (or send an unknown one) for a full sync with `reset:true`. Persist the returned token per Core and per install; `seq` increments only when something changed ([cap]: `:2` -> `:2` (no change) -> `:3` (marker added) -> `:4` (recent added)). Core restart or cleanup -> `reset:true`: drop local state and take the full answer. Loop while `isPartial:true`. [cap]+[core]
- Cadence seen (app already running, so startup is not covered): one sync, another about 29 s later, and one 2 s after a play action (carrying the `recent` mutation). [cap]
- Response [cap]:

```
{ "status": null, "token": "<token>", "reset": false, "isPartial": false,
  "profiles": {added,updated,removed}, "metadataObjects": {"updated":[{objectType,objectId}]},
  "markers": {"added":[{"objectType":"artist","objectId":"122:9:982842","profileId":null,"marker":"library"}],"removed":[]},
  "tags": {...}, "playlists": {...}, "playlistFolders": {...}, "albumRatings": {"updated":[]},
  "recents": {"added":[{"profileId","recentId":"5:2:<b64>","time","count":0,"type":"play","album":{"albumId":"47:9:903422"}}],
              "removed":["5:2:<b64>"]},
  "listenLaterItems": {...},
  "profileSettings": [{"profileId","hasUsedListenLater":true,"listenLaterImageUris":["api:image/..."]}],
  "locations": {added,removed,updated} | null, "hasDownloadableAlbums": true|null }
```

  `markers[].profileId` is `null` for library-wide markers (`library`). `metadataObjects.updated` must be followed by `POST /metadata`. More element shapes: 13.2, 13.6.

Mutations (all carry ISO `timestamp` and `mutationType`) [core]:

| `mutationType` | Fields | Seen |
|---|---|---|
| `recent` | `profileId, type ("play"), objectType ("album"), objectId, text:null` | [cap] |
| `deleteRecent` | `profileId, recentId` | |
| `recent` (search history) | `type: "search"`, and either `objectType: "text", text: <query>, objectId: null` (a submitted search) or `objectType`/`objectId` of the tapped instant result. ARC's RECENT list is the synced recents with `type == "search"`; its x sends `deleteRecent`. | [app] `RecentSearchMutation.textSearch/instantSearchResult`, `RecentManager.getRecentSearches` + [core] `SyncRecentMutation` (`text` case) |
| `addMarker` / `removeMarker` | `objectType, objectId, profileId, marker (favorite\|banned\|library\|...)` | |
| `albumRating` | `albumId, profileId, rating` | |
| `playHistory` | see below | not captured |
| `addListenLaterItem` / `removeListenLaterItem` | `objectType, objectId, profileId` | |
| `createPlaylist` / `editPlaylist` / `deletePlaylist`, `createPlaylistFolder` / `editPlaylistFolder` / `deletePlaylistFolder` | 13.6, 13.6.1 | |
| `createTag` / `editTag` / `deleteTag` | 13.6 | |
| `favoriteFolder` / `banFolder` | `profileId, contentLocation, isFavorite\|isBanned` | |
| `downloadCompleted` / `downloadRemoved` | `profileId, item{objectType,objectId}, downloadMode, downloadQuality, downloadSizeBytes` / `removalReason ("manual"...)` | |

### 7.3 Play history (`playHistory` mutation)

There is no play-report route; plays count only through `/sync`. [core]

```
{ "mutationType": "playHistory", "timestamp": "<play time, ISO>", "profileId": "<guid>",
  "zoneId": "arc:<uuid>", "trackId": "<TrackLite.trackId>",
  "playedSeconds": <int>, "lengthSeconds": <int|null>,
  "contextType": "<str>", "contextId": "<str>", "playedHow": "radio"|"mix"|<other>,
  "format": <str|null>, "startedAt": <ISO|null>, "endedAt": <ISO|null>,
  "ranges": [{"start": <s>, "end": <s>}] | null }
```

| Gate | Rule | Source |
|---|---|---|
| Client sends | after the 1/3 rule (`PlayHistoryFeedback`) | [app] |
| Roon play recorded | `playedSeconds > 30` OR (`lengthSeconds > 0` AND `playedSeconds > lengthSeconds/3`), using the mutation's `lengthSeconds` | [core] |
| Last.fm / ListenBrainz | track length > 30 AND (`playedSeconds >= 240` OR `>= length/2`), using the track's own length | [core] |
| Service telemetry (Nugs only) | needs `format`, `startedAt`, `endedAt` all non-null | [core] |
| Dedup | same `profileId\|track\|timestamp-second` is ignored, so resending is safe | [core] |

In the capture a 232 s track was paused after 33 s and no `playHistory` followed: the app sends it when the track ends or is skipped (11.4).

---

## 8. Open questions

Status of each question. The numbers are cited elsewhere.

| # | Question | Status |
|---|---|---|
| 8.1 | Login `challenge` encoding and `roonarc://` callback | Answered in 10: URL-safe base64, `roonarc://login?code=<code>`. |
| 8.2 | Who builds `/playback/<kp>/<hex>`, and with which keypair | The cloud does (10). Open: whether the playback keypair id differs from the API one. |
| 8.3 | What `playbackuri` returns for streaming services | TIDAL answered in 11.2. Open: Qobuz, and whether the engine adds auth. |
| 8.4 | How the app trusts the Core's expired `RoonBroker` cert (pin, custom CA or trust-all) | Open. |
| 8.5 | When `playHistory` is sent and with which fields | Answered in 11.4. |
| 8.6 | Image scale strings the app requests | `300sq` and `500sq` are accepted (12). Open: the app's full set. |
| 8.7 | Keypair fetch: id segment, response shape, validity window | Answered in 9 and 10. Open: `api` vs `playback` keypair ids. |
| 8.8 | Which embedded key opens the entitlement box | Answered in 10: the embedded entitlement pk with the grant sk. |
| 8.9 | `ROONv1` session token and the GET signing string | Answered in 9 and 10. |
| 8.10 | ARC's endpoint order, probe timeouts and behaviour on 503 | Open. Racing `/hello` works (10). |
| 8.11 | `report` triggers beyond play and pause (track change, seek, stop, radio) | Open. |
| 8.12 | Whether the app sends `Accept-Encoding: gzip` to the Core | Open. |
| 8.13 | Qobuz and TIDAL landing pages and "view all" bodies | TIDAL answered in 13.9. Open: Qobuz. |
| 8.14 | Browser v3 bodies for tracks, artists, composers and the `/focus/*/artists` list | The criteria and the lists are answered in 5.1 and 5.5 from the Core's code. |
| 8.15 | `playbackuri` body: which id goes in `trackId`, which `quality` ARC picks per network | Open. |
| 8.16 | Does every Core serve the bundled `RoonBroker` cert? | A real Core served the pinned leaf (10). [core] says it is bundled with every Core (section 4). |

## 9. Cold-login capture (2026-12-11)

A cold login of the ARC app with its data wiped, in order. Everything below is [cap] and upgrades the matching [app]/[inf] rows above.

| # | Call | Notes |
|---|---|---|
| 1 | `POST /1/q/roonmobile.` | Bits (feature flags) query, signed. Before login, then again with `?roon_auth_token=<token>` after. |
| 2 | `POST /1/events/push` | Analytics, signed. Repeats; a client can skip it. |
| 3 | `POST /1/auth/arcv2?format=json` | Entitlement grant, signed. |
| 4 | entitlement opened with `crypto_box_open_easy` | JSON `{resource:"RoonARC", user_id, mobile_id, start, end, token, machine_ids:[coreId-like], access_key}`. `end - start` is 14 days. `mobile_id` = Android ID (16 hex). |
| 5 | `GET /2/arc/discover?refresh=true`, then `?refresh=false` | Signed GET: signing string `GET\n<sha1 of empty body>\n\n<date>\n<path with query>` (empty content-type line). |
| 6 | `GET /2/arc/{coreId}/keypair` | **Confirms `{coreId}` is the Core's unique id.** Response holds three sealed fields, each opened with `crypto_box_open_easy` to exactly 32 bytes: transmit public key, receive public key, receive private key (order as captured; roles per 3.x). |
| 7 | first sealed Core request `{"coreId": ...}` | The periodic hello; repeats about every 10 s. |
| 8 | `GET /2/api/messages/{userId}` | Signed GET. In-app messages. |
| 9 | Core `/sync` with `token: null` | Full resync: one response of a few MB (profiles, playlists, tags, markers, recents...). `reset: true`. |
| 10 | `POST /2/api/devices/` | Push registration (FCM). A Linux client skips it. |
| 11 | `POST /2/arc/sync` | Cloud-side sync, signed. Body not seen (not sealed). |

Also seen: a wiped install gets a **new ARC zone id** (`arc:<uuid>` changes), so the zone id is per install and a client must generate and persist its own.

The keypair is cached across "Disconnect from <Core>" + reconnect (no fetch on reconnect); only a fresh install fetched it. Cache it with its `validTo`.

## 10. Verified end to end with a test client (2026-12-11, a real Core 2.76 build 1732)

Everything here ran against a real Core and the Roon cloud; it supersedes any [app]/[inf] row above.

| Step | Result |
|---|---|
| SSO | `challenge` = **URL-safe** base64 of SHA-256(verifier), `=` stripped (resolves 8.1). Redirect is `roonarc://login?code=<code>`. `api/token` 200 with `{v, userid, groups, access_token, logout_token, confirmed{<ssoId>: true}}`. |
| `accounts/3/login` | 200 `{status:"Success", userid, token, expiration: 30, email, groups}` (`expiration` in days). |
| `arcv2` | `refreshTime` is an ISO 8601 UTC string with 7 fraction digits (`2026-01-01T15:00:00.0000000Z`, about 3 h after the grant), not a number. **Must be ROONv1-signed**, with an **empty** session token (`ROONv1 <keyId>::<mac>`). Unsigned = 403 with empty body. Response `{mobileAppEntitlement, servicesEntitlement, refreshTime}`; entitlement opens with `crypto_box_open_easy(…, <embedded entitlement pk>, <grant sk>)`. |
| Signing token for `/2/arc/*` | **`servicesEntitlement`** (the string, as is). The entitlement's own `token` field gives 401. |
| discover | 200. `localEndpoints` = one per network interface of the Core host (VPN and container bridges included), `publicEndpoints` = the WAN address. Pick by racing `/hello` across them. |
| keypair | 200; the three fields open with `crypto_box_open_easy` using the two `openServerKeypair` constants (one order works). `receiveKey.validTo` was about 2 h after issue: renew before it. |
| Expired keypair | 48 min past `receiveKey.validTo`, `/hello` and `/profiles` with the old id answer **HTTP 500, empty body, no keypair header** (same as a missing header). A refetch returns a **new `keypairId`** with `validTo` 2 h from the fetch; `/hello` with it is 200 straight away. So: renew before `validTo` by wall clock (not a monotonic timer, which stops in suspend), and treat a 500 on a call as "renew the keypair and retry once". arcd and the Android app both do this. |
| Playing on after a long pause | A track's playback URL dies with the keypair it was made for (HTTP 500), an HLS transcode after 30 minutes (404), a TIDAL URL with its signature (403): the client asks for a new URL and goes on at the same place. Measured on a real Core after a pause of 2 h 15 min: arcd and the Android app both play on past what was buffered and into the next tracks. |
| Core TLS | Leaf SHA-256 `4F:7E:B8:53:…:D3:56:A5` (see section 4). |
| `/hello` | sealed `{}` 200. `/profiles` 200 (GET, keypair header, sealed reply). |
| `/pages/home` | several hundred parts in about 1 s; `/pages/album` about 100 parts in under 1 s. **The Core never sends the chunked terminator after the closing `--<boundary>--`**: a client must stop at the closing boundary, not wait for EOF (http.client blocks until the socket times out). |
| `/playback/info/<trackId>` | default: `hlsPlaylist: null` (direct file). `?quality=lossy`: inline HLS playlist, `#EXT-X-ROON-MEDIA-FORMAT:ogg/opus`, 9.96 s segments `__PLAYBACK_URI__/<transcodeId>/NNNNN.opus`. |
| `playbackuri` | `POST /2/arc/<coreId>/playbackuri` `{mobileId, trackId, quality, deviceTakeover}` -> `{status:"Success", playbackUris:[one per Core endpoint]}`, each `https://<ep>/mobile/1/api/playback/<playbackKeypairId>/<hex>`. **The cloud builds the playback token; a client never seals it itself.** Quality here does not change the direct file. |
| Direct file | GET of the playback URI: `audio/flac`, the original file (44.1 kHz/16, decodes cleanly). |
| HLS segment | GET `<playbackUri>/<transcodeId>/00000.opus`: Ogg Opus, 48 kHz stereo, about 96 kbit/s, 9.97 s each, each a standalone Ogg stream. |

A client takes the app constants from Roon's own APK (section 14) and keeps tokens and keys out of its repo.

## 11. Media, history and sessions, verified (2026-12-11)

### 11.1 What each quality delivers (local library, `/playback/info/<id>?quality=` then the cloud `playbackuri`)

| Source file | default / `original` | `cd` | `lossyHigh` | `lossy` |
|---|---|---|---|---|
| FLAC 44.1/16 | direct `audio/flac` | direct | HLS ogg/opus | HLS ogg/opus |
| FLAC 96/24, 192/24 | direct `audio/flac` | **HLS ogg/flac** (downsampled) | HLS ogg/opus | HLS ogg/opus |
| ALAC (m4a) | direct `audio/m4a` | direct | HLS ogg/opus | HLS ogg/opus |
| AAC (m4a) | direct `audio/m4a` | direct | direct | direct |
| MP3 | direct `audio/mp3` | direct | direct | HLS ogg/opus |
| WAV | direct `audio/wav` | direct | HLS ogg/opus | HLS ogg/opus |

- "Direct" = the stored file, as is. The playback URI supports `Range` (206 + `Content-Range`, `Accept-Ranges: bytes`) for every format: use it for seeking and streaming starts.
- The decoder therefore has to handle FLAC, ALAC, AAC, MP3, WAV, Ogg FLAC and Ogg Opus. Linux: FFmpeg (libavformat/libavcodec). Android: Media3 ExoPlayer (FLAC/ALAC/AAC/MP3/WAV/Ogg natively on API 29+; check ALAC on the target devices).
- HLS: VOD playlist, `#EXT-X-ROON-MEDIA-FORMAT:ogg/opus|ogg/flac`, 9.96 s segments, each a standalone Ogg stream. Concatenating all 24 segments of a 232.613 s track decoded to 232.617 s (3.8 ms total excess), so playing segments back to back is gapless enough; trim nothing.
- `lossyBitrate` is set only for lossy sources. Opus segments run at about 96 kbit/s.

### 11.2 Streaming services

- TIDAL tracks: `/playback/info` returns gain/peak only (`sourceSignalPath: null`, no playlist). The cloud `playbackuri` returns **one TIDAL CDN URL** (signed query), not a Core URL: `original` -> `https://lgf.audio.tidal.com/mediatracks/.../0.flac?token=...` (`audio/flac`, Range OK); `lossy` -> `https://amz-pr-fa.audio.tidal.com/<id>_36.mp4?token=...` (`audio/mp4` AAC, Range OK). The Core never touches TIDAL audio; the client fetches it with normal public TLS.
- So one HTTP media path (Range GETs + FFmpeg/ExoPlayer) covers local direct files, HLS segments and TIDAL. Qobuz/KKBox/nugs: not signed in on a real Core, untested.

### 11.3 Multipart framing, again

Raw socket test, with and without `Accept-Encoding: gzip`: the Core sends the closing `--<boundary>--` as its last chunk and then **neither a `0\r\n\r\n` terminator nor a close**; the connection idles until the client gives up. A client must:
- stop reading at the closing boundary and close that connection (do not return it to a keep-alive pool);
- in OkHttp: read `body.source()` incrementally, stop at the boundary, then `call.cancel()`.

### 11.4 Play history (`/sync` mutation, captured at track end)

```json
{ "mutationType": "playHistory", "timestamp": "<ISO now>", "profileId": "<profile>",
  "trackId": "<library or streaming trackId>", "playedSeconds": 44, "lengthSeconds": 288,
  "contextType": "track", "contextId": null, "playedHow": "manual", "format": "lossless",
  "startedAt": "<ISO>", "endedAt": "<ISO>",
  "ranges": [ {"start": 0.0, "end": 38.75}, {"start": 283.606, "end": 288.606} ] }
```

Sent in the next `POST /sync` (`mutations: [ ... ]`, normal sync token) when the track ends or is skipped. `ranges` are the stretches actually heard (seeks split them); `playedSeconds` is their sum. The Core applies its own thresholds (7.3) for history, Last.fm and ListenBrainz.

### 11.5 Continue Listening and sessions

- Home tile "Continue Listening from <zone>" comes from `POST /continue_listening/select {profileId, zoneId: <own arc:uuid>, offersOwn: true}` -> `{session: {zoneId, zoneName, state, kind, trackIds[], index, seekSeconds, ...}}` describing a Roon zone's queue.
- Tapping it **copies** that queue into the client's own session and reports it (`POST /continue_listening/report {profileId, session: {zoneId: <own arc:uuid>, zoneName: "ARC", state, kind, trackIds, index, seekSeconds, title, subtitle, imageKeys, radioSeed, updatedAt, startedAt: null, albumId, artists, lineArtists, radioArtist, line, playedCount, shuffle, loop, standsFor: "queue"}, sentAt}`). Verified: **the source zone keeps playing**; nothing is sent to it.
- The client re-reports its session on state changes (play, pause with `seekSeconds`, track change), so other Roon remotes can offer "Continue from ARC".

## 12. Live results of the two clients (2026-12-11)

- Both clients (arcd and the Android app) complete SSO, account login, arcv2, discover and keypair; `refreshTime` parses as an ISO string.
- Home, search, artist and album pages render from live fragments.
- A local FLAC (original) and a TIDAL track (CDN URL) play.
- `playHistory` sent through `/sync` shows up in Roon's history.
- Continue Listening from a zone copies the zone's queue; the zone keeps playing; playback starts at the `seekSeconds` the Core gives (0), same as ARC.

Image scales `300sq` and `500sq` are accepted for `__ROON_IMAGE_SIZE__`.

## 13. Radio, sync items, folders and browse settings (2026-12-11; the Android client implements these)

### 13.1 Roon Radio as ARC drives it [app]

| Item | Rule |
|---|---|
| `/radio/session/new` body | field order `zoneId, profileId, type, objectId, preplayTrackFromSeed, limitToLibrary, filterExplicitContent, browseSettings`. |
| `zoneId` | **ARC itself sends `""`** (`_startNewSession`); the Core then makes `Sooid(22, "")`. Clients of this repo send their own `arc:<uuid>` zone and nothing else (the mock refuses any other value). Never a Roon zone id (5.7). |
| Auto radio (queue sheet switch, "Starts after the music ends") | mode `auto` maps to `type: "trackRadio"` seeded from the playing (last) track; ARC configures it in `_manageNoSession` when the last queue item plays, loop mode is off and about 30 s (`30000` ms) remain. With a session already running ARC sets the radio's next item right away (`_manageSessionActive` -> `setRoonRadioNext`), so only the start of auto radio waits for the 30 s mark. **[impl]** Android: one timer armed from the known position and duration (`AutoRadioTimer`), re-armed on track start, play/pause, seek, duration known, queue tail or repeat change and the switch; it fires at once inside the last 30 s. A start still in flight when the last track ends continues playback with the first radio track. No polling. |
| `preplayTrackFromSeed` | true only for an explicit start in "play now" state (state `startingNow`), false for auto radio. |
| Buffer | ARC keeps radio tracks in its own buffer: while it holds **80 or fewer**, it asks `next` for `itemCount = min(20, 100 - buffered)` with `flushTrackIds: []` and `browseSettings` (`_manageSessionActive`, `_requestMoreTracks`). An empty `items` list means the session ended; 404 on any op means the session is gone (`answeredNotFound` -> `_invalidateSession`). |
| Ends | when non-radio tracks are added to the queue ("radio session ended because non-radio tracks have been added to the queue", `_onPlayQueueNext`/`_onPlayQueueChange`), when the user starts something else, when the switch goes off. `end` is `POST /radio/session/<id>/end`. |
| Errors (texts) | "Couldn't Start Roon Radio", "Roon Radio: Nothing similar to play!", "Roon Radio is not available.". Statuses `startedLibraryRadioSeedNotFound`, `startedLibraryRadioNetworkError`, `failedUnknown`, `failedSeedNotFound` are failures. |
| Reporting | plays of radio tracks go out as `playHistory` with `playedHow: "radio"`; Continue Listening reports `kind: "radio"` and `radioSeed: {type, objectId}` (7.1). |

### 13.2 `/sync` element shapes [core]

| Collection | Shape |
|---|---|
| `listenLaterItems.added/updated[]` | `MobileSyncListenLaterItem {objectId, objectType ("album"\|"track"\|"artist"), profileId, timestamp (ISO "o"), status ("listenLater" = pending \| "played")}`. `updated` is sent when an item's timestamp changed (e.g. it became `played`). |
| `listenLaterItems.removed[]` | `ObjectIdProfile {objectType, objectId, profileId}` objects, not ids. Key items by all three. |
| Listen Later mutations | `addListenLaterItem` sets state Pending, `removeListenLaterItem` sets None (`SyncListenLaterItemMutation`); `objectType` album, track or artist. |
| `recents` types | the Core sends its stored recents of type `play`, `radio` and `search` (genre recents dropped), **plus a synthesized list of the 500 most recently imported albums as `type: "add_to_library"`** (`time` = album import date, `recentId` = the album id) (`SyncRecents`). |
| ARC's tabs [app] `RecentManager` | "Played" = `getRecentlyPlayed`: types `play`, `radio`, object types album, track, playlist, artist, composition. "Added" = `getRecentlyAdded`: type `add_to_library`, object type album. RECENT on Search = `getRecentSearches`: type `search`. Each newest first. |

### 13.3 Folders [core] `FolderDetails`, `API_folder_tracks`

- `/pages/folderbrowser` (body `profileId`, `browseSettings`): `page.folderbrowser.favorites {folders:[FolderItem]}`, `page.folderbrowser.root_folders {folders:[{name, locationId, relativePath:"", locationType, pathComponents[]}]}` (verified on a real Core's capture, `tests/arc/fixtures/page-folderbrowser.json`).
- `/pages/folderdetails` + `contentLocation {locationId, relativePath}` (`""` = the location's root): `info {currentFolder: FolderItem}`, `folders`, `other`, `tracksExtraInfo {<trackId>: {fileName, fileSize, format, sampleRate, bitDepth, channels, loudnessRange}}` and `tracks.sorted.<key>` for **`name, length, album_artist, album, format, release_date, date_added, date_modified, size, most_played, last_played`**; the track objects arrive as `object.track` parts.
- `POST /folder/tracks`: `contentLocation` (req), `limit` (500), `sortBy` (the same eleven keys, unknown = `name`), `order` (`asc`\|`desc`), `shuffle` (bool), `textFilter`. Walks the folder tree depth first. -> `{tracks:[TrackLite]}`; 404 for an unknown folder.

### 13.4 BROWSING settings -> `browseSettings` [app] `BrowseSettings`

| Setting (arc-ux) | Field | Default |
|---|---|---|
| Album dates for sorting: Original release date / Release date | `orderAlbumsByDate`: `"originalReleaseDate"` / `"releaseDate"` | original |
| Name for artist sorting: First name / Last name | `orderArtistsByLastFirstName` | false |
| Name for composer sorting | `orderComposersByLastFirstName` | true |
| Name for compilation sorting: Use album title / Album artist | `orderVariousArtistsAlbumsByAlbumTitle` | true |
| Show hidden tracks and albums | `includeHiddenItems` | false |
| Folder browser shows cover art | `folderBrowserDisplaysCoverArt` (client only, not sent) | true |
| Language preferences for names | `localizationLanguages` (enabled languages in priority order) | UI language |
| Editorial sources | `localizationContentSources`: enabled `ContentLocalizationPreference` entries as `<source>:<language>` | the four sources of 5.1 |

`uiLanguage` is the app locale's language tag.

### 13.5 Markers: Favorite and Add to / Remove from library (2026-12-11)

| Item | Rule | Source |
|---|---|---|
| Mutation | `addMarker` / `removeMarker` `{timestamp, objectType, objectId, marker, profileId}` (`_$MarkerMutationToJson`; marker enum of 3: `favorite`, `banned`, `library`). Key order does not matter: the Core converts the JSON to a MessagePack map. | [app] + [core] `MobileSyncManager.SyncMutations` |
| `favorite` | per profile: the Core calls `FavoriteOrBan(profileId.Value, obj, state)` for `album`, `track`, `artist`, `composition`, so `profileId` is required. The object must be a library object (else "not found while syncing" and nothing happens) unless the library supports global bans. | [core] `SyncMarkerMutation` |
| Who may favorite | ARC's `FavoriteManager.canFavorite` compares the object's source with `"Local"`; with the Core rule above, clients offer Favorite only for library objects (a `library` marker, or `source: "Local"`). | [app] + [core] |
| `library` add | `album` and `track` only: `AddToLibrary(profile, id, "mobile_sync")`, then the Core waits up to 10 s for the import before it answers. | [core] |
| `library` remove | **destructive**: `PreviewDelete` + `Delete` of the object. For a library file that deletes it from the library. Clients send it only for streaming albums/tracks that carry a `library` marker; "Permanently delete from library" is not built. | [core] + **[impl]** |
| Markers in `/sync` | the Core sends `library` (no profile) for every library track, album, artist and composition, and `favorite` (with the profile) for each favorite of those; `removed` has the same element shape. | [core] `SyncMarkersAndMetadataObjects` |
| Favorites filter | ARC's album, artist and track browsers have a Favorites filter button (`filter_favorites`) that sets `focusCriteria.requireFavorite: true` on the browser page request. | [app] album, artist and track browser pages |

Menus [app]: track: play actions, `addToLibraryItem`, `favoriteItem`, `listenLater`, share, `addToPlaylistItem`, `addToTagForMarkableItem`, `lyricsItems`, `viewCreditsItem`, go to album / composition / folder, `goToArtistForModelObjectItems`, ban. Album: play actions, library, favorite, share, Listen Later, downloads, playlist, tag, folder, artists, ban, remove/delete. Artist: play, favorite, Listen Later, share, tag, artist image, ban. Composition: favorite, tag, artists (composers), ban. Playlist: play, downloads, Add to playlist (copies its tracks), tag removal, move, copy, rename/delete. Texts: "Favorite", "Remove from favorites", "Add to library", "Remove from library", "Added to favorites", "Removed from favorites", "Added to library".

### 13.6 Playlists and tags from the menus (2026-12-11)

| Item | Rule | Source |
|---|---|---|
| New ids | made on the client: playlist `"40:1:" + uuid v4`, tag `"53:1:" + uuid v4`; the Core takes them as `new Sooid(id)`. | [app] `PlaylistMutations.create`, `TagMutations.create` + [core] |
| `createPlaylist` | `{timestamp, playlistId, name, items:[{playlistItemId, trackId}], profileId, parentId, focusFilterBlob}`; the Core creates it, then inserts the items at the beginning (in order). | [app] + [core] `SyncCreatePlaylistMutation` |
| `editPlaylist` | `{timestamp, modificationTime, playlistId, name?, profileId?, items?:{oldItems, newItems}, parentId?}`; null parts are skipped. Add to playlist sends the full lists: old items as synced (with ids) and new items = old + the added tracks at the end. | [app] `PlaylistItemsMutation` + [core] `SyncEditPlaylistMutation` (`ReplaceTracksForMobile(old, new)`) |
| New entries | sent with `playlistItemId: null`: ARC gives them a local id `local:...` and strips it before sending (`PlaylistItem.withoutLocalIds`). | [app] |
| Old items | from the synced playlist's `items`, or from `page.playlist.items` when sync did not send them. | **[impl]** |
| Duplicates | ARC asks first: "Duplicate track found" / "Duplicate tracks found"; "This track is already in your "X" playlist.", "These tracks ...", "Some of these tracks ..."; buttons "Add anyway", "Skip duplicates". | [app] |
| Picker | "Add to playlist" with "New playlist..." first, then the playlists the user can edit (`canEdit`); new: "New playlist", hint "Playlist name", "Create playlist"; done: "Added to <name>". | [app] |
| `createTag` / `editTag` | `{timestamp, tagId, name, items:[{objectType, objectId}], profileId}`; edit: `{timestamp, modificationTime, tagId, name?, profileId?, items?:{oldItems, newItems}}`, the Core applies `newItems` as the explicit tag contents (`GetEditExplicitTagParameters`). A composer in a tag syncs as `artist` (`ToTagItem`), and an edit writes it back as a performer: ARC does the same, and there is no field to tell them apart. | [app] + [core] `SyncCreateTagMutation`, `SyncEditTagMutation` |
| Tags in `/sync` | `tags {added, updated, removed:[tagId]}`, element `{tagId, profileId, name, imageUris, itemCount, modificationTime, creationTime, items:[{objectType, objectId, localizedName, imageUri}], expansion}`. Texts: "Add to tag", "New tag...", "Create new tag", hint "My new tag", "Create tag". | [core] + [app] |

### 13.6.1 Playlist folders and the playlist menu (2026-12-12)

| Item | Rule | Source |
|---|---|---|
| `playlistFolders` in `/sync` | `{added, updated, removed:[playlistFolderId]}`, element `{playlistFolderId, name, folderType (custom, profile, shared, imported, itunes, tidal, qobuz, kkbox), modificationTime, parentId, childrenIds (sub-folders and playlists), canEdit, canDelete, allowSubFolders, canAddContent, isVisible}`. `canEdit`/`canDelete`/`allowSubFolders` are true only for Roon folders; the TIDAL folder is visible while TIDAL is signed in. A folder's `parentId` is written with `Sooid.ToString()`, not the API form, so clients place folders and playlists by `childrenIds`. | [core] `MobileSyncPlaylistFolder`, `ToPlaylistFolder` |
| Playlists in `/sync` | also carry `parentId` (folder), `canDelete`, `focusFilterBlob`. | [core] `MobileSyncPlaylist` |
| `profileSettings` | the whole list each time: `[{profileId, hasUsedListenLater, listenLaterImageUris}]`. | [core] `MobileSyncProfileSettings` |
| New folder... | `createPlaylistFolder {timestamp, name, playlistFolderId, parentId}`; ids made on the client: `"10:1:" + uuid v4`. | [core] `CreatePlaylistFolderMutation` + [app] `PlaylistFolderMutations.create` |
| Rename / move a folder | `editPlaylistFolder {timestamp, modificationTime, playlistFolderId, name:{oldName,newName}?, parentId:{oldParentId,newParentId}?}`; `deletePlaylistFolder {timestamp, playlistFolderId}`. | [core] |
| Rename playlist... | `editPlaylist` with `name: {oldName, newName}`, other parts null. | [core] `EditPlaylistMutation_Name` |
| Move playlist... | `editPlaylist` with `parentId: {oldParentId, newParentId}` (null = top level). | [core] `EditPlaylistMutation_Folder` |
| Copy playlist | a new playlist "<name> Copy" (`xCopy`) with the same tracks (`createPlaylist`, `parentId` = the folder). | [app] `copyPlaylistWithFolderBrowser` |
| Delete playlist | after "Are you sure?" / "Are you sure you want to delete <name>?" (Cancel, Delete): `deletePlaylist {timestamp, playlistId}`; toast "<name> was deleted". | [core] + [app] l10n |
| Remove from playlist, drag to reorder | `editPlaylist` items `{oldItems, newItems}` with the entry left out or moved; ids kept. | [core] `ReplaceTracksForMobile` |
| Versioning the kept state | the file carries a schema number; a missing or older one drops the state and its token (full sync), since a known token never brings back what an older build did not keep. | **[impl]** |
| Keeping the synced state | the Core answers a known token with changes only (it keeps each client's state per token: `MobileSyncClientState`), so a client stores the state and its token together and drops the token when the state is gone. | [core] |

### 13.6.2 TIDAL landing (2026-12-12, captured from a real Core)

| Item | Rule | Source |
|---|---|---|
| Landing | `POST /pages/landing-page/tidal {profileId, browseSettings, localTime}`; parts `page.tidallanding.<section>` (`mixes_for_you`, `history_mixes`, `recommended_new_tracks`, `top_tracks`, `rising_tracks`, `staff_picks_tracks`, `collection_favorite_tracks`, `suggested_new_albums`, `top_albums`, `rising_albums`, `staff_picks_albums`, `collection_favorite_albums`, `collection_favorite_artists`, `playlists_popular`, `playlists_popular_playlist_tab`, `playlists_new`, `playlists_staff_picks`, `staff_picks_playlists`, `playlists_essential`, `hires_headphone_playlists`, `just_updated_playlists`, `explore_genres {genres:[{name,path,image}]}`, `explore_moods {moods:[...]}`), each `null` when the account has none, plus `object.album` / `object.track` parts. Track and album sections hold ids (`{tracks:[{trackId}]}`, `{albums:[{albumId}]}`), playlists and mixes whole objects. | [cap] + [core] TidalLandingPage |
| Genre / mood | `POST /pages/landing-page/tidal/genre` (`genrePath`) and `/mood` (`moodPath`): `page.tidallanding.genre.*`, `page.tidallanding.mood.playlists`. | [cap] + [core] |
| View all (MORE) | `POST /tidal/{mixes,playlists,albums,tracks}/<category> {profileId, offset, count, browseSettings}` -> plain JSON `{mixes|playlists:[objects]}` or `{albums:[{albumId}]}` / `{tracks:[{trackId}]}`. Categories: mixes `mixesForYou`, `historyMixes`; tracks `recommendedNewTracks`, `topTracks`, `risingTracks`, `staffPicksTracks`, `favoriteTracks`; albums `suggestedNewAlbums`, `topAlbums`, `risingAlbums`, `staffPicksAlbums`, `favoriteAlbums`; playlists `popular`, `new`, `staffPicks`, `essentials`, `hiresHeadphone`, `justUpdated`. Also `/tidal/genre/{playlists,albums,tracks}/<genre path>`. | [cap] + [core] |
| What ARC 1.88 draws | four tabs: WHAT'S NEW (Mixes for you, Recommended new tracks, Suggested new albums, Popular playlists on TIDAL, Your listening history), EXPLORE (Genres, HiRes: Headphone classics, Staff picks: Albums / Playlists / Tracks, Moods, Top albums, Top tracks, TIDAL rising, Rising tracks), PLAYLISTS (New playlists, Staff picks, Popular playlists on TIDAL), MY TIDAL COLLECTION (Favorite albums ...); section to fragment and category in arc-ux.md item 34. | [app] |

### 13.7 Lyrics, credits, Go to (2026-12-11)

- View lyrics: the drawer asks `GET /tracks/<id>/lyrics` (`getLyricsForTrack`) and the lyrics view `GET /tracks/<id>/lrc` (`_requestLrcData`); each 404s when there is none. Without either: "No lyrics available for this track"; on errors: "There was a problem loading lyrics. Try again later". LRC lines are `[mm:ss.xx]text`; the sung line follows the playback position and a tap on a line seeks there (`_handleLrcLineSelection` -> `_seekToPlaybackPositionMs`). Shown in the menu when the track has `hasLyrics` or `hasLRC`. [app]
- View credits: a drawer of the track's `credits` (artist + roles). [app] `viewCreditsItem` -> `CreditsDrawer`
- Go to <artist>: one entry per performer and composer of the object. [app] `goToArtistForModelObjectItems`, `_rowForComposerMetadata`
- Go to folder (`folderForTrackItem`): only for `Local` tracks, and only once `GET /contentlocation/track/<id>` answered `{locationId, relativePath}` (404 otherwise); opens `/pages/folderdetails` for that location. [app] + [core]

### 13.8 Composition performances (2026-12-11)

- `POST /browse/composition/recordings` and `/browse/composition/albums`: body = ARC's browser spec (all optional on the Core) + `compositionId` + `profileId` (`browseRecordingsByComposition`, `browseAlbumsByComposition`). [app]
- Recordings answer `{filterInfo, groups:[{type, items:[{trackId, sortKey, sources, librarySources, isInLibrary}]}]}`: one group per performance, its tracks (movements) in order; albums answer `groups[].items[].albumId`. [core] + mock
- What ARC plays: the composition page has no page-wide play; each performance is a `RecordingTile` whose tap plays that performance's tracks (`PlayBehavior.fromTracks`). [app]
- **[impl]** Android: a Performances list (tap plays one performance, as ARC), plus Play now = the first performance and Shuffle = one performance picked at random, each whole and in movement order.


### 13.5 Learned while building the arcd features (2026-12-11)

| Item | Finding | Source |
|---|---|---|
| ARC's radio preferences | `RoonRadioPreferences` defaults: `autoRadioEnabled` true, `limitToLibrary` false, `filterExplicitContent` false. | [app] `RoonRadioPreferences` |
| `POST /radio/session/new` | the reply carries one item (`SwimSession.GetNextItems(1, ...)`); the rest come from `next`. | [core] `API_radio_new` |
| `notifypicked` | `{trackIds}` goes to `SwimSession.NotifyPicked` (the session learns which suggestions played); ARC sends it for radio tracks that played (`pendingFeedbackPicked`). | [core] `API_radio_notifypicked`; [app] `RoonRadio._sendFeedbackAndSessionEnds` |
| `next` | `itemCount` is required (`body.GetInt`); `flushTrackIds` a string list. | [core] `API_radio_next` |
| `continue_listening/dismiss` | the client sends the offered session's own `zoneId` and `startedAt` (`dismiss`); the Core's `DismissContinueListening(profile, zoneid, startedat)` drops the bundle that matches. It plays nothing. | [app] + [core] |
| Composition browser | ARC's default sort is `CompositionBrowserSort.composerName` (`composer_name`). | [app] `CompositionBrowserPreferences` |
| Listen Later status | ARC keeps `played` items (it has `markAllAsUnplayed`, `_markAsUnplayed`); its key is `"<objectType> :: <objectId> :: <profileId>"` (`ListenLaterItem.key`). | [app] `ListenLaterItem` |
| Album browser `date_added` | newest first: `AlbumImportDateOrdering` is ascending only for an explicit `Ascending` direction (`ComparerFactory.GetAlbumComparerIsAscending`). | [core] |
| `/folder/tracks` | walks the folder and its subfolders depth first (`DFS`), then sorts with `FolderDetails.GetFolderItemComparerBySortBy` (or shuffles). | [core] `API_folder_tracks` |

### 13.9 TIDAL landing page (2026-12-12, captured from a real Core)

| Item | Rule | Source |
|---|---|---|
| `POST /pages/landing-page/tidal` | Body `{profileId, browseSettings, localTime}`. Multipart page: the 23 `page.tidallanding.*` parts below plus `object.album` / `object.track` parts for the albums and tracks they name. A section TIDAL has nothing for comes as a `null` part (for example `just_updated_playlists`, `playlists_essential`, `collection_favorite_tracks`, `collection_favorite_artists`). | [cap] `page-landing-tidal.json`; [core] `TidalLandingPage` |
| Parts | `mixes_for_you`, `history_mixes` `{mixes:[Mix]}` (TIDAL mixes: `{mixId, descriptionType: "ArtistMix", artistMixDescription {artistName ("My Mix 1", "My Most Listened", "2026"), touchstones, avatarUri ...}}`); `recommended_new_tracks`, `staff_picks_tracks`, `top_tracks`, `rising_tracks`, `collection_favorite_tracks` `{tracks:[{trackId}]}` (5 each); `suggested_new_albums`, `staff_picks_albums`, `top_albums`, `rising_albums`, `collection_favorite_albums` `{albums:[{albumId}]}` (18); `playlists_popular`, `playlists_popular_playlist_tab`, `playlists_new`, `playlists_staff_picks`, `staff_picks_playlists`, `playlists_essential`, `hires_headphone_playlists`, `just_updated_playlists` `{playlists:[Playlist]}` (type `tidal`, `imageUris` are plain `http://resources.tidal.com/...` URLs); `explore_genres` `{genres:[{name, path, image}]}`, `explore_moods` `{moods:[{name, path, image}]}` (names localized by TIDAL, paths not); `collection_favorite_artists` `{artists}`. | [cap] |
| `POST /pages/landing-page/tidal/genre` | Body `{genrePath, genreName}` (+ profileId, browseSettings): `page.tidallanding.genre.{new_playlists, new_albums, new_tracks}` plus objects. | [cap] `page-landing-tidal-genre.json` |
| `POST /pages/landing-page/tidal/mood` | Body `{moodPath, moodName}`: `page.tidallanding.mood.playlists`. | [cap] `page-landing-tidal-mood.json` |
| View all (MORE) | `POST /tidal/{playlists,albums,tracks,mixes}/<category>` `{profileId, offset, count, browseSettings}` -> `{playlists:[Playlist]}`, `{albums:[{albumId}]}`, `{tracks:[{trackId}]}`, `{mixes:[Mix]}` (ids only for albums and tracks: their objects come from `/metadata` and `/tracks`). Categories: playlists `new, staffPicks, popular, essentials, justUpdated, hiresHeadphone`; albums `suggestedNewAlbums, staffPicksAlbums, risingAlbums, topAlbums, favoriteAlbums`; tracks `recommendedNewTracks, staffPicksTracks, risingTracks, topTracks, favoriteTracks`; mixes `mixesForYou, historyMixes`. Unknown category: 503. | [cap] `page-tidal-*.json`; [core] `TidalLandingPage` |
| ARC 1.88's page | Entry: Search > Services > TIDAL (and Home's TIDAL Playlists BROWSE TIDAL). Tabs WHAT'S NEW / EXPLORE / PLAYLISTS / MY TIDAL COLLECTION. WHAT'S NEW: Mixes for you, Recommended new tracks, Suggested new albums, Popular playlists on TIDAL (`playlists_popular`), Your listening history, mixes with Play now. EXPLORE: Genres, HiRes: Headphone classics, Staff picks: Albums, Staff picks: Playlists (`staff_picks_playlists`), Staff picks: Tracks, Moods, Top albums, Top tracks, TIDAL rising (`rising_albums`), Rising tracks. PLAYLISTS: New playlists, Staff picks (`playlists_staff_picks`), Popular playlists on TIDAL (`playlists_popular_playlist_tab`). MY TIDAL COLLECTION: Favorite albums (the other favorites when not null). Every list has MORE (Genres and Moods are grids without one); null sections are hidden. A genre (title "TIDAL \| Blues"): New playlists, New albums, New tracks, each with MORE. | [app] |
| Genre MORE | `POST /tidal/genre/{playlists,albums,tracks}/<genrePath>` (path URL-escaped) `{profileId, offset, count, browseSettings}` -> the same list shapes; 503 when TIDAL fails. | [core] `API_tidal_genre_*` (not captured) |

## 14. App constants from Roon's public APK (2026-12-11, verified live)

The five app constants (keyId, signKey, entitlementKey, serverKeypairA, serverKeypairB; section 2) are string literals in ARC's Dart AOT snapshot. Clients get them from Roon's own public APK instead of a file the user supplies.

### 14.1 Where they are

- APK: `https://download.roonlabs.net/builds/RoonARC.apk` (the link Roon support posts as "always the latest"; early access: `https://download.roonlabs.net/builds/earlyaccess/RoonARC.apk`). Google Cloud Storage behind it: `Accept-Ranges: bytes`, `ETag`, `Last-Modified`; 213 MB (production 1.87) / 246 MB (early access 1.88).
- Fetch only what is needed with Range requests: the last 65557 bytes (ZIP end record), the central directory, then one `lib/<abi>/libapp.so` (prefer `arm64-v8a`, then `x86_64`, `armeabi-v7a`; any ABI holds the same literals). It is DEFLATE (method 8) or stored; check size and CRC-32. About 31 MB compressed.
- In `libapp.so` the constants are plain lowercase ASCII hex: `keyId` is a standalone run of exactly 32 hex chars, the other four are standalone runs of exactly 64 (`(?<![0-9A-Fa-f])[0-9a-f]{N}(?![0-9A-Fa-f])`). Both 1.87 and 1.88 hold exactly 2 distinct 32-char runs and exactly 4 distinct 64-char runs, and the four are the four keys. File order in both: entitlementKey, serverKeypairA, signKey, serverKeypairB; keyId is the second distinct 32-char run. Order is a hint only: the compiler may reorder it in any build.

### 14.2 Telling them apart (by use, never by position)

1. keyId + signKey: sign the real `POST 1/auth/arcv2` (section 9) with each (signKey, keyId) pair, observed-order guess first. A wrong pair gets **403** with an empty body; the right pair gets 200 and a real grant. At most 4 x 2 = 8 calls, normally 1. Any status other than 200/401/403 stops the search (it is not a key problem).
2. entitlementKey: the one remaining 64-char candidate for which `crypto_box_open_easy(mobileAppEntitlement, candidate, grant sk)` opens.
3. serverKeypairA/B: the last two; the order (pk, sk) that opens a keypair field (`receiveKey.publicKey` of `GET /2/arc/{coreId}/keypair`).

Verified against the real cloud: the observed-order guess resolved all five in one arcv2 call, a rotated candidate list resolved them in six (five 403s, then 200), and both results equal the constants extracted by hand.

### 14.3 Client rules

- Resolve once and cache the constants with the APK's `ETag` (and the `libapp.so` CRC). Re-fetch only when a signed call fails in a way the current constants cannot explain (arcv2 403 with constants that worked before) or when the user asks; never on a timer.
- Show progress while downloading (about 31 MB), allow cancel, and keep "import from a file" only as the fallback when the download fails.
- The constants are secrets in the client's store (Android: encrypted prefs; arcd: its 0600 state dir). Never log values.
- **[impl]** Android: the first onboarding screen downloads the candidates by itself (progress, Cancel; Try again and "Choose file" only after a failure), keeps them with the ETag and CRC in the encrypted store, and identifies them at login (`ConstantsResolver`: arcv2 by use, then the entitlement box, then `/2/arc/discover` and the first Core whose keypair opens). An arcv2 403 with cached constants triggers a `HEAD` of the APK: same ETag = resolve again from the cached candidates, new ETag = download again. Settings has "Update from the ARC download" (forces a download) and a switch for the early access URL. Tests: `ApkConstantsTest` against the mock's stand-in APK.

### 14.4 As arcd implements it (2026-12-11)

- The download is the end record (`Range: bytes=-65557`), the central directory (often already inside that tail), the
  30-byte local header and the entry's data, each later part with `If-Range: <ETag>` (a changed APK answers 200 and the
  download stops). The entry is inflated (raw DEFLATE) as it streams; size and CRC-32 are checked at the end; the hex
  scan runs over the inflated stream (a run is a maximal `[0-9A-Fa-f]` sequence; it counts when it has exactly 32 or 64
  chars and no uppercase digit). [impl]
- The pairs are tried keyId-major per signKey: signKey candidates with the observed third one first, keyId candidates
  with the observed second one first. A 401 is treated like a 403 (as the test client of section 10 does). [impl]
- serverKeypairA/B: arcd stores the last two candidates as they come and `Cloud::keypair` opens every keypair field
  trying both orders, which is 14.2 step 3 done at every keypair fetch. [impl]

## 15. ALAC decoding (2026-12-11)

- ARC decodes ALAC with Apple's reference decoder: the APK ships `lib/<abi>/libapplealac.so` (66 KB arm64) [app]. "original" quality serves the library file as is (e.g. ALAC in MP4, `audio/m4a`), so the client decodes it.
- **FFmpeg's ALAC decoder (n9.1 and earlier) fails on real files that Apple's decoder plays.** Apple's encoder can leave arbitrary bits instead of an END tag after the last channel element (after a verbatim/escape frame); Apple's `ALACDecoder.cpp` stops once every channel is decoded ("crap data bits follow the audio bits"), FFmpeg keeps reading elements and errors ("invalid element channel count" / "no end tag found"). Reproduced with a real file (`50:9:1007`, ALAC 44.1 kHz stereo) fetched through ARC: FFmpeg n9.1 drops 4 of 1979 packets, the first at 0:54; Apple's decoder decodes all 1979 (183.8 s) and matches FFmpeg on every packet FFmpeg does decode. A libavcodec change that stops like Apple's decoder is bit-identical to it on this file.
- Client rule: decode ALAC with Apple's reference decoder (macosforge/alac, Apache 2.0), as ARC does; never with stock FFmpeg / Media3's FFmpeg extension. The Android platform decoder must be checked against the same file before being trusted.
- **[impl]** Android (2026-12-11): Apple's decoder sources (macosforge/alac `codec/`, decoder files only, commit c38887c, Apache 2.0, unchanged) in `android/app/src/main/cpp/alac`, built by the NDK as `libarcalac.so` (arm64-v8a, x86_64) with a small JNI layer (`alac_jni.cpp`: cookie with or without its `frma`/`alac` headers, one MP4 sample = one packet, a padded input copy because the bit reader looks past the end, output 16-bit / packed 24-bit (20- and 24-bit sources) / 32-bit PCM). Media3 renderer `AlacAudioRenderer` (`DecoderAudioRenderer`, so the sink's encoder delay/padding trimming keeps gapless) sits first among the audio renderers (`ArcRenderersFactory`), ahead of `MediaCodecAudioRenderer`; no FFmpeg renderer is in the app. Packets are independent, so seeking needs no decoder state.
- Measured with the host build of the same sources (`AlacTest`, Media3's own Mp4Extractor): FFmpeg-encoded 16- and 24-bit files decode bit-exactly like FFmpeg decodes them; on the repro file Apple's decoder decodes all 1979 packets (183.8 s) while FFmpeg n9.1 drops 4 of them (the first already at packet index 585, 0:54) and matches Apple's output bit for bit on every packet it does decode.
- **[impl]** arcd (2026-12-11): the same decoder files (macosforge/alac `codec/`, commit c38887c, unchanged, Apache 2.0 `LICENSE` kept) in `third_party/alac`, built as a static library (`TARGET_RT_LITTLE_ENDIAN=1` on little-endian builds: `EndianPortable.c` only knows x86 as little-endian). FFmpeg still demuxes (Range streaming and seeking unchanged); for `AV_CODEC_ID_ALAC` each packet goes to `ALACDecoder` (cookie = FFmpeg's extradata, the `alac` atom), discard-flagged packets give nothing and `AV_PKT_DATA_SKIP_SAMPLES` trims, as FFmpeg's decode layer would. PCM is converted like FFmpeg's ALAC output (s16; deeper sources left-aligned to s32), so FFmpeg-made 16- and 24-bit ALAC decode bit-identically to before, from the start, after a seek and back to back (`tests/unit/decode_test.py`). On the repro file arcd now gets all 8103375 frames (183.8 s); FFmpeg's decoder gives 8086991 (4 packets of 4096 short). More than two channels are refused (the Core transcodes those to stereo FLAC, 6.4).
- Synthetic repro: Apple's reference encoder (`convert-utility`) always ends a frame with `ID_END` and byte-aligns with zeros, and its "compressed frame too big" fallback resets the bit position before writing the escape frame. Uniform noise (16/24-bit, mono/stereo, four levels, escape frames confirmed by size) encoded with it decodes cleanly in FFmpeg n9.1, so it does not reproduce the bug; the files that do come from another encoder. No fixture was added. [impl]

## 15a. FLAC decoding on Android (2026-12-12)

- Problem: with Media3's float output on (`setEnableAudioFloatOutput(true)` in `ArcRenderersFactory`, for hi-res PCM and MUSE's float), Media3 1.11.1's `MediaCodecAudioRenderer` asks the platform FLAC decoder for float PCM; a capture on an Android emulator shows an `ENCODING_PCM_FLOAT` AudioTrack even for a 44.1/16 FLAC. The FLAC decoder on a recent Samsung phone gives corrupted, jittery audio in float mode (also reported for another Media3 player: PixelPlayerHQ/PixelPlayerOSS issue 122, PR 125). So FLAC must not depend on the platform decoder.
- **[impl]** Xiph's reference decoder, libFLAC 1.5.0 (`flac-1.5.0.tar.xz` from downloads.xiph.org, sha256 `f2c1c765...c2b920` as in Xiph's SHA256SUMS.txt and the 1.5.0 release notes; BSD-3-Clause, `COPYING.Xiph` kept), decoder sources only and unchanged, in `android/app/src/main/cpp/flac` with a hand-written `config.h` (no Ogg, no intrinsics), built by the NDK as `libarcflac.so` with a small JNI layer (`flac_jni.cpp`). Media3 renderer `FlacAudioRenderer` (`DecoderAudioRenderer`, so gapless trimming stays) sits right after the ALAC renderer, ahead of `MediaCodecAudioRenderer`, and claims every `audio/flac` format. The platform decoder is only the fallback when the library does not load.
- Every place FLAC reaches the player gives Media3 the same thing: `audio/flac`, one FLAC frame per sample, the STREAMINFO in `initializationData[0]`. FlacExtractor (native FLAC files: Original quality, the Core's direct `audio/flac`, Original downloads, offline files) and OggExtractor (the Core's cd-quality HLS segments, each a standalone Ogg FLAC stream; Ogg FLAC downloads) put `fLaC` + the STREAMINFO block (flagged last); MatroskaExtractor (CodecPrivate) and Mp4Extractor (`dfLa`) put `fLaC` + every metadata block. The renderer takes the 34-byte STREAMINFO body from any of these, and the decoder is fed `fLaC` + that block, then each sample through libFLAC's read callback. After each sample (and on a seek) the decoder is flushed: every sample starts on a frame, and libFLAC 1.5's "missing frame" check would otherwise pad up to 5 s of silence after a forward seek.
- Output: integer PCM at the stream's depth, interleaved little-endian: 16-bit for 4 to 16-bit sources, packed 24-bit for 17 to 24, 32-bit for 25 to 32. Depths between containers (8, 12, 20 bit) are left-justified (a 20-bit sample fills the top 20 bits of its 24, as Apple's ALAC decoder and `flac -d` to WAV do), so full scale stays full scale and the value is exact. The USB DAC path gets these integers untouched; on Android's output DefaultAudioSink plays 16-bit as 16-bit and turns 24/32-bit into float itself (exact for 24-bit: v / 2^23). `SourceDepth` and `DepthAwareMediaCodecAudioRenderer` stay for other codecs through MediaCodec (and FLAC only in the fallback).
- Measured with the host build of the same sources (`FlacTest`, Media3's own extractors): tests/fixtures/sine-12s.flac (44.1/16) and a generated 96/24 file decode bit-identically to `flac -d`, the 96/24 one from FLAC, Ogg FLAC, Matroska and MP4 alike; 20, 12 and 8-bit files equal `flac -d` to WAV; a seek decodes the same tail with nothing added. Through ExoPlayer with `ArcRenderersFactory` (Robolectric, what reaches the AudioTrack recorded by `OutputCapture`): the decoder is libFLAC's, a 16-bit file reaches the AudioTrack as 16-bit integers equal to `flac -d` (after DefaultAudioSink's start ramp), a 96/24 file as float equal to v / 2^23, and three Ogg FLAC HLS segments joined by `PlayerHub.mediaSourceFor` play every sample once, in order, on one AudioTrack. Not checked on a phone.

## 16. Downloads (2026-12-11, from code study, not captured)

Tags as in section 0. This section supersedes 6.6 and 6.7 where they differ.

### 16.1 Info routes [core] `API_download*`, `LibraryApi`

All are sealed like every Core call (3.3/3.4): send `X-RoonMobile-Keypair-Id`, POST bodies sealed, replies sealed. `quality` is parsed by `ParseQuality`: `original`, `cd`, `lossyHigh`, `lossy`; missing or anything else = `original`.

| Route | Method | Request | Reply |
|---|---|---|---|
| `/download/album/<albumId>/info?quality=<q>` | GET only | none | `{"tracks":[{"trackId":"<x:9:n>","estimatedSizeBytes":<double>}]}`, one row per track that is download-supported, has a storage backend, a local path and an existing file; 404 when the album is unknown, not download-supported or no file exists |
| `/download/playlist/<playlistId>/info?quality=<q>` | GET only | none | same shape; 404 also when the playlist has no download-supported track |
| `/download/album/all/info` | POST only | `{"albumIds":["<id>",...]}` (required list) | `{"original":<long>,"cd":<long>,"lossyHigh":<long>,"lossy":<long>,"duration":<long seconds>}` |
| `/download/library/estimatedsize` | POST only | body not read (send sealed `{}`) | `{"original":<double>,"cd":<double>,"lossyHigh":<double>,"lossy":<double>}` = bytes per second of audio over every download-supported album; `0.0` when the total duration is 0 |
| `/download/smart` | POST | section 17.1 | section 17.1 |

Wrong method or any other `/download/...` path: 404 with an empty body.

Download support [core] (`LibraryTrack.IsExportSupported`, `LibraryAlbum`, `Playlist`): a track is downloadable when it is a local library file and not corrupt; an album when any of its tracks is; a playlist when any item is. TIDAL, Qobuz, KKBox, Nugs and Roon editorial playlists never are. The flag reaches the client as `isDownloadSupported` on AlbumLite, TrackLite and playlists, as `page.albumbrowser.items.is_download_supported` and as `/sync` `hasDownloadableAlbums` (true when any library album is download-supported, computed only on syncs that include the library part).

Size estimates [core] (`GetEstimatedTranscodedDownloadSizeBytes`, `GetDownloadAlbumQuickInfo`). `len` = track length in seconds.

| Case | Bytes |
|---|---|
| no transcode needed (6.4 rules) | `-1` = "use the file size" (`/info` routes then report the real file length) |
| transcode to `lossy` | `len * 12000 + 1024` (96 kbps) |
| transcode to `lossyHigh` | `len * 32000 + 1024` (256 kbps) |
| transcode to `cd` / `original` | `len * 97500 + 1024` (780 kbps FLAC guess) |
| quick estimate (`album/all/info`, `library/estimatedsize`) when no transcode | `1024 +` lossless: `len * channels * rate * bits / 8` (defaults 2, 44100, 16; DSF/DFF without bits = 1) times 0.65 FLAC/Ogg, 0.55 ALAC, 1.0 WAV/AIFF/DSF/DFF, 0.9 others; lossy: `len * kbps * 1000 / 8` (kbps default 256) |

### 16.2 The transfer

1. Playback info for the download: Core `GET /playback/info/<trackId>?quality=<q>&mode=download`. Same reply as 6.2, but `hlsPlaylist` is always null (no transcode manager is passed for `mode=download`) [core]. ARC stores the whole reply with the track (`TrackDownloadEntity.dbPlaybackInfo`) and uses it offline (gain, peak, signal path) [app].
2. Media URI: the cloud `playbackuri` call (2.2) for the same track and quality, exactly as for streaming; take the `api:` URI and append `mode=download&quality=<q>` (`?` or `&` as needed) [app] `getDownloadUris`. On the Core that is `GET /playback/<keypairId>/<hexToken>?mode=download&quality=<q>` (`API_playback` -> `RespondDownload`) [core].
3. Reply codes [core]: 404 bad token, unknown track or missing file; 500 when the track lite or the quality info cannot be read, or an encoder fails to start; **406** for any non-local track (`GetDownloadQualityInfoForRoonMobile` returns no format); otherwise `200`, `Content-Type: roon/etdp`, chunked, no `Content-Length`, no content encoding, not sealed. ARC refuses anything that is not exactly `roon/etdp` ("the core does not support ETDP protocol") [app] `DownloadController.start`.
4. Range: ignored for `mode=download` (`RespondDownload` never reads it) [core]. There is no offset parameter. ARC restarts every interrupted track from byte 0: `_downloadETDP` calls `setPositionSync(0)` and zeroes `downloadedSize` before reading the first packet, although `_openFileAndSeekToPosition` logs "Resuming download" [app]. Resumability is therefore per track, not per byte.
5. Cancel: close the connection; the Core's encoder callbacks return non-zero and the worker stops [core] `EncoderHelper`.

Which packer the Core picks (`RespondDownload(tx, trackId, filePath, quality)`) [core]:

| Needs transcode (6.4) | Requested quality | Packer | `meta.quality` |
|---|---|---|---|
| no | any | `ETDPDownloadOriginal` | `"Original"` (always, even for a `cd` or `lossy` request) |
| yes | `cd` or `original` | `ETDPDownloadFlac` | `"CD"` (always) |
| yes | `lossyHigh` / `lossy` | `ETDPDownloadOpus` | `"LossyHigh"` / `"Lossy"` |

### 16.3 ETDP framing, byte by byte [core] `ETDPDownloadManager`, `EncoderHelper`

Every packet:

```
offset 0  4 bytes  type, ASCII: 6d 65 74 61 "meta" | 64 61 74 61 "data" | 65 6e 64 20 "end " (trailing space)
offset 4  4 bytes  payload length, unsigned 32-bit big-endian
offset 8  n bytes  payload
```

Stream: exactly one `meta` first, then zero or more `data`, then one `end ` with length 0 (bytes `65 6e 64 20 00 00 00 00`). Example start of an Original download:

```
6d 65 74 61 00 00 01 b2  {"track_id":<long>,"quality":"Original",...}      meta, 0x1b2 bytes of UTF-8 JSON
64 61 74 61 00 10 00 00  66 4c 61 43 ...                                    data, 1 MiB of the file ("fLaC")
...
64 61 74 61 00 03 2a 10  ...                                                last data, the rest of the file
65 6e 64 20 00 00 00 00                                                     end
```

- Data payloads concatenated in order are the output file. Packet boundaries carry no meaning: Original reads the file in 1048576-byte slices (the last one shorter; an empty file gives one 0-length `data`); the encoders' write callbacks are queued and coalesced up to 1048576 bytes per packet (a single write larger than that would go out alone) [core].
- Each `GetPacket` result is written as one HTTP buffer, but do not rely on chunk and packet boundaries matching; parse the byte stream.
- A stream that ends without `end ` (connection reset, `IsAbort`) is incomplete; discard the temp file. Errors found before the first packet are plain HTTP errors instead.
- `GenerateSeekPacket` (a `data` packet whose payload starts with an 8-byte big-endian offset) exists but has no caller; a client may treat it as unused [core].

`meta` JSON (`JDictionary.ToString()`, keys in this insertion order; parse it as JSON, whitespace is not specified) [core]:

| Key | Original | Flac | Opus |
|---|---|---|---|
| `track_id` | numeric tiny sooid (long), not `"50:9:n"` | same | same |
| `quality` | `"Original"` | `"CD"` | `"LossyHigh"` / `"Lossy"` |
| `mime_type` | by extension: `.mp3` `audio/mp3`, `.dsf` `audio/dsf`, `.dff` `audio/dff`, `.m4a`/`.alac` `audio/m4a`, `.flac` `audio/flac`, `.wav`/`.w64` `audio/wav`, `.aiff`/`.aif` `audio/aiff`, anything else `null` | `"audio/ogg"` | `"audio/opus"` |
| `file_extension` | the source extension, lowercase, with the dot (`".flac"`), or `null` | `".ogg"` | `".opus"` |
| `track_format` | the source format (below) | `{"format":"Flac","quality":"lossless","bit_rate":0,"sample_rate":44100\|48000,"bits_per_sample":<stream bits>,"channels":2,"mqa_original_sample_rate":0,"is_dts":false}` | `{"format":"Opus","quality":"low","bit_rate":256000\|96000,"sample_rate":48000,"bits_per_sample":24,"channels":2,"mqa_original_sample_rate":0,"is_dts":false}` |
| `track_format_original` | the source format | the source format | the source format |
| `signal_path` | absent | `[<source element>, <TranscodeStream steps>..., {"type":"encoding","quality":"lossless","description":"FLAC 44.1kHz 16bit 2ch"}]` | `[<source element>, ..., {"type":"encoding","quality":"low","description":"Opus 48kHz 2ch 256kbps"}]` |

Source format: `{"format":<FileFormat name, e.g. "Flac","Alac","Mp3","Dsf", or "Unknown">,"quality":"lossless"|"low","bitrate":<int|null>,"sample_rate","bits_per_sample","channels","mqa_original_sample_rate","is_dts"}`. Source element = the same plus `"type":"source"` and `"content_source":"Local"`. Note `bitrate` in the source format but `bit_rate` in the transcoded `track_format`. The FLAC description uses `44.1` or `48` and the stream's bit depth; the Opus one `256`/`96` kbps.

Payload content:

| Packer | Payload |
|---|---|
| Original | the library file, byte for byte from offset 0 (FLAC, ALAC/AAC in MP4, MP3, WAV/W64, AIFF, DSF, DFF, ...) |
| Flac | one continuous **Ogg FLAC** stream from libFLAC `FLAC__stream_encoder_init_ogg_stream` with no read, seek, tell or metadata callbacks; compression level 6; channels and rate from the transcode stream (rate must be 44100 or 48000, else 500); bits = the transcode stream's (16 requested with `enforceBitsPerSample: false`, so a 24-bit source may stay 24 [core], unverified); input fed 4096 frames at a time, samples unpacked to 32-bit and shifted right by `32 - bits`. [inf, libFLAC behaviour] without a seek callback libFLAC cannot rewrite STREAMINFO at the end, so its `total_samples` is 0 and its MD5 is zero: take the length from `TrackLite.lengthSeconds` or the last Ogg granule, never from STREAMINFO |
| Opus | one continuous **Ogg Opus** stream from libopusenc `ope_encoder_create_callbacks(rate 48000, channels = transcode stream, family 0)` with empty comments, `ope_encoder_music_setup(enc, 256000 or 96000)` (a Roon addition, not in upstream libopusenc), 2880-frame (60 ms) float writes (24-bit input scaled by `1/2147483647`), `ope_encoder_drain` at the end. Standard RFC 7845 framing: OpusHead (with pre-skip), OpusTags, audio pages; decode with libopusfile / Media3 Opus |

Unlike streaming (6.3), a transcoded download is one stream, not 10 s segments.

### 16.4 What ARC does with a download [app]

Downloadable objects are **albums and playlists** (`DownloadableEntity.objectType` `album` | `playlist`); tracks are downloaded as members of one (shared tracks once, `TrackDownloadEntity.referencedBy`). Downloads run in their own isolate (`DownloadManagerIsolate`; messages `download_item, download_all, cancel_download_of_tracks, set_user_pause, change_quality, remove_downloaded_items, free_disk_space, ...`).

Per item, in this order:

1. Create `DownloadableEntity {objectId, objectType, requestedAt, requestedTrackIds, status, desiredDownloadQualityLevel, requestContext ("manual"|"smart"), completedAt}`.
2. Cache for offline: the album's cover image (`cache_album_image`; `BackgroundImageCachingRecord {url, key, fileExtension, eTag, filePath, validTill}`) and the album page itself: `POST /pages/album {albumId, profileId, browseSettings}`, every multipart fragment kept as `CachedMultipartPage {key, fragments, headers, rebuildGeneration}` (`cache_details_page`). Downloaded albums' pages are refreshed later ("Refreshed page cache for downloaded album").
3. `GET /download/<album|playlist>/<id>/info?quality=<q>` for the track list and size estimates.
4. Per track: playback info (16.2 step 1), media URI (step 2), ETDP into a temp file, rename to the final name on `end `.
5. When every track of the item is complete: a `downloadCompleted` mutation is queued and sent with the next `/sync` (sync cause `download`); completion mutations that were never sent are resent at start ("Unsent download completion mutations are being resent").
   Both clients keep the mutation queue and the `/sync` token per Core: a mutation carries that Core's ids and profile, so it only ever goes to the Core it was made for, and a queue made before this (one file or one list for all) goes to the first Core connected after the update. [impl]
6. Failures: `TrackDownloadResult {success, retriableError, permanentError}`, retried up to `maxRetries`, then the item shows as failed ("Retry failed downloads", "Remove failed downloads").

Stored per track (`TrackDownloadEntity`): `trackId, referencedBy, filePath, fileSize, downloadedSize, status (pending, waitingToConvert, enqueued, inProgress, completed), playbackInfo (16.2), contentType (meta mime_type), originalContentType, requestedAt, completedAt, quality, and the delivered format from meta track_format: format, sampleRate, bitsPerSample, bitRate, channels, mqaOsr`.

Files: default root `<getApplicationDocumentsDirectory()>/media`, or a removable volume on Android (`MediaStorage`, Settings "Download location"); file names pass `safeFileName` (characters matching `[:*?"<>|\\]` become `_`); temp files are `temp-<name>`; moves between volumes use `.worker .tmp .old .new .moving .removing .discard .trash` state names. **[impl]** our clients: `<data dir>/downloads/<trackId with ":" -> "_"><meta file_extension>`, temp `<same>.part`, written from offset 0 on every attempt.

Downloads are tied to one Core and one Roon user: before connecting to a different Core or user, ARC writes `persisted_downloads.json {mediaDir, downloadableEntities, trackDownloadEntities}` and `persisted_downloads_metadata {serverId, userId, smartDownloadsSettings, downloadSettings}`, then removes the downloads; logging in to the same Core and user again restores them ("Log in again to restore your ARC settings and any downloads").

Not downloaded: lyrics (nothing in the download code reads `/tracks/<id>/lyrics` or `/lrc`), credits beyond what the cached album page holds, artist pages [app, by absence].

### 16.5 Mutations [core] `MobileSyncManager` `SyncDownloadCompletedMutation`, `SyncDownloadRemovedMutation`; [app] `DownloadableRemovalReason`

```json
{ "mutationType": "downloadCompleted", "timestamp": "<ISO 8601>", "profileId": "<guid>",
  "item": {"objectType": "album", "objectId": "47:9:903422"},
  "downloadMode": "manual", "downloadQuality": "lossyHigh", "downloadSizeBytes": 412734211 }

{ "mutationType": "downloadRemoved", "timestamp": "<ISO 8601>", "profileId": "<guid>",
  "item": {"objectType": "album", "objectId": "47:9:903422"},
  "downloadMode": "smart", "removalReason": "content_rotation" }
```

| Field | Values | Source |
|---|---|---|
| `item.objectType` | `album`, `playlist` | [app] |
| `downloadMode` | `manual`, `smart` (`DownloadableRequestContextType`) | [app] |
| `downloadQuality` | `original`, `cd`, `lossyHigh`, `lossy` | [inf] (the `DownloadQualityLevel` names; the Core stores it verbatim and only `ParseQuality`s the smart request) |
| `downloadSizeBytes` | bytes on disk for the item | [app] log "size" |
| `removalReason` | `manual`, `content_rotation`, `storage_budget_reduction`, `cancel_pending_smart_download`, `download_location_change` | [app] |

Core handling: both mutations need a sync token whose client state the Core still has; without it they are skipped with a warning (no error). `downloadCompleted` stores `{objectId, objectType, timestamp, profileId, downloadMode, downloadQuality, downloadSizeBytes}` in that token's `DownloadsById`; `downloadRemoved` deletes it, and with `removalReason: "manual"` also adds the id to `userRemovedDownloadIds`, which Smart Downloads never picks again for that client. The Core keeps no files and sends nothing back for these. [core]

### 16.6 Settings and UI rules

| Item | Rule | Source |
|---|---|---|
| Download on Wi-Fi only | `DownloadsPreferences.wifiOnly`, default **true**. Off Wi-Fi the manager state is `noWifiConnectivity`; a manual download then asks "You're not on WiFi" / "Downloading this album will use <size> of mobile data" with "Download anyway" | [app] defaults; dialog flow [inf] from strings |
| Download quality | `DownloadsPreferences.downloadQuality`, default **`lossyHigh`** ("Balanced"). Options and labels as streaming: Original Format `original`, CD Quality `cd`, Balanced `lossyHigh`, Bandwidth Optimized `lossy`. Changing it sends `change_quality` to the download isolate; tracks then show `waitingToConvert` / `conversion*` states (re-download at the new quality) | [app]; conversion meaning [inf] |
| Storage line | "Internal Storage \| Used · x \| Roon · y \| Free · z": Roon = size of ARC's downloads, Free = free bytes of the download volume, Used = total minus free minus Roon | [app] labels; arithmetic [inf] |
| Remove all downloads from device | confirm "Delete all downloads"; cancels the queue, deletes every file and the cached pages/covers of removed albums, sends `downloadRemoved` per item | [app]; `removalReason` value for this path [inf] `manual` |
| Out of storage | buffer = bit `roonmobile.download_manager.out_of_storage_threshold` in MiB, default 5120 (5 GiB); state `outOfStorage`, "Downloads stopped, insufficient space"; "You have less than 10% of your available storage remaining." | [app] |
| Thermal | bit `roonmobile.downloads.max_acceptable_thermal_state`; state `overheating` pauses | [app] |
| Manager states | `operational, active, paused, outOfStorage, noConnectivity, noWifiConnectivity, overheating` | [app] |
| Downloads page | buttons "Find music to download", "Set up Smart Downloads"; tabs Your Downloads / Smart Downloads / Queued Downloads (`DownloadBrowserTypeFilter allDownloads, manualDownloads, smartDownloads, queuedDownloads`); sort "Date downloaded"; queued = items not completed ("Remove queued downloads?") | [app] |
| Per-item status icon | `none, downloadQueued, downloadPaused, downloadInProgress, manualDownloadNotStarted, waitingToConvertOrConversionEnqueued, failed, smartDownloadComplete, manualDownloadComplete` | [app] `_DownloadStatusIndicatorType` |
| Smart item kept | "Keep in downloads" turns a smart download into a manual one (`roonmobile.smart_downloads.item_saved`) | [app]; wire effect [inf]: a new `downloadCompleted` with `downloadMode: "manual"` |

Offline playback of a download: the player short-circuits to the file when the track's entity is `completed` (`completeDownloaded`), with the stored playback info for leveling and the stored format for the signal path; covers come from the image cache and album pages from `CachedMultipartPage` [app]. A transcoded file is Ogg FLAC or Ogg Opus (16.3) and an Original file is whatever the library holds, so the offline decoder needs FLAC, Ogg FLAC, Opus, MP3, AAC/ALAC in MP4 (ALAC per section 15), WAV/AIFF and DSF/DFF.

### 16.7 Open points

1. `downloadQuality` string in `downloadCompleted` (assumed the wire quality name).
2. `removalReason` sent by "Remove all downloads from device" (assumed `manual`).
3. Whether the FLAC download of a 24-bit hi-res source stays 24-bit (`enforceBitsPerSample: false`).
4. Exact STREAMINFO content of the Ogg FLAC download (assumed `total_samples` 0).
5. What ARC does for a manual download while off Wi-Fi with "Wi-Fi only" on (queue and wait, or ask).
6. How a quality change re-fetches existing downloads (`waitingToConvert`).

## 17. Smart Downloads (2026-12-11, from code study, not captured)

The Core picks what to download; the app decides when to ask and how many bytes it may use. Quality = the Download quality setting (16.6); there is no separate Smart Downloads quality (the QUALITY row of the setup page shows and edits the same setting) [app] `SmartDownloadController._requestSmartDownloadsInfoFromCore` reads `DownloadsPreferences.downloadQuality`.

### 17.1 `POST /download/smart` [core] `API_download_smart`, `MobileSyncManager.DownloadSmart`

```
request:  {"profileId":"<guid>","token":"<current /sync token>","downloadQuality":"lossyHigh","availableStorageBytes":<long, may be negative>}
reply:    {"status":null,"download":[{"objectType":"album","objectId":"47:9:..."},{"objectType":"playlist","objectId":"..."}],"remove":[...]}
          {"status":"unknownToken","download":null,"remove":null}        the token has no client state on this Core (MessagePack -> JSON)
```

Any exception = 500. `objectType` is `album` or `playlist`; album ids are tiny-sooid api ids, playlist ids sooid api ids. The token must be one the Core has state for (send `/sync` first); on `unknownToken` run a `/sync` and retry. [core]

### 17.2 Selection [core] `ScoreAlbumsForDownloadSmart`, `ScorePlaylistsForDownloadSmart`

Every candidate gets one score = base + bonus. The Core first builds seven candidate lists, then scores them; an object keeps the first score it gets. Albums:

| Built | Scored | Category | Candidates | Base |
|---|---|---|---|---|
| 1 | 4 | `recently_added` | albums imported in the last 90 days, newest import first, first 20 good ones | 1.6 |
| 2 | 4 | `recently_played` | albums of the profile's recents of type `play` or `radio`, newest first, first 20 good ones (scored interleaved with `recently_added`: added[0], played[0], added[1], ...) | 1.6 |
| 3 | 6 | `favorite` | favorite albums | 1.2 |
| 4 | 5 | `very_played` | albums where every track has a play count >= 3 (see the quirk below) | 1.0 |
| 5 | 2 | `listen_later_track_album` | albums with any track in Listen Later | 2.0001 |
| 6 | 3 | `listen_later_artist_album` | albums whose main performer is in Listen Later | 1.8 |
| 7 | 1 | `listen_later_album` | albums in Listen Later | 2.2 |
| - | 7 | `other` | every library album that is good when the final loop reaches it | 0.6 |
| - | 7 | `undesirable` | every other download-supported, non-duplicate album without a score yet | 0.2 |

"Good" (`IsGoodDownload`), checked in this order: not a duplicate (`DuplicateOf == null`); no album with the same artist sort key and title sort key was checked before (each check records that pair); not in this client's `userRemovedDownloadIds`; download-supported and not banned by the profile.

Recording that pair is a side effect that happens on the first check of an album (whatever the later checks say), so **an album can pass `IsGoodDownload` only once**, at the first list that evaluates it, and any later album with the same artist and title never passes. Consequences, all [core]:
- each album sits in at most one list, the first one in build order (1-7) that evaluates it; so a Listen Later album that was also recently added scores 1.6, not 2.2;
- list 2 evaluates every recent (it checks the whole list before taking 20), so recently played albums beyond the first 20 fall to `undesirable` (0.2) instead of `other`;
- list 4 runs the good check on the album once per track, so only single-track albums (not evaluated before) can be `very_played`;
- the final loop reaches only albums no list evaluated as `other`; everything else download-supported without a score becomes `undesirable`.

Album bonus, capped at 0.1999: +0.2 favorite album; +0.1 a favorite main performer; + min(0.2, playCount * 0.02); +0.2 played in the last 30 days; + popularity * 0.2 (when known); +0.2 * (n / trackCount) where n is meant to be the Listen Later tracks but the code counts all tracks, so this term is +0.2 for every non-empty album. Net effect: every album with tracks gets exactly 0.1999, so equal bases tie and the download queue keeps scoring order for them (the sort is stable [inf, .NET behaviour]).

Playlists (scored after albums, same dictionary):

| Order | Category | Candidates | Base |
|---|---|---|---|
| 1 | `recently_modified` | up to 10 good playlists modified in the last 30 days, newest first | 1.4 |
| 2 | `most_played` | good playlists where >= 80 % of items have a play count > 0, by total play count | 0.8 |
| 3 | `other` | remaining good playlists | 0.4 |
| 4 | `all` | every other download-supported playlist | 0.0 (never downloaded: a 0 score stops the queue) |

Good playlist: not user-removed, not a smart playlist, not empty, and either every library track is download-supported or library tracks are more than 33.33 % of the items. Playlist bonus is 0.

After scoring: if this client already holds a download of an album that has a `DuplicateOf`, that original album is dropped from the candidates.

### 17.3 Planning the bytes [core] `DownloadSmart`

Constants: `AllowedBytesPerSmartDownloadRequest` 1048576000 (1000 MiB per answer), `AllowedRotationBytesPerDay` 104857600 (100 MiB), small-excess tolerances 52428800 (50 MiB) and 104857600 (100 MiB), minimum age before removal 24 h, before rotation 48 h. Sizes are `GetEstimatedDownloadSizeBytes(item, downloadQuality)` (transcode estimate or real file size, 16.1). Items with size 0 are skipped.

- Download queue: candidates by score, highest first, minus ids this client already has.
- Remove queue: this client's downloads with `downloadMode == "smart"`, lowest score first (unscored = 0).

1. `availableStorageBytes < 0` (over budget): while still negative and the remove queue is not empty: stop if the excess is under 50 MiB; stop if it is under 100 MiB and the next item is younger than 24 h; else remove it (`remove` list) and add its size back.
2. `availableStorageBytes > 0`: take download candidates while bytes remain: stop at the first item larger than what is left or with score 0; stop once this answer would exceed 1000 MiB (unless it is the first item); after adding, stop when what is left is smaller than the item just added ("Close to quota").
3. Rotation, only when steps 1-2 produced nothing: if this client downloaded less than 100 MiB in the last 24 h, take the next candidates and make room by removing the lowest-scored smart downloads that are at least 48 h old (skip ids no longer in the library), until 100 MiB per 24 h is reached or nothing more can be removed.

### 17.4 The app side [app]

| Item | Value |
|---|---|
| Enabled | `SmartDownloadPreferences.enabled`, default false; header switch and "Enable Smart Downloads" |
| Budget | `maxTotalContentSize`, default 5368709120 (5 GiB); also kept per download location (`maxTotalContentSizeByLocation`) |
| Storage buffer | `storageBufferSizeBytes` = bit `roonmobile.download_manager.out_of_storage_threshold` MiB (default 5120) |
| Available capacity | `freeBytes(download volume) - buffer` |
| Activation rule | available capacity >= 5 GiB (`validateOperationalStorageCapacityRequirements`), i.e. free space >= buffer + 5 GiB = **10 GiB** by default; the warning text shows that sum ("You must have at least 10 GB of free space to use Smart Downloads."; `availableStorageCapacityRequirements(true)` = threshold MiB << 20 + 5 GiB) |
| `availableStorageBytes` sent | `min(maxTotalContentSize, availableCapacity) - totalDownloadsSize(smart only)` (`remainingMediaStorageCapacity`); negative means "remove" |
| Environment | requirements `wifiConnectivity`, `unpausedState`, `onlySmartDownloadsQueued` (no manual download active or queued), and `deviceCharging` or battery >= 20 % (`deviceMinBatteryCharge`, 0.2); the battery rule is only checked while the app is in the background (`AppLifecycleState.paused`) [app]; exact combination [inf] |
| Interval | an automatic request at most every 15 min (`lastUpdateTime` + 900 s); a 5 min timer is used for re-checks |
| Triggers | interval timer; after a successful `/sync` when no smart download mutation is pending ("Performing conditional Smart Downloads update request after sync"); environment becoming allowed after downloads were aborted; budget changed; download state changed while no smart downloads exist; profile change; enabling |
| Results | `SmartDownloadUpdateRequestResult {updatesReceived, noUpdatesExist, intervalNotExpired, profileNotSelected, notEnabled, prohibitedByEnvironmentRules, generalFailure, notInitialized}` |
| Applying a reply | `download` -> queue each item with request context `smart` at the download quality (skip ids already on the device); `remove` -> delete the files and send `downloadRemoved` with `removalReason` `content_rotation` (budget shrink: `storage_budget_reduction`) |
| State | `SmartDownloadState {idle, active, paused, forciblyPaused}` |
| Turn off | "Turn off Smart Downloads" removes every smart download ("Anything you've manually downloaded or kept will be preserved") |

Slider (STORAGE card) [app]: minimum 5 GiB, maximum `potentialAvailableStorageCapacity` (available capacity plus what Smart Downloads already use); the position is non-linear (a power curve with exponent 20/7) and the value is rounded by `_roundedStorageSize`. Exact mapping and rounding steps [inf].

Days of music and the fun line [app] `_SmartDownloadSettingsPageState`:

- `duration = maxTotalContentSize / bytesPerSecond[downloadQuality]`, where `bytesPerSecond` comes from `POST /download/library/estimatedsize` (16.1), cached (`DownloadSizeEstimationHelper`). The heading "<N> days of music" is `longSimpleDurationDisplayString(duration, hoursOnlyDisplayDurationLimit, roundUp)` through `S.durationOfMusic`.
- The fun line: a table of 23 tiers, each with two texts. Walk the tiers from the longest down and take the first whose duration is **strictly less** than `duration`; if none, take the first tier. Show one of its two texts chosen at random (a new pick on every rebuild).

| Tier | Texts (l10n key: English) |
|---|---|
| 1 h | `enoughMusicForADriveFromSanFranciscoToPaloAlto` 🚗 Enough music for a drive from San Francisco to Palo Alto; `enoughMusicForATrainJourneyFromLondonToOxford` 🚂 Enough music for a train journey from London to Oxford |
| 2 h | 🚂 Enough music for a train journey from Washington DC to Philadelphia; ⛵️ Enough music for a sail from Porto to the Douro valley |
| 4 h | 🧩 Enough music to complete a 1000-piece jigsaw puzzle; 🎒 Enough time for a 10 mile hike |
| 8 h | 🛩️ Enough music for a flight from Paris to Mombasa; 🛩️ Enough music for a flight from New York to London |
| 12 h | 🚂 Enough music for a train journey from Madrid to Marseille; 🛩️ Enough music for a flight from San Francisco to Tokyo |
| 16 h | 🚗 Enough music for a drive from Vancouver to San Francisco; 🚂 Enough music for a train journey from Paris to Budapest |
| 20 h | 🛩️ Enough time for the world's longest nonstop flight (New York to Singapore); 🚗 Enough for a nonstop drive from Los Angeles to Chicago |
| 24 h | 🚗 Enough music for a nonstop drive from Chicago to Phoenix; 🚗 Enough music for a nonstop drive from Berlin to Istanbul |
| 48 h | 🛩️ Enough music for a hypothetical flight around the world; 🚗 Enough music for a drive from Rio de Janeiro to Asunción |
| 72 h | 🚗 Enough music for a drive from Nordkapp to Gibraltar; 🏺 Enough music to learn the basics of pottery |
| 96 h | 🚗 Enough music for a leisurely drive from Bogotá to Lima; ⛵️ Enough music for a sail from Los Angeles to Cabo San Lucas |
| 120 h | 🚗 Enough music for a scenic drive from Scotland to Greece; 🧘🏽 Enough music to soundtrack a yoga retreat |
| 144 h | 🏡 Enough time to build an elaborate treehouse; 🚂 Enough music to travel the entire Trans-Siberian Railway |
| 168 h | ⛵️ Enough time for a sail across the Atlantic; 🚗 Enough music for a drive from Portugal to Siberia |
| 336 h | 🏖️ Enough time for a long, well deserved vacation; 🤸🏼 Enough time to learn the basics of capoeira |
| 504 h | 🎨 Enough time to get the gist of watercolor painting; 🗽 Enough time to weld a metal sculpture |
| 720 h | 📖 Enough time to write a novella; 🥶 Enough time to get lost in Alaska |
| 2160 h | 📝 Enough time to become pretty decent at forgery; ⛺️ Enough time to send your kids to summer camp |
| 4320 h | 📖 Enough time to write your first great novel; 🚂 Enough time to traverse the entire global railway system |
| 8760 h | 👟 Enough time to walk from Cape Town to Magadan, Russia; 🎤 Enough time to watch every Beatles show in Hamburg |
| 17520 h | 🚗 Enough time to drive around the Earth multiple times; 🗣️ Enough time to become fluent in a new language |
| 43800 h | 🌴 Enough time for a cork tree to mature for harvest; 👽 Enough time to fly to Mars and back |
| 87600 h | 🕰️ Enough music for a lifetime; 🛸 Enough time to space travel to Pluto |

### 17.5 Open points

1. Exact slider mapping (min, max, the 20/7 curve, rounding steps).
2. Whether the battery/charging requirement applies in the foreground.
3. Rounding of "<N> days of music" (`roundUp` is passed; the unit switch `hoursOnlyDisplayDurationLimit` value is not read).
4. Whether "Turn off Smart Downloads" sends `downloadRemoved` with `cancel_pending_smart_download` for queued items and `manual` or another reason for completed ones.

## 18. Offline mode (2026-12-11, from code study, not captured)

### 18.1 How ARC gets there [app]

| Way in | Detail |
|---|---|
| Settings, PROFILE, **Offline mode** switch | preference `ConnectionPreferences_forceOfflineMode` (persisted); the connectivity isolate gets `forcedOffline`; banner "Offline mode enabled" with "Disable offline mode to reconnect" |
| Core unreachable | lockout page "Roon Server Offline" with **Use ARC offline** (`lockout_use_offline`); banner "Offline" / "You're offline"; "ARC is offline. Go online or listen to your Downloads" |
| Android Auto / CarPlay while connecting | "Browse Offline Content while ARC connects to your server": only the Downloads root works |

[impl] our clients: one switch (persisted) plus the automatic state when every endpoint fails `/hello`; forced offline sends nothing to the Core or the cloud (no hello, no `/sync`, no `/2/arc/sync`, no OPRA).

### 18.2 What changes

| Area | Offline behaviour | Source |
|---|---|---|
| Playback | only completed downloads play (16.6); the queue skips anything else; Continue Listening offers only downloaded tracks (toast key `continueListening.offlineTracks`) | [app] |
| Library browsers | show downloaded items only: the album browser switches its "downloaded" filter on through `requireIsDownloadedWhenOffline` (separate from the user's own `requireIsDownloaded`) and filters the cached library locally | [app] |
| Focus | disabled: "Focus requires a connection to the server. You can reset focus to show all available items." | [app] string |
| Album pages | from `CachedMultipartPage` (16.4); other pages need the Core and show the offline state | [app]; which pages show what [inf] |
| Home | Daily Picks hidden ("[daily-picks] OFFLINE -> hidden"); other Core sections empty [inf] | [app] log string |
| Search | Android Auto answers `roon://notice/search-no-downloads` / searches downloads; the phone UI [inf] same | [app] |
| Images | from the image cache (`BackgroundImageCachingRecord`) | [app] |
| Lyrics | not available (never downloaded) | [app, by absence] |
| MUSE | works (local); Headphone EQ browsing needs the network ("Go online to browse the Roon Open Headphone Database"); an already chosen headphone EQ keeps working because the preset stores its bands (19.4) | [app] string; [inf] |
| Settings | Smart Downloads cannot run (no Core); "Remove all downloads" works locally | [inf] |

### 18.3 What is queued and how it is flushed

| Queue | Store | Flush |
|---|---|---|
| Core `/sync` mutations (`playHistory`, `recent`, `deleteRecent`, markers, listen later, playlists, tags, folders, `downloadCompleted`, `downloadRemoved`) | objectbox `PendingMutation` rows (fields: `profileId, timestamp, objectId, objectType, rating, name, newProfileId, focusFilterBlob, parentId, text, localizedName, playedSeconds, lengthSeconds, contextType, contextId, playedHow, downloadMode, downloadQuality, downloadSizeBytes, removalReason, extraData, mutationType, type, items, item, contentLocation, format, startedAt, endedAt, ranges`) | sent in the `mutations` array of the next `/sync` once online (sync causes `pull, pageLoad, edit, appResume, languageChange, onboarding, developer, download, other`), oldest first; rows are deleted only after a 2xx reply [app]; order [inf] insertion order |
| ARC cloud presets | objectbox `PendingCloudMutation` | `POST /2/arc/sync` (19.6) when online |
| Analytics | sqlite queue | skip (not needed) |

Rules for a client:

- Keep each mutation's own `timestamp` (the time of the action, e.g. the play time for `playHistory`), never the flush time. The Core dedups `playHistory` by `profileId|track|timestamp-second` (7.3), so a resend after a lost reply is harmless.
- Send queued mutations before asking for anything else: the Core applies mutations before computing the sync diff, so the reply already reflects them [core] (7.2).
- `downloadCompleted` / `downloadRemoved` need the sync token the Core still knows (16.5). After `reset: true` (token unknown) the Core has no download state for the client: resend `downloadCompleted` for every completed item [inf].
- Local optimistic state (favorites, Listen Later, playlist edits) stays visible offline and is reconciled by the `/sync` reply [inf].

### 18.4 Open points

1. Which Home sections and pages ARC still renders offline (from caches) and which it hides.
2. Whether ARC stops `/hello` entirely in forced offline mode.
3. Whether ARC resends download state after a `/sync` `reset`.

## 19. MUSE DSP (2026-12-11, from code study, not captured)

Everything runs on the device in ARC's native engine; the Core only supplies loudness data (`/playback/info`). The Dart side holds the settings and hands them to the engine as JSON (`DSPSettings.encodeForPlaybackEngine`, the same keys as the cloud copy in 19.6); the engine builds a pipeline per track ("planner"). Wire enum strings differ from the Dart enum names: always use the strings below [app].

### 19.1 Settings JSON, defaults and ranges [app] (`_$...ToJson`, `withDefaults`, `DSPSettingBounds`)

```json
{ "dsd":                    {"dsd_to_pcm_filter": "lowpass_30KHz", "dsd_to_pcm_gain_db": 6.0, "modulator": "5th_order_clans"},
  "sample_rate_conversion": {"mode": "for_compatibility_only", "sample_rate": 44100, "filter": "minimum_phase_precise"},
  "balance":                {"is_enabled": false, "channel_gain_db": [0.0, 0.0], "mono_mode": false},
  "headroom_management":    {"mode": "auto", "manual_gain_db": -3.0},
  "volume_leveling":        {"is_enabled": false, "mode": "auto", "default_gain_db": -5.0, "target_level_db": -14.0},
  "crossfeed":              {"is_enabled": false, "feed_level_db": 6.0, "frequency": 700.0},
  "parametric_eq":          {"is_enabled": false, "gain_db": 0.0, "bands": [
      {"type": "low_shelf",  "is_enabled": true, "frequency": 100,  "gain_db": 0.0, "q": 1.0, "slope": 6},
      {"type": "peak_dip",   "is_enabled": true, "frequency": 200,  "gain_db": 0.0, "q": 1.0, "slope": 6},
      {"type": "peak_dip",   "is_enabled": true, "frequency": 1000, "gain_db": 0.0, "q": 1.0, "slope": 6},
      {"type": "peak_dip",   "is_enabled": true, "frequency": 2000, "gain_db": 0.0, "q": 1.0, "slope": 6},
      {"type": "high_shelf", "is_enabled": true, "frequency": 6000, "gain_db": 0.0, "q": 1.0, "slope": 6} ]},
  "headphone_eq":           {"is_enabled": false, "repositoryUrl": "https://opra.roonlabs.net/", "vendor": null, "product": null, "equalizer": null} }
```

The `is_enabled` defaults of the blocks are [inf] (`withDefaults` fills only missing values; the values above for frequencies, gains, modes and the 5 default bands are read from the code: band `frequency` and `slope` are ints, `q` a double).

| Field | Wire values | Default | Range / step (UI bounds) |
|---|---|---|---|
| `dsd.dsd_to_pcm_filter` | `unfiltered`, `lowpass_24KHz`, `lowpass_30KHz`, `lowpass_50KHz` | `lowpass_30KHz` ("Recommended (30kHz Low Pass Filter)") | |
| `dsd.dsd_to_pcm_gain_db` | number | 6.0 | 0 .. 6 |
| `dsd.modulator` (PCM to DSD) | `5th_order`, `7th_order`, `5th_order_clans`, `7th_order_clans` | `5th_order_clans` ("5th order (CLANS) (default)") | |
| `sample_rate_conversion.mode` | `for_compatibility_only`, `max_pcm_rate`, `max_pcm_rate_power_of_2`, `fixed_rate` | `for_compatibility_only` | |
| `sample_rate_conversion.sample_rate` | int Hz (used by `fixed_rate`) | 44100 | the device's supported rates |
| `sample_rate_conversion.filter` | `minimum_phase_smooth`, `minimum_phase_precise`, `linear_phase_smooth`, `linear_phase_precise` | `minimum_phase_precise` ("Precise, Minimum Phase (default)") | |
| `balance.channel_gain_db` | `[left, right]` dB | `[0, 0]` | -15 .. 0, step 0.1 (attenuation only) |
| `balance.mono_mode` | bool | false | |
| `headroom_management.mode` | `off`, `auto`, `manual` | `auto` ("Automatic") | |
| `headroom_management.manual_gain_db` | dB | -3.0 | -30 .. 0, step 0.5 |
| `volume_leveling.mode` | `auto`, `track`, `album` | `auto` | |
| `volume_leveling.target_level_db` | LUFS | -14 | -25 .. -14, step 1 |
| `volume_leveling.default_gain_db` ("Volume adjustment when loudness is unknown") | dB | -5 | -15 .. -1, step 1 |
| `crossfeed.frequency` | Hz | 700 | 300 .. 2000, step 1 |
| `crossfeed.feed_level_db` | dB | 6.0 | 1 .. 15, step 0.5 |
| `parametric_eq.gain_db` (preamp) | dB | 0 | [inf] -24 .. 24 |
| band `type` | `peak_dip`, `high_shelf`, `low_shelf`, `low_pass`, `high_pass`, `band_pass`, `band_stop` | | |
| band `frequency` | int Hz | | 20 .. 22000 |
| band `gain_db` | dB | 0 | -24 .. 24 |
| band `q` | | 1.0 | 0.01 .. 10 |
| band `slope` | int, dB per octave for low/high pass | 6 | order = the value in {1..6} nearest to `slope / 6` (`ParametricEqBand.order`), so 6 .. 36 dB/oct; the drawer's (1, 6) bound is this order |

Crossfeed presets (chips, not stored; they set the two numbers) `CrossfeedPreset`: **LOW** 700 Hz / 4.5 dB, **MEDIUM** 700 Hz / 6 dB (default), **HIGH** 700 Hz / 9 dB.

Device settings, per output device (`DeviceSettings`, keyed by `audioOutputDeviceId`, sent to the engine as `"device"`): `{"max_pcm_sample_rate": <int|null>, "max_dsd_sample_rate": <int|null>, "mqa": {"mqa_capabilities": "none"|"full_decoder"|"renderer", "enable_mqa_decoder": <bool>}, "dsd_playback_strategy": "convert_to_pcm"|"dop"|"dcs"|"native"}`. Defaults (`withDefaults`): max rates = the highest PCM / DSD rate the device reports, MQA `none` with the decoder on, strategy **`convert_to_pcm`**. Settings, PLAYBACK, "DSD Playback Strategy" edits it; DoP is shown as "DSD over PCM v1.0 (DoP)". The engine's RAAT config separately carries `dsd_mode: "dop"`.

### 19.2 Signal chain, in order [app]

The order below is the order of the planner's "inserting ..." steps. Steps are inserted only when needed ("needs dsp capable pipeline"); with nothing enabled and no conversion the path is bit-perfect.

| # | Step | Inserted when | Signal path element `type` |
|---|---|---|---|
| 1 | Decode | always (MQA first unfold if the source is MQA and the device allows core decoding) | `source` |
| 2 | Convert to 64-bit float | any DSP step below is needed ("If DSP features like volume leveling ... the stream is converted to 64bit floating point") | `upgrade_bit_depth` ("Bit depth conversion 24bit to 64bit Float") |
| 3 | DSD to PCM | source is DSD and the strategy or any DSP needs PCM | `dsd_to_pcm` |
| 4 | Channel mixdown | source has more than 2 channels (to stereo), or mono mode is on (to mono) | `channel_mixing` / `channel_mapping` |
| 5 | Sample rate conversion | per `sample_rate_conversion.mode` (19.3.7) | `pcm_sample_rate_conversion` |
| 6 | Headroom | `headroom_management.mode` != `off` and the computed gain != 0 | `headroom_management` / `headroom_gain` |
| 7 | Volume leveling | `volume_leveling.is_enabled` | `volume_leveling` |
| 8 | Crossfeed | `crossfeed.is_enabled` and the pipeline is not mono ("crossfeed disabled due to monoaural pipeline") | `crossfeed` |
| 9 | Parametric EQ | `parametric_eq.is_enabled` | `parametric_eq` |
| 10 | Headphone EQ | `headphone_eq.is_enabled` and an equalizer is chosen | `headphone_eq` |
| 11 | Balance | `balance.is_enabled` (gains or mono) | `balance` |
| 12 | PCM to DSD (sigma-delta) | output is DSD (native/DoP) and the source was converted to PCM | `pcm_to_dsd` |
| 13 | Output format | repack (`repacking to %d bits`) or truncate with dither (`truncating to %d bits`, `roon_dsp_truncate_dither`) to the device format; DoP wrapping | `truncate` / `dither` / `dsd_encapsulate`; last element `output` |

Placement of steps 2 and 4 relative to 3 and 5 is [inf] (their planner strings are checks, not insertions); 6 to 12 are in planner order.

### 19.3 The blocks

**19.3.1 Bit depth to 64-bit float.** Integer PCM `s` of `b` bits becomes `s / 2^(b-1)` as double [inf, standard]; all DSP runs in double (`roon_dsp_gain64`, `roon_dsp_channel_gain64`).

**19.3.2 Parametric EQ** (and the band maths shared with Headphone EQ). Each enabled band is one biquad (shelves, peak, band pass/stop) or a Butterworth cascade of order N (low/high pass), applied in band order, then the preamp `gain_db`. Filter formulas: ARC's UI curve (the IIR filter model) uses the RBJ Audio EQ Cookbook at a fixed 44100 Hz; confirmed in the app for `peak_dip` and `low_shelf` [app]: with `A = 10^(gain/40)`, `w0 = 2*pi*f/fs`, `alpha = sin(w0)/(2*Q)`:

| Type | b0 | b1 | b2 | a0 | a1 | a2 |
|---|---|---|---|---|---|---|
| `peak_dip` | 1 + alpha*A | -2 cos w0 | 1 - alpha*A | 1 + alpha/A | -2 cos w0 | 1 - alpha/A |
| `low_shelf` | A((A+1) - (A-1)cos w0 + 2 sqrt(A) alpha) | 2A((A-1) - (A+1)cos w0) | A((A+1) - (A-1)cos w0 - 2 sqrt(A) alpha) | (A+1) + (A-1)cos w0 + 2 sqrt(A) alpha | -2((A-1) + (A+1)cos w0) | (A+1) + (A-1)cos w0 - 2 sqrt(A) alpha |
| `high_shelf` | A((A+1) + (A-1)cos w0 + 2 sqrt(A) alpha) | -2A((A-1) + (A+1)cos w0) | A((A+1) + (A-1)cos w0 - 2 sqrt(A) alpha) | (A+1) - (A-1)cos w0 + 2 sqrt(A) alpha | 2((A-1) - (A+1)cos w0) | (A+1) - (A-1)cos w0 - 2 sqrt(A) alpha |
| `band_pass` | alpha | 0 | -alpha | 1 + alpha | -2 cos w0 | 1 - alpha |
| `band_stop` | 1 | -2 cos w0 | 1 | 1 + alpha | -2 cos w0 | 1 - alpha |
| `low_pass` / `high_pass` | Butterworth of order N = round(`slope`/6) in 1..6 (`butterworthLowPass/HighPass`: second-order sections, plus one first-order section when N is odd) | | | | | |

All coefficients are divided by a0. Shelves use Q (not the cookbook's S). The `high_shelf`, `band_pass`, `band_stop` and Butterworth rows are the cookbook forms the function names point to [inf]; the engine's own design is not known [inf]: implement these formulas at the stream's real sample rate.

**19.3.3 Headphone EQ (OPRA).** Same band model; the chosen OPRA equalizer (19.5) becomes parametric settings: `gain_db` = `parameters.gain_db` (preamp), each OPRA band -> one band with the same `type` string, `frequency` truncated to int, `gain_db`, `q`, `slope` [app] `ParametricEqSettings.fromEqualizerParameters`, `ParametricEqBand.fromEqualizerBand`. The settings store `{"is_enabled", "repositoryUrl", "vendor", "product", "equalizer"}` where `vendor`/`product`/`equalizer` are the OPRA objects (19.5), so the EQ works offline. UI: graph -24..+24 dB, 20 Hz..16 kHz (arc-ux.md); "There's an updated version of this preset" when the database entry changed [app] string.

**19.3.4 Crossfeed.** The engine links **libbs2b** ("Bauer stereo-to-binaural", `bs2b_*` symbols) [app]; `frequency` = bs2b `fcut`, `feed_level_db * 10` = bs2b `feed` (the UI ranges are exactly bs2b's `BS2B_MINFCUT..MAXFCUT` 300..2000 and `MINFEED..MAXFEED` 1..15 dB). LOW = bs2b's default level (700 Hz, 4.5 dB), MEDIUM = Chu Moy (700, 6.0). Algorithm (libbs2b 3.1.0 `init`/`cross_feed`; checked numerically against the system `libbs2b.so.0`, max deviation 3e-17), per sample rate `fs`:

```
GB_lo = feed * -5/6 - 3        G_lo = 10^(GB_lo/20)
GB_hi = feed / 6 - 3           G_hi = 1 - 10^(GB_hi/20)
Fc_hi = fcut * 2^((GB_lo - 20*log10(G_hi)) / 12)
x = exp(-2*pi*fcut/fs):  b1_lo = x;  a0_lo = G_lo*(1 - x)
x = exp(-2*pi*Fc_hi/fs): b1_hi = x;  a0_hi = 1 - G_hi*(1 - x);  a1_hi = -x
gain = 1 / (1 - G_hi + G_lo)
per channel c:  lo[c] = a0_lo*in[c] + b1_lo*lo[c]
                hi[c] = a0_hi*in[c] + a1_hi*prev_in[c] + b1_hi*hi[c];  prev_in[c] = in[c]
out[L] = (hi[L] + lo[R]) * gain;   out[R] = (hi[R] + lo[L]) * gain
```

Linux: link the system libbs2b; Android: build libbs2b (MIT) with the NDK. [impl]

**19.3.5 Volume leveling.** Loudness data comes only from the Core's `/playback/info` reply (6.2; ARC's `PlaybackInfo` model); ARC's TrackLite model has no gain or loudness field (only albums carry `loudnessRange`, a display value, 20.2): `trackGainDb`, `trackPeakDb`, `albumGainDb`, `albumPeakDb` (gains relative to -23 LUFS; TIDAL: ReplayGain - 5), stored with downloads for offline use. Engine formula [app]:

```
G   = chosen gain (track or album, below)
g   = G + target_level_db + 23                      (target -14 -> G + 9)
if g > 0 and g > -peak:  g = -peak                  (a boost never lifts the peak above 0 dBFS)
unknown loudness (no gain data): g = default_gain_db [inf, by the setting's name; the code path not traced]
```

Mode: `track` uses the track pair, `album` the album pair (falling back to the track pair when the album values are missing), `auto` [inf] uses the album pair when consecutive tracks play from the same album in album order and the track pair otherwise (Roon's documented Auto). The signal path shows the applied `g` ("Volume leveling -8.9dB").

**19.3.6 Balance.** Attenuation only: `out[L] *= 10^(channel_gain_db[0]/20)`, `out[R] *= 10^(channel_gain_db[1]/20)`. Mono mode first mixes to one channel ("needed for mixdown from %d channels to mono") and plays it on both outputs; [inf] the mix is the mean of the channels. Crossfeed is skipped in mono.

**19.3.7 Sample rate conversion.** Polyphase resampler (`roon_polyphase_*`, "polyphase resampler filter: %s"); the four filters are tables inside the encrypted `Roon.Audio.resource` asset, so their coefficients are **not determined** [app]. Modes, from the planner log strings:

| Mode | Target rate |
|---|---|
| `for_compatibility_only` | the source rate if the device supports it, else the nearest supported rate (same family preferred) [inf for "nearest"] |
| `max_pcm_rate` | the device's highest PCM rate (`max_pcm_sample_rate`); if impossible, falls back to compatibility mode |
| `max_pcm_rate_power_of_2` | the highest supported rate that is a power-of-2 multiple of the source rate (44.1 k family or 48 k family); else compatibility mode |
| `fixed_rate` | `sample_rate`; else compatibility mode |

[impl] use libsoxr: `minimum_phase_*` -> `SOXR_MINIMUM_PHASE`, `linear_phase_*` -> `SOXR_LINEAR_PHASE`, `*_precise` -> `SOXR_VHQ`, `*_smooth` -> `SOXR_HQ`; how close this is to Roon's filters is unknown.

**19.3.8 DSD.** DSD to PCM: decimating low-pass filter (`dsdlpf`, "dsdtopcm: filter:lp30k (default), gain:%.2fdb"), filter choice `unfiltered`/24 k/30 k/50 k, then `dsd_to_pcm_gain_db` (0..6 dB, default +6) [app] strings; filter coefficients live in the encrypted resource: **not determined**. PCM to DSD: sigma-delta modulator `roon_sdm_*`, 5th or 7th order, plain or "CLANS" (closed-loop analysis of noise-shaper stability) variants; coefficients **not determined**. DSD playback strategy (device setting): `convert_to_pcm` (default; always PCM out), `dop` (DSD over PCM v1.0: 16 DSD bits per channel in 24-bit PCM frames with the 0x05/0xFA marker, at rate/16), `dcs` (dCS DSD over PCM variant), `native` (USB DAC native DSD) [inf for dcs/native framing]. A Linux client outputs PCM (convert) unless it implements DoP itself.

**19.3.9 Headroom management.** Gain applied before the DSP steps (signal path "Headroom adjustment"; "The audio stream has been attenuated to create headroom for DSP"). [app]:

```
mode off:    no step
mode manual: attenuation = -manual_gain_db          (default 3 dB)
mode auto:   if parametric EQ or headphone EQ is enabled:
                 m = max(0, max PEQ band gain_db) + PEQ gain_db        (when PEQ is on)
                 m = max(m, max headphone band gain_db) + headphone gain_db   (when headphone EQ is on)
                 attenuation = max(3.0, max(0, m))
             else if crossfeed is enabled: attenuation = 0.5
             else: no step
```

The two EQ fields added in the `auto` formula are taken to be the two preamps [inf]. The signal path shows the attenuation as a negative gain.

**19.3.10 Output.** Repack to the device's integer format or truncate with TPDF dither [inf: dither type] (`roon_dsp_truncate_dither`, "The bit-depth of the audio stream is being reduced ... dithered"); DSD out via DoP or native.

### 19.4 Presets [app]

DSP preset (`DSPPreset`, JSON keys in `_$DSPPresetToJson` order):

```json
{ "dspPresetId": "<uuid v4>", "name": "Mock Earbuds", "icon": "earbuds",
  "modificationTime": "<string, ISO 8601 [inf]>", "version": <int>, "profileId": "<guid>",
  "dspSettings": { ...19.1 without the equalizer preset... },
  "restorePointSettings": { ...19.1, the state to go back to... } | null,
  "order": <int>, "isVirtual": false, "createdForDeviceId": "<audio output device id>" | null,
  "equalizerPreset": "<equalizerPresetId>" | null, "restorePointEqPreset": "<equalizerPresetId>" | null }
```

Equalizer preset (`EqualizerPreset`): `{"equalizerPresetId", "name", "profileId", "version", "equalizerSettings": <parametric_eq JSON>, "restorePointSettings": <same> | null}`; a DSP preset links one by id ("Save EQ preset", "Saved EQ presets"). Both are per profile.

| Rule | Detail |
|---|---|
| Icons (wire string) | `headphones`, `earbuds`, `speaker`, `smartSpeaker`, `car1`, `car2`, `usbDAC`, `genericBluetooth`, `usbDrive`, `phone`, `tablet`, `chromecast`, `airplay`, `hdmi`, `custom` |
| Icon for a new output (`getIconFor`, by `AudioOutputDeviceType`) | headphones -> `headphones`, bluetooth -> `genericBluetooth`, genericUSB -> `usbDrive`, usbDAC -> `usbDAC`, internal -> `tablet` or `phone` (by screen size), car -> `car1`, chromecast, airplay, hdmi, speaker -> same names |
| Preset for an output (`getPresetFor`) | 1) the preset last used with this output by this profile (`DSPPreferences.dspPresetByProfileAudioOutputId`); 2) a preset whose `createdForDeviceId` is this output; 3) otherwise create a **virtual** preset (`isVirtual: true`, new uuid, default settings, icon as above, `createdForDeviceId` = the output) |
| Virtual preset name | internal speaker: "Android Phone" / "Android Tablet"; Bluetooth: the device name; USB: the device name with a leading "USB-Audio -" removed; made unique with " 2", " 3" ... (`nextUniqueName`) |
| Virtual presets | not listed as saved presets until edited or saved; unused ones are removed when the output changes (`_removeUnusedVirtualPresets`) [inf: exact trigger] |
| Order | `order` int, drag to reorder on the Presets EDIT page |
| Selecting | `selectPreset` remembers it for (profile, output) and pushes the settings to the engine (event `dsp.settings.change`) |

**Output ids** (`createdForDeviceId`, the output half of `dspPresetByProfileAudioOutputId`). The id is the `deviceId` the Java side sends with `onAudioOutputDeviceChange`; Dart's `_getAudioOutputDevice` makes `AudioOutputDevice(id: deviceId, name: name ?? deviceId, type)` from it and `getPresetFor` compares it as a plain string [app].

| Output | `deviceId` (= preset id) | type string -> `AudioOutputDeviceType` | Source |
|---|---|---|---|
| Any Android route (built-in speaker, wired headset/headphones, Bluetooth A2DP/SCO/LE, USB through Android, HDMI, line, dock, ...) | `AudioDeviceInfo.getProductName().toString()` of the device a probe media `AudioTrack` is routed to (`AudioTrack.getRoutedDevice()`); Android returns `Build.MODEL` when the port has no name, so the built-in speaker is usually the phone's model (e.g. `SM-X000`) | `RouteTypes.hostAppDeviceType(type)`: 3, 4, 22, 23 `headphones`; 5, 6, 13, 14, 16, 19, 20, 21 `speaker`; 7, 8, 26, 27, 30 `bluetooth`; 9, 10, 29 `hdmi`; 11, 12 `usb` -> `genericUSB`; anything else `internal` | [app] `com.roonlabs.playbackengine.AudioOutputTracker.notifyDeviceTypeMatch` (`deviceId` := `name`), `RouteTypes` |
| Bluetooth | as above (the product name, not the address); the alias (`BluetoothDevice.getAlias()`, needs BLUETOOTH_CONNECT) travels separately as `alias` (Dart logs "audio device alias"; whether it names the virtual preset is [inf]; Loom names it so [impl]) | `bluetooth`; `btprofile` `a2dp`/`sco`/`headset` | [app] `BluetoothAudioDeviceTypeResolution` |
| Android Auto | `"Android Auto"` (name and id) while the routed device is type 25 (REMOTE_SUBMIX) and `CarConnection` reports 1 (native) or 2 (projection) | `car` | [app] `AndroidAutoDeviceTypeResolution`, `AutoConnectionDetector` (provider `content://androidx.car.app.connection`, column `CarConnectionState`, broadcast `androidx.car.app.connection.action.CAR_CONNECTION_UPDATED`) |
| USB DAC through ARC's own driver | `"%d:%d"` of vendor id and product id, **decimal** (`"4617:4269"` for 0x1209:0x10ad); [inf] this map is the output while the driver plays (`reconfigureRAAT` awaits `getUSBDeviceInfo` and passes its map to `_getAudioOutputDevice`; the branch between the two maps was not read) | `usbdac` -> `usbDAC` | [app] `USBManager.getUSBAudioDeviceInformation` |
| Cast / AirPlay | `chromecast` and `airplay` exist in the Dart type map, but the Android Java side never sends them | | [app, by absence] |
| iOS ARC (for comparison) | CoreAudio port UIDs: Bluetooth A2DP `<MAC uppercase>-tacl` (`AVAudioSessionPortDescription.UID`), USB `AppleUSBAudioEngine:<manufacturer>:<product>:<id>:<n>`, CarPlay `carplay` | | [cap] a test account's synced presets (2026-12-12); [inf] `-tacl` is Apple's UID format, absent from every Android string |

So an iPhone-made preset never matches on ARC for Android (different ids for the same device). **[impl]** Loom ARC uses ARC Android's ids, so presets made by ARC on Android match both ways, and additionally lets a Bluetooth output match a preset whose `createdForDeviceId` is `<its MAC uppercase>-tacl` (an iPhone's preset for the same headphones); an Android-made preset for the device wins over the iPhone's. The real MAC needs BLUETOOTH_CONNECT: without it Android reports `XX:XX:XX:XX:ab:cd` [inf] (AOSP frameworks/av anonymizes Bluetooth addresses in audio device descriptors for apps without it), so the app asks for it when a Bluetooth device becomes the output, as ARC does. A remembered *virtual* preset never hides a saved preset made for the output that arrived later (a cloud sync after the output was first seen) [impl].

### 19.5 OPRA (headphone EQ database) [app] package `roon_open_headphones_db_client`

| Item | Value |
|---|---|
| Base | `repositoryUrl`, default `https://opra.roonlabs.net/` |
| Database | one file, `GET <base>/database_v1.jsonl` (`RoonOpenHeadphonesDatabaseProxy.fetchDatabase`), timeout 5 s; JSON Lines, one object per line, parsed in a background isolate; cached in memory for 5 min ("OPRA database loading cache hit") |
| Images | vendor logo `<base>/<vendor.data.logo>`, product picture `<base>/<product.data.line_art_96x64_png>` (relative paths joined with one `/`, `_getFullUrl`); `line_art_svg` also exists |

Line schema (`BaseOpenHeadphonesDbObject.fromJson`: top-level `type` picks the class, top-level `id`, every other field under `data`; the `id`-from-top-level / `name`-from-`data` split is from `Vendor.fromJson`):

```json
{"type":"vendor","id":"<vendor id>","data":{"name":"Sennheiser","official_name":"Sennheiser electronic GmbH & Co. KG","blurb":"...","logo":"<path>"}}
{"type":"product","id":"<product id>","data":{"vendor_id":"<vendor id>","name":"HD 600","blurb":"...","type":"headphones","subtype":"over_the_ear","line_art_svg":"<path>","line_art_96x64_png":"<path>"}}
{"type":"eq","id":"<eq id>","data":{"product_id":"<product id>","author":"oratory1990","details":"...","link":"https://...","type":"parametric_eq",
                                   "parameters":{"gain_db":-6.5,"bands":[{"type":"low_shelf","frequency":105,"gain_db":5.5,"q":0.71},
                                                                         {"type":"peak_dip","frequency":2900,"gain_db":-2.1,"q":2.0}]}}}
```

| Field | Values |
|---|---|
| `type` | `vendor`, `product`, `eq` (Dart enum names) |
| product `type` | `headphones` (only value) |
| product `subtype` | `over_the_ear`, `on_ear`, `in_ear`, `earbuds` |
| eq `type` | `parametric_eq` (only value) |
| band `type` | `peak_dip`, `high_shelf`, `low_shelf`, `low_pass`, `high_pass`, `band_pass`, `band_stop` |
| band `frequency` | number (required); `gain_db`, `q`, `slope` optional numbers |
| optional | vendor `official_name`, `blurb`, `logo`; product `blurb`, `line_art_*`; eq `details`, `link` |

Picker ("Select headphone preset"): vendors grid (logo tiles), search "Search by model name or manufacturer" over vendor and product names, products of a vendor, then the equalizers of a product ("Preset created by <author>"; "No presets found for this headphone model"). Values in the example above are illustrative, not database content.

### 19.6 Cloud sync of presets: `POST /2/arc/sync` [app]; [cap] section 9 row 11

Host `roonservice.roonlabs.net`, path `/2/arc/sync`, ROONv1-signed like every `/2/arc/*` call (2.3; session token = `servicesEntitlement`), `Content-Type: application/json`, plain JSON (not sealed).

```
request:  {"application":"arc","token":<last token|null>,"registryPaths":["arc/*"],"mutations":[<mutation>...]}
mutation: {"type":"dspPreset.update","timestamp":"<ISO>","dspPresetId":"<id>","data":<DSPPreset JSON 19.4>}
          {"type":"dspPreset.remove","timestamp":"<ISO>","dspPresetId":"<id>","data":null}
          {"type":"equalizerPreset.update","timestamp":"<ISO>","equalizerPresetId":"<id>","data":<EqualizerPreset JSON>}
          {"type":"equalizerPreset.remove","timestamp":"<ISO>","equalizerPresetId":"<id>","data":null}
reply:    {"token":"<new token>",
           "registry":{"updated":[{"path":"arc/...","value":<any>}],"removed":["arc/..."]},
           "dspPreset":{"updated":[{"dspPresetId":"<id>","data":<DSPPreset JSON>}],"removed":["<id>"]},
           "equalizerPreset":{"updated":[{"equalizerPresetId":"<id>","data":<EqualizerPreset JSON>}],"removed":["<id>"]}}
```

| Rule | Detail |
|---|---|
| Queue | every local preset change writes a `PendingCloudMutation {profileId, timestamp, mutationType, dspPresetId, dspPresetData, equalizerPresetId, equalizerPresetData}`; a sync runs 5 s after the last change (debounce), and as a task on start / `dspPresetsChanged` / `equalizerPresetsChanged` |
| Coalescing | pending rows are grouped by preset id (`groupListsBy`) before sending, one mutation per preset [inf: the last one wins] |
| After 2xx | delete the sent rows, apply `equalizerPreset` first, then `dspPreset` (`updated` = upsert the whole object, re-linking `equalizerPreset`/`restorePointEqPreset` ids; `removed` = delete), then store the new `token` (`CloudSyncToken`) |
| Failure | rows stay and go with the next sync |
| Conflicts | no client-side merge: the server applies the client's mutations and answers with every change since the client's token, which the client applies over its local copy, so the last write the server accepted wins [inf] |
| `registry` | `arc/*` key/values (not used by the preset UI; keep them) |
| `timestamp`, `modificationTime` format | mutation `timestamp` = `DateTime.now().toUtc().toIso8601String()` (e.g. `2026-12-11T10:00:00.123456Z`) [app] `PendingCloudMutation`; preset `modificationTime` is parsed as a string (`_$DSPPresetFromJson`) [app], ISO 8601 by analogy [inf] |

### 19.7 Signal path sheet [app] (strings from its l10n)

Opened from the quality pill while playing. Title = overall quality name, subtitle "Click on any stage of the path to learn more"; one row per engine `signal_path` element, each with a quality star; tapping a row shows its description:

| Element `type` | Row title | Description (l10n) |
|---|---|---|
| `source` | format line, e.g. "FLAC 48 kHz 24bit 2ch" | "Describes the file or streaming format, sample rate, bit-depth, and channel count of the source media." |
| (stream) | "Streaming to ARC" / "MUSE Precision Audio Control" | "Media is being transcoded/encoded according to your streaming quality settings." when transcoded |
| `upgrade_bit_depth` | "Bit depth conversion" ("24bit to 64bit Float") | "If DSP features like volume leveling, crossfade, sample conversion, and others are enabled, the stream is converted to 64bit floating point for the highest processing quality." |
| `dsd_to_pcm` | "DSD to PCM conversion" | "Audio is being converted from DSD to PCM." |
| `pcm_sample_rate_conversion` | "Sample rate conversion" | up/down-sampling texts |
| `headroom_management`/`headroom_gain` | "Headroom adjustment" | "The audio stream has been attenuated to create headroom for DSP" |
| `volume_leveling` | "Volume leveling" ("-8.9dB") | "Volume leveling uses R128 data to adjust track volume, ..." |
| `crossfeed` | "Crossfeed" | "Crossfeed is being applied to enhance headphone listening." |
| `parametric_eq` / `headphone_eq` | "Equalizer" / "Headphone EQ" | "Equalization is being applied to the audio stream." |
| `balance` | "Balance" | |
| `channel_mixing` | | "The audio is being downmixed to a single channel." / mono to stereo text |
| `pcm_to_dsd` | | "Multi-bit audio is being modulated into a 1-bit DSD stream." |
| `dsd_encapsulate` | "DSD over PCM v1.0 (DoP)" | "DSD content is being encapsulated losslessly within a PCM stream ..." |
| `truncate` / `dither` | "Bit depth conversion" / "Dither" | "The bit-depth of the audio stream is being reduced before transmission ..." |
| `output` | device model, green dot | |
| unknown | | "Unknown element in the Signal path. Check to make sure your software is up to date." |

Before it encodes, the Core converts, and each step is an element of its own [core]: `upgrade_bit_depth` and `truncate` with `from_bits_per_sample`, `to_bits_per_sample` (64 = float), `pcm_sample_rate_conversion` and `dsd_to_pcm` with `from_sample_rate`, `to_sample_rate`, `channel_mixing` and `channel_mapping` with `description` ("5.1 → 2.0"), and last `encoding` with `description` ("Opus 48kHz 2ch 256kbps"). They carry no title: the client words them.

Quality tiers (pill and stars): `lossless` "Lossless", `enhanced` "Enhanced", `high` "High Quality", `low` (lossy), `clipping` "Clipping"; the overall value is the worst element [inf]. While paused the pill only shows a dot.

### 19.8 Open points

1. The `is_enabled` defaults of each block (assumed false) and the preset `version` value and time formats.
2. Exact `auto` volume leveling rule and the unknown-loudness path in the engine.
3. SRC filters, DSD-to-PCM filters, sigma-delta coefficients: inside the encrypted `Roon.Audio.resource`; not determined.
4. The engine's own EQ filter design (assumed RBJ at the stream rate like the UI curve; high shelf, band pass/stop and Butterworth not confirmed).
5. The two preamp fields in the auto headroom formula, and the no-EQ branch, which starts from a value that was not traced: "crossfeed only = 0.5 dB, else no step" assumes that value is 0.
6. Cloud sync conflict rules and whether `removed` lists are strings or objects.
7. Placement of the float conversion and mixdown relative to DSD to PCM and SRC.

## 20. Album versions, the INFO stats line, the genre page (2026-12-11, from code study, not captured)

### 20.1 VERSIONS tab: `page.album.versions` [core] album page builder; [app]

Part of `POST /pages/album` (5.4). Before the fragment the Core sends an `object.album` part for every album it lists, so the tab needs no extra `/metadata`.

```json
{ "libraryGroupVersions": [ {"albumId":"47:9:903422","version":"Deluxe","trackCount":12,"formats":["FLAC 44.1kHz 16bit"],
                              "contentSources":["Local"],"isPrimary":true,"contentLocations":[{"location":"<locationId>","path":["Music","Artist","Album"]}]} ],
  "libraryOtherVersions": [ ... "isPrimary": false ... ],
  "streamingVersions":    [ ... "contentSources":["Tidal"], "isPrimary": false ... ] }
```

| Field | Meaning |
|---|---|
| `libraryGroupVersions` | the album and its duplicates grouped with it in the library; `isPrimary` = not a duplicate (`!IsDuplicate`) |
| `libraryOtherVersions` | other library albums of the same release group; `isPrimary` always false |
| `streamingVersions` | TIDAL/Qobuz versions; `isPrimary` always false |
| `albumId` | api id of the version (open its page with it) |
| `version` | edition text or null |
| `formats` | display strings, e.g. `"FLAC 44.1kHz 16bit"` [cap] |
| `contentSources` | `MediaSource` names (`Local`, `Tidal`, `Qobuz`, ...) |
| `contentLocations` | storage locations as `ContentLocationToApi` (5.6 FolderItem `contentLocation` shape) |

UI (arc-ux.md, [app] strings): header "<n> library version(s)" with a library icon; "Currently viewing" (accent) above the version whose `albumId` is the open page; rows: cover, title, artist, source icon, download button (16), ⋯; streaming versions follow under their service; "Other versions" / "No other versions". The album's own `object.album.version` is shown next to the title when set [inf].

### 20.2 INFO tab stats line [app] `_albumInfoTableData`

The line is built from a record `{albumFormat, albumType, containsExplicitContent, isBootleg, isCompilation, isLive, isPick, isSingle, loudnessRange, originalReleaseDate, releaseDate, version}` (AlbumLite fields, 5.6) plus the page's `page.album.info.addedDate`. Example: "54 min | Album | FLAC 48 kHz 24bit | <DR icon> 4 | Added January 1, 2026".

| Item | Source | Rendering |
|---|---|---|
| length | sum of the album's tracks' `lengthSeconds` [inf] | "54 min" (`DurationDisplayFormatter`) |
| type | `AlbumLite.albumType`: wire `"Main"`, `"Single"`, `"ExtendedPlay"`, `"Soundtrack"`, `"Other"`, `"Unknown"` or null; flags `isCompilation`, `isLive`, `isBootleg` | l10n `albumTypeMain` "Main", `albumTypeSingle` "Single", `albumTypeEP` "EP", `albumTypeSoundtrack` "Soundtrack", `albumTypeOther` "Other", `compilationAlbums` "Compilation", `bootlegAlbums` "Bootleg"; ARC shows "Album" for a main album [inf: generic label for `Main`/null] |
| format | `AlbumLite.albumFormat {isMixed, format, sampleRate, bitsPerSample, channels, mqaOriginalSampleRate, lossyBitrate}` | "FLAC 48 kHz 24bit"; lossy "<codec> <kbps> kbps" [inf]; `isMixed` = several formats [inf "Mixed"] |
| dynamic range | `AlbumLite.loudnessRange` (double, from the Core's analysis; null when not analysed) | DR icon + the number rounded to an integer [inf rounding] |
| added | `page.album.info.addedDate` (`YYYYMMDD`) | "Added January 1, 2026" |
| explicit, pick | `containsExplicitContent`, `isPick` | badges [inf] |

The INFO tab continues with genre chips (`page.album.info.localizedGenres`, tap -> 20.3), the review (`page.album.reviewv2.*` / `review`), labels, catalog number, recording dates (5.6).

### 20.3 Genre page `POST /pages/genre` [core] `GenrePage`, `API_pages_genre`

Request: `{"profileId", "browseSettings", "genre": "<genre name>"}` (the English `name`, not `localizedName`). Unknown genre: `page.not_found`. Fragments, in this order (each is `Empty` when there is nothing):

| Fragment | Payload | UI section |
|---|---|---|
| `page.genre.info` | `{parent, localizedParent, name, localizedName, description, imageUri, subGenres:[BrowserGenre]}` (localized for `browseSettings.uiLanguage`) | title (+ **Start radio** = `/radio/session/new` with `type: "genreRadio"`, `objectId` = genre name [inf]), Subgenres grid |
| `page.genre.your_albums` | `{"albums":[{"albumId"}]}` (`AlbumIdToApi`); `object.album` parts first | Albums in my library (MORE) |
| `page.genre.your_artists` | `{"artists":[{"artistId"}]}` (`PerformerIdToApi`); `object.artist` parts first | Artists in my library (MORE) |
| `page.genre.new_releases_for_fans_of` | `{"albums":[{"albumId","review"}]}` | New releases for fans of <GENRE> |
| `page.genre.recommended_albums` | `{"albums":[{"albumId","review"}]}` | Recommended albums |
| `page.genre.recommended_artists` | `{"artists":[PerformerWithExtras]}` | Recommended Artists |
| `page.genre.top_composers` | `{"artists":[PerformerWithExtras]}` | top composers (classical genres) |
| `page.genre.notable_compositions` | `{"forms":[{"form","localizedForm","compositions":[{"compositionId"}]}]}` (`WorkIdToApi`); `object.composition` parts follow | notable compositions |
| `page.genre.popular_stations` | `{"stations":[Channel]}` | radio |
| `page.genre.local_stations` | `{"stations":[Channel]}` | radio |

`your_albums`/`your_artists` are the genre's sample albums and performers from the library (`Genre.SampleAlbums`, `SamplePerformers`); MORE opens the album/artist browser with focus `requireGenres:[<name>]` [inf]. `PerformerWithExtras` swaps `albumIds` and `trackIds` (5.6).

### 20.4 Open points

1. How ARC labels a `Main` album ("Album" on screen vs l10n "Main") and lossy/mixed formats.
2. Rounding of the DR value and whether ARC hides it when `loudnessRange` is null.
3. The length in the stats line (sum of tracks vs another field).
4. Genre radio `objectId` (name or another id).

## 21. Car library and Android Auto (2026-12-11, from code study, not captured)

### 21.1 `POST /browse/carlibrary/{albums,artists}` [core] `CarLibraryBrowser`, `CarLibraryChunker`; [app]

Request (sealed): `{"surface":"android_auto"|"carplay", "sort":"<sort>", "profileId":"<guid>", "browseSettings":{...}, "focusCriteria":{...}?, "offset":<int>?, "count":<int>?}`. `surface` and `sort` required (400 `surface and sort are required`), `browseSettings` required (400). Unknown sort: 400 `unknown sort '<x>'`.

| Kind | Sorts (wire) | Class |
|---|---|---|
| albums | `album_title`, `album_artist` | alpha |
| albums | `date_added`, `most_played`, `date` | top |
| albums | `random` | random |
| artists | `name` | alpha |
| artists | `most_played`, `album_count` | top |
| artists | `random` | random |

Reply: `{"threshold":<int>,"totalCount":<int>,"ids":[...]}` or `{"threshold","totalCount","chunks":[{"offset","count","label","children":[...]?}]}`; a reply with neither is an error (`CarLibraryFormatException` "reply has neither ids nor chunks"). Threshold: bit `roon.broker.core.car_library_threshold_android_auto` default 150, `..._carplay` default 499 (the app has the same defaults: `CarLibrarySurface androidAuto` 150, `carPlay` 499). Rules (`CarLibraryChunker.Plan`, `Chunk`): `random` -> up to `threshold` random ids; `top` -> the first `threshold`; `alpha` -> all ids when `totalCount <= threshold`, else chunks of at most `threshold` items each: items are bucketed by their folded sort key, a bucket that is too big is split by a longer key prefix, runs of small buckets are packed together, items with identical keys are split by year (album dates) or numbered `"<label> (1)"`, `"<label> (2)"`, non-letters go to `"#"`; a chunk's `label` is its first and last label joined by an en dash (U+2013) after their common words (`Join`, e.g. `"A–C"`), or one label when they are equal; when there are more chunks than `threshold`, chunks are grouped into parent chunks whose `children` hold them (repeated until at most `threshold` remain). With `offset`/`count` the reply is that slice (clamped) as `ids`, no chunks. Items whose sort key starts with `\n` go last. Ids are album / artist api ids; fetch objects with `/metadata`.

The app has its own copy of the chunker (same label rules) for the fallback below. Older Cores without the route: the app falls back to `POST /pages/albumbrowser` / `/pages/artistbrowser` (`version: 3`) and builds the same lists from `page.<x>browser.items.sorted.<key>` and `.items.filter` (`legacyPageOf`) [app].

### 21.2 Car Library Sort settings [app] (`CarLibraryPreferences`)

| Setting | Values (label -> wire) | Default |
|---|---|---|
| Albums | "A-Z by artist" `alphabetical` -> `album_artist`; "Recently added" `recentlyAdded` -> `date_added`; "Most played" `mostPlayed` -> `most_played` | `alphabetical` |
| Artists | "A-Z by name" `name` -> `name`; "Most played" `mostPlayed` -> `most_played` | `name` |
| Playlists | "A-Z by name" `name`, `trackCount`, `length`, `dateModified` (client-side sort of the synced playlists, `PlaylistOrdering`) | `name` |

### 21.3 The Android Auto browse tree [app] package `roon_android_auto_core`

Media ids are `roon://` URIs. Root `roon://root` has four tabs (Android Auto shows at most four):

| Node | Children | Data |
|---|---|---|
| `roon://home` | Continue Listening (`roon://continue-listening`, playable), `roon://home/recently-played`, `roon://home/listen-later`, `roon://home/new-releases`, `roon://home/roon-playlists` | `/continue_listening/select`; `/sync` recents and Listen Later; `page.home.new_releases_for_you`; `page.home.roon_editorial_playlists` |
| `roon://library` | `roon://library/albums`, `roon://library/artists`, `roon://library/playlists` | 21.1 with the 21.2 sorts (albums/artists), synced playlists (playlists); a chunked list shows chunk nodes (`chunk`, `offset`, `count` in the URI) |
| `roon://browse` | `roon://browse/genres` | `page.genrebrowser.items`; a genre opens `/pages/genre` (`page.genre.your_albums`) |
| `roon://downloads` | downloaded albums and playlists (16.4), works offline | local store |

Entity nodes: `roon://<type>/<id>` with `type` in `album`, `artist`, `composer`, `playlist`, `mix`, `roon-playlist`, `track`, `composition`, `genre` (`MediaItemType` adds `folder`); query parameters `action` (`none`, `playNow`, `playFromHere`, `addNext`, `queue`, `startRadio`, `shuffle`, `addNextFromHere`, `queueFromHere`), `from`, `index`, `row`, `q` (search), `offset`, `count`, `chunk`. Album -> `page.album.tracks` (+ `page.album.discs`); artist -> `page.artist.popular_tracks` and `page.artist.library_albums`; playlist -> `page.playlist.items`. Search (`onSearch`, voice): `POST /pages/search` sections `top_result, artists, albums, tracks, playlists, composers, compositions, genres`, or `/search/voice` (5.5) for "play X"; notices `roon://notice/search-empty`, `search-no-results`, `search-no-downloads`, `search-unavailable`. Unspecific "play music": resume, else shuffle downloads (offline) or library albums.

Item styles: `ChildrenStyle {grid, list, gridWithListActions}`, `ItemStyle {grid, list}`; icons `home, library, browse, downloads, albums, artists, playlists, genres, play, radio, shuffle`. Errors shown in the car (`AndroidAutoErrorCode`): `notAuthenticated` "Please login to use ARC", `noCore` "No Roon Server connected", `noProfile` "No profile selected", `connecting` "Connecting to your Roon Server", `offline`, `browseFailed`, `notFound`, `playbackRejected`, `searchUnavailable`, `unknown`.

[impl] Kotlin client: implement this tree in a Media3 `MediaLibraryService` with the same ids (they are our own namespace; Android Auto only needs them stable). A Linux client has no car surface; MPRIS exposes only the queue.

### 21.4 Open points

1. Whether the app's own chunker (legacy path) labels exactly like the Core's `CarLibraryChunker` (same strings seen, the rules were not compared in detail).
2. Which home rows show when offline in the car (only `roon://downloads` is known to work).

## Live checks of sections 16-21 (2026-12-11, a real Core 2.76 b1732 and the real cloud, read only)

| Item | Result |
|---|---|
| ETDP download, FLAC 48 kHz/24-bit source, `quality=cd` | 200 `roon/etdp`, 56 packets (`meta`, 54 `data`, `end `); `meta.quality` "Original", `mime_type` "audio/flac", `file_extension` ".flac", `track_format` = `track_format_original` (Flac 48000/24/2, `bitrate` null, `mqa_original_sample_rate` null). The concatenated data is the library file (decodes clean, 232.24 s). So a 48/24 FLAC needs no transcode for `cd` (16.2 packer table holds). |
| Same track, `quality=lossyHigh` | 200, 236 packets; `meta` keys `track_id, quality, mime_type, file_extension, track_format, track_format_original, signal_path`; "LossyHigh", "audio/opus", ".opus", `track_format` Opus 48000, `bit_rate` 256000, `bits_per_sample` 24; `signal_path` = source element + `{"type":"encoding","quality":"low","description":"Opus 48kHz 2ch 256kbps"}`. Payload is one Ogg Opus stream, 232.25 s, 255.9 kbps. Matches 16.3. |
| ALAC source (`50:9:1007`), `cd` and `original` | both "Original", "audio/m4a", ".m4a": ALAC is downloaded as the MP4 file, so offline ALAC playback also needs Apple's decoder (section 15). |
| FLAC packer (`ETDPDownloadFlac`) and the 24-bit open point | not exercised: none of the tracks checked was above 48 kHz or DSD. The open point stays [core]-only. |
| OPRA `GET https://opra.roonlabs.net/database_v1.jsonl` | 200, 12.6 MB, 19538 lines: 714 vendors, 6230 products, 12594 EQs. Schema as 19.5. Product `type` only `headphones`; subtypes `in_ear` 3933, `over_the_ear` 2167, `earbuds` 126, `on_ear` 4. EQ `type` only `parametric_eq`; band types in use `peak_dip`, `low_shelf`, `high_shelf`, `low_pass` (5). EQ keys `author, details, type, parameters, product_id`, `link` on 1068. Vendor keys `name`, `logo` on 199, `blurb` on 197. |
| Cloud `POST /2/arc/sync` (`token` null, no mutations) | 200 `application/json`; top keys `token, registry, dspPreset, equalizerPreset`; `dspPreset` and `equalizerPreset` carry the changes; an empty `registry`. DSP preset `data` keys: `dspPresetId, name, icon, modificationTime, version, profileId, dspSettings, restorePointSettings, order, isVirtual, createdForDeviceId, equalizerPreset, restorePointEqPreset`; EQ preset `data`: `equalizerPresetId, name, profileId, version, equalizerSettings, restorePointSettings`. **`version` = 1**; `isVirtual` false; `createdForDeviceId` a string. `dspSettings` blocks: `dsd {dsd_to_pcm_filter, dsd_to_pcm_gain_db, modulator}`, `sample_rate_conversion {mode, sample_rate, filter}`, `balance {is_enabled, channel_gain_db, mono_mode}`, `headroom_management {mode, manual_gain_db}`, `volume_leveling {is_enabled, mode, default_gain_db, target_level_db}`, `crossfeed {is_enabled, feed_level_db, frequency}`, `parametric_eq {is_enabled, gain_db, bands}`, `headphone_eq {is_enabled, repositoryUrl, vendor, product, equalizer}`; **`is_enabled` defaults false; unset values are `null`** (= the block's default). |

## 22. How arcd implements sections 16-21 (2026-12-12, [impl] choices)

Every row here is a choice our client makes where the spec leaves room; the wire shapes are the ones above.

| Area | Choice |
|---|---|
| Download store | `$XDG_DATA_HOME/arc/downloads/<coreId>-<userId>/` (`index.json` 0600, `media/<trackId with ":" -> "_"><meta file_extension>`, temp `<same>.part`, `pages/<kind>-<id>.json` with every fragment of `/pages/album` or `/pages/playlist`, `images/` with the cover at `300sq` and `600sq`). Another Core or user = another directory, so signing in again to the same one restores the downloads (16.4) without moving files. |
| Transfer | One track at a time, manual items before smart ones, each in the order asked. A failed track is tried again after 2, 4 s, then the item is failed after 3 tries; 404 on the info route, 406 or a non-`roon/etdp` reply fail it at once ("Not available for download"). A restart starts interrupted tracks from byte 0 (16.2). Progress is published at most twice a second. |
| Mutations | `downloadCompleted` once per item and quality (a quality change sends a new one); `downloadRemoved` only for items that completed, or smart items still queued (`cancel_pending_smart_download`). "Remove all downloads" and removing an item use `manual`; turning Smart Downloads off uses `storage_budget_reduction`, smart removals the Core asks for `content_rotation` (or `storage_budget_reduction` when the budget was exceeded). After a `/sync` with `reset: true` every completed item is sent again (18.3). |
| Quality change | Every item takes the new quality and is fetched again track by track; the old file plays until its replacement is complete (`waitingToConvert`). |
| Wi-Fi only | "Cellular" = NetworkManager `Metered` yes or guess-yes on the system bus (read only: `GetAll` and `PropertiesChanged`). A manual download then answers `needsConfirmation: "cellular"` with the size from the info route; the frontend asks "You're not on WiFi" and sends it again with `force` ("Download anyway"). A running transfer stops when the network turns metered (unless forced). No NetworkManager: Wi-Fi. |
| Storage | Free and total bytes from `statvfs` of the download directory; the buffer is the bit's default 5120 MiB (`downloadStorageBufferMiB` in arcd.conf). Below it the queue waits (`outOfStorage`). |
| Smart Downloads | Battery rule (charging, on AC, or at least 20 %, UPower `OnBattery` and the DisplayDevice) applies always: a daemon has no foreground. A failed request is checked again 5 min later; answers at most every 15 min (event-driven timer, only while enabled). |
| Offline | Forced (Settings switch, persisted) or automatic when every endpoint fails `/hello`, or the keypair cannot be fetched before the Core was reached; it lasts through the retries and ends only when the Core answers. Offline: Core and cloud calls answer `offline` at once (calls already waiting for the Core too), pages waiting for the Core end with `offline`, downloaded albums and playlists open from their stored page, the album browser lists downloaded albums by title, `fetchObjects` answers from what is known, a downloaded track plays from its file, anything else is skipped. Queued `/sync` mutations and preset changes go out when the Core is reachable again. |
| Listen Later bulk | "Mark all as unplayed" sends `addListenLaterItem` for each played item, "Clear all" `removeListenLaterItem` for each item (no dedicated mutation is known). |
| Streaming quality | "Automatically pick best quality" on: Original Format unless the network is metered, then Balanced. Off: the WiFi and Cellular choices (defaults Original Format / Balanced). |
| MUSE chain | Built per track in the decoder thread (64-bit float), in 19.2's order; with no block on there is no chain (bit-perfect, tested). Volume leveling replaced the old ReplayGain setting (`setReplayGain` sets the current preset's block). Headroom is applied only when another block is on. A settings change takes effect at once: the playing track restarts from where it is with the new chain. The resampler is drained at the end of each track. |
| Output device | PipeWire's default sink (the `default` metadata's `default.audio.sink` and its node), id `pipewire:<node.name>`, remembered for the next start; before the first play the placeholder `pipewire:default`, whose presets move to the real id. Icon: Bluetooth node `genericBluetooth`, USB `usbDAC`, "Headphone"/"Headset" `headphones`, HDMI `hdmi`, else `speaker`. Highest PCM rate 192 kHz unless the device settings say otherwise. |
| Output stage | The stream goes to PipeWire as 32-bit float: the last stage is "64bit Float to 32bit Float", no dither (float keeps 24-bit resolution). |
| SRC | libsoxr: `*_precise` = `SOXR_VHQ`, `*_smooth` = `SOXR_HQ`, `minimum_phase_*` / `linear_phase_*` the matching phase. "Supported rates" are 44.1 kHz to 768 kHz up to the highest rate; compatibility mode picks the source rate, else the next same-family rate (or the highest below). |
| DSD | FFmpeg decodes DSD to PCM (its own decimation); the filter choice adds a 4th-order Butterworth low pass at 24/30/50 kHz when below the rate, then the DSD to PCM gain. The modulator and DoP are stored but unused: a Linux client outputs PCM. |
| Mixdown, mono, balance | More than 2 channels: FL + 0.707 FC + 0.707 surround to each side (FFmpeg's default order). Mono = the mean of the channels, played on both outputs, each with its balance gain. |
| Quality tiers | Per ARC's stars: bit depth and output `lossless`; volume leveling, headroom, balance, mono, SRC, DSD to PCM `high`; crossfeed, equalizer, headphone EQ `enhanced`; the pill shows the worst ("High Quality" with leveling). |
| Presets | The list shows the current profile's presets (and the current virtual one). A virtual preset is named after the output. "New preset" starts from the defaults (`copyCurrent` copies the current settings). The start-up sync runs once the Core is first reachable. Values outside the drawers' bounds are clamped. |
| OPRA | `[bases] opra` (default `https://opra.roonlabs.net`), the database kept in memory for 5 min; the preset stores the vendor, product and EQ lines whole (`{type, id, data}`), so it works offline. |
| Focus | Criteria as in 5.1: histogram items, packed dates, plain integers. |
| Genre radio | `objectId` = the genre's English `name` (20.3). |
| Not built | Car Library Sort and the Android Auto tree (21): a Linux client has no car surface. Enable USB Driver: Android only. |

## 23. How the Android client implements sections 16-21 (2026-12-12, [impl] choices)

Same wire shapes as above; where section 22 (arcd) made a choice, the Android client makes the same one unless a row says otherwise.

| Area | Choice |
|---|---|
| Download store | One folder per Core and Roon user, `files/downloads/<coreId>-<userId>/` (as arcd), each with `downloads.json` (items and track files), files `<trackId ":" -> "_"><meta file_extension>`, `.part` while the ETDP stream runs, renamed on `end `; `pages/<kind>_<id>.json` with every fragment of the album/playlist page; `covers/<sha1 of the image key>.jpg` (600 px) so pages and rows show covers offline. Signing in to another Core or user shows that one's downloads and leaves the others on disk; signing in again brings them back (16.4's restore, without moving files). Offline mode lists and plays only the current one's. Signed out: nothing listed, nothing deleted. A run that started for one Core stops at the next track after a switch and never writes into the other folder; its `downloadCompleted` waits (`completionSent` false) and goes out when that Core/user is signed in again. The flat `files/downloads` of earlier versions moves into the first Core/user signed in. |
| Quality change | As arcd (section 22): every item takes the new quality and its tracks are fetched again track by track (`change_quality`); a completed item stays `completed` with `converting` (ARC's `waitingToConvert`) so it still plays and lists offline, each old file is replaced (and deleted if its extension differs) only when the new one is complete; a track that keeps failing stays at the old quality ("n tracks stayed at the previous quality", Retry). Downloads page: converting items show under Queued Downloads with "Converting to <quality>", the sync icon and progress (tracks done at the new quality plus the running track's bytes over its estimate). A new `downloadCompleted` with the new `downloadQuality` when it is done. |
| Transfer | WorkManager: one unique job, network `UNMETERED` with Wi-Fi only on, else `CONNECTED`, storage-not-low; runs as a foreground worker (dataSync notification "Downloading") so a long Original album is not cut at WorkManager's 10 min limit. "Download anyway" and a Wi-Fi switch change replace a waiting job; a running one is kept. A track restarts at byte 0 (16.2); a failed track is retried by the job (3 tries), 404/406 fail it at once. |
| Mutations | As section 22: `downloadCompleted` once per completed item; `downloadRemoved` only for completed items, or `cancel_pending_smart_download` for a smart item still queued; Remove all and removing an item `manual`; turning Smart Downloads off `storage_budget_reduction`; Core-asked removals `content_rotation`. After a `/sync` reset every completed item is sent again. |
| Smart Downloads | `availableStorageBytes` = min(budget, free - buffer) - smart bytes, as 17.4 writes it. Periodic WorkManager job every 15 min (its minimum, ARC's interval) with Wi-Fi and battery-not-low constraints; also run when enabled and on Ready. The battery rule (charging or >= 20 %) is checked in the background only (17.4). Slider: the 20/7 power curve, whole GB below 100 GB, 10 GB above. "<N> days of music": hours below 48 h, else days, rounded up. The fun line is picked once per page visit. |
| Offline | Settings PROFILE switch (persisted). `ArcSession` refuses every Core and cloud call at once (`OfflineException`), so nothing leaves the device (tested against the mock's request log). Queued `/sync` mutations are persisted (`pending-mutations.json`) with their own timestamps and go out, oldest first, at the next sync online; preset changes stay in `muse.json` until `/2/arc/sync` answers. Offline: Home is the offline notice and the downloads, the album and playlist browsers list downloaded items, downloaded albums and playlists open from their stored page, only downloaded tracks play (the queue keeps the rest out), Android Auto shows only Downloads. Going online runs `/sync`, the preset sync and the download job. |
| MUSE chain | `libarcmuse` (C++, 64-bit float) in the app's audio sink, in front of both Android's AudioTrack and the USB driver, in 19.2's order; with no block on and a format the output takes there is no chain (bit-perfect, tested). Android output: float32; USB DAC: integers at the DAC's depth for the chosen rate, TPDF dither (+-1 LSB). Settings changes apply from the next buffer: same output format = the chain is swapped in place, another format = the output is drained and set up again. Volume leveling replaced the old ReplayGain player volume; Settings PLAYBACK "Volume leveling" edits the current preset's block. Auto leveling uses the album pair while the queue plays an album's tracks in a row (a queue neighbour from the same album) [inf]. |
| SRC | libsoxr 0.1.3 vendored (LGPL-2.1, `app/src/main/cpp/soxr`, scalar engines): `*_precise` VHQ, `*_smooth` HQ, minimum/linear phase. Compatibility mode: the source rate if the output lists it, else the lowest listed rate above it in the same family, else the lowest above it in the other family, else the family's highest (never lower than needed when something higher exists). Android's output lists 44.1 to 192 kHz. |
| DSD | Own DSF and DFF extractors for Media3 (bytes MSB first, channels byte-interleaved, an even count per channel so DoP frames stay whole, padded with 0x69). DoP or dCS straight to a USB DAC that lists rate/16 at 24 bits when no DSP block is on (the DSD Playback Strategy); otherwise DSD to PCM in `libarcmuse`: a 4-term Blackman-Harris windowed-sinc FIR (1024 taps at DSD64) through byte tables, decimating to 176.4 kHz, cutoff 24/30/50 kHz or 0.40 x the PCM rate for Unfiltered, then the DSD to PCM gain; then SRC to what the output takes. The sigma-delta modulator setting is stored, unused (no PCM to DSD). |
| Crossfeed | libbs2b 3.1.0's algorithm in C++ (19.3.4), checked sample by sample against the system `libbs2b.so` (max deviation < 1e-6 through float32). |
| EQ | RBJ biquads and Butterworth cascades at the stream's rate in the engine; the page's curve uses the same formulas at 44.1 kHz, as ARC's UI does (tested equal to the engine's sections). Band `frequency` and `slope` are ints in the JSON (19.1). |
| Quality tiers | As section 22. |
| Presets | Per profile; the output decides the preset (`getPresetFor`); a virtual preset is named after the output (a Bluetooth device's alias when readable) and becomes a saved one (and syncs) when edited. Output ids are ARC Android's (19.4 "Output ids"): the USB driver's DAC decimal `vendor:product` (usbDAC), else the product name of Android's media route (API 33 `getAudioDevicesForAttributes`; before 33 the first of wired/USB headset, Bluetooth, USB audio, HDMI, then the built-in speaker; the remote submix while Android Auto is connected = `Android Auto`). A Bluetooth output also matches iPhone presets made for `<MAC>-tacl`. Ids from before this (`usb:vvvv:pppp`, `android:<kind>:<name>`, `android:internal`) move to the new id with their remembered preset, device settings and `createdForDeviceId` (a saved preset syncs with the new id). Car connection from the `androidx.car.app.connection` provider and its broadcast, Bluetooth renames from `ACTION_NAME_CHANGED`/`ACTION_ALIAS_CHANGED`, no polling. Presets EDIT reorders with Move up / Move down in the row menu. Sync 5 s after the last change, at Ready and on a profile change. |
| Focus | As section 22. Album browser only; the counts and Apply (N) come from `/focus/albumbrowser` on every change. |
| Listen Later bulk | As section 22. |
| Genre radio | `objectId` = the English `name`. |
| Car library | `/browse/carlibrary` with the CAR LIBRARY SORT settings; chunk nodes as the Core sends them; playlists sorted on the device. Media3 `MediaLibraryService` with the ids of 21.3; playing a track node plays its context from there. Artwork through a content provider (`content://codes.noa.arc.artwork/...`) that fetches through the app's pinned Core client, because the car host cannot reach the Core. Voice "play X" = the first playable search result; an empty query plays the downloads. |
| Album page | Download icon state in the top bar (local albums); ⋯ is a sheet with the four round buttons; "Ban this album" = `banned` marker; "Permanently delete from library" = the `library` marker removed, after a confirm prompt (13.5, destructive). |
