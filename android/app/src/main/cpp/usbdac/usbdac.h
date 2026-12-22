// Userspace USB Audio Class 1.0/2.0 playback driver over libusb (docs/arc-usb.md).
// The same code runs on Android (fd from UsbManager.openDevice) and in the Linux test VM (tools/usbvm).
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "pcm_pack.h"
#include "uac_desc.h"

struct libusb_context;
struct libusb_device_handle;
struct libusb_transfer;

namespace usbdac {

struct Stats {
    int64_t packets = 0;          // data packets sent since configure
    int64_t framesSent = 0;       // real frames carried by those packets
    int64_t framesWire = 0;       // all frames on the wire, silence included (packet sizing)
    int64_t xrunPackets = 0;      // packets padded with silence while playing (producer too slow)
    int64_t starved = 0;          // completions with nothing else queued on the bus
    int64_t isoErrors = 0;        // packets the host controller reported as failed
    int64_t fbUpdates = 0;        // feedback values accepted
    uint32_t fbValue = 0;         // last feedback, Q16.16 frames per (micro)frame
    uint32_t nominal = 0;         // nominal rate, same unit
    int fbShift = 0;
    int64_t inexact = 0;          // float samples that were not an exact integer of the source depth
};

class UsbDac {
public:
    // Takes over [fd] (a usbfs device node, e.g. from UsbDeviceConnection.getFileDescriptor); does not close it.
    static std::unique_ptr<UsbDac> open(int fd, std::string& err);
    ~UsbDac();

    const AudioFunction& function() const { return fn_; }
    std::string manufacturer, product, serial;
    uint16_t vid = 0, pid = 0;
    bool highSpeed = false;
    // Rates an alt setting can run at (UAC2: its clock source's ranges; UAC1: the alt's own list).
    std::vector<uint32_t> ratesFor(const AltSetting& a) const;
    // The listed rates whose packets fit the endpoint at its interval (bandwidth); the ones the app is offered.
    std::vector<uint32_t> playableRates(const AltSetting& a) const;
    bool fits(const AltSetting& a, uint32_t rate) const;
    // Everything the app shows and decides on, as JSON (device, version, formats, volume).
    std::string infoJson() const;

    // Picks the alt setting for the stream and sets it up (clock rate, interface). Returns "" or the reason it can't.
    // srcBytes: 2/3/4 for integer PCM, 4 for float; srcBits: the integer depth the float stands for (0 = unknown).
    std::string configure(uint32_t rate, int channels, int srcBytes, bool srcFloat, int srcBits, Mode mode);
    bool configured() const { return alt_ != nullptr; }
    const AltSetting* alt() const { return alt_; }
    uint32_t rate() const { return rate_; }
    int srcFrameBytes() const { return pack_.srcFrameBytes(); }

    // Non-blocking: copies as many whole source frames as fit, returns the bytes taken.
    int write(const uint8_t* src, int bytes);
    void play();                  // streams once enough is queued (or at end of stream)
    void pause();                 // lets the packets in flight finish, then stops; queued data is kept
    void flush();                 // drops everything queued and in flight, position back to 0
    void endOfStream();           // no more data for now: start even if short, don't count the tail as xruns
    void clearEndOfStream();
    int64_t written() const { return written_.load(); }
    int64_t played() const { return played_.load(); }
    int64_t queued() const { return written_.load() - played_.load(); }
    int64_t capacity() const { return ringFrames_; }
    bool running() const { return running_; }
    // For the test tool: block until [frames] fit, or until everything written has played.
    bool waitSpace(int frames, int timeoutMs);
    bool waitPlayed(int64_t frames, int timeoutMs);

    bool lost() const { return lost_.load(); }
    void setLostCallback(std::function<void()> cb) { std::lock_guard<std::mutex> l(m_); lostCb_ = std::move(cb); }

    // Hardware volume through the feature unit next to the streaming input terminal.
    bool hasVolume() const { return volUnit_ != 0; }
    bool hasMute() const { return muteUnit_ != 0; }
    int16_t volMin() const { return volMin_; }
    int16_t volMax() const { return volMax_; }
    int16_t volRes() const { return volRes_; }
    bool setVolumeRaw(int16_t v);          // 1/256 dB
    bool getVolumeRaw(int16_t& v);
    bool setVolumeLevel(float level);      // 0..1, linear in dB between min and max
    float volumeLevel();
    bool setMute(bool on);

    Stats stats() const;

private:
    UsbDac() = default;
    struct Xfer;
    bool setup(int fd, std::string& err);
    void eventLoop();
    int control(uint8_t reqType, uint8_t req, uint16_t value, uint16_t index, uint8_t* data, uint16_t len);
    void queryClockRates();
    uint8_t resolveClock(uint8_t id);
    std::string setRate(const AltSetting& a, uint32_t rate);
    void probeVolume();
    void freeTransfers();
    void maybeStartLocked();
    void startLocked();
    void stopLocked(bool cancel);
    void fill(Xfer& x);
    uint32_t nextPacketFrames();
    void onData(libusb_transfer* t);
    void onFeedback(libusb_transfer* t);
    void markLost(const char* why);
    static void dataCb(libusb_transfer* t);
    static void fbCb(libusb_transfer* t);

    libusb_context* ctx_ = nullptr;
    libusb_device_handle* h_ = nullptr;
    std::thread events_;
    std::atomic<bool> quit_{false};
    std::vector<uint8_t> claimed_;
    std::vector<uint8_t> reattach_;

    AudioFunction fn_;
    std::vector<std::pair<uint8_t, std::vector<uint32_t>>> clockRates_;   // clock source id -> rates
    const AltSetting* alt_ = nullptr;
    uint8_t activeIface_ = 0xff;
    PackFormat pack_;
    uint32_t rate_ = 0;
    int frameBytes_ = 0;          // wire bytes per frame
    uint32_t maxFrames_ = 0;      // per packet
    int intervalLog2_ = 0;        // packets every 2^n (micro)frames
    uint32_t unitsPerSec_ = 1000; // (micro)frames per second
    uint64_t acc_ = 0;            // nominal packet size accumulator
    uint32_t phase_ = 0;          // feedback packet size accumulator (Q16.16)
    uint32_t nominal_ = 0;        // Q16.16 frames per (micro)frame
    std::atomic<uint32_t> fb_{0};
    int fbShift_ = 0;
    bool fbShiftKnown_ = false;
    bool marker_ = true, silenceMarker_ = true;

    // Ring of wire-format frames: the producer (write) and the event thread (fill) each own one counter.
    std::vector<uint8_t> ring_;
    int64_t ringFrames_ = 0;
    std::atomic<int64_t> written_{0}, read_{0}, played_{0};
    std::atomic<int64_t> inexact_{0};

    std::vector<Xfer*> data_, fbx_;
    int packetsPerXfer_ = 0;
    uint64_t seq_ = 0;
    mutable std::mutex m_;
    std::condition_variable cv_;
    int inflight_ = 0;            // data + feedback transfers owned by libusb
    int dataInflight_ = 0;
    bool wantPlay_ = false, running_ = false, stopping_ = false, eos_ = false;
    std::atomic<bool> lost_{false};
    std::function<void()> lostCb_;

    uint8_t volUnit_ = 0, muteUnit_ = 0;
    std::vector<uint8_t> volChannels_;
    int16_t volMin_ = 0, volMax_ = 0, volRes_ = 1;

    mutable std::mutex statsM_;
    Stats stats_;
};

}  // namespace usbdac
