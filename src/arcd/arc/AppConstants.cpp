#include "AppConstants.h"

#include "Http.h"

#include "base/Log.h"

#include <zlib.h>

#include <algorithm>
#include <cstdlib>
#include <map>

namespace arc {

using namespace loom::base;

namespace {

// docs/arc-protocol.md 14.1: any ABI holds the same literals; arm64-v8a first.
const char *const kAbis[] = {"lib/arm64-v8a/libapp.so", "lib/x86_64/libapp.so", "lib/armeabi-v7a/libapp.so"};
constexpr long kTail = 65557;   // ZIP end record (22 bytes) + the longest possible comment

uint16_t le16(const std::string &b, size_t at) { return uint16_t(uint8_t(b[at]) | uint8_t(b[at + 1]) << 8); }
uint32_t le32(const std::string &b, size_t at) { return uint32_t(le16(b, at)) | uint32_t(le16(b, at + 2)) << 16; }

bool isHex(unsigned char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

void addUnique(std::vector<std::string> &l, const std::string &v)
{
    if (std::find(l.begin(), l.end(), v) == l.end())
        l.push_back(v);
}

// `first` to the front (the observed position, when there is one), the rest in file order.
std::vector<std::string> withFirst(const std::vector<std::string> &l, size_t first)
{
    if (first >= l.size())
        return l;
    std::vector<std::string> out = {l[first]};
    for (size_t i = 0; i < l.size(); ++i)
        if (i != first)
            out.push_back(l[i]);
    return out;
}

} // namespace

struct AppConstants::Download {
    std::string url, etag;
    uint64_t http = 0;
    long fileSize = 0;
    // libapp.so
    std::string abi;
    uint32_t method = 0, crc = 0, csize = 0, usize = 0, offset = 0;
    // streaming inflate, CRC and the hex scan
    z_stream zs {};
    bool zInit = false;
    uint32_t crcNow = 0;
    uint64_t out = 0, received = 0, lastPublished = 0;
    size_t run = 0;          // length of the current [0-9A-Fa-f] run
    bool runUpper = false;   // it has an uppercase hex digit
    std::string runText;     // its first 64 chars
    std::vector<std::string> id32, key64;

    ~Download()
    {
        if (zInit)
            inflateEnd(&zs);
    }
    void endRun()
    {
        if (!runUpper && (run == 32 || run == 64))
            addUnique(run == 32 ? id32 : key64, runText);
        run = 0;
        runUpper = false;
        runText.clear();
    }
    void scan(const unsigned char *p, size_t n)
    {
        crcNow = uint32_t(crc32(crcNow, p, uInt(n)));
        out += n;
        for (size_t i = 0; i < n; ++i) {
            const unsigned char c = p[i];
            if (!isHex(c)) {
                if (run)
                    endRun();
                continue;
            }
            ++run;
            runUpper = runUpper || (c >= 'A' && c <= 'F');
            if (run <= 64)
                runText += char(c);
        }
    }
    // false: corrupt data
    bool feed(std::string_view chunk)
    {
        received += chunk.size();
        if (method == 0) {
            scan(reinterpret_cast<const unsigned char *>(chunk.data()), chunk.size());
            return true;
        }
        zs.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(chunk.data()));
        zs.avail_in = uInt(chunk.size());
        unsigned char buf[65536];
        while (zs.avail_in > 0) {
            zs.next_out = buf;
            zs.avail_out = sizeof buf;
            const int r = inflate(&zs, Z_NO_FLUSH);
            if (r != Z_OK && r != Z_STREAM_END && r != Z_BUF_ERROR)
                return false;
            scan(buf, sizeof buf - zs.avail_out);
            if (r == Z_STREAM_END)
                break;
            if (r == Z_BUF_ERROR && zs.avail_out == sizeof buf)
                break;
        }
        return true;
    }
};

AppConstants::AppConstants(Config &config, Store &store, ipc::PropStore &props)
    : m_config(config), m_store(store), m_props(props)
{
}

AppConstants::~AppConstants()
{
    m_life.reset();
    if (m_dl && m_dl->http)
        http::Client::instance().cancel(m_dl->http);
}

void AppConstants::start()
{
    if (!m_config.constantsPath.empty()) {
        // An explicit file (constants= or $ARC_CONSTANTS) overrides everything.
        m_source = "config";
        m_state = m_config.hasConstants() ? "ready" : "error";
        m_error = m_config.hasConstants() ? std::string() : m_config.constantsError;
        return publish();
    }
    const Json &saved = jget(m_store.data(), "appConstants");
    std::string err;
    if (saved.is_object()) {
        Constants c;
        c.keyId = jstr(saved, "keyId");
        c.signKey = fromHex(jstr(saved, "signKey"));
        c.entitlementKey = fromHex(jstr(saved, "entitlementKey"));
        c.serverKeypairA = fromHex(jstr(saved, "serverKeypairA"));
        c.serverKeypairB = fromHex(jstr(saved, "serverKeypairB"));
        if (c.valid()) {
            m_config.constants = c;
            m_source = jstr(saved, "source");
            m_state = "ready";
            return publish();
        }
    }
    if (hasCandidates()) {
        m_source = "apk";
        m_state = "candidates";
        return publish();
    }
    fetch();
}

void AppConstants::registerCalls(ipc::Server &server)
{
    server.addCall("fetchConstants", [this](const Json &, ipc::Reply reply) {
        if (m_source == "config")
            return reply(false, "the app constants come from " + m_config.constantsPath);
        // Asked for: candidates the cloud refused get one more chance (the user may know Roon fixed something).
        if (Json &c = m_store["apkCandidates"]; c.is_object() && c.contains("rejected")) {
            c.erase("rejected");
            m_store.save();
        }
        fetch();
        reply(true, Json::object());
    });
    server.addCall("cancelConstants", [this](const Json &, ipc::Reply reply) {
        const bool running = m_dl != nullptr;
        cancel();
        reply(true, Json {{"cancelled", running}});
    });
    server.addCall("importConstants", [this](const Json &args, ipc::Reply reply) { importFile(jstr(args, "path"), reply); });
}

bool AppConstants::hasCandidates() const
{
    const Json &c = jget(m_store.data(), "apkCandidates");
    return !jbool(c, "rejected") && !jget(c, "id32").empty() && jget(c, "key64").size() >= 4;
}

std::vector<std::string> AppConstants::keyIdCandidates() const
{
    // keyId was the second distinct 32-char run in 1.87 and 1.88 (14.1); a hint, tried first.
    return withFirst(jstringList(jget(jget(m_store.data(), "apkCandidates"), "id32")), 1);
}

std::vector<std::string> AppConstants::keyCandidates() const
{
    // signKey was the third distinct 64-char run (14.1).
    return withFirst(jstringList(jget(jget(m_store.data(), "apkCandidates"), "key64")), 2);
}

void AppConstants::publish()
{
    Json p = {{"state", m_state}, {"source", m_source.empty() ? Json() : Json(m_source)},
              {"url", m_config.apkUrl}, {"received", m_dl ? Json(m_dl->received) : Json(0)},
              {"total", m_dl ? Json(m_dl->csize) : Json(0)}};
    if (!m_error.empty())
        p["error"] = m_error;
    m_props.set("constants", p);
    changed.emit();
}

void AppConstants::fail(const std::string &error)
{
    if (m_dl && m_dl->http)
        http::Client::instance().cancel(m_dl->http);
    m_dl.reset();
    logWarning("arcd: app constants from the APK: {}", error);
    m_error = error;   // shown; sign-in still works with what is cached, if anything
    m_state = ready() ? "ready" : hasCandidates() ? "candidates" : "error";
    publish();
}

void AppConstants::setResolving(bool on)
{
    m_state = on ? "resolving" : (ready() ? "ready" : hasCandidates() ? "candidates" : m_state);
    publish();
}

void AppConstants::resolved(const std::string &keyId, const std::string &signKey, const std::string &entitlementKey,
                            const std::string &pairA, const std::string &pairB)
{
    Constants c;
    c.keyId = keyId;
    c.signKey = fromHex(signKey);
    c.entitlementKey = fromHex(entitlementKey);
    // Which of the last two is the public and which the secret half is settled when a keypair opens
    // (Cloud::keypair tries both orders, docs/arc-protocol.md 14.2 step 3).
    c.serverKeypairA = fromHex(pairA);
    c.serverKeypairB = fromHex(pairB);
    m_config.constants = c;
    const Json &cand = jget(m_store.data(), "apkCandidates");
    m_store["appConstants"] = {{"keyId", keyId}, {"signKey", signKey}, {"entitlementKey", entitlementKey},
                               {"serverKeypairA", pairA}, {"serverKeypairB", pairB}, {"source", "apk"},
                               {"etag", jget(cand, "etag")}, {"crc", jget(cand, "crc")}};
    m_store.save();
    m_source = "apk";
    m_state = "ready";
    m_error.clear();
    logInfo("arcd: app constants identified from the APK");
    publish();
}

void AppConstants::rejected()
{
    // A file the user chose stays as it is; without candidates to try, the stored ones stay too (a 403 can have
    // other causes). The stored constants are only replaced when another pair is accepted.
    if (m_source != "apk" || !hasCandidates())
        return;
    logWarning("arcd: the Roon cloud refused the app constants; trying the APK's candidates again");
    m_config.constants = Constants();
    m_state = "candidates";
    publish();
}

void AppConstants::candidatesFailed(const std::string &why)
{
    // Marked, not dropped: the APK is fetched again only when its ETag changed (a new ARC release), so a cloud that
    // keeps refusing never turns into repeated downloads or arcv2 tries (docs/arc-protocol.md 14.3).
    logWarning("arcd: {}; checking for a new Roon ARC app", why);
    m_store["apkCandidates"]["rejected"] = true;
    m_store.save();
    m_error = why;
    // Constants that worked before come back: the refusal may not have been about them.
    const Json &saved = jget(m_store.data(), "appConstants");
    Constants c;
    c.keyId = jstr(saved, "keyId");
    c.signKey = fromHex(jstr(saved, "signKey"));
    c.entitlementKey = fromHex(jstr(saved, "entitlementKey"));
    c.serverKeypairA = fromHex(jstr(saved, "serverKeypairA"));
    c.serverKeypairB = fromHex(jstr(saved, "serverKeypairB"));
    if (c.valid()) {
        m_config.constants = c;
        m_state = "ready";
        publish();
    }
    fetch();
}

void AppConstants::importFile(const std::string &path, ipc::Reply reply)
{
    if (m_source == "config")
        return reply(false, "the app constants come from " + m_config.constantsPath);
    std::string err;
    auto c = loadConstants(path, &err);
    if (!c)
        return reply(false, err);
    cancel();
    m_config.constants = *c;
    m_store["appConstants"] = {{"keyId", c->keyId}, {"signKey", toHex(c->signKey)}, {"entitlementKey", toHex(c->entitlementKey)},
                               {"serverKeypairA", toHex(c->serverKeypairA)}, {"serverKeypairB", toHex(c->serverKeypairB)},
                               {"source", "file"}};
    m_store.save();
    m_source = "file";
    m_state = "ready";
    m_error.clear();
    publish();
    reply(true, Json::object());
}

// ---- the download ---------------------------------------------------------------------------------

namespace {
http::Request apkRequest(const Config &config, const std::string &url, const std::string &range, const std::string &etag)
{
    http::Request r;
    r.url = url;
    r.followRedirects = true;
    r.connectTimeoutMs = 15000;
    r.timeoutMs = 60000;
    r.headers.emplace_back("Range", "bytes=" + range);
    // Every part from the same APK: a changed one answers 200 with the whole file, which is refused.
    if (!etag.empty())
        r.headers.emplace_back("If-Range", etag);
    if (!config.cloudPin.empty()) {
        r.tls = http::Tls::Pin;
        r.pin = config.cloudPin;
    }
    return r;
}
} // namespace

void AppConstants::cancel()
{
    if (!m_dl)
        return;
    if (m_dl->http)
        http::Client::instance().cancel(m_dl->http);
    m_dl.reset();
    m_state = ready() ? "ready" : hasCandidates() ? "candidates" : "cancelled";
    m_error.clear();
    logInfo("arcd: APK download cancelled");
    publish();
}

void AppConstants::step(const std::string &what) { logInfo("arcd: app constants: {}", what); }

void AppConstants::fetch()
{
    if (m_dl)
        return;   // already on its way
    m_dl = std::make_unique<Download>();
    m_dl->url = m_config.apkUrl;
    m_error.clear();
    if (!ready())
        m_source = "apk";
    m_state = "downloading";
    publish();
    step("reading the ZIP directory of " + m_dl->url);
    m_dl->http = http::Client::instance().send(apkRequest(m_config, m_dl->url, "-" + std::to_string(kTail), {}),
                                               [this, g = m_life.guard()](http::Response &r) {
        if (!g || !m_dl)
            return;
        m_dl->http = 0;
        if (!r.ok())
            return fail("download: " + (r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error));
        long total = long(r.body.size());
        if (const std::string cr = r.header("content-range"); !cr.empty())
            if (const size_t slash = cr.rfind('/'); slash != std::string::npos)
                total = std::atol(cr.c_str() + slash + 1);
        m_dl->etag = r.header("etag");
        haveTail(r.body, total);
    });
}

void AppConstants::haveTail(const std::string &tail, long total)
{
    m_dl->fileSize = total;
    // Same APK as the cached candidates: nothing more to fetch.
    const Json &cand = jget(m_store.data(), "apkCandidates");
    if (!m_dl->etag.empty() && jstr(cand, "etag") == m_dl->etag) {
        if (jbool(cand, "rejected"))
            return fail("the Roon cloud does not accept the keys of the current Roon ARC app");
        if (hasCandidates()) {
            step("the APK is unchanged");
            m_dl.reset();
            m_state = ready() ? "ready" : "candidates";
            return publish();
        }
    }
    const size_t at = tail.rfind(std::string("PK\x05\x06", 4));
    if (at == std::string::npos || at + 22 > tail.size())
        return fail("not a ZIP file (no end record)");
    const uint32_t cdSize = le32(tail, at + 12), cdOff = le32(tail, at + 16);
    if (cdSize == 0xFFFFFFFF || cdOff == 0xFFFFFFFF)
        return fail("ZIP64 is not supported");
    const long tailStart = total - long(tail.size());
    if (long(cdOff) >= tailStart && long(cdOff + cdSize) <= total)
        return haveDirectory(tail.substr(size_t(long(cdOff) - tailStart), cdSize));   // already in hand
    m_dl->http = http::Client::instance().send(
        apkRequest(m_config, m_dl->url, std::to_string(cdOff) + "-" + std::to_string(cdOff + cdSize - 1), m_dl->etag),
        [this, cdSize, g = m_life.guard()](http::Response &r) {
            if (!g || !m_dl)
                return;
            m_dl->http = 0;
            if (!r.ok() || r.status != 206 || r.body.size() != cdSize)
                return fail("download of the ZIP directory: " + (r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error));
            haveDirectory(r.body);
        });
}

void AppConstants::haveDirectory(const std::string &cd)
{
    struct Entry {
        uint32_t method, crc, csize, usize, offset;
    };
    std::map<std::string, Entry> entries;
    size_t p = 0;
    while (p + 46 <= cd.size() && le32(cd, p) == 0x02014B50) {
        const uint16_t nlen = le16(cd, p + 28), xlen = le16(cd, p + 30), clen = le16(cd, p + 32);
        if (p + 46 + nlen > cd.size())
            break;
        entries[cd.substr(p + 46, nlen)] = {le16(cd, p + 10), le32(cd, p + 16), le32(cd, p + 20), le32(cd, p + 24), le32(cd, p + 42)};
        p += 46 + nlen + xlen + clen;
    }
    for (const char *abi : kAbis)
        if (auto it = entries.find(abi); it != entries.end() && m_dl->abi.empty()) {
            m_dl->abi = abi;
            m_dl->method = it->second.method;
            m_dl->crc = it->second.crc;
            m_dl->csize = it->second.csize;
            m_dl->usize = it->second.usize;
            m_dl->offset = it->second.offset;
        }
    if (m_dl->abi.empty())
        return fail("the APK has no libapp.so");
    if (m_dl->method != 0 && m_dl->method != 8)
        return fail("libapp.so uses an unknown compression");
    m_dl->http = http::Client::instance().send(
        apkRequest(m_config, m_dl->url, std::to_string(m_dl->offset) + "-" + std::to_string(m_dl->offset + 29), m_dl->etag),
        [this, g = m_life.guard()](http::Response &r) {
            if (!g || !m_dl)
                return;
            m_dl->http = 0;
            if (!r.ok() || r.status != 206 || r.body.size() != 30 || le32(r.body, 0) != 0x04034B50)
                return fail("download of libapp.so's header: " + (r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error));
            haveLocalHeader(r.body);
        });
}

void AppConstants::haveLocalHeader(const std::string &lh)
{
    const uint32_t start = m_dl->offset + 30 + le16(lh, 26) + le16(lh, 28);
    if (m_dl->method == 8) {
        if (inflateInit2(&m_dl->zs, -15) != Z_OK)
            return fail("inflate");
        m_dl->zInit = true;
    }
    step("reading " + m_dl->abi + " (" + std::to_string(m_dl->csize) + " bytes)");
    publish();
    http::Request req = apkRequest(m_config, m_dl->url, std::to_string(start) + "-" + std::to_string(start + m_dl->csize - 1), m_dl->etag);
    req.timeoutMs = 0;   // tens of MB: no whole-transfer limit (the connect timeout and cancel still apply)
    http::StreamHandlers h;
    h.onHeaders = [this, g = m_life.guard()](const http::Response &head) {
        return g && m_dl && head.status == 206;
    };
    h.onData = [this, g = m_life.guard()](std::string_view chunk) {
        if (!g || !m_dl)
            return http::DataResult::Stop;
        if (!m_dl->feed(chunk))
            return http::DataResult::Stop;
        // Progress about every 1 % (not per chunk).
        if (m_dl->received - m_dl->lastPublished >= std::max<uint64_t>(m_dl->csize / 100, 65536)) {
            m_dl->lastPublished = m_dl->received;
            publish();
        }
        return http::DataResult::Continue;
    };
    h.onDone = [this, g = m_life.guard()](http::Response &r) {
        if (!g || !m_dl)
            return;
        m_dl->http = 0;
        if (!r.error.empty() || r.status != 206)
            return fail("download of libapp.so: " + (r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error));
        finishDownload();
    };
    m_dl->http = http::Client::instance().stream(req, h);
}

void AppConstants::finishDownload()
{
    Download &d = *m_dl;
    if (d.run)
        d.endRun();
    if (d.received != d.csize || d.out != d.usize || d.crcNow != d.crc)
        return fail("libapp.so failed its size or CRC check");
    if (d.id32.empty() || d.key64.size() < 4)
        return fail("libapp.so does not hold the app constants (" + std::to_string(d.id32.size()) + " and "
                    + std::to_string(d.key64.size()) + " candidates)");
    step("libapp.so checked; " + std::to_string(d.id32.size()) + " keyId and " + std::to_string(d.key64.size())
         + " key candidates, identified at sign-in");
    m_store["apkCandidates"] = {{"id32", d.id32}, {"key64", d.key64}, {"etag", d.etag}, {"crc", d.crc}, {"abi", d.abi},
                                {"url", d.url}};
    m_store.save();
    m_dl.reset();
    m_state = ready() ? "ready" : "candidates";
    m_error.clear();
    publish();
}

} // namespace arc
