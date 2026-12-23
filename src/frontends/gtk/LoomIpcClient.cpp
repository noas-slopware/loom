#include "LoomIpcClient.h"

#include "base/PeerExe.h"

#include <gio/gunixsocketaddress.h>
#include <unistd.h>

#include <cstdlib>
#include <cstring>

namespace loom::gtk {

namespace {

std::string findDaemonBinary(backend::Kind kind)
{
    const std::string name = backend::daemonName(kind);
    const char *home = g_get_home_dir();
    std::vector<std::string> candidates;
    if (home && *home)
        candidates.push_back(std::string(home) + "/.local/bin/" + name);
    candidates.push_back("/usr/local/bin/" + name);
    candidates.push_back("/usr/bin/" + name);
    for (const auto &c : candidates) {
        if (g_file_test(c.c_str(), G_FILE_TEST_IS_EXECUTABLE))
            return c;
    }
    return name;
}

std::string nodeToCompactJson(JsonNode *node)
{
    JsonGenerator *gen = json_generator_new();
    json_generator_set_root(gen, node);
    gsize len = 0;
    gchar *str = json_generator_to_data(gen, &len);
    std::string out(str ? str : "", len);
    g_free(str);
    g_object_unref(gen);
    return out;
}

} // namespace

LoomIpcClient::LoomIpcClient()
    : m_socketName(backend::defaultSocket(m_kind))
{
}

void LoomIpcClient::setKind(backend::Kind kind)
{
    m_kind = kind;
    m_socketName = backend::defaultSocket(kind);
}

bool LoomIpcClient::isDefaultSocket() const
{
    return (m_socketName.starts_with('/') ? m_socketName : "/tmp/" + m_socketName) == backend::defaultSocket(m_kind);
}

LoomIpcClient::~LoomIpcClient()
{
    stop();
}

void LoomIpcClient::start()
{
    if (m_started)
        return;
    m_started = true;
    m_spawnedOnce = false;
    tryConnect();
}

void LoomIpcClient::stop()
{
    m_started = false;
    if (m_retryId) {
        g_source_remove(m_retryId);
        m_retryId = 0;
    }
    if (m_cancel) {
        g_cancellable_cancel(m_cancel);
        g_clear_object(&m_cancel);
    }
    g_clear_object(&m_in);
    m_out = nullptr;
    if (m_conn) {
        g_io_stream_close(G_IO_STREAM(m_conn), nullptr, nullptr);
        g_clear_object(&m_conn);
    }
    m_connected = m_accepted = false;
}

void LoomIpcClient::scheduleRetry(guint ms)
{
    if (!m_started || m_retryId)
        return;
    m_retryId = g_timeout_add(ms, &LoomIpcClient::onRetryTimer, this);
}

gboolean LoomIpcClient::onRetryTimer(gpointer userData)
{
    auto *self = static_cast<LoomIpcClient *>(userData);
    self->m_retryId = 0;
    self->tryConnect();
    return G_SOURCE_REMOVE;
}

bool LoomIpcClient::trySpawnDaemon(bool replace)
{
    const std::string bin = findDaemonBinary(m_kind);
    std::vector<std::string> args = {bin};
    if (!isDefaultSocket()) {
        args.push_back("--socket");
        args.push_back(m_socketName);
    }
    if (m_dryRun)
        args.push_back("--dry-run");
    if (replace)
        args.push_back("--replace");
    std::vector<char *> argv;
    for (auto &a : args)
        argv.push_back(a.data());
    argv.push_back(nullptr);
    GError *err = nullptr;
    const gboolean ok = g_spawn_async(nullptr, argv.data(), nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, &err);
    if (!ok) {
        if (err) {
            g_warning("loom-gtk: failed to spawn %s: %s", backend::daemonName(m_kind), err->message);
            g_error_free(err);
        }
        return false;
    }
    return true;
}

void LoomIpcClient::tryConnect()
{
    if (!m_started || m_connected)
        return;
    const std::string path = (m_socketName.rfind('/', 0) == 0) ? m_socketName : ("/tmp/" + m_socketName);
    GSocketAddress *addr = g_unix_socket_address_new(path.c_str());
    GSocketClient *client = g_socket_client_new();
    GError *err = nullptr;
    GSocketConnection *conn = g_socket_client_connect(client, G_SOCKET_CONNECTABLE(addr), nullptr, &err);
    g_object_unref(client);
    g_object_unref(addr);

    if (!conn) {
        if (err)
            g_error_free(err);
        // Only the user's own daemon is started on demand. A named socket is a test, a mock or another instance: a
        // loomd started for it would use the user's Core identity (her config and token) and fight her loomd.
        // (arcd has no dry run: a test names its socket.)
        if (isDefaultSocket() && !(m_dryRun && m_kind == backend::Kind::Arcd) && !m_spawnedOnce && trySpawnDaemon()) {
            m_spawnedOnce = true;
            scheduleRetry(300);
            return;
        }
        scheduleRetry(1000);
        return;
    }

    m_conn = conn;
    m_connected = true;
    m_spawnedOnce = false;
    m_cancel = g_cancellable_new();
    m_in = g_data_input_stream_new(g_io_stream_get_input_stream(G_IO_STREAM(m_conn)));
    g_data_input_stream_set_newline_type(m_in, G_DATA_STREAM_NEWLINE_TYPE_LF);
    g_buffered_input_stream_set_buffer_size(G_BUFFERED_INPUT_STREAM(m_in), 65536);
    m_out = g_io_stream_get_output_stream(G_IO_STREAM(m_conn));

    m_accepted = false;
    write(R"({"v":1,"cmd":"hello","client":"loom-gtk","role":"ui","subscribe":"full"})");
    readNextLine();
}

void LoomIpcClient::onHello(JsonObject *msg)
{
    const char *kind = json_object_get_string_member_with_default(msg, "backend", "");
    // Before anything else: the other mode's daemon is left alone, never replaced or stopped (docs/arc-ipc.md).
    if (!backend::matches(m_kind, kind ? kind : "")) {
        const std::string why = backend::wrongDaemonText(m_kind);
        g_warning("loom-gtk: %s", why.c_str());
        stop();
        if (m_onWrong)
            m_onWrong(why);
        return;
    }
    m_accepted = true;
    // The user's own daemon running a program that was replaced on disk (a package upgrade; base/PeerExe.h): start the
    // installed one with --replace, which stops this one and takes over; the retry after the drop reconnects to it.
    if (isDefaultSocket()) {
        GSocket *sock = g_socket_connection_get_socket(m_conn);
        if (sock && loom::base::peerExecutableReplaced(g_socket_get_fd(sock))) {
            g_message("loom-gtk: %s runs a program that was replaced on disk; starting the installed one", backend::daemonName(m_kind));
            trySpawnDaemon(true);
        }
    }
    if (m_onConn)
        m_onConn(true);
}

void LoomIpcClient::readNextLine()
{
    if (!m_in || !m_cancel)
        return;
    g_data_input_stream_read_line_async(m_in, G_PRIORITY_DEFAULT, m_cancel, &LoomIpcClient::onLineRead, this);
}

void LoomIpcClient::onLineRead(GObject *src, GAsyncResult *res, gpointer userData)
{
    auto *self = static_cast<LoomIpcClient *>(userData);
    GError *err = nullptr;
    gsize len = 0;
    gchar *line = g_data_input_stream_read_line_finish_utf8(G_DATA_INPUT_STREAM(src), res, &len, &err);
    if (err) {
        const bool cancelled = g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED);
        g_error_free(err);
        if (!cancelled)
            self->handleDisconnect();
        return;
    }
    if (!line) {
        self->handleDisconnect();
        return;
    }
    if (len > 0) {
        JsonParser *parser = json_parser_new();
        if (json_parser_load_from_data(parser, line, gssize(len), nullptr)) {
            JsonNode *root = json_parser_get_root(parser);
            if (root && JSON_NODE_HOLDS_OBJECT(root)) {
                JsonObject *obj = json_node_get_object(root);
                const char *ev = json_object_has_member(obj, "event") ? json_object_get_string_member(obj, "event") : "";
                if (ev && std::strcmp(ev, "hello") == 0)
                    self->onHello(obj);
                if (ev && std::strcmp(ev, "result") == 0 && json_object_has_member(obj, "id")) {
                    const auto it = self->m_requests.find(int(json_object_get_int_member(obj, "id")));
                    if (it != self->m_requests.end()) {
                        const ReplyCallback done = std::move(it->second);
                        self->m_requests.erase(it);
                        const bool ok = json_object_get_boolean_member_with_default(obj, "ok", FALSE);
                        done(ok, json_object_get_member(obj, ok ? "result" : "error"));
                    }
                } else if (self->m_accepted && self->m_onMessage && ev && *ev) {
                    self->m_onMessage(ev, obj);
                }
            }
        }
        g_object_unref(parser);
    }
    g_free(line);
    if (self->m_connected)
        self->readNextLine();
}

void LoomIpcClient::handleDisconnect()
{
    const bool was = m_accepted;
    m_connected = m_accepted = false;
    if (m_cancel) {
        g_cancellable_cancel(m_cancel);
        g_clear_object(&m_cancel);
    }
    g_clear_object(&m_in);
    m_out = nullptr;
    if (m_conn) {
        g_io_stream_close(G_IO_STREAM(m_conn), nullptr, nullptr);
        g_clear_object(&m_conn);
    }
    if (was && m_onConn)
        m_onConn(false);
    failRequests();
    if (m_started)
        scheduleRetry(1000);
}

// Requests whose answer can't come any more.
void LoomIpcClient::failRequests()
{
    std::map<int, ReplyCallback> gone;
    gone.swap(m_requests);
    if (gone.empty())
        return;
    JsonNode *why = json_node_new(JSON_NODE_VALUE);
    json_node_set_string(why, (std::string(backend::daemonName(m_kind)) + " is not running").c_str());
    for (const auto &[id, done] : gone)
        done(false, why);
    json_node_unref(why);
}

void LoomIpcClient::sendJson(const std::string &jsonLine)
{
    if (m_accepted)
        write(jsonLine);
}

bool LoomIpcClient::write(const std::string &jsonLine)
{
    if (!m_connected || !m_out)
        return false;
    std::string data = jsonLine;
    if (data.empty() || data.back() != '\n')
        data.push_back('\n');
    gsize written = 0;
    GError *err = nullptr;
    if (!g_output_stream_write_all(m_out, data.data(), data.size(), &written, nullptr, &err)) {
        if (err)
            g_error_free(err);
        handleDisconnect();
        return false;
    }
    return true;
}

void LoomIpcClient::sendRequest(const std::string &method, JsonObject *args, ReplyCallback done)
{
    const int id = ++m_lastRequest;
    m_requests[id] = std::move(done);
    if (!m_accepted) {
        failRequests();
        return;
    }
    JsonObject *obj = json_object_new();
    json_object_set_string_member(obj, "cmd", "call");
    json_object_set_int_member(obj, "id", id);
    json_object_set_string_member(obj, "method", method.c_str());
    json_object_set_object_member(obj, "args", args ? json_object_ref(args) : json_object_new());
    JsonNode *node = json_node_new(JSON_NODE_OBJECT);
    json_node_take_object(node, obj);
    sendJson(nodeToCompactJson(node));
    json_node_unref(node);
}

void LoomIpcClient::sendCall(const std::string &method, JsonObject *args)
{
    JsonObject *obj = json_object_new();
    json_object_set_string_member(obj, "cmd", "call");
    json_object_set_string_member(obj, "method", method.c_str());
    json_object_set_object_member(obj, "args", args ? json_object_ref(args) : json_object_new());
    JsonNode *node = json_node_new(JSON_NODE_OBJECT);
    json_node_take_object(node, obj);
    sendJson(nodeToCompactJson(node));
    json_node_unref(node);
}

void LoomIpcClient::sendSetProp(const std::string &name, JsonNode *value)
{
    JsonObject *obj = json_object_new();
    json_object_set_string_member(obj, "cmd", "setProp");
    json_object_set_string_member(obj, "name", name.c_str());
    json_object_set_member(obj, "value", value);
    JsonNode *node = json_node_new(JSON_NODE_OBJECT);
    json_node_take_object(node, obj);
    sendJson(nodeToCompactJson(node));
    json_node_unref(node);
}

void LoomIpcClient::sendFetchRows(const std::string &modelId, int start, int count)
{
    JsonObject *obj = json_object_new();
    json_object_set_string_member(obj, "cmd", "fetchRows");
    json_object_set_string_member(obj, "id", modelId.c_str());
    json_object_set_int_member(obj, "start", start);
    json_object_set_int_member(obj, "count", count);
    JsonNode *node = json_node_new(JSON_NODE_OBJECT);
    json_node_take_object(node, obj);
    sendJson(nodeToCompactJson(node));
    json_node_unref(node);
}

} // namespace loom::gtk
