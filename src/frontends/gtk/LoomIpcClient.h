// Pure GLib/GIO Unix-domain-socket IPC v1 client for loomd, or for arcd with --arc (zero Qt dependencies).
#pragma once

#include "base/Backend.h"

#include <gio/gio.h>
#include <json-glib/json-glib.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace loom::gtk {

class LoomIpcClient {
public:
    using MessageCallback = std::function<void(const std::string &event, JsonObject *msg)>;
    using ConnCallback = std::function<void(bool connected)>;
    // A call's answer: its result, or the reason it failed (a string node). value is only valid inside the callback.
    using ReplyCallback = std::function<void(bool ok, JsonNode *value)>;

    LoomIpcClient();
    ~LoomIpcClient();

    void setSocketName(const std::string &name) { m_socketName = name; }
    // Which daemon this frontend talks to; before start(), and before setSocketName().
    void setKind(backend::Kind kind);
    backend::Kind kind() const { return m_kind; }
    void setDryRun(bool on) { m_dryRun = on; }
    bool dryRun() const { return m_dryRun; }
    const std::string &socketName() const { return m_socketName; }
    void setMessageCallback(MessageCallback cb) { m_onMessage = std::move(cb); }
    void setConnectionCallback(ConnCallback cb) { m_onConn = std::move(cb); }
    void setWrongDaemonCallback(std::function<void(const std::string &why)> cb) { m_onWrong = std::move(cb); }

    void start();
    void stop();
    // The user's own daemon running a program that was replaced on disk (a package upgrade; base/PeerExe.h): start the
    // installed one with --replace, which stops this one and takes over; the retry after the drop reconnects to it.
    void replaceOutdatedDaemon();
    bool isConnected() const { return m_accepted; }   // the hello came, from the right daemon

    void sendJson(const std::string &jsonLine);
    void sendCall(const std::string &method, JsonObject *args = nullptr);
    void sendRequest(const std::string &method, JsonObject *args, ReplyCallback done);
    void sendSetProp(const std::string &name, JsonNode *value);
    void sendFetchRows(const std::string &modelId, int start, int count);

private:
    void tryConnect();
    bool trySpawnDaemon(bool replace = false);   // replace: `loomd --replace` (base/PeerExe.h)
    void readNextLine();
    void onHello(JsonObject *msg);
    bool isDefaultSocket() const;
    bool write(const std::string &jsonLine);
    void failRequests();
    void handleDisconnect();
    void scheduleRetry(guint ms);
    static gboolean onRetryTimer(gpointer userData);
    static void onLineRead(GObject *src, GAsyncResult *res, gpointer userData);

    backend::Kind m_kind = backend::Kind::Loomd;
    std::string m_socketName;
    bool m_dryRun = false;
    bool m_started = false;
    bool m_connected = false;
    bool m_accepted = false;
    bool m_spawnedOnce = false;
    bool m_replacing = false;   // --replace was started for this connection

    GSocketConnection *m_conn = nullptr;
    GDataInputStream *m_in = nullptr;
    GOutputStream *m_out = nullptr;
    GCancellable *m_cancel = nullptr;
    guint m_retryId = 0;

    MessageCallback m_onMessage;
    ConnCallback m_onConn;
    std::function<void(const std::string &)> m_onWrong;
    std::map<int, ReplyCallback> m_requests;
    int m_lastRequest = 0;
};

} // namespace loom::gtk
