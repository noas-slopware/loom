#include "Session.h"

#include <QRegularExpression>
#include <QTimer>

namespace loom::intern {

namespace {

// GETSVC on this GUID hands back the Root service; the Core then streams its graph.
const QByteArray kRootServiceGuid = QByteArray::fromHex("bcd36e8478a3e111b2725b4a6188709b");

// The Core drops a peer after ~30 s without traffic from it. Send a PING only
// after this much outbound silence; any other traffic (including our PING
// answers) re-arms the timer, so a busy session never pings.
constexpr int kKeepaliveIdleMs = 10000;

// Debounce: models release in bursts (a page scrolled away, a view closed).
constexpr int kSweepDelayMs = 2000;
// Updates from the Core (now playing, queue, seek) orphan the objects they replace.
// Sweep after a batch that changed something, at most this often, like the official
// client's 30 s _CompactTable; an idle Core with nothing changing costs nothing.
constexpr int kSweepAfterChangesMs = 30000;

} // namespace

Session::Session(QObject *parent)
    : QObject(parent)
{
    m_sweep.setSingleShot(true);
    connect(&m_sweep, &QTimer::timeout, this, &Session::sweepNow);
    m_keepalive.setSingleShot(true);
    m_keepalive.setInterval(kKeepaliveIdleMs);
    connect(&m_keepalive, &QTimer::timeout, this, [this] {
        if (m_state != State::Ready && m_state != State::Loading)
            return;
        ++m_pingsSent;
        m_remoting->ping([this](const CallResult &r) {
            if (r.transportError && m_conn)
                m_conn->close();
        });
    });
}

void Session::retain(quint64 oid)
{
    if (oid)
        m_retained[oid]++;
}

void Session::release(quint64 oid)
{
    auto it = m_retained.find(oid);
    if (it == m_retained.end())
        return;
    if (--*it <= 0)
        m_retained.erase(it);
    if (!m_sweep.isActive() || m_sweep.remainingTime() > kSweepDelayMs)
        m_sweep.start(kSweepDelayMs);
}

qsizetype Session::unreachableCount() const
{
    QList<quint64> roots = m_retained.keys();
    roots.append(m_rootOid);
    return m_graph.objectCount() - m_graph.reachableFrom(roots).size();
}

void Session::sweepNow()
{
    if (m_state != State::Ready)
        return;
    // Results of in-flight calls arrive before their callback can retain them.
    if (m_remoting->pendingCount() > 0) {
        m_sweep.start(kSweepDelayMs);
        return;
    }
    QList<quint64> roots = m_retained.keys();
    roots.append(m_rootOid);
    const QSet<quint64> live = m_graph.reachableFrom(roots);
    QList<quint64> dead;
    for (quint64 oid : m_graph.allOids())
        if (!live.contains(oid))
            dead.append(oid);
    m_lastSweepReleased = int(dead.size());
    m_totalReleased += m_lastSweepReleased;
    if (dead.isEmpty())
        return;
    for (qsizetype i = 0; i < dead.size(); i += 1000)
        m_remoting->gcObjects(dead.mid(i, 1000));
    m_graph.forget(dead);
}

Session::~Session()
{
    // Children (Connection, Remoting) die after our members; cut their signals
    // into us first so a closing socket can't call back into a dead Session.
    if (m_conn)
        m_conn->disconnect(this);
    if (m_remoting)
        m_remoting->disconnect(this);
    m_graph.disconnect(this);
    m_keepalive.stop();
    m_sweep.stop();
    if (m_recording.isOpen())
        m_recording.close();
}

bool Session::startRecording(const QString &path)
{
    m_recording.setFileName(path);
    return m_recording.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text);
}

void Session::record(char dir, const QByteArray &bytes)
{
    if (!m_recording.isOpen())
        return;
    m_recording.write(QByteArray(1, dir) + ' ' + QByteArray::number(m_clock.elapsed()) + ' ' + bytes.toHex() + '\n');
}

void Session::setState(State s)
{
    if (m_state == s)
        return;
    m_state = s;
    emit stateChanged(s);
}

void Session::open(const QString &host, const QString &coreId, quint16 port)
{
    Q_ASSERT(m_state == State::Idle);
    const QByteArray brokerId = Connection::brokerIdFromCoreId(coreId);
    m_clock.start();
    m_conn = new Connection(this);
    m_remoting = new Remoting(m_conn, this);

    connect(m_conn, &Connection::dataReceived, this, [this](const QByteArray &b) { record('<', b); });
    connect(m_conn, &Connection::bytesSent, this, [this](const QByteArray &b) {
        record('>', b);
        armKeepalive();
    });
    connect(m_conn, &Connection::established, this, &Session::onEstablished);
    connect(m_conn, &Connection::closed, this, [this](const QString &reason) {
        m_keepalive.stop();
        setState(State::Closed);
        if (m_recording.isOpen())
            m_recording.flush();
        emit closed(reason);
    });
    connect(m_remoting, &Remoting::pingReceived, this, [this] { ++m_pingsReceived; });
    connect(m_remoting, &Remoting::pushed, this, [this](const Frame &f) {
        m_graph.ingest(f);
        emit frameIn(f);
    });
    // The initial graph is done when the first FLUSH lands after GETSVC(root) answered.
    connect(&m_graph, &ObjectGraph::objectChanged, this, [this] { m_changedSinceFlush = true; });
    connect(&m_graph, &ObjectGraph::flushed, this, [this] {
        m_flushedOnce = true;
        if (m_state == State::Loading && m_rootResolved) {
            setState(State::Ready);
            m_changedSinceFlush = false;
            emit ready();
            return;
        }
        if (m_state == State::Ready && m_changedSinceFlush && !m_sweep.isActive())
            m_sweep.start(kSweepAfterChangesMs);
        m_changedSinceFlush = false;
    });

    if (brokerId.size() != 16) {
        setState(State::Closed);
        emit closed(QStringLiteral("not a Roon core id: %1").arg(coreId));
        return;
    }
    setState(State::Connecting);
    m_conn->open(host, port, brokerId);
}

void Session::onEstablished()
{
    setState(State::Loading);
    m_remoting->getService(kRootServiceGuid, [this](bool ok, quint64 oid, const QString &status) {
        if (!ok) {
            emit closed(QStringLiteral("GETSVC(root) failed: %1").arg(status));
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
        if (m_state == State::Loading && m_flushedOnce && !m_changedSinceFlush) {
            setState(State::Ready);
            emit ready();
        }
    });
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

QByteArray Session::profileId() const
{
    if (!m_profileOverride.isEmpty())
        return m_profileOverride;
    for (const RoonObject *o : m_graph.byType(QStringLiteral("Profile"))) {
        const QVariant v = o->field(QStringLiteral("ProfileId"));
        if (v.metaType() == QMetaType::fromType<QByteArray>() && !v.toByteArray().isEmpty())
            return v.toByteArray();
    }
    return {};
}

quint64 Session::serviceOid(const QString &shortName) const
{
    const RoonObject *o = m_graph.first(shortName);
    return o ? o->oid : 0;
}

bool Session::isReadOnlyMethod(const QString &method)
{
    static const QRegularExpression read(QStringLiteral(
        "^(Get[A-Z]\\w*|Browse[A-Z]\\w*|Load|UnifiedSearch|UnifiedAutocomplete|RetainPage|ReleasePage|Dispose|Destroy|Virtual[A-Za-z]*Query|ChannelQuery|GenreQuery)$"));
    return read.match(method).hasMatch();
}

namespace {
bool dryRun()
{
    static const bool on = qEnvironmentVariableIntValue("LOOM_DRY_RUN") == 1
                        || qEnvironmentVariableIntValue("DUXROON_DRY_RUN") == 1;
    return on;
}
} // namespace

void Session::call(quint64 oid, const QString &service, const QString &method, const QStringList &paramTypes,
                   const QByteArray &args, Remoting::Callback cb, int timeoutMs)
{
    if (dryRun() && !isReadOnlyMethod(method)) {
        qWarning("loom: dry-run: not sent %s::%s @%llu args %s", qPrintable(service), qPrintable(method), oid, args.toHex().constData());
        QTimer::singleShot(0, this, [cb = std::move(cb)] { CallResult r; r.status = QStringLiteral("DryRun"); cb(r); });
        return;
    }
    m_remoting->call(oid, methodSignature(service, method, paramTypes), args, std::move(cb), timeoutMs);
}

void Session::callNoReply(quint64 oid, const QString &service, const QString &method, const QStringList &paramTypes,
                          const QByteArray &args)
{
    if (dryRun() && !isReadOnlyMethod(method)) {
        qWarning("duxroon: dry-run: not sent %s::%s @%llu args %s", qPrintable(service), qPrintable(method), oid, args.toHex().constData());
        return;
    }
    m_remoting->callNoReply(oid, methodSignature(service, method, paramTypes), args);
}

} // namespace loom::intern
