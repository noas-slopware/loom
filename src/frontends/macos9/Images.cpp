#include "Images.h"

#include "Backend.h"

#include "base/Job.h"
#include "base/Log.h"
#include "base/Loop.h"
#include "base/System.h"
#include "daemon2/live/ExportCover2.h"
#include "daemon2/live/HttpFetch2.h"

#include <algorithm>

namespace loom::macos9 {

namespace {
Images *g_images;
const size_t kAtOnce = 4;
const std::string_view kFile = "file:";

// A picture from the web is any format in any size: on white, and no larger than it is shown (an average of the pixels).
Cover fit(const daemon2::media::Bitmap &b, int side)
{
    Cover c;
    if (b.width < 1 || b.height < 1 || (b.channels != 3 && b.channels != 4))
        return c;
    const int most = std::max(b.width, b.height), to = std::min(side, most);
    c.width = std::max(1, b.width * to / most);
    c.height = std::max(1, b.height * to / most);
    c.pixels.reset(new (std::nothrow) uint32_t[size_t(c.width) * size_t(c.height)]);
    if (!c.pixels)
        return {};
    for (int y = 0; y < c.height; ++y) {
        base::jobBreathe();
        const int y0 = int(int64_t(y) * b.height / c.height), y1 = std::max(y0 + 1, int(int64_t(y + 1) * b.height / c.height));
        for (int x = 0; x < c.width; ++x) {
            const int x0 = int(int64_t(x) * b.width / c.width), x1 = std::max(x0 + 1, int(int64_t(x + 1) * b.width / c.width));
            uint32_t sum[3] = {}, n = uint32_t(y1 - y0) * uint32_t(x1 - x0);
            for (int v = y0; v < y1; ++v) {
                const uint8_t *p = b.px.data() + (size_t(v) * size_t(b.width) + size_t(x0)) * size_t(b.channels);
                for (int u = x0; u < x1; ++u, p += b.channels) {
                    const uint32_t a = b.channels == 4 ? p[3] : 255;
                    for (int k = 0; k < 3; ++k)
                        sum[k] += (p[k] * a + 255 * (255 - a)) / 255;
                }
            }
            c.pixels[size_t(y) * size_t(c.width) + size_t(x)] = sum[0] / n << 16 | sum[1] / n << 8 | sum[2] / n;
        }
    }
    return c;
}
}

Images::Images(size_t bytes) : m_limit(bytes)
{
    g_images = this;
#ifdef LOOM_STEP_TRACE
    base::Loop::afterStep = [](const char *kind, const char *what) {
        if (g_images)
            g_images->look(kind, what);
    };
#endif
}

#ifdef LOOM_STEP_TRACE
// Test builds: whether the heap and the pictures are still whole, half a millisecond after every step. Damage shows long
// after it was done otherwise, in whatever draws next.
void Images::look(const char *kind, const char *what) const
{
    static bool told = false;
    if (told)
        return;
    if (!IsHeapValid()) {
        told = true;
        base::logWarning("DAMAGE: the heap, after {} ({})", kind, what);
    }
    for (const auto &[key, image] : m_images) {
        if (!image.world)
            continue;
        const PixMapHandle map = GetGWorldPixMap(image.world);
        if (map && IsHandleValid(Handle(map)) && (**map).baseAddr == reinterpret_cast<Ptr>(image.cover.pixels.get()))
            continue;
        told = true;
        base::logWarning("DAMAGE: picture {} at {}, world {}, map {}, after {} ({})", key.first, key.second, static_cast<void *>(image.world), static_cast<void *>(map), kind, what);
        return;
    }
}
#endif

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
            // A picture that didn't come from the Core: read or decoded apart from the loop.
            const auto decode = [this, key, g = m_life.guard()](std::string body) {
                auto made = std::make_shared<Cover>();
                const auto finish = [this, key, g, made] {
                    base::Loop::instance().post([this, key, g, made] {
                        if (!g)
                            return;
                        m_loading.erase(key);
                        done(key, std::move(*made));
                    });
                };
                base::startJob([key, body = std::make_shared<std::string>(std::move(body)), made, finish] {
                    if (key.first.starts_with(kFile))
                        if (auto file = base::readFile(key.first.substr(kFile.size())))
                            *body = std::move(*file);
                    if (const auto b = daemon2::media::decodeImage(*body))
                        *made = fit(*b, key.second);
                    finish();
                }, [finish](const std::string &) { finish(); });
            };
            if (key.first.starts_with(kFile)) {
                m_loading.insert(key);
                decode({});
                continue;
            }
            const std::string url = Backend::get().state.artUrl(key.first, key.second);
            if (url.empty())
                continue;
            m_loading.insert(key);
            daemon2::net::httpFetchAsync(base::Loop::instance(), {.url = url, .timeoutMs = 20000}, [this, key, decode, g = m_life.guard()](std::optional<daemon2::net::HttpResponse> r) {
                if (!g)
                    return;
                if (!r || r->status != 200) {
                    // No answer at all (the network is gone): asked again when somebody shows it again.
                    m_loading.erase(key);
                    if (r)
                        done(key, {});
                    return;
                }
                if (key.first.starts_with("http")) {
                    decode(std::move(r->body));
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

bool Images::copy(const ImageKey &key)
{
    const auto at = m_images.find(key);
    if (at == m_images.end() || !at->second.world)
        return false;
    const Image &image = at->second;
    CGrafPtr port;
    GDHandle device;
    GetGWorld(&port, &device);
    SetGWorld(image.world, nullptr);
    ForeColor(blackColor);
    BackColor(whiteColor);
    const Rect r = box(0, 0, image.cover.width, image.cover.height);
    OpenCPicParams p{};
    p.srcRect = r;
    p.hRes = p.vRes = 72L << 16;
    p.version = -2;
    const PicHandle pic = OpenCPicture(&p);   // nothing is drawn while it records
    if (pic) {
        ClipRect(&r);
        const BitMap *bits = GetPortBitMapForCopyBits(image.world);
        CopyBits(bits, bits, &r, &r, srcCopy, nullptr);
        ClosePicture();
    }
    const bool good = pic && QDError() == noErr && !EmptyRect(&(*pic)->picFrame);
    SetGWorld(port, device);
    ScrapRef scrap;
    OSStatus err = good ? ClearCurrentScrap() : OSStatus(memFullErr);
    if (err == noErr && (err = GetCurrentScrap(&scrap)) == noErr) {
        HLock(Handle(pic));
        err = PutScrapFlavor(scrap, kScrapFlavorTypePicture, kScrapFlavorMaskNone, GetHandleSize(Handle(pic)), *pic);
    }
    if (pic)
        KillPicture(pic);
    return err == noErr;
}

bool Images::draw(const ImageKey &key, const Rect &r, Rect *where)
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
    if (where)
        *where = to;
    CGrafPtr port;
    GDHandle device;
    GetGWorld(&port, &device);
    RGBColor fore, back;
    GetForeColor(&fore);
    GetBackColor(&back);
    ForeColor(blackColor);
    BackColor(whiteColor);
    // Not *GetGWorldPixMap(): that record isn't locked, and CopyBits may move memory while it reads it.
    CopyBits(GetPortBitMapForCopyBits(image.world), GetPortBitMapForCopyBits(port), &from, &to, srcCopy, nullptr);
    RGBForeColor(&fore);
    RGBBackColor(&back);
    return true;
}

namespace {

// A record without a sleeve, a person, or the small icon: in soft greys, so that a page without pictures still looks tidy.
void drawNothing(const Rect &r, Icon icon)
{
    const RGBColor ground = {0xEEEE, 0xEEEE, 0xEEEE}, dark = {0xCCCC, 0xCCCC, 0xCCCC}, middle = {0xDDDD, 0xDDDD, 0xDDDD};
    const int side = std::min(widthOf(r), heightOf(r)), x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
    RGBForeColor(&ground);
    PaintRect(&r);
    const auto disc = [&](int cx, int cy, int radius, const RGBColor &c) {
        const Rect o = rect(cx - radius, cy - radius, cx + radius, cy + radius);
        RGBForeColor(&c);
        PaintOval(&o);
    };
    if (icon == Icon::Album || icon == Icon::Track) {
        disc(x, y, side * 38 / 100, dark);
        RGBForeColor(&middle);
        for (int k = 32; k > 14; k -= 6) {
            const int o = side * k / 100;
            const Rect groove = rect(x - o, y - o, x + o, y + o);
            FrameOval(&groove);
        }
        disc(x, y, side * 13 / 100, ground);
        disc(x, y, std::max(1, side * 3 / 100), dark);
    } else if (icon == Icon::Artist || icon == Icon::Composer) {
        const Clip clip(r);
        disc(x, r.top + side * 40 / 100, side * 17 / 100, dark);
        const Rect body = rect(x - side * 32 / 100, r.top + side * 62 / 100, x + side * 32 / 100, r.top + side * 130 / 100);
        PaintOval(&body);
    } else {
        ForeColor(blackColor);
        drawIcon(icon, x - 8, y - 8);
    }
    ForeColor(blackColor);
}

} // namespace

void drawCover(const ImageKey &key, const Rect &r, Icon icon)
{
    Rect at = r;
    if (key.first.empty() || !Images::get().draw(key, r, &at))
        drawNothing(at = r, icon);
    drawFrame(at);
}

void drawFrame(const Rect &at)
{
    const RGBColor edge = {0x6666, 0x6666, 0x6666}, near = {0xAAAA, 0xAAAA, 0xAAAA}, far = {0xDDDD, 0xDDDD, 0xDDDD};
    const Rect frame = inset(at, -1, -1);
    RGBForeColor(&edge);
    FrameRect(&frame);
    for (int k = 0; k < 2; ++k) {
        RGBForeColor(k ? &far : &near);
        MoveTo(short(frame.left + 2 + k), short(frame.bottom + k));
        LineTo(short(frame.right + k), short(frame.bottom + k));
        LineTo(short(frame.right + k), short(frame.top + 2 + k));
    }
    ForeColor(blackColor);
}

PictureView::PictureView(Window &w, std::string key, int side) : View(w), m_key(std::move(key), side)
{
    if (!m_key.first.empty())
        Images::get().want(this, {m_key});
    Images::get().arrived.connect(m_life, [this](const ImageKey &k) {
        if (k == m_key)
            redraw();
    });
}

void PictureView::set(const std::string &key)
{
    if (key == m_key.first)
        return;
    m_key.first = key;
    Images::get().want(this, key.empty() ? std::vector<ImageKey>() : std::vector<ImageKey>{m_key});
    redraw();
}

void PictureView::paint()
{
    const Rect r = frame;
    BackColor(whiteColor);
    EraseRect(&r);
    Images::get().draw(m_key, r);
}

} // namespace loom::macos9
