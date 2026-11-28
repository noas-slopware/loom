// Embedded native RAAT audio endpoint (libraat-endpoint.so) lifecycle manager for loomd.
// Toggleable at runtime via Settings; supports PipeWire, ALSA, and RAATflector (Tailscale/VPN).
#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

namespace loom {

class RoonController;

class RaatEndpointManager : public QObject {
    Q_OBJECT
public:
    explicit RaatEndpointManager(RoonController *roon, QObject *parent = nullptr);
    ~RaatEndpointManager() override;

    // Start on boot if user enabled it in QSettings (skipped in --dry-run).
    void startIfEnabled();
    void stop();
    void configure(const QVariantMap &patch);

    bool isRunning() const { return m_running; }
    QVariantMap state() const;

private:
    void applyState();
    void publish();
    static QString defaultName();

    RoonController *m_roon;
    bool m_enabled = false;
    bool m_running = false;
    QString m_backend;
    QString m_name;
    QString m_raatflectorServer;
    QString m_raatflectorToken;
    int m_managerPort = 0;
    int m_soodPort = 0;
    QString m_uniqueId;
    QString m_error;
};

} // namespace loom
