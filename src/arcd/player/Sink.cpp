#include "Sink.h"

#include "base/Log.h"

#include <chrono>
#include <cstdio>
#include <cstring>

#include <nlohmann/json.hpp>
#include <pipewire/extensions/metadata.h>
#include <pipewire/pipewire.h>

#include <map>
#include <spa/param/audio/format-utils.h>
#include <spa/pod/builder.h>

namespace arc::player {

using namespace loom::base;

std::unique_ptr<Sink> Sink::create(const std::string &spec, AudioQueue &queue, Loop &main)
{
    if (spec == "null")
        return std::make_unique<FileSink>(queue, std::string(), 0);
    if (spec.starts_with("file:")) {
        std::string path = spec.substr(5);
        double speed = 0;
        if (const size_t c = path.find(",speed="); c != std::string::npos) {
            speed = std::strtod(path.c_str() + c + 7, nullptr);
            path.resize(c);
        }
        return std::make_unique<FileSink>(queue, path, speed);
    }
    if (spec != "pipewire" && !spec.empty()) {
        logWarning("arcd: unknown audio sink \"{}\", discarding audio", spec);
        return std::make_unique<FileSink>(queue, std::string(), 0);
    }
    return std::make_unique<PipeWireSink>(queue, main);
}

// ---- FileSink ------------------------------------------------------------------------------------

FileSink::FileSink(AudioQueue &queue, std::string path, double speed)
    : m_queue(queue), m_path(std::move(path)), m_speed(speed)
{
    if (!m_path.empty())
        if (FILE *f = std::fopen(m_path.c_str(), "wb"))
            std::fclose(f);
    m_thread = std::thread([this] { run(); });
}

FileSink::~FileSink()
{
    {
        std::lock_guard lock(m_mu);
        m_quit = true;
        m_cv.notify_all();
    }
    m_queue.stop();
    m_thread.join();
}

void FileSink::start()
{
    std::lock_guard lock(m_mu);
    m_queue.restart();
    m_running = true;
    ++m_epoch;
    m_cv.notify_all();
}

void FileSink::setPaused(bool paused)
{
    {
        std::lock_guard lock(m_mu);
        m_paused = paused;
        ++m_epoch;
        m_cv.notify_all();
    }
    if (paused)
        m_queue.stop();   // wake a reader blocked on an empty queue
    else
        m_queue.restart();
}

void FileSink::stop()
{
    {
        std::lock_guard lock(m_mu);
        m_running = false;
        ++m_epoch;
        m_cv.notify_all();
    }
    m_queue.stop();
}

void FileSink::run()
{
    std::vector<float> buf;
    FILE *out = nullptr;
    FILE *formats = nullptr;
    PcmFormat written;
    uint64_t framesWritten = 0;
    for (;;) {
        uint64_t epoch;
        {
            std::unique_lock lock(m_mu);
            m_cv.wait(lock, [&] { return m_quit || (m_running && !m_paused); });
            if (m_quit)
                break;
            epoch = m_epoch;
        }
        auto t0 = std::chrono::steady_clock::now();
        double paced = 0;   // seconds written since t0
        while (true) {
            if (!m_queue.waitForData())
                break;   // stopped or paused: back to the outer wait
            {
                std::lock_guard lock(m_mu);
                if (m_quit || !m_running || m_paused || m_epoch != epoch)
                    break;
            }
            const PcmFormat fmt = m_queue.headFormat();
            if (!fmt.valid()) {
                float dummy[1];
                m_queue.read(dummy, 0, fmt);   // zero-frame markers only: consume them
                continue;
            }
            buf.resize(4096 * size_t(fmt.channels));
            const size_t n = m_queue.read(buf.data(), 4096, fmt);
            if (n == 0)
                continue;
            if (!m_path.empty()) {
                if (!out) {
                    out = std::fopen(m_path.c_str(), "ab");
                    formats = std::fopen((m_path + ".formats").c_str(), "a");
                }
                if (fmt != written && formats) {
                    std::fprintf(formats, "%llu %d %d\n", static_cast<unsigned long long>(framesWritten), fmt.rate, fmt.channels);
                    std::fflush(formats);
                    written = fmt;
                }
                if (out) {
                    std::fwrite(buf.data(), sizeof(float), n * size_t(fmt.channels), out);
                    std::fflush(out);
                }
                framesWritten += n;
            }
            if (m_speed > 0) {
                paced += double(n) / fmt.rate / m_speed;
                const auto due = t0 + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                          std::chrono::duration<double>(paced));
                std::unique_lock lock(m_mu);
                m_cv.wait_until(lock, due, [&] { return m_quit || m_epoch != epoch; });
            }
        }
    }
    if (out)
        std::fclose(out);
    if (formats)
        std::fclose(formats);
}

// ---- PipeWireSink --------------------------------------------------------------------------------

struct PipeWireSink::Impl {
    PipeWireSink *owner = nullptr;
    pw_thread_loop *loop = nullptr;
    pw_stream *stream = nullptr;
    spa_hook listener {};
    PcmFormat format;
    bool formatChangePosted = false;
    // The output device: the "default" metadata's default.audio.sink and the Audio/Sink nodes (registry, read only).
    pw_registry *registry = nullptr;
    spa_hook registryListener {};
    pw_metadata *metadata = nullptr;
    spa_hook metadataListener {};
    std::map<std::string, std::string> sinks;   // node.name -> node.description
    std::string defaultSink, reported;
    Lifetime life;
};

AudioQueue *pipeWireQueue(PipeWireSink::Impl *impl);
void pipeWireFormatChange(PipeWireSink::Impl *impl, PcmFormat f);

namespace {

void onProcess(void *data)
{
    auto *impl = static_cast<PipeWireSink::Impl *>(data);
    pw_buffer *b = pw_stream_dequeue_buffer(impl->stream);
    if (!b)
        return;
    spa_buffer *buf = b->buffer;
    auto *dst = static_cast<float *>(buf->datas[0].data);
    if (!dst)
        return;
    const uint32_t stride = sizeof(float) * uint32_t(impl->format.channels);
    uint32_t frames = buf->datas[0].maxsize / stride;
    if (b->requested && b->requested < frames)
        frames = uint32_t(b->requested);
    PcmFormat next;
    const size_t n = pipeWireQueue(impl)->read(dst, frames, impl->format, &next);
    if (n < frames)
        std::memset(dst + n * size_t(impl->format.channels), 0, (frames - n) * stride);   // underrun: silence
    buf->datas[0].chunk->offset = 0;
    buf->datas[0].chunk->stride = int32_t(stride);
    buf->datas[0].chunk->size = frames * stride;
    pw_stream_queue_buffer(impl->stream, b);
    if (next.valid() && next != impl->format && !impl->formatChangePosted) {
        impl->formatChangePosted = true;
        pipeWireFormatChange(impl, next);
    }
}

// MUSE's device icon for a PipeWire sink [impl]: Bluetooth, USB, headphones by name, else a speaker.
std::string iconFor(const std::string &name, const std::string &desc)
{
    auto has = [](const std::string &s, const char *x) { return s.find(x) != std::string::npos; };
    if (name.starts_with("bluez_output."))
        return "genericBluetooth";
    if (has(name, ".usb-"))
        return "usbDAC";
    if (has(desc, "Headphone") || has(desc, "Headset") || has(name, "headphone"))
        return "headphones";
    if (has(name, "hdmi") || has(desc, "HDMI"))
        return "hdmi";
    return "speaker";
}

void reportDevice(PipeWireSink::Impl *impl);

void onMetadataProperty(void *data, uint32_t subject, const char *key, const char *type, const char *value)
{
    auto *impl = static_cast<PipeWireSink::Impl *>(data);
    if (subject != PW_ID_CORE || !key || std::strcmp(key, "default.audio.sink") != 0)
        return;
    std::string name;
    if (value) {
        const auto j = nlohmann::json::parse(value, nullptr, false);
        if (j.is_object() && j.contains("name") && j["name"].is_string())
            name = j["name"].get<std::string>();
    }
    impl->defaultSink = name;
    reportDevice(impl);
}

const pw_metadata_events kMetadataEvents = [] {
    pw_metadata_events e {};
    e.version = PW_VERSION_METADATA_EVENTS;
    e.property = [](void *data, uint32_t subject, const char *key, const char *type, const char *value) {
        onMetadataProperty(data, subject, key, type, value);
        return 0;
    };
    return e;
}();

void onGlobal(void *data, uint32_t id, uint32_t, const char *type, uint32_t, const spa_dict *props)
{
    auto *impl = static_cast<PipeWireSink::Impl *>(data);
    if (!props)
        return;
    if (std::strcmp(type, PW_TYPE_INTERFACE_Node) == 0) {
        const char *cls = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS);
        const char *name = spa_dict_lookup(props, PW_KEY_NODE_NAME);
        if (cls && name && std::strcmp(cls, "Audio/Sink") == 0) {
            const char *desc = spa_dict_lookup(props, PW_KEY_NODE_DESCRIPTION);
            impl->sinks[name] = desc ? desc : name;
            reportDevice(impl);
        }
    } else if (std::strcmp(type, PW_TYPE_INTERFACE_Metadata) == 0 && !impl->metadata) {
        const char *mn = spa_dict_lookup(props, "metadata.name");
        if (mn && std::strcmp(mn, "default") == 0) {
            impl->metadata = static_cast<pw_metadata *>(pw_registry_bind(impl->registry, id, type, PW_VERSION_METADATA, 0));
            if (impl->metadata)
                pw_metadata_add_listener(impl->metadata, &impl->metadataListener, &kMetadataEvents, impl);
        }
    }
}

const pw_registry_events kRegistryEvents = [] {
    pw_registry_events e {};
    e.version = PW_VERSION_REGISTRY_EVENTS;
    e.global = onGlobal;
    return e;
}();

const pw_stream_events kEvents = [] {
    pw_stream_events e {};
    e.version = PW_VERSION_STREAM_EVENTS;
    e.process = onProcess;
    return e;
}();

} // namespace

// Small bridges so the C callback can reach the private parts without friend gymnastics.
struct PipeWireBridge {
    static AudioQueue *queue(PipeWireSink *s);
    static Loop *main(PipeWireSink *s);
    static void reopen(PipeWireSink *s, PcmFormat f);
};

namespace {
void reportDevice(PipeWireSink::Impl *impl)
{
    // PipeWire's thread: hand the device to the main loop once both the default and its node are known.
    auto it = impl->sinks.find(impl->defaultSink);
    if (impl->defaultSink.empty() || it == impl->sinks.end() || impl->reported == impl->defaultSink)
        return;
    impl->reported = impl->defaultSink;
    const std::string id = "pipewire:" + it->first, name = it->second, icon = iconFor(it->first, it->second);
    PipeWireSink *owner = impl->owner;
    loom::base::Guard g = impl->life.guard();
    PipeWireBridge::main(owner)->post([owner, g, id, name, icon] {
        if (g && owner->onDevice)
            owner->onDevice(id, name, icon);
    });
}
} // namespace

PipeWireSink::PipeWireSink(AudioQueue &queue, Loop &main) : m_queue(queue), m_main(main)
{
    static bool inited = [] {
        pw_init(nullptr, nullptr);
        return true;
    }();
    (void)inited;
}

PipeWireSink::~PipeWireSink()
{
    m_queue.setOnNonEmpty(nullptr);
    close();
}

void PipeWireSink::start()
{
    if (m_impl)
        return;
    const PcmFormat f = m_queue.headFormat();
    if (f.valid()) {
        open(f);
        return;
    }
    // Nothing decoded yet: open when the first block arrives (no polling).
    m_queue.setOnNonEmpty([this, &main = m_main] {
        main.post([this] {
            if (m_impl)
                return;
            const PcmFormat f2 = m_queue.headFormat();
            if (f2.valid())
                open(f2);
        });
    });
}

void PipeWireSink::open(const PcmFormat &fmt)
{
    m_queue.setOnNonEmpty(nullptr);
    m_impl = std::make_unique<Impl>();
    m_impl->owner = this;
    m_impl->format = fmt;
    m_impl->loop = pw_thread_loop_new("arcd-audio", nullptr);
    pw_thread_loop_lock(m_impl->loop);
    pw_thread_loop_start(m_impl->loop);
    pw_properties *props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback",
                                             PW_KEY_MEDIA_ROLE, "Music", PW_KEY_APP_NAME, "Roon ARC (arcd)",
                                             PW_KEY_NODE_NAME, "arcd", PW_KEY_NODE_DESCRIPTION, "Roon ARC", nullptr);
    pw_properties_setf(props, PW_KEY_NODE_RATE, "1/%d", fmt.rate);   // ask the graph for the source rate
    m_impl->stream = pw_stream_new_simple(pw_thread_loop_get_loop(m_impl->loop), "arcd", props, &kEvents, m_impl.get());
    uint8_t podBuf[1024];
    spa_pod_builder b = SPA_POD_BUILDER_INIT(podBuf, sizeof podBuf);
    spa_audio_info_raw info {};
    info.format = SPA_AUDIO_FORMAT_F32;
    info.rate = uint32_t(fmt.rate);
    info.channels = uint32_t(fmt.channels);
    static const uint32_t positions[] = {SPA_AUDIO_CHANNEL_FL, SPA_AUDIO_CHANNEL_FR, SPA_AUDIO_CHANNEL_FC, SPA_AUDIO_CHANNEL_LFE,
                                         SPA_AUDIO_CHANNEL_RL, SPA_AUDIO_CHANNEL_RR, SPA_AUDIO_CHANNEL_SL, SPA_AUDIO_CHANNEL_SR};
    if (fmt.channels == 1)
        info.position[0] = SPA_AUDIO_CHANNEL_MONO;
    else
        for (int i = 0; i < fmt.channels && i < 8; ++i)
            info.position[i] = positions[i];
    const spa_pod *params[1] = {spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info)};
    pw_stream_connect(m_impl->stream, PW_DIRECTION_OUTPUT, PW_ID_ANY,
                      pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS), params, 1);
    if (m_paused)
        pw_stream_set_active(m_impl->stream, false);
    if (pw_core *core = pw_stream_get_core(m_impl->stream)) {
        m_impl->registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
        if (m_impl->registry)
            pw_registry_add_listener(m_impl->registry, &m_impl->registryListener, &kRegistryEvents, m_impl.get());
    }
    pw_thread_loop_unlock(m_impl->loop);
    logInfo("arcd: PipeWire stream open, {} Hz, {} ch", fmt.rate, fmt.channels);
}

void PipeWireSink::close()
{
    if (!m_impl)
        return;
    m_impl->life.reset();
    pw_thread_loop_lock(m_impl->loop);
    if (m_impl->metadata) {
        spa_hook_remove(&m_impl->metadataListener);
        pw_proxy_destroy(reinterpret_cast<pw_proxy *>(m_impl->metadata));
        m_impl->metadata = nullptr;
    }
    if (m_impl->registry) {
        spa_hook_remove(&m_impl->registryListener);
        pw_proxy_destroy(reinterpret_cast<pw_proxy *>(m_impl->registry));
        m_impl->registry = nullptr;
    }
    if (m_impl->stream) {
        pw_stream_disconnect(m_impl->stream);
        pw_stream_destroy(m_impl->stream);
        m_impl->stream = nullptr;
    }
    pw_thread_loop_unlock(m_impl->loop);
    pw_thread_loop_stop(m_impl->loop);
    pw_thread_loop_destroy(m_impl->loop);
    m_impl.reset();
}

void PipeWireSink::setPaused(bool paused)
{
    m_paused = paused;
    if (!m_impl)
        return;
    pw_thread_loop_lock(m_impl->loop);
    pw_stream_set_active(m_impl->stream, !paused);
    pw_thread_loop_unlock(m_impl->loop);
}

void PipeWireSink::flush()
{
    if (!m_impl)
        return;
    pw_thread_loop_lock(m_impl->loop);
    pw_stream_flush(m_impl->stream, false);
    pw_thread_loop_unlock(m_impl->loop);
}

void PipeWireSink::stop()
{
    m_queue.setOnNonEmpty(nullptr);
    close();
}

AudioQueue *pipeWireQueue(PipeWireSink::Impl *impl) { return PipeWireBridge::queue(impl->owner); }

void pipeWireFormatChange(PipeWireSink::Impl *impl, PcmFormat f)
{
    PipeWireSink *owner = impl->owner;
    Guard g = impl->life.guard();
    PipeWireBridge::main(owner)->post([owner, g, f] {
        if (g)
            PipeWireBridge::reopen(owner, f);
    });
}

AudioQueue *PipeWireBridge::queue(PipeWireSink *s) { return &s->m_queue; }
Loop *PipeWireBridge::main(PipeWireSink *s) { return &s->m_main; }
void PipeWireBridge::reopen(PipeWireSink *s, PcmFormat f)
{
    s->close();
    s->open(f);
}

} // namespace arc::player
