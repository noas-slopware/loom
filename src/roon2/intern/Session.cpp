#include "Session.h"

#include "FseMessage.h"
#include "TestZone.h"

#include "base/Log.h"
#include "base/Strings.h"

#include <format>
#include <set>

namespace loom::intern2 {

using namespace loom::base;

namespace {

// GETSVC on this GUID hands back the Root service; the Core then streams its graph.
const Bytes &rootServiceGuid()
{
    static const Bytes guid = fromHex("bcd36e8478a3e111b2725b4a6188709b");
    return guid;
}

// The Core drops a peer after ~30 s without traffic from it. Send a PING only
// after this much outbound silence; any other traffic (including our PING
// answers) re-arms the timer, so a busy session never pings.
constexpr int kKeepaliveIdleMs = 10000;

// Debounce: models release in bursts (a page scrolled away, a view closed).
constexpr int kSweepDelayMs = 2000;
constexpr uint64_t kSweepSliceUsec = 25000;
// Updates from the Core (now playing, queue, seek) orphan the objects they replace.
// Sweep after a batch that changed something, at most this often, like the official
// client's 30 s _CompactTable; an idle Core with nothing changing costs nothing.
constexpr int kSweepAfterChangesMs = 30000;

bool isIdentWordChar(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}
bool allWord(std::string_view s) { return std::all_of(s.begin(), s.end(), isIdentWordChar); }
bool allLetters(std::string_view s)
{
    return std::all_of(s.begin(), s.end(), [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); });
}

// What a dry run logs of a call's arguments: never a password, a sign-in code or a scrobbler token.
std::string loggedArgs(const std::string &method, const Bytes &args)
{
    static const std::set<std::string> secret{"Login", "LoginSSOConfirm", "Authenticate", "Edit"};
    return secret.contains(method) ? "(" + std::to_string(args.size()) + " bytes)" : toHex(args);
}

bool dryRun()
{
    static const bool on = envInt("LOOM_DRY_RUN") == 1 || envInt("DUXROON_DRY_RUN") == 1;
    return on;
}

TestZone &testZone()   // one per program: the variable is read once, like the ones above
{
    static TestZone z{envString("LOOM_TEST_ZONE")};
    return z;
}

} // namespace

Session::Session(Loop &loop) : m_loop(loop), m_keepalive(loop), m_sweep(loop)
{
    m_sweep.setSingleShot(true);
    m_sweep.setCallback([this] {
        if (sweepSome(Loop::nowUsec() + kSweepSliceUsec))
            m_sweep.start(0);
    });
    m_keepalive.setSingleShot(true);
    m_keepalive.setInterval(kKeepaliveIdleMs);
    m_keepalive.setCallback([this] {
        if (m_state != State::Ready && m_state != State::Loading)
            return;
        ++m_pingsSent;
        m_remoting->ping([this, g = m_life.guard()](const CallResult &r) {
            if (g && r.transportError && m_conn)
                m_conn->close();
        });
    });
}

Session::~Session()
{
    // Cut every signal into us before the members (Connection, Remoting) go away.
    m_life.reset();
    m_connections.clear();
    m_keepalive.stop();
    m_sweep.stop();
    if (m_recording)
        std::fclose(m_recording);
}

void Session::retain(uint64_t oid)
{
    if (!oid)
        return;
    m_retained[oid]++;
    m_graph.markAlso(oid);
}

void Session::release(uint64_t oid)
{
    auto it = m_retained.find(oid);
    if (it == m_retained.end())
        return;
    if (--it->second <= 0)
        m_retained.erase(it);
    m_sweepAgain = true;   // one that is under way may have passed it
    if (!m_sweep.isActive() || m_sweep.remainingTime() > kSweepDelayMs)
        m_sweep.start(kSweepDelayMs);
}

std::vector<uint64_t> Session::retainedRoots() const
{
    std::vector<uint64_t> roots;
    roots.reserve(m_retained.size() + 1);
    for (const auto &[oid, n] : m_retained)
        roots.push_back(oid);
    roots.push_back(m_rootOid);
    return roots;
}

size_t Session::unreachableCount() const
{
    return m_graph.objectCount() - m_graph.reachableFrom(retainedRoots()).size();
}

void Session::sweepNow()
{
    while (sweepSome(UINT64_MAX)) {
    }
}

// A library is tens of thousands of objects: following and dropping them all at once would hold up everything else on a
// slow machine. True when there is more to do.
bool Session::sweepSome(uint64_t untilUsec)
{
    if (m_state != State::Ready) {
        stopSweep();
        return false;
    }
    if (m_sweepPhase == SweepPhase::None || m_sweepPhase == SweepPhase::Mark) {
        // Results of in-flight calls arrive before their callback can retain them.
        if (m_remoting->pendingCount() > 0) {
            stopSweep();
            m_sweep.start(kSweepDelayMs);
            return false;
        }
        if (m_sweepPhase == SweepPhase::None) {
            m_sweepPhase = SweepPhase::Mark;
            m_sweepAgain = false;
            m_graph.startMarking(retainedRoots());
        }
        if (!m_graph.mark(untilUsec))
            return true;
        m_dead = m_graph.unmarked();
        m_sweepPhase = SweepPhase::Drop;
        std::vector<uint64_t> oids;
        for (const auto &[type, list] : m_dead)
            for (const auto &[oid, revision] : list)
                oids.push_back(oid);
        m_lastSweepReleased = int(oids.size());
        m_totalReleased += m_lastSweepReleased;
        for (size_t i = 0; i < oids.size(); i += 1000)
            m_remoting->gcObjects(std::vector<uint64_t>(oids.begin() + ptrdiff_t(i),
                                                        oids.begin() + ptrdiff_t(std::min(oids.size(), i + 1000))));
    }
    // One type after the other: a type's list of objects never names one that is gone.
    while (!m_dead.empty()) {
        if (loom::base::Loop::nowUsec() >= untilUsec)
            return true;
        m_graph.forget(m_graph.unchanged(m_dead.begin()->second));   // the Core may have sent one again since
        m_dead.erase(m_dead.begin());
    }
    m_sweepPhase = SweepPhase::None;
    if (m_sweepAgain)
        m_sweep.start(kSweepDelayMs);
    return false;
}

void Session::stopSweep()
{
    m_graph.stopMarking();
    m_dead.clear();
    m_sweepPhase = SweepPhase::None;
}

bool Session::startRecording(const std::string &path)
{
    if (m_recording)
        std::fclose(m_recording);
    m_recording = std::fopen(path.c_str(), "we");
    return m_recording != nullptr;
}

int64_t Session::elapsedMs() const
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - m_clock).count();
}

void Session::record(char dir, const Bytes &bytes)
{
    if (!m_recording)
        return;
    const std::string line = std::format("{} {} {}\n", dir, elapsedMs(), toHex(bytes));
    std::fwrite(line.data(), 1, line.size(), m_recording);
}

void Session::setState(State s)
{
    if (m_state == s)
        return;
    m_state = s;
    stateChanged.emit(s);
}

void Session::open(const std::string &host, const std::string &coreId, uint16_t port)
{
    if (m_state != State::Idle) {
        logWarning("loom: Session::open on a used session");
        return;
    }
    const Bytes brokerId = Connection::brokerIdFromCoreId(coreId);
    m_clock = std::chrono::steady_clock::now();
    m_conn = std::make_unique<Connection>(m_loop);
    m_remoting = std::make_unique<Remoting>(*m_conn, m_loop);   // connects to the Connection first, like the Qt port

    m_connections.push_back(m_conn->dataReceived.scoped([this](const Bytes &b) { record('<', b); }));
    m_connections.push_back(m_conn->bytesSent.scoped([this](const Bytes &b) {
        record('>', b);
        armKeepalive();
    }));
    m_connections.push_back(m_conn->established.scoped([this] { onEstablished(); }));
    m_connections.push_back(m_conn->closed.scoped([this](const std::string &reason) {
        m_keepalive.stop();
        setState(State::Closed);
        if (m_recording)
            std::fflush(m_recording);
        closed.emit(reason);
    }));
    m_connections.push_back(m_remoting->pingReceived.scoped([this] { ++m_pingsReceived; }));
    m_connections.push_back(m_remoting->connectReply.scoped([this](const Bytes &body) {
        const auto msg = decodeFseMessage(body);
        if (!msg)
            return;
        const std::string type = loom::base::jstr(loom::base::jget(*msg, "_type"));
        if (type.ends_with(".InvalidVersionResponse"))
            m_invalidVersion = true;
        const Guard g = m_life.guard();
        connectMessage.emit(*msg);
        // RemoteBrokerV2.OnConnectResponse: DisconnectedResponse -> Disconnect().
        if (g && type.ends_with(".DisconnectedResponse") && m_conn)
            m_conn->close();
    }));
    m_connections.push_back(m_remoting->pushed.scoped([this](const Frame &f) {
        const Guard g = m_life.guard();
        m_graph.ingest(f);
        if (g)
            frameIn.emit(f);
    }));
    // The initial graph is done when the first FLUSH lands after GETSVC(root) answered.
    m_connections.push_back(m_graph.objectChanged.scoped([this](uint64_t, const std::string &, bool) { m_changedSinceFlush = true; }));
    m_connections.push_back(m_graph.flushed.scoped([this] {
        m_flushedOnce = true;
        // A Core that refused our version (InvalidVersionResponse) still answers GETSVC (ServerConnectionV2.OnGetService
        // isn't gated); Roon's client never asks then, so the link must not become Ready either.
        if (m_state == State::Loading && m_rootResolved && !m_invalidVersion) {
            setState(State::Ready);
            m_changedSinceFlush = false;
            ready.emit();
            return;
        }
        if (m_state == State::Ready && m_changedSinceFlush && !m_sweep.isActive())
            m_sweep.start(kSweepAfterChangesMs);
        m_changedSinceFlush = false;
    }));

    if (brokerId.size() != 16) {
        setState(State::Closed);
        closed.emit(std::format("not a Roon core id: {}", coreId));
        return;
    }
    setState(State::Connecting);
    m_conn->open(host, port, brokerId);
}

void Session::onEstablished()
{
    setState(State::Loading);
    m_remoting->getService(rootServiceGuid(), [this, g = m_life.guard()](bool ok, uint64_t oid, const std::string &status) {
        if (!g)
            return;
        if (!ok && m_invalidVersion)
            return;   // the Core refused our version and won't serve objects: stay linked for its updates
        if (!ok) {
            closed.emit(std::format("GETSVC(root) failed: {}", status));
            if (g && m_conn)
                m_conn->close();
            return;
        }
        m_rootOid = oid;
        m_rootResolved = true;
        // The Core answers GETSVC(root) right AFTER the initial push's FLUSH (seen 2026-11-26:
        // objects, FLUSH, then the rid 2 answer). Waiting for the next FLUSH then hangs until the
        // Core happens to push something else (zone/queue change), which on a quiet Core never
        // comes: the "Connecting to Roon..." stalls. The initial graph is complete at that FLUSH,
        // so with nothing changed since, the session is ready now.
        if (m_state == State::Loading && m_flushedOnce && !m_changedSinceFlush && !m_invalidVersion) {
            setState(State::Ready);
            ready.emit();
        }
    });
}

void Session::sendUpdateRequest(const std::string &shortTypeName)
{
    if (m_remoting && m_conn)
        m_remoting->sendMessage(encodeFseMessage("Sooloos.Msg.DistributedBroker." + shortTypeName));
}

void Session::armKeepalive()
{
    if (m_state == State::Loading || m_state == State::Ready)
        m_keepalive.start();
}

void Session::close()
{
    if (m_conn)
        m_conn->close();
}

Bytes Session::profileId() const
{
    if (!m_profileOverride.empty())
        return m_profileOverride;
    for (const RoonObject *o : m_graph.byType("Profile")) {
        const Value &v = o->field("ProfileId");
        if (v.isBytes() && !v.toByteArray().empty())
            return v.toByteArray();
    }
    return {};
}

uint64_t Session::serviceOid(const std::string &shortName) const
{
    const RoonObject *o = m_graph.first(shortName);
    return o ? o->oid : 0;
}

bool Session::isReadOnlyMethod(const std::string &m)
{
    // ^(Get[A-Z]\w*|Browse[A-Z]\w*|Load|UnifiedSearch|UnifiedAutocomplete|RetainPage|ReleasePage|Dispose|Destroy
    //   |Virtual[A-Za-z]*Query|ChannelQuery|GenreQuery|Select|SelectAll|SelectNone)$
    // plus the editors' lookups (pickers, metadata searches, file search) and type-to-jump: they only read.
    // Select / SelectAll / SelectNone only move the selection of loomd's own VirtualQuery (Roon's browser "Select all", the
    // folder browser's recursive selection; only the Virtual*Query types have a Select); nothing in the library changes.
    static const char *const exact[] = {"Load", "UnifiedSearch", "UnifiedAutocomplete", "RetainPage", "ReleasePage",
                                        "Dispose", "Destroy", "ChannelQuery", "GenreQuery", "Select", "SelectAll", "SelectNone",
                                        "TagQuery", "PerformerQuery", "CreditRoleQuery", "PlaceQuery", "CountryQuery", "LabelQuery",
                                        "AutomaticSearch", "UserSearch", "FileSearch",
                                        "AlphaIndexOf", "AlphaNavIndexOf", "AlphaNavNextChars"};
    for (const char *e : exact)
        if (m == e)
            return true;
    for (std::string_view prefix : {std::string_view("Get"), std::string_view("Browse")}) {
        if (m.size() > prefix.size() && m.starts_with(prefix)) {
            const char c = m[prefix.size()];
            if (c >= 'A' && c <= 'Z' && allWord(std::string_view(m).substr(prefix.size() + 1)))
                return true;
        }
    }
    if (m.starts_with("Virtual") && m.ends_with("Query") && m.size() >= 12
        && allLetters(std::string_view(m).substr(7, m.size() - 12)))
        return true;
    return false;
}

void Session::call(uint64_t oid, const std::string &service, const std::string &method,
                   const std::vector<std::string> &paramTypes, const Bytes &args, Remoting::Callback cb, int timeoutMs)
{
    if (dryRun() && method == "GetDspConfig" && !testZone().name.empty() && oid == testZone().deviceConfig(m_graph)) {
        testZone().dspConfig = 0;
        cb = [this, g = m_life.guard(), oid, cb = std::move(cb)](const CallResult &r) {
            if (g && r.success) {
                const Value v = m_graph.decodeReturnValue(r.payload);
                testZone().dspConfig = v.isRef() ? v.refOid() : 0;
                testZone().dspDevice = oid;
            }
            cb(r);
        };
    }
    if (dryRun() && method == "BeginSetup" && !testZone().name.empty() && oid == testZone().device(m_graph)) {
        cb = [this, g = m_life.guard(), cb = std::move(cb)](const CallResult &r) {
            if (g && r.success) {
                const Value v = m_graph.decodeReturnValue(r.payload);
                testZone().setup = v.isRef() ? v.refOid() : 0;
            }
            cb(r);
        };
    }
    if (dryRun() && !isReadOnlyMethod(method) && !testZone().allows(m_graph, profileId(), oid, service, method, paramTypes, args)) {
        logWarning("loom: dry-run: not sent {}::{} @{} args {}", service, method, oid, loggedArgs(method, args));
        m_loop.invokeLater([cb = std::move(cb)] {
            CallResult r;
            r.status = "DryRun";
            cb(r);
        }, m_life.guard());
        return;
    }
    m_remoting->call(oid, methodSignature(service, method, paramTypes), args, std::move(cb), timeoutMs);
}

void Session::callNoReply(uint64_t oid, const std::string &service, const std::string &method,
                          const std::vector<std::string> &paramTypes, const Bytes &args)
{
    if (dryRun() && !isReadOnlyMethod(method) && !testZone().allows(m_graph, profileId(), oid, service, method, paramTypes, args)) {
        logWarning("loom: dry-run: not sent {}::{} @{} args {}", service, method, oid, loggedArgs(method, args));
        return;
    }
    m_remoting->callNoReply(oid, methodSignature(service, method, paramTypes), args);
}

} // namespace loom::intern2
