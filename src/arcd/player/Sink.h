// Audio outputs. Each pulls PCM from the AudioQueue on its own thread:
//  - PipeWireSink: a pw_stream (F32, the source's rate and channels; PipeWire converts only when
//    the graph cannot run at that rate), paced by the PipeWire graph. Torn down when stopped, so an
//    idle daemon holds no node and wakes for nothing.
//  - AlsaSink (Alsa.h): a sound card to itself.
//  - FileSink: raw float32 interleaved PCM appended to a file (tests), optionally paced at
//    `speed` times real time; "null" discards.
#pragma once

#include "AudioQueue.h"
#include "Outputs.h"

#include "base/Loop.h"

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace arc::player {

struct PipeWireBridge;

class Sink {
public:
    virtual ~Sink() = default;
    virtual void start() = 0;           // consume from the queue
    virtual void setPaused(bool paused) = 0;
    virtual void flush() = 0;           // drop what the device holds (after a seek)
    virtual void stop() = 0;            // stop consuming and release the device
    virtual std::string name() const = 0;

    // Main loop: a stream on the device was opened or closed.
    std::function<void(bool open)> onOpen;
    // Which output, with its volume. An open device is left; start() opens the new one.
    virtual void setTarget(const OutputTarget &) {}
    virtual void setVolume(double, bool) {}
    // Main loop: the device refused or went away (the sink has released it).
    std::function<void(const std::string &why, bool gone)> onLost;
    // Main loop: how the device runs, as the sink itself knows it (ALSA; PipeWire's sinks tell Outputs). Closed: {}.
    std::function<void(const DeviceState &)> onDevice;
    // Main loop: what the device takes. refused: it was asked for something else, and nothing plays.
    std::function<void(const std::string &id, const std::vector<int> &rates, int channels, bool refused)> onCapabilities;
    // Main loop: someone else changed the stream's volume.
    std::function<void(double linear, bool muted)> onVolume;

    // "pipewire", "null", "file:<path>[,speed=<x>]".
    static std::unique_ptr<Sink> create(const std::string &spec, AudioQueue &queue, loom::base::Loop &main);
};

class FileSink : public Sink {
public:
    FileSink(AudioQueue &queue, std::string path, double speed);
    ~FileSink() override;
    void start() override;
    void setPaused(bool paused) override;
    void flush() override {}
    void stop() override;
    std::string name() const override { return m_path.empty() ? "null" : "file"; }

private:
    void run();
    AudioQueue &m_queue;
    std::string m_path;
    double m_speed;
    std::mutex m_mu;
    std::condition_variable m_cv;
    bool m_running = false, m_paused = false, m_quit = false;
    uint64_t m_epoch = 0;   // bumps on start/stop/pause so pacing restarts
    std::thread m_thread;
};

// The system's outputs: PipeWire, or ALSA, whichever the target names.
class SystemSink : public Sink {
public:
    SystemSink(AudioQueue &queue, loom::base::Loop &main);
    void start() override { sink().start(); }
    void setPaused(bool paused) override;
    void flush() override { sink().flush(); }
    void stop() override { sink().stop(); }
    void setTarget(const OutputTarget &target) override;
    void setVolume(double linear, bool muted) override { sink().setVolume(linear, muted); }
    std::string name() const override { return m_kind; }

private:
    Sink &sink() { return m_kind == "alsa" ? *m_alsa : *m_pipewire; }
    std::unique_ptr<Sink> m_pipewire, m_alsa;
    std::string m_kind = "pipewire";
};

class PipeWireSink : public Sink {
public:
    PipeWireSink(AudioQueue &queue, loom::base::Loop &main);
    ~PipeWireSink() override;
    void start() override;
    void setPaused(bool paused) override;
    void flush() override;
    void stop() override;
    void setTarget(const OutputTarget &target) override;
    void setVolume(double linear, bool muted) override;
    std::string name() const override { return "pipewire"; }

    struct Impl;

private:
    friend struct PipeWireBridge;
    void open(const PcmFormat &fmt);
    void close();
    void applyVolume();   // with the stream's loop locked
    AudioQueue &m_queue;
    loom::base::Loop &m_main;
    OutputTarget m_target;
    loom::base::Timer m_release;   // exclusive and paused: the device goes back after a while
    loom::base::Timer m_reopen;    // another format, once the device has played the old one
    PcmFormat m_next;
    std::unique_ptr<Impl> m_impl;
    bool m_paused = false;
};

} // namespace arc::player
