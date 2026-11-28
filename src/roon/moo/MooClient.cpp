#include "MooClient.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

namespace loom::moo {

QByteArray encode(const QString &verb, const QString &name, int requestId, const QJsonObject *body)
{
    QByteArray out = "MOO/1 " + verb.toUtf8() + ' ' + name.toUtf8() + "\nRequest-Id: " + QByteArray::number(requestId) + '\n';
    if (body) {
        const QByteArray json = QJsonDocument(*body).toJson(QJsonDocument::Compact);
        out += "Content-Length: " + QByteArray::number(json.size()) + "\nContent-Type: application/json\n\n" + json;
    } else {
        out += '\n';
    }
    return out;
}

std::optional<Message> decode(const QByteArray &frame)
{
    const qsizetype split = frame.indexOf("\n\n");
    const QByteArray head = split >= 0 ? frame.left(split) : frame;
    const QByteArray body = split >= 0 ? frame.mid(split + 2) : QByteArray();
    const QList<QByteArray> lines = head.split('\n');
    if (lines.isEmpty() || !lines.first().startsWith("MOO/"))
        return std::nullopt;
    // "MOO/1 VERB name..."
    const QByteArray first = lines.first();
    const qsizetype s1 = first.indexOf(' ');
    const qsizetype s2 = first.indexOf(' ', s1 + 1);
    if (s1 < 0 || s2 < 0)
        return std::nullopt;
    Message m;
    m.verb = QString::fromUtf8(first.mid(s1 + 1, s2 - s1 - 1));
    m.name = QString::fromUtf8(first.mid(s2 + 1));
    QByteArray contentType;
    for (qsizetype i = 1; i < lines.size(); ++i) {
        const QByteArray &l = lines.at(i);
        const qsizetype c = l.indexOf(':');
        if (c < 0)
            continue;
        const QByteArray key = l.left(c).trimmed();
        const QByteArray value = l.mid(c + 1).trimmed();
        if (key == "Request-Id")
            m.requestId = value.toInt();
        else if (key == "Content-Type")
            contentType = value;
    }
    if (contentType == "application/json" && !body.isEmpty())
        m.body = QJsonDocument::fromJson(body).object();
    return m;
}

MooClient::MooClient(ExtensionInfo info, QString statePath, QObject *parent)
    : QObject(parent)
    , m_info(std::move(info))
    , m_statePath(std::move(statePath))
{
    connect(&m_ws, &QWebSocket::connected, this, &MooClient::startRegistration);
    connect(&m_ws, &QWebSocket::binaryMessageReceived, this, &MooClient::onBinary);
    connect(&m_ws, &QWebSocket::textMessageReceived, this, [this](const QString &t) { onBinary(t.toUtf8()); });
    connect(&m_ws, &QWebSocket::disconnected, this, [this] {
        const QString reason = m_ws.closeReason().isEmpty() ? QStringLiteral("Core closed the connection") : m_ws.closeReason();
        const auto pending = std::exchange(m_pending, {});
        m_statusSubscriptions.clear();
        setState(State::Closed);
        emit closed(reason);
    });
}

MooClient::~MooClient()
{
    // ~QWebSocket closes and emits disconnected after m_pending is gone: unhook first.
    m_ws.disconnect(this);
    m_pending.clear();
    m_ws.abort();
}

void MooClient::setState(State s)
{
    if (m_state == s)
        return;
    m_state = s;
    emit stateChanged(s);
}

void MooClient::open(const QString &host, quint16 port)
{
    setState(State::Connecting);
    m_ws.open(QUrl(QStringLiteral("ws://%1:%2/api").arg(host).arg(port)));
}

void MooClient::close()
{
    m_ws.close();
}

int MooClient::request(const QString &name, const QJsonObject &body, Callback cb)
{
    const int id = m_nextId++;
    if (cb)
        m_pending.insert(id, std::move(cb));
    m_ws.sendBinaryMessage(encode(QStringLiteral("REQUEST"), name, id, body.isEmpty() ? nullptr : &body));
    return id;
}

void MooClient::reply(int requestId, const QString &verb, const QString &name, const QJsonObject &body)
{
    m_ws.sendBinaryMessage(encode(verb, name, requestId, &body));
}

QString MooClient::loadToken(const QString &coreId) const
{
    QFile f(m_statePath);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("tokens")).toObject().value(coreId).toString();
}

void MooClient::saveToken(const QString &coreId, const QString &token)
{
    QJsonObject root;
    {
        QFile f(m_statePath);
        if (f.open(QIODevice::ReadOnly))
            root = QJsonDocument::fromJson(f.readAll()).object();
    }
    QJsonObject tokens = root.value(QStringLiteral("tokens")).toObject();
    tokens.insert(coreId, token);
    root.insert(QStringLiteral("tokens"), tokens);
    QDir().mkpath(QFileInfo(m_statePath).absolutePath());
    QSaveFile f(m_statePath);   // atomic, and private: it's a credential
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write(QJsonDocument(root).toJson());
    f.commit();
}

void MooClient::startRegistration()
{
    request(QStringLiteral("com.roonlabs.registry:1/info"), {}, [this](const Message &info) {
        m_coreId = info.body.value(QStringLiteral("core_id")).toString();
        m_coreName = info.body.value(QStringLiteral("display_name")).toString();
        QJsonObject reg{
            {QStringLiteral("extension_id"), m_info.extensionId},
            {QStringLiteral("display_name"), m_info.displayName},
            {QStringLiteral("display_version"), m_info.displayVersion},
            {QStringLiteral("publisher"), m_info.publisher},
            {QStringLiteral("email"), m_info.email},
            {QStringLiteral("website"), m_info.website},
            {QStringLiteral("description"), m_info.description},
            {QStringLiteral("required_services"), QJsonArray{QStringLiteral("com.roonlabs.transport:2")}},
            {QStringLiteral("optional_services"), QJsonArray{}},
            {QStringLiteral("provided_services"), QJsonArray{QStringLiteral("com.roonlabs.ping:1"), QStringLiteral("com.roonlabs.status:1")}},
        };
        const QString token = loadToken(m_coreId);
        if (!token.isEmpty())
            reg.insert(QStringLiteral("token"), token);
        setState(State::WaitingForApproval);
        request(QStringLiteral("com.roonlabs.registry:1/register"), reg, [this](const Message &r) {
            if (r.name != QLatin1String("Registered"))
                return;   // not enabled yet: Roon answers once the user enables us
            const QString core = r.body.value(QStringLiteral("core_id")).toString(m_coreId);
            saveToken(core, r.body.value(QStringLiteral("token")).toString());
            m_coreId = core;
            setState(State::Registered);
            emit registered(m_coreId, r.body.value(QStringLiteral("display_name")).toString(m_coreName));
        });
    });
}

void MooClient::setStatus(const QString &message, bool isError)
{
    m_statusMessage = message;
    m_statusError = isError;
    const QJsonObject body{{QStringLiteral("message"), message}, {QStringLiteral("is_error"), isError}};
    for (int id : std::as_const(m_statusSubscriptions))
        reply(id, QStringLiteral("CONTINUE"), QStringLiteral("Changed"), body);
}

void MooClient::onServerRequest(const Message &m)
{
    const QJsonObject status{{QStringLiteral("message"), m_statusMessage}, {QStringLiteral("is_error"), m_statusError}};
    if (m.name == QLatin1String("com.roonlabs.ping:1/ping")) {
        reply(m.requestId, QStringLiteral("COMPLETE"), QStringLiteral("Success"), {});
    } else if (m.name == QLatin1String("com.roonlabs.status:1/get_status")) {
        reply(m.requestId, QStringLiteral("COMPLETE"), QStringLiteral("Success"), status);
    } else if (m.name == QLatin1String("com.roonlabs.status:1/subscribe_status")) {
        m_statusSubscriptions.append(m.requestId);
        reply(m.requestId, QStringLiteral("CONTINUE"), QStringLiteral("Subscribed"), status);
    } else if (m.name == QLatin1String("com.roonlabs.status:1/unsubscribe_status")) {
        m_statusSubscriptions.clear();
        reply(m.requestId, QStringLiteral("COMPLETE"), QStringLiteral("Unsubscribed"), {});
    } else {
        reply(m.requestId, QStringLiteral("COMPLETE"), QStringLiteral("InvalidRequest"),
              {{QStringLiteral("error"), QStringLiteral("unknown request: %1").arg(m.name)}});
    }
}

void MooClient::onBinary(const QByteArray &frame)
{
    const auto m = decode(frame);
    if (!m)
        return;
    if (m->verb == QLatin1String("REQUEST")) {
        onServerRequest(*m);
        return;
    }
    auto it = m_pending.find(m->requestId);
    if (it == m_pending.end())
        return;
    const Callback cb = *it;
    if (m->verb == QLatin1String("COMPLETE"))
        m_pending.erase(it);
    cb(*m);
}

} // namespace loom::moo
