#include "AudioQueue.h"

#include <algorithm>
#include <cstring>

namespace arc::player {

bool AudioQueue::push(Block b, uint64_t generation)
{
    std::unique_lock lock(m_mu);
    const double secs = b.format.rate ? double(b.frames()) / b.format.rate : 0;
    m_notFull.wait(lock, [&] { return m_generation.load() != generation || m_queued < m_capacity || m_blocks.empty(); });
    if (m_generation.load() != generation)
        return false;
    m_queued += secs;
    const bool wasEmpty = m_blocks.empty();
    m_blocks.push_back(std::move(b));
    m_notEmpty.notify_all();
    auto cb = wasEmpty ? m_onNonEmpty : nullptr;
    lock.unlock();
    if (cb)
        cb();
    return true;
}

uint64_t AudioQueue::flush()
{
    std::lock_guard lock(m_mu);
    m_blocks.clear();
    m_headOffset = 0;
    m_queued = 0;
    m_serial.store(0);   // nothing of what comes next has played: the owner's own position counts until it does
    const uint64_t g = ++m_generation;
    m_notFull.notify_all();
    return g;
}

PcmFormat AudioQueue::headFormat()
{
    std::lock_guard lock(m_mu);
    return m_blocks.empty() ? PcmFormat {} : m_blocks.front().format;
}

bool AudioQueue::empty()
{
    std::lock_guard lock(m_mu);
    return m_blocks.empty();
}

double AudioQueue::queuedSeconds()
{
    std::lock_guard lock(m_mu);
    return m_queued;
}

bool AudioQueue::waitForData()
{
    std::unique_lock lock(m_mu);
    m_notEmpty.wait(lock, [&] { return m_stopped || !m_blocks.empty(); });
    return !m_stopped;
}

void AudioQueue::stop()
{
    std::lock_guard lock(m_mu);
    m_stopped = true;
    m_notEmpty.notify_all();
    m_notFull.notify_all();
}

void AudioQueue::restart()
{
    std::lock_guard lock(m_mu);
    m_stopped = false;
}

size_t AudioQueue::read(void *dst, size_t maxFrames, const PcmFormat &format, PcmFormat *nextFormat, bool *ended)
{
    size_t done = 0;
    std::vector<std::function<void()>> fire;
    {
        std::lock_guard lock(m_mu);
        while (!m_blocks.empty()) {
            Block &b = m_blocks.front();
            if (b.format != format && b.frames() > 0) {
                if (nextFormat)
                    *nextFormat = b.format;
                break;
            }
            if (done >= maxFrames && b.frames() > m_headOffset)
                break;   // full; zero-frame markers at the head still go
            if (m_headOffset == 0 && b.trackStart && m_events.trackStarted) {
                const uint64_t s = b.serial;
                const double p = b.pos;
                fire.push_back([this, s, p] { m_events.trackStarted(s, p); });
            }
            const size_t avail = b.frames() - m_headOffset;
            const size_t n = std::min(avail, maxFrames - done);
            if (n > 0) {
                const size_t frame = size_t(format.channels) * 4;
                std::memcpy(static_cast<char *>(dst) + done * frame, static_cast<const char *>(b.samples()) + m_headOffset * frame, n * frame);
                done += n;
                m_headOffset += n;
                m_serial.store(b.serial);
                m_pos.store(b.pos + double(m_headOffset) / b.format.rate);
                m_queued -= double(n) / b.format.rate;
            }
            if (m_headOffset >= b.frames()) {
                if (b.trackEnd && m_events.trackFinished) {
                    const uint64_t s = b.serial;
                    const double end = m_serial.load() == s ? m_pos.load() : 0.0;
                    fire.push_back([this, s, end] { m_events.trackFinished(s, end); });
                }
                if (b.streamEnd && ended)
                    *ended = true;
                else if (b.streamEnd)
                    fire.push_back([this] { finished(); });
                m_blocks.pop_front();
                m_headOffset = 0;
                if (m_queued < 0 || m_blocks.empty())
                    m_queued = std::max(0.0, m_blocks.empty() ? 0.0 : m_queued);
                m_notFull.notify_all();
            }
        }
    }
    for (auto &f : fire)
        f();
    return done;
}

} // namespace arc::player
