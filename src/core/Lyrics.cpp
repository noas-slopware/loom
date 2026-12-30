#include "Lyrics.h"

#include <QJsonArray>
#include <QRegularExpression>

namespace loom {

QList<LyricLine> parseLrc(const QString &lrc)
{
    static const QRegularExpression stamp(QStringLiteral("\\[(\\d+):(\\d+(?:[.:]\\d+)?)\\]"));
    QList<LyricLine> out;
    const QStringList rows = lrc.split(QLatin1Char('\n'));
    for (const QString &raw : rows) {
        const QString row = raw.trimmed();
        QList<qint64> times;
        qsizetype pos = 0;
        // All leading timestamps, then the text.
        for (;;) {
            const auto m = stamp.match(row, pos, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption);
            if (!m.hasMatch())
                break;
            const qint64 min = m.captured(1).toLongLong();
            const double sec = QString(m.captured(2)).replace(QLatin1Char(':'), QLatin1Char('.')).toDouble();
            times.append(min * 60000 + qint64(sec * 1000.0 + 0.5));
            pos = m.capturedEnd();
        }
        if (times.isEmpty())
            continue;   // metadata tags like [ar:...] and blank rows
        const QString text = row.mid(pos).trimmed();
        for (qint64 t : times) {
            LyricLine l;
            l.ms = t;
            l.text = text;
            out.append(l);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const LyricLine &a, const LyricLine &b) { return a.ms < b.ms; });
    return out;
}

QList<LyricLine> parseDmsSynced(const QJsonObject &result)
{
    QList<LyricLine> out;
    QStringList voiceOrder;
    auto ms = [](const QJsonValue &v) { return qint64(v.toDouble() * 1000.0 + 0.5); };
    for (const QJsonValue &v : result.value(QStringLiteral("synced")).toArray()) {
        const QJsonObject o = v.toObject();
        if (!o.value(QStringLiteral("t")).isDouble() || !o.value(QStringLiteral("x")).isString())
            continue;
        LyricLine l;
        l.ms = ms(o.value(QStringLiteral("t")));
        l.endMs = o.value(QStringLiteral("e")).isDouble() ? ms(o.value(QStringLiteral("e"))) : 0;
        l.text = o.value(QStringLiteral("x")).toString();
        l.background = o.value(QStringLiteral("background")).toBool();
        const QString voice = o.value(QStringLiteral("voice")).toString();
        if (!voice.isEmpty() && !l.background) {
            if (!voiceOrder.contains(voice))
                voiceOrder.append(voice);
            l.voice = int(voiceOrder.indexOf(voice));
        }
        // Words only count when they spell the line, like DMS's wordsFor().
        QString joined;
        for (const QJsonValue &wv : o.value(QStringLiteral("w")).toArray()) {
            const QJsonObject w = wv.toObject();
            LyricWord word{ms(w.value(QStringLiteral("t"))), w.value(QStringLiteral("e")).isDouble() ? ms(w.value(QStringLiteral("e"))) : 0,
                           w.value(QStringLiteral("x")).toString()};
            joined += word.text;
            l.words.append(word);
        }
        if (joined != l.text)
            l.words.clear();
        out.append(l);
    }
    std::stable_sort(out.begin(), out.end(), [](const LyricLine &a, const LyricLine &b) { return a.ms < b.ms; });
    return out;
}

Lyrics::Lyrics(QObject *parent)
    : QObject(parent)
{
    m_next.setSingleShot(true);
    m_next.setTimerType(Qt::PreciseTimer);
    connect(&m_next, &QTimer::timeout, this, &Lyrics::update);
}

bool Lyrics::wordSynced() const
{
    return std::ranges::any_of(m_lines, [](const LyricLine &l) { return !l.words.isEmpty(); });
}

QVariantList Lyrics::lines() const
{
    QVariantList out;
    out.reserve(m_lines.size());
    for (const LyricLine &l : m_lines) {
        QVariantList words;
        for (const LyricWord &w : l.words)
            words.append(QVariantMap{{QStringLiteral("ms"), w.ms}, {QStringLiteral("endMs"), w.endMs}, {QStringLiteral("text"), w.text}});
        out.append(QVariantMap{{QStringLiteral("ms"), l.ms}, {QStringLiteral("text"), l.text}, {QStringLiteral("words"), words},
                               {QStringLiteral("voice"), l.voice}, {QStringLiteral("background"), l.background}});
    }
    return out;
}

void Lyrics::setLoading()
{
    m_lines.clear();
    m_plain.clear();
    m_rawLrc.clear();
    m_source.clear();
    m_instrumental = false;
    m_loading = true;
    m_pinnedLine = -1;
    m_floorMs = 0;
    m_seekTargetMs = -1;
    m_seekGuard.invalidate();
    m_next.stop();
    emit changed();
    if (m_current != -1) {
        m_current = -1;
        m_currentWord = 0;
        emit currentChanged();
    }
}

void Lyrics::set(const QString &lrc, const QString &plain, const QString &source)
{
    m_lines = parseLrc(lrc);
    m_plain = plain;
    m_rawLrc = lrc;
    m_source = source;
    m_instrumental = false;
    m_loading = false;
    m_pinnedLine = -1;
    emit changed();
    update();
}

void Lyrics::setDms(const QJsonObject &result)
{
    m_lines = parseDmsSynced(result);
    m_plain = result.value(QStringLiteral("plain")).toString();
    m_rawLrc.clear();
    m_instrumental = result.value(QStringLiteral("instrumental")).toBool();
    m_source = result.value(QStringLiteral("attribution")).toObject().value(QStringLiteral("name")).toString();
    m_loading = false;
    m_pinnedLine = -1;
    emit changed();
    update();
}

void Lyrics::clear()
{
    m_lines.clear();
    m_plain.clear();
    m_rawLrc.clear();
    m_source.clear();
    m_instrumental = false;
    m_loading = false;
    m_pinnedLine = -1;
    m_floorMs = 0;
    m_seekTargetMs = -1;
    m_seekGuard.invalidate();   // the clock runs on: only the text is gone, and progress bars read it too (nowMs)
    m_next.stop();
    emit changed();
    if (m_current != -1) {
        m_current = -1;
        m_currentWord = 0;
        emit currentChanged();
    }
}

void Lyrics::setPosition(qint64 ms, bool playing, bool exactTick)
{
    const bool toggled = playing != m_playing;
    const qint64 cur = positionMs();
    if (m_seekGuard.isValid() && m_seekGuard.elapsed() < 1500) {
        // Ignore stale pre-seek ticks (and transient state="loading" with old position)
        // right after a user seek so lyrics never jump back to the pre-seek line.
        const bool nearTarget = ms >= m_seekTargetMs - 1000 && ms <= m_seekTargetMs + 2500;
        if (!nearTarget)
            return;
        if (exactTick && playing)
            m_seekGuard.invalidate();
    } else {
        m_seekGuard.invalidate();
        m_seekTargetMs = -1;
    }

    if (m_clock.isValid() && !toggled) {
        const qint64 drift = ms - cur;
        if (playing) {
            if (!exactTick && qAbs(drift) < 1500)
                return;
            if (exactTick && qAbs(drift) < 120)
                return;
            // If Roon's clock is slightly behind ours (0.12-2.0s, e.g. RAAT post-seek buffering
            // or network jitter), re-anchor the underlying clock to Roon's real time WITHOUT
            // jumping displayed lyrics backward: hold smoothly at m_floorMs until Roon catches up.
            if (exactTick && drift < 0 && drift > -2000) {
                m_floorMs = qMax(m_floorMs, cur);
                m_anchorMs = ms;
                m_clock.start();
                update();
                return;
            }
        }
    }
    m_floorMs = 0;
    m_anchorMs = ms;
    m_playing = playing;
    m_clock.start();
    update();
    if (toggled)
        emit currentChanged();   // word sweeps start/stop with the clock
}

void Lyrics::seekTo(qint64 ms, qint64 pinLineAtMs)
{
    m_anchorMs = qMax<qint64>(0, ms);
    m_floorMs = 0;
    m_seekTargetMs = m_anchorMs;
    m_pinnedLine = -1;
    if (pinLineAtMs >= 0) {
        for (int i = 0; i < m_lines.size() && m_lines.at(i).ms <= pinLineAtMs; ++i)
            if (!m_lines.at(i).background || m_pinnedLine < 0)
                m_pinnedLine = i;
    }
    m_clock.start();
    m_seekGuard.start();
    update();
    emit currentChanged();
}

qint64 Lyrics::rawPositionMs() const
{
    return m_anchorMs + (m_playing && m_clock.isValid() ? m_clock.elapsed() : 0);
}

qint64 Lyrics::positionMs() const
{
    const qint64 raw = rawPositionMs();
    return raw < m_floorMs ? m_floorMs : raw;
}

void Lyrics::update()
{
    m_next.stop();
    if (m_lines.isEmpty())
        return;
    const qint64 now = positionMs();
    // Background vocals overlap the lead; the current line is the last lead line started.
    int idx = -1;
    for (int i = 0; i < m_lines.size() && m_lines.at(i).ms <= now; ++i)
        if (!m_lines.at(i).background || idx < 0)
            idx = i;
    qint64 pinWake = -1;
    if (m_pinnedLine >= 0 && m_pinnedLine < m_lines.size()) {
        const qint64 pinMs = m_lines.at(m_pinnedLine).ms;
        if (now >= pinMs || now < pinMs - 1500) {
            m_pinnedLine = -1;
        } else {
            idx = m_pinnedLine;
            pinWake = pinMs;
        }
    }
    int word = 0;
    qint64 nextEvent = pinWake;
    if (idx >= 0) {
        const auto &words = m_lines.at(idx).words;
        while (word < words.size() && words.at(word).ms <= now)
            ++word;
        if (word < words.size())
            nextEvent = nextEvent < 0 ? words.at(word).ms : qMin(nextEvent, words.at(word).ms);
    }
    if (idx != m_current || word != m_currentWord) {
        m_current = idx;
        m_currentWord = word;
        emit currentChanged();
    }
    // Wake exactly at the next word or line; nothing while paused.
    for (int i = idx + 1; i < m_lines.size(); ++i)
        if (m_lines.at(i).ms > now) {
            nextEvent = nextEvent < 0 ? m_lines.at(i).ms : qMin(nextEvent, m_lines.at(i).ms);
            break;
        }
    if (m_playing && nextEvent >= 0)
        m_next.start(int(qMax<qint64>(1, nextEvent - rawPositionMs())));
}

} // namespace loom
