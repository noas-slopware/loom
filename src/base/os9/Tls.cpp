#include "Tls.h"

#include "Entropy.h"
#include "Worker.h"
#include "base/Log.h"

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/error.h>
#include <mbedtls/memory_buffer_alloc.h>
#include <mbedtls/platform.h>
#include <mbedtls/platform_time.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/sha512.h>
#include <mbedtls/ssl.h>
#include <psa/crypto.h>

#include <algorithm>
#include <cstring>
#include <ctime>
#include <format>
#include <map>

namespace loom::base {

namespace {

constexpr size_t kArena = 512 * 1024;
constexpr size_t kSealed = 8 * 1024, kOpened = 16 * 1024, kSeed = 64;

struct Connection;   // the task's

// The message. Main fills in the first part and sends it; the task fills in the second and gives it back.
struct Job {
    enum class What : uint8_t { Step, Forget } what = What::Step;
    char host[256] = {};
    TlsRoots roots{};
    int64_t now = 0;                       // seconds since 1970, UTC
    uint8_t entropy[kEntropyBytes] = {};   // of this moment
    const char *in = nullptr;              // from the network
    size_t inSize = 0;
    bool inEnds = false;
    const char *plain = nullptr;   // to write
    size_t plainSize = 0;

    size_t inUsed = 0, plainUsed = 0, sealedSize = 0, openedSize = 0;
    bool more = false;    // call again, there was no room
    bool ended = false;   // the peer is done
    int error = 0;
    uint32_t verify = 0;   // MBEDTLS_X509_BADCERT_*, when the certificate was the reason
    TlsMemory memory{};
    uint8_t seed[kSeed] = {};   // for the next run of Loom
    char sealed[kSealed], opened[kOpened];

    Connection *connection = nullptr;   // the task's; main only asks whether there is one
    void *state = nullptr;              // main's
};

// ---- the task ------------------------------------------------------------------------------------------------------------
// From here on to the end of this part everything runs in the task: see Worker.h for what it may use.

struct Connection {
    mbedtls_ssl_context ssl;
    Job *job;         // whose buffers are in use
    size_t writing;   // of a write that had no room to finish
    bool open;
};

enum class Ready : uint8_t { No, Yes, Failed } t_ready;
mbedtls_ssl_config t_config;
mbedtls_ctr_drbg_context t_random;
int64_t t_now;
TlsRoots t_roots;
unsigned char *g_arena;   // main makes it before the task starts and frees it when the task is over

int random(void *, unsigned char *out, size_t size)
{
    while (size > 0) {
        const size_t n = std::min<size_t>(size, MBEDTLS_CTR_DRBG_MAX_REQUEST);
        if (const int e = mbedtls_ctr_drbg_random(&t_random, out, n))
            return e;
        out += n;
        size -= n;
    }
    return 0;
}

struct Pool {
    const uint8_t *samples;
    uint8_t count;
};

int fromPool(void *pool, unsigned char *out, size_t size)   // hashes of the samples, as many as it takes
{
    Pool &p = *static_cast<Pool *>(pool);
    while (size > 0) {
        unsigned char hash[64];
        mbedtls_sha512_context c;
        mbedtls_sha512_init(&c);
        ++p.count;
        int e = mbedtls_sha512_starts(&c, 0);
        if (!e)
            e = mbedtls_sha512_update(&c, &p.count, 1);
        if (!e)
            e = mbedtls_sha512_update(&c, p.samples, kEntropyBytes);
        if (!e)
            e = mbedtls_sha512_finish(&c, hash);
        mbedtls_sha512_free(&c);
        if (e)
            return e;
        const size_t n = std::min(size, sizeof hash);
        std::memcpy(out, hash, n);
        mbedtls_platform_zeroize(hash, sizeof hash);
        out += n;
        size -= n;
    }
    return 0;
}

mbedtls_time_t taskTime(mbedtls_time_t *out)
{
    if (out)
        *out = mbedtls_time_t(t_now);
    return mbedtls_time_t(t_now);
}

// The roots with the name of whoever signed `child`. mbedTLS checks the signature and frees them.
int findRoots(void *, const mbedtls_x509_crt *child, mbedtls_x509_crt **out)
{
    *out = nullptr;
    const uint8_t *p = t_roots.data, *end = p + t_roots.size;
    while (p < end) {
        const size_t nameSize = size_t(p[0]) << 8 | p[1];
        const uint8_t *name = p + 2, *cert = name + nameSize + 2;
        const size_t certSize = size_t(cert[-2]) << 8 | cert[-1];
        p = cert + certSize;
        if (nameSize != child->issuer_raw.len || std::memcmp(name, child->issuer_raw.p, nameSize) != 0)
            continue;
        if (!*out) {
            *out = static_cast<mbedtls_x509_crt *>(mbedtls_calloc(1, sizeof(mbedtls_x509_crt)));
            if (!*out)
                return MBEDTLS_ERR_X509_ALLOC_FAILED;
            mbedtls_x509_crt_init(*out);
        }
        if (const int e = mbedtls_x509_crt_parse_der_nocopy(*out, cert, certSize)) {
            mbedtls_x509_crt_free(*out);
            mbedtls_free(*out);
            *out = nullptr;
            return e;
        }
    }
    return 0;
}

int send(void *connection, const unsigned char *data, size_t size)
{
    Job &j = *static_cast<Connection *>(connection)->job;
    const size_t n = std::min(size, kSealed - j.sealedSize);
    if (n == 0)
        return MBEDTLS_ERR_SSL_WANT_WRITE;
    std::memcpy(j.sealed + j.sealedSize, data, n);
    j.sealedSize += n;
    return int(n);
}

int receive(void *connection, unsigned char *out, size_t size)
{
    Job &j = *static_cast<Connection *>(connection)->job;
    const size_t n = std::min(size, j.inSize - j.inUsed);
    if (n == 0)
        return j.inEnds ? 0 : MBEDTLS_ERR_SSL_WANT_READ;
    std::memcpy(out, j.in + j.inUsed, n);
    j.inUsed += n;
    return int(n);
}

int makeReady(const Job &j)
{
    mbedtls_memory_buffer_alloc_init(g_arena, kArena);
    mbedtls_platform_set_time(taskTime);
    mbedtls_ctr_drbg_init(&t_random);
    mbedtls_ssl_config_init(&t_config);
    mbedtls_ctr_drbg_set_reseed_interval(&t_random, 0x7fffffff);   // every message brings something new anyway
    Pool pool{j.entropy, 0};
    if (const int e = mbedtls_ctr_drbg_seed(&t_random, fromPool, &pool, nullptr, 0))
        return e;
    if (const psa_status_t e = psa_crypto_init())
        return int(e);
    if (const int e = mbedtls_ssl_config_defaults(&t_config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT))
        return e;
    mbedtls_ssl_conf_rng(&t_config, random, nullptr);
    mbedtls_ssl_conf_authmode(&t_config, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_cb(&t_config, findRoots, nullptr);
    return 0;
}

void forget(Job &j)
{
    if (j.connection) {
        mbedtls_ssl_free(&j.connection->ssl);
        mbedtls_free(j.connection);
        j.connection = nullptr;
    }
}

int connect(Job &j)
{
    auto *c = static_cast<Connection *>(mbedtls_calloc(1, sizeof(Connection)));
    if (!c)
        return MBEDTLS_ERR_SSL_ALLOC_FAILED;
    mbedtls_ssl_init(&c->ssl);
    j.connection = c;
    if (const int e = mbedtls_ssl_setup(&c->ssl, &t_config))
        return e;
    if (const int e = mbedtls_ssl_set_hostname(&c->ssl, j.host))
        return e;
    mbedtls_ssl_set_bio(&c->ssl, c, send, receive, nullptr);
    return 0;
}

int proceed(Job &j)
{
    Connection &c = *j.connection;
    c.job = &j;
    if (!c.open) {
        if (const int e = mbedtls_ssl_handshake(&c.ssl))
            return e;
        c.open = true;
    }
    while (j.plainUsed < j.plainSize) {
        // A write that found no room must be repeated with the same size: more may have been added since.
        const size_t n = c.writing ? c.writing : j.plainSize - j.plainUsed;
        const int r = mbedtls_ssl_write(&c.ssl, reinterpret_cast<const unsigned char *>(j.plain) + j.plainUsed, n);
        c.writing = r == MBEDTLS_ERR_SSL_WANT_WRITE ? n : 0;
        if (r < 0)
            return r;
        j.plainUsed += size_t(r);
    }
    while (j.openedSize < kOpened) {
        const int r = mbedtls_ssl_read(&c.ssl, reinterpret_cast<unsigned char *>(j.opened) + j.openedSize, kOpened - j.openedSize);
        if (r == 0 || r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || r == MBEDTLS_ERR_SSL_CONN_EOF) {
            j.ended = true;
            return 0;
        }
        if (r < 0)
            return r;
        j.openedSize += size_t(r);
    }
    j.more = true;
    return 0;
}

void work(void *message)
{
    Job &j = *static_cast<Job *>(message);
    t_now = j.now;
    t_roots = j.roots;
    if (t_ready == Ready::No) {
        j.error = makeReady(j);
        t_ready = j.error ? Ready::Failed : Ready::Yes;
    } else if (t_ready == Ready::Yes) {
        unsigned char fresh[64];
        Pool pool{j.entropy, 128};
        j.error = fromPool(&pool, fresh, sizeof fresh);
        if (!j.error)
            j.error = mbedtls_ctr_drbg_update(&t_random, fresh, sizeof fresh);
        mbedtls_platform_zeroize(fresh, sizeof fresh);
    } else {
        j.error = MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }
    mbedtls_platform_zeroize(j.entropy, sizeof j.entropy);
    if (j.what == Job::What::Forget) {
        if (t_ready == Ready::Yes)
            forget(j);
    } else if (!j.error) {
        j.error = random(nullptr, j.seed, sizeof j.seed);
        if (!j.error && !j.connection)
            j.error = connect(j);
        if (!j.error)
            j.error = proceed(j);
        if (j.error == MBEDTLS_ERR_SSL_WANT_WRITE)
            j.more = true;
        if (j.error == MBEDTLS_ERR_SSL_WANT_WRITE || j.error == MBEDTLS_ERR_SSL_WANT_READ)
            j.error = 0;
        if (j.error && j.connection)
            j.verify = mbedtls_ssl_get_verify_result(&j.connection->ssl);
    }
#ifdef MBEDTLS_MEMORY_DEBUG
    size_t blocks;
    mbedtls_memory_buffer_alloc_cur_get(&j.memory.used, &blocks);
    mbedtls_memory_buffer_alloc_max_get(&j.memory.peak, &blocks);
#endif
    j.memory.size = kArena;
}

} // namespace

// ---- what mbedTLS asks the platform for ------------------------------------------------------------------------------------

extern "C" {
int loom_tls_snprintf(char *out, size_t size, const char *, ...)
{
    if (size)
        *out = 0;
    return -1;
}
int loom_tls_printf(const char *, ...) { return 0; }
int loom_tls_fprintf(void *, const char *, ...) { return 0; }
void loom_tls_exit(int)   // the arena is damaged: stop here, for good, rather than go on with it
{
    volatile bool forever = true;
    while (forever) {
    }
}
mbedtls_ms_time_t mbedtls_ms_time(void) { return mbedtls_ms_time_t(t_now) * 1000; }
struct tm *mbedtls_platform_gmtime_r(const mbedtls_time_t *t, struct tm *out)   // the C library's looks for time zones
{
    const int64_t days = *t / 86400;   // since 1970; the past before that doesn't come up
    const int seconds = int(*t % 86400);
    // Howard Hinnant's civil_from_days, for eras after 0000-03-01.
    const int64_t z = days + 719468, era = z / 146097;
    const int doe = int(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    std::memset(out, 0, sizeof *out);
    out->tm_mday = doy - (153 * mp + 2) / 5 + 1;
    out->tm_mon = mp < 10 ? mp + 2 : mp - 10;
    out->tm_year = int(yoe + era * 400) + (out->tm_mon <= 1) - 1900;
    out->tm_hour = seconds / 3600;
    out->tm_min = seconds / 60 % 60;
    out->tm_sec = seconds % 60;
    return out;
}
psa_status_t mbedtls_psa_external_get_random(mbedtls_psa_external_random_context_t *, uint8_t *out, size_t size, size_t *length)
{
    if (random(nullptr, out, size))
        return PSA_ERROR_INSUFFICIENT_ENTROPY;
    *length = size;
    return PSA_SUCCESS;
}
}

// ---- main ----------------------------------------------------------------------------------------------------------------

struct TlsClient::State {
    Job job;
    std::string in, plain;           // what the job points to while it is out
    std::string nextIn, nextPlain;   // came in the meantime
    bool inEnds = false;
    bool started = false;       // the network is there
    bool out = false;           // the task has the job
    bool idle = false;          // the last step used up all there was
    TlsClient *client = nullptr;   // null: nobody waits for it any more
};

namespace {

TlsRoots g_roots = kTlsRoots;
TlsMemory g_memory{};
bool g_seedKept = false;

std::string explain(int error, uint32_t verify)
{
    if (verify && verify != 0xffffffffu) {
        if (verify & MBEDTLS_X509_BADCERT_CN_MISMATCH)
            return "the certificate is for another server";
        if (verify & MBEDTLS_X509_BADCERT_EXPIRED)
            return "the certificate has expired";
        if (verify & MBEDTLS_X509_BADCERT_FUTURE)
            return "the certificate isn't valid yet";
        if (verify & MBEDTLS_X509_BADCERT_NOT_TRUSTED)
            return "the certificate isn't from an authority Loom knows";
        return std::format("the certificate can't be used ({:#x})", verify);
    }
    if (error == MBEDTLS_ERR_SSL_CONN_EOF)
        return "the server hung up";
    return std::format("TLS error -{:#06x}", -error);
}

// The one task, from the first connection on.
class Task {
public:
    explicit Task(std::function<void(void *)> reply)
    {
        g_arena = static_cast<unsigned char *>(std::malloc(kArena));
        t_ready = Ready::No;
        m_worker = std::make_unique<Worker>(work, std::move(reply));
    }
    ~Task()
    {
        m_worker.reset();
        std::free(g_arena);
    }
    Worker &worker() { return *m_worker; }

private:
    std::unique_ptr<Worker> m_worker;
};
std::unique_ptr<Task> g_task;
std::map<TlsClient::State *, std::shared_ptr<TlsClient::State>> g_out;   // whose jobs the task has
bool g_ended = false;

} // namespace

void setTlsRoots(const TlsRoots &roots) { g_roots = roots; }
TlsMemory tlsMemory() { return g_memory; }
void endTls()
{
    g_ended = true;
    g_task.reset();
    g_out.clear();
}

TlsClient::TlsClient(const std::string &host) : m_state(std::make_shared<State>())
{
    State &s = *m_state;
    s.client = this;
    host.copy(s.job.host, sizeof s.job.host - 1);
    m_wait.setSingleShot(true);
    m_wait.setCallback([this] { pump(); });
}

TlsClient::~TlsClient()
{
    m_state->client = nullptr;
    if (!m_state->out)
        step(m_state);
}

void TlsClient::start()
{
    m_state->started = true;
    pump();
}

void TlsClient::received(std::string_view sealed)
{
    m_state->nextIn += sealed;
    m_state->idle = false;
    pump();
}

void TlsClient::peerClosed()
{
    m_state->inEnds = true;
    m_state->idle = false;
    pump();
}

void TlsClient::write(std::string_view plain)
{
    m_state->nextPlain += plain;
    m_state->idle = false;
    pump();
}

void TlsClient::pump()
{
    if (!m_state->started || m_state->out || m_state->idle)
        return;
    if (!entropyReady()) {   // only on a first start: a few hundred packets from the Core make enough of it
        if (!m_wait.isActive())
            m_wait.start(200);
        return;
    }
    step(m_state);
}

// Hand the job to the task, with everything there is; without a client, to clean up after it.
void TlsClient::step(const std::shared_ptr<State> &state)
{
    State &s = *state;
    Job &j = s.job;
    if (!s.client && !j.connection)
        return;
    s.in += std::exchange(s.nextIn, {});
    s.plain += std::exchange(s.nextPlain, {});
    j.what = s.client ? Job::What::Step : Job::What::Forget;
    j.roots = g_roots;
    j.now = int64_t(std::time(nullptr));
    entropyCopy(j.entropy);
    j.in = s.in.data();
    j.inSize = s.in.size();
    j.inEnds = s.inEnds;
    j.plain = s.plain.data();
    j.plainSize = s.plain.size();
    j.inUsed = j.plainUsed = j.sealedSize = j.openedSize = 0;
    j.more = j.ended = false;
    j.error = 0;
    j.verify = 0;
    if (s.client && j.now < g_roots.made) {
        const auto client = s.client;
        s.idle = true;
        Loop::instance().invokeLater([client] {
            if (const auto end = client->onEnd)
                end("this computer's clock is wrong, so no certificate can be checked");
        }, client->m_life.guard());
        return;
    }
    if (g_ended)
        return;
    if (!g_task)
        g_task = std::make_unique<Task>([](void *message) {
            State &s = *static_cast<State *>(static_cast<Job *>(message)->state);
            const std::shared_ptr<State> keep = std::move(g_out.extract(&s).mapped());
            Job &j = s.job;
            s.out = false;
            g_memory = j.memory;
            if (!s.client) {
                step(keep);   // still a connection? then once more
                return;
            }
            if (!g_seedKept && !j.error) {
                entropyKeep(j.seed, sizeof j.seed);
                g_seedKept = true;
            }
            s.in.erase(0, j.inUsed);
            s.plain.erase(0, j.plainUsed);
            s.idle = !j.more && s.nextIn.empty() && s.nextPlain.empty() && (!s.inEnds || j.inEnds);
            // Any of these may destroy the client, and itself with it: a copy is called.
            const auto call = [&](const auto &callback, const auto &with) {
                if (const auto f = callback)
                    f(with);
            };
            if (j.sealedSize)
                call(s.client->onSend, std::string_view(j.sealed, j.sealedSize));
            if (s.client && j.openedSize)
                call(s.client->onData, std::string_view(j.opened, j.openedSize));
            if (s.client && (j.error || j.ended)) {
                s.idle = true;
                call(s.client->onEnd, j.error ? explain(j.error, j.verify) : std::string());
                return;
            }
            if (s.client)
                s.client->pump();
        });
    s.out = true;
    g_out[&s] = state;
    j.state = &s;
    g_task->worker().send(&j);
}

} // namespace loom::base
