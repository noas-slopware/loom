// Roon's public Extension API: MOO/1 over a WebSocket (ws://<core>:<http_port>/api).
// Message layout per rust-roon-api's moo.rs (MIT):
//   MOO/1 <VERB> <name>\nRequest-Id: <n>\n[Content-Length: <len>\nContent-Type: application/json\n]\n<body>
// VERB is REQUEST (name = service/method), CONTINUE or COMPLETE (name = status).
// Pairing: registry:1/info, then registry:1/register (with a saved token); the Core
// answers CONTINUE Registered {core_id, token} once the extension is enabled in
// Roon's Settings > Extensions. We provide ping:1 and status:1, require transport:2.
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QWebSocket>
#include <functional>

namespace loom::moo {

struct Message {
    QString verb;      // REQUEST, CONTINUE, COMPLETE
    QString name;      // "Success", "Changed", ... or "service/method" for REQUEST
    int requestId = -1;
    QJsonObject body;
};

QByteArray encode(const QString &verb, const QString &name, int requestId, const QJsonObject *body);
std::optional<Message> decode(const QByteArray &frame);

class MooClient : public QObject {
    Q_OBJECT
public:
    enum class State { Idle, Connecting, WaitingForApproval, Registered, Closed };
    Q_ENUM(State)

    struct ExtensionInfo {
        QString extensionId, displayName, displayVersion, publisher, email, website, description;
    };
    using Callback = std::function<void(const Message &)>;

    explicit MooClient(ExtensionInfo info, QString statePath, QObject *parent = nullptr);
    ~MooClient() override;

    void open(const QString &host, quint16 port);
    void close();
    State state() const { return m_state; }
    QString coreId() const { return m_coreId; }
    QString coreName() const { return m_coreName; }

    // Every CONTINUE and the final COMPLETE for this request go to cb.
    int request(const QString &name, const QJsonObject &body, Callback cb = {});
    void setStatus(const QString &message, bool isError);

signals:
    void stateChanged(State state);
    void registered(const QString &coreId, const QString &coreName);
    void closed(const QString &reason);

private:
    void onBinary(const QByteArray &frame);
    void onServerRequest(const Message &m);
    void reply(int requestId, const QString &verb, const QString &name, const QJsonObject &body);
    void startRegistration();
    void setState(State s);
    QString loadToken(const QString &coreId) const;
    void saveToken(const QString &coreId, const QString &token);

    ExtensionInfo m_info;
    QString m_statePath;
    QWebSocket m_ws;
    State m_state = State::Idle;
    int m_nextId = 0;
    QHash<int, Callback> m_pending;
    QString m_coreId, m_coreName;
    QString m_statusMessage;
    bool m_statusError = false;
    QList<int> m_statusSubscriptions;
};

} // namespace loom::moo
