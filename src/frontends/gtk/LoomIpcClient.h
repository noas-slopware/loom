// Pure GLib/GIO Unix-domain-socket IPC v1 client for loomd (zero Qt dependencies).
#pragma once

#include <gio/gio.h>
#include <json-glib/json-glib.h>

#include <functional>
#include <string>
#include <vector>

namespace loom::gtk {

class LoomIpcClient {
public:
    using MessageCallback = std::function<void(const std::string &event, JsonObject *msg)>;
    using ConnCallback = std::function<void(bool connected)>;

    LoomIpcClient();
    ~LoomIpcClient();

    void setSocketName(const std::string &name) { m_socketName = name; }
    void setDryRun(bool on) { m_dryRun = on; }
    bool dryRun() const { return m_dryRun; }
    const std::string &socketName() const { return m_socketName; }
    void setMessageCallback(MessageCallback cb) { m_onMessage = std::move(cb); }
    void setConnectionCallback(ConnCallback cb) { m_onConn = std::move(cb); }

    void start();
    void stop();
    bool isConnected() const { return m_connected; }

    void sendJson(const std::string &jsonLine);
    void sendCall(const std::string &method, JsonObject *args = nullptr);
    void sendSetProp(const std::string &name, JsonNode *value);
    void sendFetchRows(const std::string &modelId, int start, int count);

private:
    void tryConnect();
    bool trySpawnDaemon(bool replace = false);   // replace: `loomd --replace` (base/PeerExe.h)
    void readNextLine();
    void handleDisconnect();
    void scheduleRetry(guint ms);
    static gboolean onRetryTimer(gpointer userData);
    static void onLineRead(GObject *src, GAsyncResult *res, gpointer userData);

    std::string m_socketName;
    bool m_dryRun = false;
    bool m_started = false;
    bool m_connected = false;
    bool m_spawnedOnce = false;

    GSocketConnection *m_conn = nullptr;
    GDataInputStream *m_in = nullptr;
    GOutputStream *m_out = nullptr;
    GCancellable *m_cancel = nullptr;
    guint m_retryId = 0;

    MessageCallback m_onMessage;
    ConnCallback m_onConn;
};

} // namespace loom::gtk
