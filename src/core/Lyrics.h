// Lyrics for what plays. Sources, best first:
//  1. Dux Modular Shell's lyrics engine (DmsLyrics): the user's DMS providers,
//     often word-synced with voices (duets, background vocals).
//  2. Roon's Library::GetLyrics: line-synced LRC and/or plain text.
// Tracks the current line and word with one single-shot timer armed for the
// next timestamp while playing; nothing runs while paused.
#pragma once

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QVariantList>

namespace loom {

struct LyricWord {
    qint64 ms = 0;
    qint64 endMs = 0;
    QString text;
};

struct LyricLine {
    qint64 ms = 0;
    qint64 endMs = 0;   // 0 = until the next line
    QString text;
    QList<LyricWord> words;
    int voice = 0;          // 0 = first singer, 1 = second (duets), ...
    bool background = false;
};

// "[mm:ss.xx]text" lines; several timestamps per line allowed; [ar:..] style tags skipped.
QList<LyricLine> parseLrc(const QString &lrc);
// DMS lyrics.get result -> lines (seconds -> ms, voices numbered by first appearance).
QList<LyricLine> parseDmsSynced(const QJsonObject &result);

class Lyrics : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool synced READ synced NOTIFY changed)
    Q_PROPERTY(bool wordSynced READ wordSynced NOTIFY changed)
    Q_PROPERTY(bool instrumental READ instrumental NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    // [{ ms, text, words: [{ ms, text }], voice, background }]
    Q_PROPERTY(QVariantList lines READ lines NOTIFY changed)
    Q_PROPERTY(QString plain READ plain NOTIFY changed)
    Q_PROPERTY(QString source READ source NOTIFY changed)   // "Apple Music", "Roon", ...
    Q_PROPERTY(int current READ current NOTIFY currentChanged)
    Q_PROPERTY(int currentWord READ currentWord NOTIFY currentChanged)   // sung words in the current line
    // The playback clock runs (word sweeps animate only while it does).
    Q_PROPERTY(bool playing READ playing NOTIFY currentChanged)
public:
    explicit Lyrics(QObject *parent = nullptr);

    bool available() const { return !m_lines.isEmpty() || !m_plain.isEmpty() || m_instrumental; }
    bool synced() const { return !m_lines.isEmpty(); }
    bool wordSynced() const;
    bool instrumental() const { return m_instrumental; }
    bool loading() const { return m_loading; }
    QVariantList lines() const;
    QString plain() const { return m_plain; }
    QString rawLrc() const { return m_rawLrc; }
    QString source() const { return m_source; }
    int current() const { return m_current; }
    int currentWord() const { return m_currentWord; }
    bool playing() const { return m_playing; }
    // Where playback is now, in ms (anchor + time since), for a word's sweep start.
    Q_INVOKABLE qint64 nowMs() const { return positionMs(); }

    void setLoading();
    void set(const QString &lrc, const QString &plain, const QString &source);
    void setDms(const QJsonObject &result);
    void clear();
    // Where playback is now, and whether the clock runs.
    // exactTick = true when this came directly from Roon's zones_seek_changed whole-second tick.
    void setPosition(qint64 ms, bool playing, bool exactTick = false);
    // Explicit user seek: re-anchor immediately, pin the clicked line during lead-in,
    // and ignore stale pre-seek ticks briefly.
    void seekTo(qint64 ms, qint64 pinLineAtMs = -1);

signals:
    void changed();
    void currentChanged();

private:
    qint64 rawPositionMs() const;
    qint64 positionMs() const;
    void update();

    QList<LyricLine> m_lines;
    QString m_plain;
    QString m_rawLrc;
    QString m_source;
    bool m_instrumental = false;
    bool m_loading = false;
    int m_current = -1;
    int m_currentWord = 0;
    int m_pinnedLine = -1;
    qint64 m_anchorMs = 0;
    qint64 m_floorMs = 0;
    qint64 m_seekTargetMs = -1;
    bool m_playing = false;
    QElapsedTimer m_clock;
    QElapsedTimer m_seekGuard;
    QTimer m_next;
};

} // namespace loom
