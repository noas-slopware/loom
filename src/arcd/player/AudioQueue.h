// Decoded PCM between the decoder thread and the sink: interleaved blocks of float32, or of the source's own integers
// left-aligned in 32 bits (outputs that take them, when nothing changes the samples), each tagged with
// the queue entry it belongs to (serial) and its position in that track. The consumer reads
// across track boundaries without a gap (gapless) as long as the format stays the same; a block
// in another format waits until the sink has switched.
//
// Bounded by duration: push() blocks while more than `capacity` seconds are queued. Everything
// waits on condition variables; nothing polls.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <vector>

namespace arc::player {

enum class Sample : uint8_t { Float, Int };   // four bytes each

struct PcmFormat {
    int rate = 0;
    int channels = 0;
    Sample sample = Sample::Float;
    int bits = 0;   // Int: how many of the 32 the source has
    bool dop = false;   // Int: DSD, 16 of its bits in each frame below the byte the marker goes into (the output adds it)
    bool operator==(const PcmFormat &) const = default;
    bool valid() const { return rate > 0 && channels > 0; }
};

struct Block {
    uint64_t serial = 0;        // which queue entry
    PcmFormat format;
    double pos = 0;             // track position of the first frame (seconds)
    std::vector<float> data;    // interleaved: this, or `ints` when the format says so
    std::vector<int32_t> ints;
    bool trackStart = false;    // first block of this serial (after a seek, too)
    bool trackEnd = false;      // the decoder finished this serial after this block
    bool streamEnd = false;     // nothing follows (no next track queued)
    size_t frames() const { return format.channels ? (format.sample == Sample::Int ? ints.size() : data.size()) / size_t(format.channels) : 0; }
    const void *samples() const { return format.sample == Sample::Int ? static_cast<const void *>(ints.data()) : data.data(); }
};

// What the consumer reports, on the consumer's thread; the owner forwards it to the main loop.
struct PlayEvents {
    std::function<void(uint64_t serial, double pos)> trackStarted;
    std::function<void(uint64_t serial, double endPos)> trackFinished;
    std::function<void()> streamFinished;
};

class AudioQueue {
public:
    explicit AudioQueue(double capacitySeconds = 2.0) : m_capacity(capacitySeconds) {}

    // Producer. false when the queue was flushed for `generation` meanwhile (the block is dropped).
    bool push(Block b, uint64_t generation);
    // Drop everything queued and wake a blocked producer; returns the new generation.
    uint64_t flush();
    uint64_t generation() const { return m_generation.load(); }

    // Consumer: copy up to maxFrames frames of `format` into dst. Stops at a format change (the
    // head block's format then shows in *nextFormat). *ended: nothing follows; the consumer calls finished() once
    // the device has played what it was given (without `ended` that is reported here). Returns frames copied.
    size_t read(void *dst, size_t maxFrames, const PcmFormat &format, PcmFormat *nextFormat = nullptr, bool *ended = nullptr);
    void finished()
    {
        if (m_events.streamFinished)
            m_events.streamFinished();
    }
    // The head block's format, invalid when empty.
    PcmFormat headFormat();
    // Block until something is queued or stop() was called (file/null sinks).
    bool waitForData();
    void stop();      // wake waitForData for good
    void restart();   // after stop()

    void setEvents(PlayEvents ev) { m_events = std::move(ev); }
    // Producer thread: the queue went from empty to holding a block.
    void setOnNonEmpty(std::function<void()> fn)
    {
        std::lock_guard lock(m_mu);
        m_onNonEmpty = std::move(fn);
    }

    // Last consumed position (consumer side); serial 0 after a flush, until something plays again.
    uint64_t playingSerial() const { return m_serial.load(); }
    double playingPos() const { return m_pos.load(); }
    double queuedSeconds();
    bool empty();

private:
    std::mutex m_mu;
    std::condition_variable m_notFull, m_notEmpty;
    std::deque<Block> m_blocks;
    size_t m_headOffset = 0;   // frames of the head block already consumed
    double m_queued = 0;       // seconds
    double m_capacity;
    std::atomic<uint64_t> m_generation {1};
    std::atomic<uint64_t> m_serial {0};
    std::atomic<double> m_pos {0};
    bool m_stopped = false;
    PlayEvents m_events;
    std::function<void()> m_onNonEmpty;
};

} // namespace arc::player
