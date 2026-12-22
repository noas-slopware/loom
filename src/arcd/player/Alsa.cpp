#include "Alsa.h"

#include "base/Log.h"
#include "base/Strings.h"

#include <alsa/asoundlib.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <poll.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <unistd.h>

namespace arc::player {

using namespace loom::base;

// ---- the cards -----------------------------------------------------------------------------------

namespace {

// HDMI and DisplayPort outputs exist whether or not something is plugged in; one with nothing has an empty ELD.
bool nothingPlugged(snd_ctl_t *ctl, int device)
{
    snd_ctl_elem_value_t *value;
    snd_ctl_elem_value_alloca(&value);
    snd_ctl_elem_value_set_interface(value, SND_CTL_ELEM_IFACE_PCM);
    snd_ctl_elem_value_set_name(value, "ELD");
    snd_ctl_elem_value_set_device(value, unsigned(device));
    snd_ctl_elem_info_t *info;
    snd_ctl_elem_info_alloca(&info);
    snd_ctl_elem_info_set_interface(info, SND_CTL_ELEM_IFACE_PCM);
    snd_ctl_elem_info_set_name(info, "ELD");
    snd_ctl_elem_info_set_device(info, unsigned(device));
    if (snd_ctl_elem_info(ctl, info) < 0)
        return false;   // not such an output
    if (snd_ctl_elem_info_get_count(info) == 0 || snd_ctl_elem_read(ctl, value) < 0)
        return true;
    return snd_ctl_elem_value_get_byte(value, 0) == 0;
}

std::vector<AlsaDevice> fromEnvironment(const std::string &text)
{
    std::vector<AlsaDevice> out;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(';', at), text.size());
        const std::string one = text.substr(at, end - at);
        if (const size_t eq = one.rfind('='); eq != std::string::npos)
            out.push_back({one.substr(0, std::min(eq, one.find('@'))), one.substr(eq + 1), "usbDAC"});
        at = end + 1;
    }
    return out;
}

} // namespace

// The number a test's device is reserved under, -1 for none.
static int testCardOf(const std::string &pcm)
{
    const char *fixed = std::getenv("ARC_ALSA_DEVICES");
    const std::string text = fixed ? fixed : "";
    const size_t at = text.find(pcm + "@");
    return at == std::string::npos ? -1 : std::atoi(text.c_str() + at + pcm.size() + 1);
}

AlsaCards::AlsaCards(std::function<void()> changed) : m_settle(std::move(changed))
{
    m_settle.setSingleShot(true);
    if (!std::getenv("ARC_ALSA_DEVICES"))
        watch();
}

void AlsaCards::watch()
{
    m_inotify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (m_inotify < 0)
        return;
    // Without a card there is no /dev/snd yet: /dev tells when it comes.
    const auto add = [this] {
        if (inotify_add_watch(m_inotify, "/dev/snd", IN_CREATE | IN_DELETE | IN_ATTRIB) < 0)
            inotify_add_watch(m_inotify, "/dev", IN_CREATE | IN_ONLYDIR);
    };
    add();
    m_watch = std::make_unique<IoWatch>(m_inotify, EPOLLIN, [this, add](uint32_t) {
        alignas(inotify_event) char buf[4096];
        bool sound = false;
        for (ssize_t n; (n = ::read(m_inotify, buf, sizeof buf)) > 0;)
            for (ssize_t at = 0; at < n;) {
                const auto *ev = reinterpret_cast<const inotify_event *>(buf + at);
                const std::string_view name = ev->len ? ev->name : "";
                if (name == "snd")
                    add();
                sound |= name == "snd" || name.starts_with("controlC") || name.starts_with("pcmC") || (ev->mask & IN_IGNORED);
                if (ev->mask & IN_IGNORED)
                    add();   // the last card took the directory with it
                at += ssize_t(sizeof(inotify_event) + ev->len);
            }
        if (sound)
            m_settle.start(300);
    });
}

AlsaCards::~AlsaCards()
{
    m_watch.reset();
    if (m_inotify >= 0)
        ::close(m_inotify);
}

std::vector<AlsaDevice> AlsaCards::list() const
{
    if (const char *fixed = std::getenv("ARC_ALSA_DEVICES"))
        return fromEnvironment(fixed);
    std::vector<AlsaDevice> out;
    snd_ctl_card_info_t *cardInfo;
    snd_ctl_card_info_alloca(&cardInfo);
    snd_pcm_info_t *pcmInfo;
    snd_pcm_info_alloca(&pcmInfo);
    for (int card = -1; snd_card_next(&card) == 0 && card >= 0;) {
        snd_ctl_t *ctl = nullptr;
        if (snd_ctl_open(&ctl, std::format("hw:{}", card).c_str(), SND_CTL_NONBLOCK) < 0)
            continue;
        if (snd_ctl_card_info(ctl, cardInfo) == 0) {
            const std::string id = snd_ctl_card_info_get_id(cardInfo), cardName = snd_ctl_card_info_get_name(cardInfo);
            const bool usb = std::string_view(snd_ctl_card_info_get_driver(cardInfo)) == "USB-Audio";
            std::vector<AlsaDevice> found;
            for (int dev = -1; snd_ctl_pcm_next_device(ctl, &dev) == 0 && dev >= 0;) {
                snd_pcm_info_set_device(pcmInfo, unsigned(dev));
                snd_pcm_info_set_subdevice(pcmInfo, 0);
                snd_pcm_info_set_stream(pcmInfo, SND_PCM_STREAM_PLAYBACK);
                if (snd_ctl_pcm_info(ctl, pcmInfo) < 0 || nothingPlugged(ctl, dev))
                    continue;
                const std::string name = snd_pcm_info_get_name(pcmInfo);
                const bool hdmi = name.find("HDMI") != std::string::npos;
                found.push_back({std::format("hw:CARD={},DEV={}", id, dev), name, usb ? "usbDAC" : hdmi ? "hdmi" : "speaker"});
            }
            for (AlsaDevice &d : found) {
                d.name = found.size() == 1 && d.icon != "hdmi" ? cardName : cardName + ", " + d.name;
                out.push_back(d);
            }
        }
        snd_ctl_close(ctl);
    }
    return out;
}

// ---- the hardware volume -------------------------------------------------------------------------

double AlsaMixer::sliderOf(long db, long min, long max)
{
    if (max <= min)
        return 1.0;
    if (max - min <= 2400)
        return std::clamp(double(db - min) / double(max - min), 0.0, 1.0);
    double v = std::pow(10.0, double(db - max) / 6000.0);
    if (min != SND_CTL_TLV_DB_GAIN_MUTE) {
        const double floor = std::pow(10.0, double(min - max) / 6000.0);
        v = (v - floor) / (1.0 - floor);
    }
    return std::clamp(v, 0.0, 1.0);
}

long AlsaMixer::dbOf(double slider, long min, long max)
{
    slider = std::clamp(slider, 0.0, 1.0);
    if (max - min <= 2400)
        return min + std::lround(slider * double(max - min));
    if (min != SND_CTL_TLV_DB_GAIN_MUTE) {
        const double floor = std::pow(10.0, double(min - max) / 6000.0);
        slider = slider * (1.0 - floor) + floor;
    }
    return slider <= 0 ? min : std::max(min, std::lround(6000.0 * std::log10(slider)) + max);
}

AlsaMixer::AlsaMixer(const std::string &pcm, std::function<void()> changed) : m_changed(std::move(changed))
{
    if (!pcm.starts_with("hw:"))
        return;
    const std::string card = pcm.substr(0, pcm.find(','));
    if (snd_mixer_open(&m_mixer, 0) < 0) {
        m_mixer = nullptr;
        return;
    }
    if (snd_mixer_attach(m_mixer, card.c_str()) < 0 || snd_mixer_selem_register(m_mixer, nullptr, nullptr) < 0 || snd_mixer_load(m_mixer) < 0)
        return;
    // The control in front of the device: by its usual names, else the only one there is.
    std::vector<snd_mixer_elem_t *> all;
    for (snd_mixer_elem_t *e = snd_mixer_first_elem(m_mixer); e; e = snd_mixer_elem_next(e))
        if (snd_mixer_selem_is_active(e) && snd_mixer_selem_has_playback_volume(e))
            all.push_back(e);
    for (const char *name : {"Master", "Digital", "PCM", "Headphone", "Speaker", "Line Out"})
        for (snd_mixer_elem_t *e : all)
            if (!m_elem && std::strcmp(snd_mixer_selem_get_name(e), name) == 0)
                m_elem = e;
    if (!m_elem && all.size() == 1)
        m_elem = all.front();
    if (!m_elem)
        return;
    m_db = snd_mixer_selem_get_playback_dB_range(m_elem, &m_min, &m_max) == 0 && m_max > m_min;
    if (!m_db)
        snd_mixer_selem_get_playback_volume_range(m_elem, &m_min, &m_max);
    m_switch = snd_mixer_selem_has_playback_switch(m_elem);
    std::vector<pollfd> fds(size_t(std::max(0, snd_mixer_poll_descriptors_count(m_mixer))));
    snd_mixer_poll_descriptors(m_mixer, fds.data(), unsigned(fds.size()));
    for (const pollfd &f : fds)
        m_watches.push_back(std::make_unique<IoWatch>(f.fd, EPOLLIN, [this](uint32_t events) {
            if (events & (EPOLLERR | EPOLLHUP)) {   // unplugged
                for (auto &w : m_watches)
                    w->setEnabled(false);
                return;
            }
            snd_mixer_handle_events(m_mixer);
            m_changed();
        }));
}

AlsaMixer::~AlsaMixer()
{
    m_watches.clear();
    if (m_mixer)
        snd_mixer_close(m_mixer);
}

double AlsaMixer::percent() const
{
    long v = 0;
    if (!m_elem)
        return 100;
    if (m_db) {
        if (snd_mixer_selem_get_playback_dB(m_elem, SND_MIXER_SCHN_FRONT_LEFT, &v) < 0)
            return 100;
        return std::round(sliderOf(v, m_min, m_max) * 100);
    }
    snd_mixer_selem_get_playback_volume(m_elem, SND_MIXER_SCHN_FRONT_LEFT, &v);
    return m_max > m_min ? std::round(double(v - m_min) * 100.0 / double(m_max - m_min)) : 100;
}

bool AlsaMixer::muted() const
{
    int on = 1;
    if (m_elem && m_switch)
        snd_mixer_selem_get_playback_switch(m_elem, SND_MIXER_SCHN_FRONT_LEFT, &on);
    return m_elem && (m_switch ? !on : percent() == 0);
}

void AlsaMixer::set(double percent, bool muted, int direction)
{
    if (!m_elem)
        return;
    percent = std::clamp(percent, 0.0, 100.0);
    if (m_switch) {
        snd_mixer_selem_set_playback_switch_all(m_elem, !muted);
    } else if (muted) {
        if (this->percent() > 0)
            m_before = this->percent();
        percent = 0;
    } else if (percent == 0 && this->percent() == 0) {
        percent = m_before;   // unmuted
    }
    if (m_db)
        snd_mixer_selem_set_playback_dB_all(m_elem, dbOf(percent / 100, m_min, m_max), direction);
    else
        snd_mixer_selem_set_playback_volume_all(m_elem, m_min + std::lround(percent / 100 * double(m_max - m_min)));
}

// ---- samples -------------------------------------------------------------------------------------

int alsaBytes(AlsaFormat f) { return f == AlsaFormat::S16 ? 2 : f == AlsaFormat::S24in3 ? 3 : 4; }
int alsaBits(AlsaFormat f) { return f == AlsaFormat::S16 ? 16 : f == AlsaFormat::S32 ? 32 : 24; }

std::vector<AlsaFormat> alsaFormatsFor(const PcmFormat &source)
{
    using enum AlsaFormat;
    if (source.dop)
        return {S24in3, S24in4, S32};   // the marker is the top one of 24 bits
    if (source.sample == Sample::Int && source.bits <= 16)
        return {S16, S24in3, S24in4, S32};
    if (source.sample == Sample::Int && source.bits <= 24)
        return {S24in3, S24in4, S32, S16};
    return {S32, S24in4, S24in3, S16};
}

void AlsaConverter::run(const void *src, size_t frames, const PcmFormat &source, AlsaFormat f, const std::vector<int> &channels, uint8_t *dst)
{
    const int bits = alsaBits(f), bytes = alsaBytes(f);
    const bool integer = source.sample == Sample::Int;
    // A float has 24 bits of its own; anything wider than the device gets dither before it is cut.
    const bool dither = (integer ? source.bits : 24) > bits;
    const double lsb = std::ldexp(1.0, 32 - bits);
    std::uniform_real_distribution<double> noise(-0.5, 0.5);
    for (size_t i = 0; i < frames; ++i) {
        const int32_t marker = !source.dop ? 0 : int32_t((m_marker ? 0xFAu : 0x05u) << 24);
        m_marker = !m_marker;
        for (const int c : channels) {
            if (c < 0) {
                dst = std::fill_n(dst, bytes, uint8_t(0));
                continue;
            }
            const size_t at = i * size_t(source.channels) + size_t(c);
            int64_t v;
            if (integer && !dither) {
                v = static_cast<const int32_t *>(src)[at] | marker;
            } else {
                double x = integer ? double(static_cast<const int32_t *>(src)[at]) : double(static_cast<const float *>(src)[at]) * 2147483648.0;
                if (dither)
                    x += (noise(m_random) + noise(m_random)) * lsb;
                v = int64_t(std::floor(std::clamp(x, -2147483648.0, 2147483647.0) / lsb + 0.5)) * int64_t(lsb);
                v = std::min<int64_t>(v, 2147483648 - int64_t(lsb));
            }
            const uint32_t word = uint32_t(int32_t(v) >> (f == AlsaFormat::S24in4 ? 8 : 32 - 8 * bytes));   // 24 in 32: sign-extended, as alsa-lib does
            for (int b = 0; b < bytes; ++b)
                *dst++ = uint8_t(word >> (8 * b));
        }
    }
}

std::vector<int> alsaChannels(int source, int device, const std::vector<unsigned> &positions)
{
    std::vector<int> out(size_t(device), -1);
    if (source == 1) {   // on both front ones
        std::fill_n(out.begin(), std::min(device, 2), 0);
        return out;
    }
    for (int c = 0; c < std::min(source, device); ++c)
        out[size_t(c)] = c;
    // The source's order is WAVE's; a card may have another beyond the front two.
    static const unsigned wave[] = {SND_CHMAP_FL, SND_CHMAP_FR, SND_CHMAP_FC, SND_CHMAP_LFE, SND_CHMAP_RL, SND_CHMAP_RR, SND_CHMAP_SL, SND_CHMAP_SR};
    if (source < 5 || source > 8 || int(positions.size()) != device)
        return out;
    std::vector<int> placed(size_t(device), -1);
    for (int c = 0; c < source; ++c) {
        const unsigned want = wave[c];
        auto at = std::find(positions.begin(), positions.end(), want);
        if (at == positions.end() && source < 7 && (want == SND_CHMAP_RL || want == SND_CHMAP_RR))   // one pair of surrounds, by either name
            at = std::find(positions.begin(), positions.end(), want == SND_CHMAP_RL ? SND_CHMAP_SL : SND_CHMAP_SR);
        if (at == positions.end())
            return out;
        placed[size_t(at - positions.begin())] = c;
    }
    return placed;
}

// ---- the output ----------------------------------------------------------------------------------

namespace {

constexpr int kHoldMs = 5000;   // paused this long, the device goes back

snd_pcm_format_t alsaFormat(AlsaFormat f)
{
    switch (f) {
    case AlsaFormat::S16: return SND_PCM_FORMAT_S16_LE;
    case AlsaFormat::S24in3: return SND_PCM_FORMAT_S24_3LE;
    case AlsaFormat::S24in4: return SND_PCM_FORMAT_S24_LE;
    default: return SND_PCM_FORMAT_S32_LE;
    }
}

// The program that has a playback device open, from /proc/asound.
std::string openedBy(int card, const std::string &pcm)
{
    const size_t at = pcm.find("DEV=");
    if (card < 0 || at == std::string::npos)
        return {};
    std::ifstream status(std::format("/proc/asound/card{}/pcm{}p/sub0/status", card, std::atoi(pcm.c_str() + at + 4)));
    for (std::string key, colon; status >> key;) {
        if (key == "owner_pid") {
            int pid = 0;
            status >> colon >> pid;
            std::string name;
            std::getline(std::ifstream(std::format("/proc/{}/comm", pid)), name);
            return name;
        }
    }
    return {};
}

} // namespace

AlsaSink::AlsaSink(AudioQueue &queue, Loop &main) : m_queue(queue), m_main(main)
{
    m_wake = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
}

AlsaSink::~AlsaSink()
{
    m_life.reset();
    m_queue.setOnNonEmpty(nullptr);
    if (m_thread.joinable()) {
        {
            std::lock_guard lock(m_mu);
            m_quit = true;
        }
        wake();
        m_thread.join();
    }
    ::close(m_wake);
}

void AlsaSink::wake()
{
    const uint64_t one = 1;
    (void)!::write(m_wake, &one, sizeof one);
}

void AlsaSink::post(std::function<void()> fn)
{
    m_main.post([g = m_life.guard(), fn = std::move(fn)] {
        if (g)
            fn();
    });
}

void AlsaSink::start()
{
    {
        std::lock_guard lock(m_mu);
        m_running = true;
    }
    m_queue.setOnNonEmpty([this] { wake(); });
    if (!m_thread.joinable())   // no thread until ALSA is used
        m_thread = std::thread([this] { run(); });
    wake();
}

void AlsaSink::setPaused(bool paused)
{
    {
        std::lock_guard lock(m_mu);
        m_paused = paused;
    }
    wake();
}

void AlsaSink::flush()
{
    {
        std::lock_guard lock(m_io);
        ++m_flushes;
        m_pending.clear();
        m_recent.clear();
        if (m_pcm && !m_draining) {
            snd_pcm_drop(m_pcm);
            snd_pcm_prepare(m_pcm);
        }
    }
    wake();
}

void AlsaSink::stop()
{
    m_queue.setOnNonEmpty(nullptr);
    {
        std::lock_guard lock(m_mu);
        m_running = false;
    }
    wake();
}

void AlsaSink::setTarget(const OutputTarget &target)
{
    {
        std::lock_guard lock(m_mu);
        if (!target.sameRoute(m_target)) {
            m_running = false;
            m_moved = true;
        }
        m_target = target;
    }
    wake();
}

void AlsaSink::run()
{
    int64_t releaseAt = 0;
    for (;;) {
        bool running, paused, moved;
        {
            std::lock_guard lock(m_mu);
            if (m_quit)
                break;
            running = m_running;
            paused = m_paused;
            moved = std::exchange(m_moved, false);
        }
        if (moved || !running) {
            std::lock_guard lock(m_io);
            m_pending.clear();
            m_recent.clear();
        }
        if (m_pcm && (!running || moved))
            close();
        if (paused && m_pcm) {
            if (!m_held) {
                hold();
                releaseAt = Loop::nowMs() + kHoldMs;
            } else if (Loop::nowMs() >= releaseAt) {
                logInfo("arcd: paused, the output is free for others");
                close();
            }
        }
        if (running && !paused) {
            m_held = false;
            const PcmFormat f = m_pcm ? m_source : m_queue.headFormat();
            if (f.valid() && !((m_pcm || open(f)) && play())) {
                close();   // reported already; the owner starts it again
                continue;
            }
        }

        std::vector<pollfd> fds {{m_wake, POLLIN, 0}};
        const size_t bus = m_reservation.fd() >= 0 ? fds.size() : 0;
        if (bus)
            fds.push_back({m_reservation.fd(), m_reservation.events(), 0});
        const size_t pcm = fds.size();
        if (m_pcm) {
            fds.resize(pcm + size_t(std::max(0, snd_pcm_poll_descriptors_count(m_pcm))));
            snd_pcm_poll_descriptors(m_pcm, fds.data() + pcm, unsigned(fds.size() - pcm));
            if (m_starved || m_held)   // nothing to write: hear only that it failed
                for (size_t i = pcm; i < fds.size(); ++i)
                    fds[i].events = 0;
        }
        const int timeout = m_pcm && m_held ? int(std::max<int64_t>(0, releaseAt - Loop::nowMs())) : -1;
        if (::poll(fds.data(), nfds_t(fds.size()), timeout) < 0 && errno != EINTR)
            break;
        if (fds[0].revents) {
            uint64_t n;
            (void)!::read(m_wake, &n, sizeof n);
            m_starved = false;
        }
        if (bus && fds[bus].revents)
            m_reservation.process();
        if (m_pcm && fds.size() > pcm) {
            unsigned short events = 0;
            snd_pcm_poll_descriptors_revents(m_pcm, fds.data() + pcm, unsigned(fds.size() - pcm), &events);
            if (events & (POLLERR | POLLHUP | POLLNVAL))
                if (const snd_pcm_sframes_t r = snd_pcm_avail_update(m_pcm); !recover(r < 0 ? int(r) : -EPIPE))
                    close();
        }
    }
    close();
}

bool AlsaSink::open(const PcmFormat &fmt)
{
    OutputTarget target;
    {
        std::lock_guard lock(m_mu);
        target = m_target;
    }
    const std::string &pcm = target.node;
    const std::string name = target.name.empty() ? pcm : target.name;
    int card = testCardOf(pcm);
    if (pcm.starts_with("hw:CARD=")) {
        card = snd_card_get_index(pcm.substr(8, pcm.find(',') - 8).c_str());
        if (card < 0) {
            lost(name + " isn't connected.", true);
            return false;
        }
    }
    if (m_reservation.fd() < 0) {
        std::string holder;
        if (!m_reservation.acquire(card, name, &holder)) {
            const std::string app = openedBy(card, pcm);
            lost((!app.empty() ? app : !holder.empty() ? holder : "Another app") + " is using " + name + ". ALSA playback needs it alone.", false);
            return false;
        }
    }
    snd_pcm_t *dev = nullptr;
    int r = 0;
    for (int i = 0; i < 6; ++i) {   // who just let go of it may still be closing it
        r = snd_pcm_open(&dev, pcm.c_str(), SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK);
        if (r != -EBUSY)
            break;
        ::poll(nullptr, 0, 100);
    }
    if (r < 0) {
        const std::string app = r == -EBUSY ? openedBy(card, pcm) : std::string();
        m_reservation.release();
        lost(r == -EBUSY ? (app.empty() ? "Another app" : app) + " is using " + name + ". ALSA playback needs it alone."
                         : name + " can't be opened: " + snd_strerror(r),
             r == -ENODEV || r == -ENOENT);
        return false;
    }

    snd_pcm_hw_params_t *hw;
    snd_pcm_hw_params_alloca(&hw);
    snd_pcm_hw_params_any(dev, hw);
    snd_pcm_hw_params_set_rate_resample(dev, hw, 0);
    r = snd_pcm_hw_params_set_access(dev, hw, SND_PCM_ACCESS_RW_INTERLEAVED);
    // What the device takes, so that whatever it doesn't is converted before it gets here.
    std::vector<int> rates;
    for (const int rate : {32000, 44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000, 705600, 768000})
        if (snd_pcm_hw_params_test_rate(dev, hw, unsigned(rate), 0) == 0)
            rates.push_back(rate);
    if (rates.empty()) {
        unsigned only = 0;
        int dir = 0;
        snd_pcm_hw_params_get_rate_max(hw, &only, &dir);
        rates.push_back(int(only));
    }
    unsigned most = 0;
    snd_pcm_hw_params_get_channels_max(hw, &most);
    // Its fewest channels that hold the source's: an interface may only open with all it has. The others stay silent.
    m_channels = fmt.channels;
    while (m_channels < int(std::min(most, 32u)) && snd_pcm_hw_params_test_channels(dev, hw, unsigned(m_channels)) < 0)
        ++m_channels;
    const bool refused = snd_pcm_hw_params_test_rate(dev, hw, unsigned(fmt.rate), 0) < 0
                         || snd_pcm_hw_params_test_channels(dev, hw, unsigned(m_channels)) < 0;
    if (refused)
        stopRunning();
    post([this, id = "alsa:" + pcm, rates, channels = int(std::min(most, 32u)), refused] {
        if (onCapabilities)
            onCapabilities(id, rates, channels, refused);
    });
    if (refused) {
        logInfo("arcd: {} doesn't take {} Hz, {} ch", pcm, fmt.rate, fmt.channels);
        snd_pcm_close(dev);
        return false;
    }
    const std::vector<AlsaFormat> formats = alsaFormatsFor(fmt);
    const auto f = std::find_if(formats.begin(), formats.end(),
                                [&](AlsaFormat x) { return snd_pcm_hw_params_test_format(dev, hw, alsaFormat(x)) == 0; });
    if (f == formats.end())
        r = -EINVAL;
    const AlsaFormat before = std::exchange(m_format, f == formats.end() ? AlsaFormat::S16 : *f);
    unsigned rate = unsigned(fmt.rate), buffer = 200'000, period = 50'000;
    for (const auto &step : std::initializer_list<std::function<int()>> {
             [&] { return snd_pcm_hw_params_set_format(dev, hw, alsaFormat(m_format)); },
             [&] { return snd_pcm_hw_params_set_channels(dev, hw, unsigned(m_channels)); },
             [&] { return snd_pcm_hw_params_set_rate(dev, hw, rate, 0); },
             [&] { return snd_pcm_hw_params_set_buffer_time_near(dev, hw, &buffer, nullptr); },
             [&] { return snd_pcm_hw_params_set_period_time_near(dev, hw, &period, nullptr); },
             [&] { return snd_pcm_hw_params(dev, hw); }})
        if (r >= 0)
            r = step();
    snd_pcm_hw_params_get_buffer_size(hw, &m_bufferFrames);
    snd_pcm_hw_params_get_period_size(hw, &m_periodFrames, nullptr);
    if (r >= 0) {
        snd_pcm_sw_params_t *sw;
        snd_pcm_sw_params_alloca(&sw);
        snd_pcm_sw_params_current(dev, sw);
        snd_pcm_uframes_t boundary = 0;
        snd_pcm_sw_params_get_boundary(sw, &boundary);
        snd_pcm_sw_params_set_start_threshold(dev, sw, boundary);   // fill() starts it
        snd_pcm_sw_params_set_avail_min(dev, sw, m_periodFrames);
        r = snd_pcm_sw_params(dev, sw);
    }
    if (r < 0) {
        lost(name + " can't be opened: " + snd_strerror(r), false);
        snd_pcm_close(dev);
        return false;
    }
    std::vector<unsigned> positions;
    if (snd_pcm_chmap_t *map = snd_pcm_get_chmap(dev)) {
        positions.assign(map->pos, map->pos + map->channels);
        std::free(map);
    }
    {
        std::lock_guard lock(m_io);
        if (fmt != m_source || before != m_format)
            m_pending.clear();
        m_source = fmt;
        m_map = alsaChannels(fmt.channels, m_channels, positions);
        m_recent.clear();
        m_starved = false;
        m_pcm = dev;
    }
    DeviceState d;
    d.rate = int(rate);
    d.channels = m_channels;
    d.card = true;
    const int significant = snd_pcm_hw_params_get_sbits(hw);
    d.bits = significant > 0 ? std::min(significant, alsaBits(m_format)) : alsaBits(m_format);
    d.format = snd_pcm_format_name(alsaFormat(m_format));
    logInfo("arcd: ALSA {} open, {} Hz, {} ch, {}", pcm, d.rate, d.channels, d.format);
    post([this, d] {
        if (onDevice)
            onDevice(d);
    });
    return true;
}

void AlsaSink::close()
{
    if (m_pcm) {
        {
            std::lock_guard lock(m_io);
            snd_pcm_drop(m_pcm);
            snd_pcm_close(m_pcm);
            m_pcm = nullptr;
        }
        post([this] {
            if (onDevice)
                onDevice({});
        });
    }
    m_held = false;
    m_reservation.release();
}

AlsaSink::Filled AlsaSink::fill(PcmFormat *next)
{
    const size_t frame = size_t(m_channels) * size_t(alsaBytes(m_format));
    size_t wrote = 0;
    Filled result = Filled::Ok;
    std::lock_guard lock(m_io);
    while (wrote < m_bufferFrames && result == Filled::Ok) {
        const snd_pcm_sframes_t avail = snd_pcm_avail_update(m_pcm);
        if (avail < 0) {
            if (!recover(int(avail)))
                return Filled::Failed;
            continue;
        }
        bool ended = false;
        if (m_pending.empty()) {
            if (size_t(avail) < m_periodFrames)
                break;
            m_words.resize(m_periodFrames * size_t(m_source.channels) * 4);
            const size_t n = m_queue.read(m_words.data(), m_periodFrames, m_source, next, &ended);
            m_pending.resize(n * frame);
            m_converter.run(m_words.data(), n, m_source, m_format, m_map, m_pending.data());
            if (ended)
                result = Filled::Ended;
            else if (n == 0 && next->valid())
                result = Filled::NewFormat;
            else if (n == 0)
                m_starved = true;
            if (n == 0)
                break;
        }
        const snd_pcm_sframes_t n = avail == 0 ? 0 : snd_pcm_writei(m_pcm, m_pending.data(), std::min(size_t(avail), m_pending.size() / frame));
        if (n == -EAGAIN || n == 0)
            break;
        if (n < 0) {
            if (!recover(int(n)))
                return Filled::Failed;
            continue;
        }
        const auto end = m_pending.begin() + ptrdiff_t(size_t(n) * frame);
        m_recent.insert(m_recent.end(), m_pending.begin(), end);
        if (const size_t keep = m_bufferFrames * frame; m_recent.size() > 2 * keep)
            m_recent.erase(m_recent.begin(), m_recent.end() - ptrdiff_t(keep));
        m_pending.erase(m_pending.begin(), end);
        wrote += size_t(n);
    }
    if (snd_pcm_state(m_pcm) == SND_PCM_STATE_PREPARED && wrote > 0)
        snd_pcm_start(m_pcm);
    return result;
}

bool AlsaSink::play()
{
    PcmFormat next;
    switch (fill(&next)) {
    case Filled::Failed:
        return false;
    case Filled::Ok:
        return true;
    case Filled::Ended:
        if (drain())
            m_queue.finished();
        m_starved = true;
        return true;
    case Filled::NewFormat:
        break;
    }
    // This one is heard to its end, then the device is opened anew. It stays reserved.
    drain();
    {
        std::lock_guard lock(m_io);
        snd_pcm_close(m_pcm);
        m_pcm = nullptr;
    }
    const PcmFormat now = m_queue.headFormat();   // a seek may have come between
    return !now.valid() || (open(now) && play());
}

void AlsaSink::hold()
{
    std::lock_guard lock(m_io);
    m_held = true;
    snd_pcm_pause(m_pcm, 1);   // where the hardware can: nothing plays between the question and the drop
    snd_pcm_sframes_t delay = 0;
    const size_t frame = size_t(m_channels) * size_t(alsaBytes(m_format));
    if (snd_pcm_delay(m_pcm, &delay) == 0 && delay > 0) {
        const size_t bytes = std::min(size_t(delay) * frame, m_recent.size());
        m_pending.insert(m_pending.begin(), m_recent.end() - ptrdiff_t(bytes), m_recent.end());
    }
    m_recent.clear();
    snd_pcm_drop(m_pcm);
    snd_pcm_prepare(m_pcm);
}

bool AlsaSink::drain()
{
    unsigned flushes;
    std::vector<uint8_t> rest;
    {
        std::lock_guard lock(m_io);
        m_draining = true;
        flushes = m_flushes;
        rest.swap(m_pending);   // the last bit that didn't fit yet
    }
    snd_pcm_nonblock(m_pcm, 0);
    if (const size_t frame = size_t(m_channels) * size_t(alsaBytes(m_format)); !rest.empty())
        snd_pcm_writei(m_pcm, rest.data(), rest.size() / frame);
    snd_pcm_drain(m_pcm);
    snd_pcm_nonblock(m_pcm, 1);
    snd_pcm_prepare(m_pcm);
    std::lock_guard lock(m_io);
    m_draining = false;
    m_recent.clear();
    return m_flushes == flushes;
}

bool AlsaSink::recover(int error)
{
    if (error == -ESTRPIPE)   // the machine slept
        for (int i = 0; i < 10 && (error = snd_pcm_resume(m_pcm)) == -EAGAIN; ++i)
            ::poll(nullptr, 0, 100);
    if (error == 0)
        return true;
    if (error != -ENODEV && error != -EBADFD && snd_pcm_state(m_pcm) != SND_PCM_STATE_DISCONNECTED && snd_pcm_prepare(m_pcm) == 0) {
        m_recent.clear();
        return true;
    }
    lost({}, true);
    return false;
}

void AlsaSink::stopRunning()
{
    std::lock_guard lock(m_mu);
    m_running = false;
}

void AlsaSink::lost(const std::string &why, bool gone)
{
    logWarning("arcd: ALSA: {}", why.empty() ? "the device is gone" : why);
    stopRunning();   // before it is told: the answer may be start()
    post([this, why, gone] {
        if (onLost)
            onLost(why, gone);
    });
}

} // namespace arc::player
