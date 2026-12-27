#include "Images.h"

#include "Backend.h"

#include "daemon2/live/HttpFetch2.h"

#include <algorithm>

namespace loom::macos9 {

namespace {
Images *g_images;
const size_t kAtOnce = 4;
}

Images::Images(size_t bytes) : m_limit(bytes) { g_images = this; }

Images::~Images()
{
    m_life.reset();
    g_images = nullptr;
    for (auto &[key, image] : m_images)
        if (image.world)
            DisposeGWorld(image.world);
}

Images &Images::get() { return *g_images; }

void Images::want(const void *who, std::vector<ImageKey> keys)
{
    if (keys.empty())
        m_wanted.erase(who);
    else
        m_wanted[who] = std::move(keys);
    next();
}

void Images::next()
{
    for (const auto &[who, keys] : m_wanted)
        for (const ImageKey &key : keys) {
            if (m_loading.size() >= kAtOnce)
                return;
            if (key.first.empty() || m_images.contains(key) || m_loading.contains(key))
                continue;
            const std::string url = Backend::get().state.artUrl(key.first, key.second);
            if (url.empty())
                continue;
            m_loading.insert(key);
            daemon2::net::httpFetchAsync(base::Loop::instance(), {.url = url, .timeoutMs = 20000}, [this, key, g = m_life.guard()](std::optional<daemon2::net::HttpResponse> r) {
                if (!g)
                    return;
                if (!r || r->status != 200) {
                    // No answer at all (the network is gone): asked again when somebody shows it again.
                    m_loading.erase(key);
                    if (r)
                        done(key, {});
                    return;
                }
                m_decoder.decode(base::Bytes(r->body), [this, key](Cover c) {
                    m_loading.erase(key);
                    done(key, std::move(c));
                });
            });
        }
}

void Images::done(const ImageKey &key, Cover cover)
{
    Image &image = m_images[key];
    image.cover = std::move(cover);
    image.used = ++m_clock;
    if (image.cover.pixels) {
        const Rect r = box(0, 0, image.cover.width, image.cover.height);
        if (NewGWorldFromPtr(&image.world, k32ARGBPixelFormat, &r, nullptr, nullptr, 0, reinterpret_cast<Ptr>(image.cover.pixels.get()), image.cover.width * 4) != noErr)
            image.world = nullptr;
        else
            LockPixels(GetGWorldPixMap(image.world));
    }
    m_bytes += image.bytes();
    makeRoom();
    arrived.emit(key);
    next();
}

void Images::makeRoom()
{
    if (m_bytes <= m_limit)
        return;
    std::set<ImageKey> wanted;
    for (const auto &[who, keys] : m_wanted)
        wanted.insert(keys.begin(), keys.end());
    std::vector<std::pair<uint64_t, ImageKey>> old;
    for (const auto &[key, image] : m_images)
        if (!wanted.contains(key))
            old.emplace_back(image.used, key);
    std::sort(old.begin(), old.end());
    // A bit more than needed, so that this doesn't run for every picture.
    for (const auto &[used, key] : old) {
        if (m_bytes <= m_limit - m_limit / 8)
            break;
        const auto at = m_images.find(key);
        m_bytes -= at->second.bytes();
        if (at->second.world)
            DisposeGWorld(at->second.world);
        m_images.erase(at);
    }
}

bool Images::draw(const ImageKey &key, const Rect &r)
{
    const auto at = m_images.find(key);
    if (at == m_images.end() || !at->second.world)
        return false;
    Image &image = at->second;
    image.used = ++m_clock;
    const int w = image.cover.width, h = image.cover.height;
    int dw = widthOf(r), dh = heightOf(r);
    if (w <= dw && h <= dh) {
        dw = w;
        dh = h;
    } else if (w * dh > h * dw) {
        dh = std::max(1, h * dw / w);
    } else {
        dw = std::max(1, w * dh / h);
    }
    const Rect from = box(0, 0, w, h), to = box(r.left + (widthOf(r) - dw) / 2, r.top + (heightOf(r) - dh) / 2, dw, dh);
    CGrafPtr port;
    GDHandle device;
    GetGWorld(&port, &device);
    RGBColor fore, back;
    GetForeColor(&fore);
    GetBackColor(&back);
    ForeColor(blackColor);
    BackColor(whiteColor);
    CopyBits(reinterpret_cast<BitMap *>(*GetGWorldPixMap(image.world)), GetPortBitMapForCopyBits(port), &from, &to, srcCopy, nullptr);
    RGBForeColor(&fore);
    RGBBackColor(&back);
    return true;
}

} // namespace loom::macos9
