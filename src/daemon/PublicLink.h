// The public Extension API half of the hybrid backend: zones, now playing,
// volume, seek and transport over MOO/1 (transport:2). The internal protocol
// half (LiveSource) does everything else; the two links fail independently.
#pragma once

#include "Sood.h"
#include "moo/MooClient.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QTimer>

namespace loom {

class RoonController;

class PublicLink : public QObject {
    Q_OBJECT
public:
    explicit PublicLink(RoonController *roon, QObject *parent = nullptr);
    void connectTo(const CoreInfo &core);
    void forgetPairing();
    // Quit: close the link without the reconnect machinery reacting.
    void shutdown();
    ~PublicLink() override { shutdown(); }

    // Per-host extension_id so multiple machines running DuxRoon never kick each other off the Core.
    static QString extensionId();
    static QString displayName();

private:
    void start();
    void onRegistered();
    void onZones(const moo::Message &m);
    void publishZones();
    void publishPlayback(bool exactTick = false);
    void handleCommand(const QString &command, const QVariantMap &args);
    QVariantMap toUi(const QJsonObject &zone) const;
    QJsonObject outputOf(const QString &outputId) const;

    RoonController *m_roon;
    moo::MooClient *m_moo = nullptr;
    CoreInfo m_core;
    bool m_haveCore = false;
    QHash<QString, QJsonObject> m_zones;   // zone_id -> zone as the Core sent it
    QStringList m_order;                   // zone order as first seen
    QTimer m_retry;
    int m_attempt = 0;
};

} // namespace loom
