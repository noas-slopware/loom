// MPRIS2 D-Bus media player service for loomd (org.mpris.MediaPlayer2.loom).
// Automatically yields (disables itself) when the DMS Roon extension
// (org.mpris.MediaPlayer2.roon) is registered on the session bus.
#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class QDBusServiceWatcher;

namespace loom {

class RoonController;
class MprisService;

class MprisRootAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")

    Q_PROPERTY(bool CanQuit READ canQuit CONSTANT)
    Q_PROPERTY(bool CanRaise READ canRaise CONSTANT)
    Q_PROPERTY(bool HasTrackList READ hasTrackList CONSTANT)
    Q_PROPERTY(QString Identity READ identity CONSTANT)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry CONSTANT)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes CONSTANT)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes CONSTANT)

public:
    explicit MprisRootAdaptor(MprisService *parent);

    bool canQuit() const { return false; }
    bool canRaise() const { return false; }
    bool hasTrackList() const { return false; }
    QString identity() const { return QStringLiteral("Loom"); }
    QString desktopEntry() const { return QStringLiteral("codes.noa.Loom"); }
    QStringList supportedUriSchemes() const { return {}; }
    QStringList supportedMimeTypes() const { return {}; }

public slots:
    void Raise() {}
    void Quit() {}
};

class MprisPlayerAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")

    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(QString LoopStatus READ loopStatus WRITE setLoopStatus)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(bool Shuffle READ shuffle WRITE setShuffle)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(double MinimumRate READ minimumRate CONSTANT)
    Q_PROPERTY(double MaximumRate READ maximumRate CONSTANT)
    Q_PROPERTY(bool CanGoNext READ canGoNext CONSTANT)
    Q_PROPERTY(bool CanGoPrevious READ canGoPrevious CONSTANT)
    Q_PROPERTY(bool CanPlay READ canPlay CONSTANT)
    Q_PROPERTY(bool CanPause READ canPause CONSTANT)
    Q_PROPERTY(bool CanSeek READ canSeek CONSTANT)
    Q_PROPERTY(bool CanControl READ canControl CONSTANT)

public:
    explicit MprisPlayerAdaptor(MprisService *parent);

    QString playbackStatus() const;
    QString loopStatus() const;
    void setLoopStatus(const QString &status);
    double rate() const { return 1.0; }
    void setRate(double) {}
    bool shuffle() const;
    void setShuffle(bool on);
    QVariantMap metadata() const;
    double volume() const;
    void setVolume(double v);
    qlonglong position() const;
    double minimumRate() const { return 1.0; }
    double maximumRate() const { return 1.0; }
    bool canGoNext() const { return true; }
    bool canGoPrevious() const { return true; }
    bool canPlay() const { return true; }
    bool canPause() const { return true; }
    bool canSeek() const { return true; }
    bool canControl() const { return true; }

public slots:
    void Next();
    void Previous();
    void Pause();
    void PlayPause();
    void Stop();
    void Play();
    void Seek(qlonglong offsetUs);
    void SetPosition(const QDBusObjectPath &trackId, qlonglong positionUs);
    void OpenUri(const QString &uri) { Q_UNUSED(uri); }

signals:
    void Seeked(qlonglong Position);

private:
    MprisService *m_svc;
};

class MprisService : public QObject {
    Q_OBJECT
public:
    explicit MprisService(RoonController *roon, QObject *parent = nullptr);
    ~MprisService() override;

    RoonController *roon() const { return m_roon; }

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }
    bool isActive() const { return m_registered; }
    bool isDmsDetected() const { return m_dmsDetected; }
    QVariantMap status() const;

    QString playbackStatus() const;
    QString loopStatus() const;
    bool shuffle() const;
    QVariantMap metadata() const;
    double volume() const;
    qlonglong positionUs() const;

    void setLoopStatus(const QString &status);
    void setShuffle(bool on);
    void setVolume(double v);
    void play();
    void pause();
    void playPause();
    void stop();
    void next();
    void previous();
    void seekOffsetUs(qlonglong offsetUs);
    void setPositionUs(qlonglong positionUs);

private:
    void checkDmsService();
    void updateRegistration();
    void publishStatus();
    void notifyPropertiesChanged(const QVariantMap &changed);
    void syncPlaybackState();

    RoonController *m_roon;
    MprisRootAdaptor *m_rootAdaptor = nullptr;
    MprisPlayerAdaptor *m_playerAdaptor = nullptr;
    QDBusServiceWatcher *m_watcher = nullptr;

    bool m_enabled = true;
    bool m_dmsDetected = false;
    bool m_registered = false;
    bool m_dryRun = false;

    QString m_lastStatus;
    QVariantMap m_lastMetadata;
    QString m_lastLoop;
    bool m_lastShuffle = false;
    double m_lastVolume = -1.0;
};

} // namespace loom
