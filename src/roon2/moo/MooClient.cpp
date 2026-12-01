#include "MooClient.h"

#include "base/JsonWriter.h"
#include "base/Strings.h"
#include "base/System.h"

#include <format>

namespace loom::moo2 {

using namespace loom::base;

Bytes encode(const std::string &verb, const std::string &name, int requestId, const Json *body)
{
    Bytes out = "MOO/1 " + verb + ' ' + name + "\nRequest-Id: " + std::to_string(requestId) + '\n';
    if (body) {
        const std::string json = dumpJsonQtCompact(*body);   // QJsonDocument::Compact, byte for byte
        out += "Content-Length: " + std::to_string(json.size()) + "\nContent-Type: application/json\n\n" + json;
    } else {
        out += '\n';
    }
    return out;
}

std::optional<Message> decode(const Bytes &frame)
{
    const size_t split = frame.find("\n\n");
    const std::string head = split != std::string::npos ? frame.substr(0, split) : std::string(frame);
    const std::string body = split != std::string::npos ? frame.substr(split + 2) : std::string();
    const std::vector<std::string> lines = loom::base::split(head, '\n');
    if (lines.empty() || !lines.front().starts_with("MOO/"))
        return std::nullopt;
    // "MOO/1 VERB name..."
    const std::string &first = lines.front();
    const size_t s1 = first.find(' ');
    const size_t s2 = s1 == std::string::npos ? std::string::npos : first.find(' ', s1 + 1);
    if (s1 == std::string::npos || s2 == std::string::npos)
        return std::nullopt;
    Message m;
    m.verb = utf8Sanitized(first.substr(s1 + 1, s2 - s1 - 1));
    m.name = utf8Sanitized(first.substr(s2 + 1));
    std::string contentType;
    for (size_t i = 1; i < lines.size(); ++i) {
        const std::string &l = lines[i];
        const size_t c = l.find(':');
        if (c == std::string::npos)
            continue;
        const std::string_view key = trimmedAscii(std::string_view(l).substr(0, c));
        const std::string_view value = trimmedAscii(std::string_view(l).substr(c + 1));
        if (key == "Request-Id")
            m.requestId = parseInt32(value).value_or(0);   // QByteArray::toInt: 0 when invalid
        else if (key == "Content-Type")
            contentType = value;
    }
    if (contentType == "application/json" && !body.empty()) {
        m.body = parseJsonObject(body);
        normalizeQtNumbers(m.body);   // QJsonDocument::fromJson typing
    }
    return m;
}

MooClient::MooClient(ExtensionInfo info, std::string statePath, Loop &loop)
    : m_info(std::move(info)), m_statePath(std::move(statePath)), m_ws(loop)
{
    m_ws.onConnected = [this] { startRegistration(); };
    m_ws.onBinaryMessage = [this](const Bytes &frame) { onBinary(frame); };
    m_ws.onTextMessage = [this](const std::string &t) { onBinary(Bytes(t)); };
    m_ws.onDisconnected = [this] {
        const std::string reason = m_ws.closeReason().empty() ? "Core closed the connection" : m_ws.closeReason();
        const auto pending = std::exchange(m_pending, {});
        m_statusSubscriptions.clear();
        const Guard g = m_life.guard();
        setState(State::Closed);
        if (g)
            closed.emit(reason);
    };
}

MooClient::~MooClient()
{
    // The socket must not call back into us while we go.
    m_life.reset();
    m_ws.onConnected = nullptr;
    m_ws.onBinaryMessage = nullptr;
    m_ws.onTextMessage = nullptr;
    m_ws.onDisconnected = nullptr;
    m_pending.clear();
    m_ws.abort();
}

void MooClient::setState(State s)
{
    if (m_state == s)
        return;
    m_state = s;
    stateChanged.emit(s);
}

void MooClient::open(const std::string &host, uint16_t port)
{
    setState(State::Connecting);
    m_ws.open(host, port, "/api");
}

void MooClient::close()
{
    m_ws.close();
}

int MooClient::request(const std::string &name, const Json &body, Callback cb)
{
    const int id = m_nextId++;
    if (cb)
        m_pending[id] = std::move(cb);
    const bool empty = !body.is_object() || body.empty();
    m_ws.sendBinary(encode("REQUEST", name, id, empty ? nullptr : &body));
    return id;
}

void MooClient::reply(int requestId, const std::string &verb, const std::string &name, const Json &body)
{
    m_ws.sendBinary(encode(verb, name, requestId, &body));
}

std::string MooClient::loadToken(const std::string &coreId) const
{
    const auto data = readFile(m_statePath);
    if (!data)
        return {};
    return jstrictStr(jget(parseJsonObject(*data), "tokens"), coreId);
}

void MooClient::saveToken(const std::string &coreId, const std::string &token)
{
    Json root = Json::object();
    if (const auto data = readFile(m_statePath))
        root = parseJsonObject(*data);
    Json tokens = jget(root, "tokens").is_object() ? jget(root, "tokens") : Json::object();
    tokens[coreId] = token;
    root["tokens"] = tokens;
    mkpath(dirName(m_statePath));
    writeFileAtomic(m_statePath, dumpJsonQtIndented(root), mode_t(0600));   // private: it's a credential
}

void MooClient::startRegistration()
{
    request("com.roonlabs.registry:1/info", Json::object(), [this](const Message &info) {
        m_coreId = jstrictStr(info.body, "core_id");
        m_coreName = jstrictStr(info.body, "display_name");
        Json reg{
            {"extension_id", m_info.extensionId},
            {"display_name", m_info.displayName},
            {"display_version", m_info.displayVersion},
            {"publisher", m_info.publisher},
            {"email", m_info.email},
            {"website", m_info.website},
            {"description", m_info.description},
            {"required_services", Json::array({"com.roonlabs.transport:2"})},
            {"optional_services", Json::array()},
            {"provided_services", Json::array({"com.roonlabs.ping:1", "com.roonlabs.status:1"})},
        };
        const std::string token = loadToken(m_coreId);
        if (!token.empty())
            reg["token"] = token;
        setState(State::WaitingForApproval);
        request("com.roonlabs.registry:1/register", reg, [this](const Message &r) {
            if (r.name != "Registered")
                return;   // not enabled yet: Roon answers once the user enables us
            const std::string core = jstrictStr(r.body, "core_id", m_coreId);
            saveToken(core, jstrictStr(r.body, "token"));
            m_coreId = core;
            const Guard g = m_life.guard();
            setState(State::Registered);
            if (g)
                registered.emit(m_coreId, jstrictStr(r.body, "display_name", m_coreName));
        });
    });
}

void MooClient::setStatus(const std::string &message, bool isError)
{
    m_statusMessage = message;
    m_statusError = isError;
    const Json body{{"message", message}, {"is_error", isError}};
    for (int id : std::vector<int>(m_statusSubscriptions))
        reply(id, "CONTINUE", "Changed", body);
}

void MooClient::onServerRequest(const Message &m)
{
    const Json status{{"message", m_statusMessage}, {"is_error", m_statusError}};
    if (m.name == "com.roonlabs.ping:1/ping") {
        reply(m.requestId, "COMPLETE", "Success", Json::object());
    } else if (m.name == "com.roonlabs.status:1/get_status") {
        reply(m.requestId, "COMPLETE", "Success", status);
    } else if (m.name == "com.roonlabs.status:1/subscribe_status") {
        m_statusSubscriptions.push_back(m.requestId);
        reply(m.requestId, "CONTINUE", "Subscribed", status);
    } else if (m.name == "com.roonlabs.status:1/unsubscribe_status") {
        m_statusSubscriptions.clear();
        reply(m.requestId, "COMPLETE", "Unsubscribed", Json::object());
    } else {
        reply(m.requestId, "COMPLETE", "InvalidRequest", Json{{"error", std::format("unknown request: {}", m.name)}});
    }
}

void MooClient::onBinary(const Bytes &frame)
{
    const auto m = decode(frame);
    if (!m)
        return;
    if (m->verb == "REQUEST") {
        onServerRequest(*m);
        return;
    }
    const auto it = m_pending.find(m->requestId);
    if (it == m_pending.end())
        return;
    const Callback cb = it->second;
    if (m->verb == "COMPLETE")
        m_pending.erase(it);
    cb(*m);
}

} // namespace loom::moo2
