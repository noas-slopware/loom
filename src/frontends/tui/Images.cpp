#include "Images.h"

#include <chafa.h>
#include <turbojpeg.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace loom::tui {

namespace {
constexpr size_t kDecodedMax = 64;   // ~23 MB of 300 px covers
constexpr size_t kEncodedMax = 96;
constexpr size_t kKittyMax = 160;
constexpr size_t kSymbolsMax = 160;
} // namespace

bool decodeJpeg(const std::string &data, int minW, int minH, Pixels &out)
{
    tjhandle h = tjInitDecompress();
    if (!h)
        return false;
    int w = 0, hh = 0, sub = 0, cs = 0;
    bool ok = false;
    if (tjDecompressHeader3(h, reinterpret_cast<const unsigned char *>(data.data()), static_cast<unsigned long>(data.size()), &w, &hh, &sub, &cs) == 0
        && w > 0 && hh > 0) {
        // The smallest DCT scaling factor that still covers the size asked for.
        int n = 0;
        tjscalingfactor *sf = tjGetScalingFactors(&n);
        int bestW = w, bestH = hh;
        for (int i = 0; i < n; ++i) {
            const int sw = TJSCALED(w, sf[i]), sh = TJSCALED(hh, sf[i]);
            if (sw >= minW && sh >= minH && sw * sh < bestW * bestH) {
                bestW = sw;
                bestH = sh;
            }
        }
        out.w = bestW;
        out.h = bestH;
        out.rgba.assign(size_t(bestW) * size_t(bestH) * 4, 0);
        ok = tjDecompress2(h, reinterpret_cast<const unsigned char *>(data.data()), static_cast<unsigned long>(data.size()), out.rgba.data(),
                           bestW, bestW * 4, bestH, TJPF_RGBA, TJFLAG_FASTDCT)
          == 0;
    }
    tjDestroy(h);
    return ok;
}

Pixels resizeBox(const Pixels &src, int w, int h)
{
    Pixels out;
    out.w = std::max(1, w);
    out.h = std::max(1, h);
    out.rgba.assign(size_t(out.w) * size_t(out.h) * 4, 0);
    if (src.w <= 0 || src.h <= 0)
        return out;
    for (int y = 0; y < out.h; ++y) {
        const int y0 = y * src.h / out.h, y1 = std::max(y0 + 1, (y + 1) * src.h / out.h);
        for (int x = 0; x < out.w; ++x) {
            const int x0 = x * src.w / out.w, x1 = std::max(x0 + 1, (x + 1) * src.w / out.w);
            unsigned sum[4] = {0, 0, 0, 0};
            unsigned n = 0;
            for (int sy = y0; sy < y1 && sy < src.h; ++sy)
                for (int sx = x0; sx < x1 && sx < src.w; ++sx) {
                    const uint8_t *p = &src.rgba[(size_t(sy) * size_t(src.w) + size_t(sx)) * 4];
                    for (int c = 0; c < 4; ++c)
                        sum[c] += p[c];
                    ++n;
                }
            uint8_t *d = &out.rgba[(size_t(y) * size_t(out.w) + size_t(x)) * 4];
            for (int c = 0; c < 4; ++c)
                d[c] = uint8_t(n ? sum[c] / n : 0);
        }
    }
    return out;
}

std::string base64(const uint8_t *data, size_t n)
{
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((n + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < n; i += 3) {
        const uint32_t v = uint32_t(data[i]) << 16 | uint32_t(data[i + 1]) << 8 | data[i + 2];
        out += tbl[v >> 18 & 63];
        out += tbl[v >> 12 & 63];
        out += tbl[v >> 6 & 63];
        out += tbl[v & 63];
    }
    if (i < n) {
        uint32_t v = uint32_t(data[i]) << 16;
        if (i + 1 < n)
            v |= uint32_t(data[i + 1]) << 8;
        out += tbl[v >> 18 & 63];
        out += tbl[v >> 12 & 63];
        out += i + 1 < n ? tbl[v >> 6 & 63] : '=';
        out += '=';
    }
    return out;
}

Images::Images(base::Loop &loop, client2::HttpClient &http, ImageProtocol proto, const Caps &caps)
    : m_loop(loop)
    , m_http(http)
    , m_proto(proto)
{
    if (caps.cellW > 0 && caps.cellH > 0) {
        m_cellW = caps.cellW;
        m_cellH = caps.cellH;
    }
    m_truecolor = caps.truecolor;
    ChafaTermDb *db = chafa_term_db_get_default();
    m_termInfo = chafa_term_db_get_fallback_info(db);
}

Images::~Images()
{
    m_life.reset();
    if (m_termInfo)
        chafa_term_info_unref(m_termInfo);
}

void Images::setProtocol(ImageProtocol p)
{
    m_proto = p;
    m_encoded.clear();
    m_encodedLru.clear();
    invalidate();
}

void Images::setCellSize(int w, int h)
{
    if (w > 0 && h > 0 && (w != m_cellW || h != m_cellH)) {
        m_cellW = w;
        m_cellH = h;
        m_encoded.clear();
        m_encodedLru.clear();
        m_symbols.clear();
        m_symbolsLru.clear();
    }
}

void Images::touch(const std::string &url)
{
    m_lru.remove(url);
    m_lru.push_front(url);
    while (m_lru.size() > kDecodedMax) {
        const std::string old = m_lru.back();
        m_lru.pop_back();
        auto it = m_decoded.find(old);
        if (it != m_decoded.end() && it->second.state != Entry::Loading)
            m_decoded.erase(it);
    }
}

Images::Entry *Images::entry(const std::string &url)
{
    auto it = m_decoded.find(url);
    if (it != m_decoded.end()) {
        touch(url);
        return &it->second;
    }
    Entry &e = m_decoded[url];
    touch(url);
    ++m_requests;
    const base::Guard g = m_life.guard();
    e.req = m_http.get(url, [this, g, url](const client2::HttpResponse &resp) {
        if (!g)
            return;
        auto it2 = m_decoded.find(url);
        if (it2 == m_decoded.end())
            return;
        Entry &en = it2->second;
        en.req = 0;
        if (resp.status == 200 && decodeJpeg(resp.body, 1 << 16, 1 << 16, en.px)) {
            en.state = Entry::Ready;
            if (m_proto == ImageProtocol::Iterm)
                en.jpeg = resp.body;
        } else {
            en.state = Entry::Failed;
        }
        if (onLoaded)
            m_loop.invokeLater([this] {
                if (onLoaded)
                    onLoaded();
            }, m_life.guard());
    });
    if (!e.req)
        e.state = Entry::Failed;   // not plain http (https art is not fetched: no TLS here)
    return &e;
}

void Images::beginFrame()
{
    m_cur.clear();
    m_occluders.clear();
}

void Images::invalidate()
{
    m_invalid = true;
}

bool Images::draw(Screen &s, const Rect &r, const std::string &url)
{
    if (m_proto == ImageProtocol::None || url.empty() || r.w <= 0 || r.h <= 0)
        return false;
    for (const Rect &o : m_occluders)
        if (o.intersects(r))
            return false;
    if (r.x < 0 || r.y < 0 || r.x + r.w > s.cols() || r.y + r.h > s.rows())
        return false;   // partly off screen: Sixel / Kitty can't clip
    Entry *e = entry(url);
    if (e->state != Entry::Ready)
        return false;
    if (m_proto == ImageProtocol::Symbols) {
        drawSymbols(s, r, url, e->px);
        return true;
    }
    Placement p;
    p.url = url;
    p.r = r;
    // Keep the id of an identical placement from the last frame (its cells stay reserved as-is).
    for (const Placement &old : m_prev)
        if (old == p && !m_invalid) {
            p.id = old.id;
            p.kittyImage = old.kittyImage;
        }
    if (!p.id)
        p.id = m_nextId++;
    s.reserve(r, p.id);
    m_cur.push_back(p);
    return true;
}

const std::string &Images::encoded(const std::string &url, const Pixels &px, int cols, int rows)
{
    const std::string key = url + "|" + std::to_string(cols) + "x" + std::to_string(rows) + "|" + protocolName(m_proto) + "|"
                          + std::to_string(m_cellW) + "x" + std::to_string(m_cellH);
    auto it = m_encoded.find(key);
    if (it != m_encoded.end()) {
        m_encodedLru.remove(key);
        m_encodedLru.push_front(key);
        return it->second;
    }
    ChafaCanvasConfig *cfg = chafa_canvas_config_new();
    chafa_canvas_config_set_geometry(cfg, cols, rows);
    chafa_canvas_config_set_cell_geometry(cfg, m_cellW, m_cellH);
    chafa_canvas_config_set_pixel_mode(cfg, m_proto == ImageProtocol::Sixel ? CHAFA_PIXEL_MODE_SIXELS : CHAFA_PIXEL_MODE_ITERM2);
    chafa_canvas_config_set_canvas_mode(cfg, CHAFA_CANVAS_MODE_TRUECOLOR);
    ChafaCanvas *cv = chafa_canvas_new(cfg);
    chafa_canvas_draw_all_pixels(cv, CHAFA_PIXEL_RGBA8_UNASSOCIATED, px.rgba.data(), px.w, px.h, px.w * 4);
    GString *gs = chafa_canvas_print(cv, m_termInfo);
    std::string seq(gs->str, gs->len);
    g_string_free(gs, TRUE);
    chafa_canvas_unref(cv);
    chafa_canvas_config_unref(cfg);
    m_encodedLru.push_front(key);
    while (m_encodedLru.size() > kEncodedMax) {
        m_encoded.erase(m_encodedLru.back());
        m_encodedLru.pop_back();
    }
    return m_encoded[key] = std::move(seq);
}

void Images::drawSymbols(Screen &s, const Rect &r, const std::string &url, const Pixels &px)
{
    const std::string key = url + "|" + std::to_string(r.w) + "x" + std::to_string(r.h) + "|" + std::to_string(m_cellW) + "x" + std::to_string(m_cellH);
    auto it = m_symbols.find(key);
    if (it != m_symbols.end()) {
        m_symbolsLru.remove(key);
        m_symbolsLru.push_front(key);
    } else {
        ChafaSymbolMap *map = chafa_symbol_map_new();
        chafa_symbol_map_add_by_tags(map, ChafaSymbolTags(CHAFA_SYMBOL_TAG_BLOCK | CHAFA_SYMBOL_TAG_HALF | CHAFA_SYMBOL_TAG_QUAD
                                                          | CHAFA_SYMBOL_TAG_SEXTANT | CHAFA_SYMBOL_TAG_SPACE));
        ChafaCanvasConfig *cfg = chafa_canvas_config_new();
        chafa_canvas_config_set_geometry(cfg, r.w, r.h);
        chafa_canvas_config_set_cell_geometry(cfg, m_cellW, m_cellH);
        chafa_canvas_config_set_pixel_mode(cfg, CHAFA_PIXEL_MODE_SYMBOLS);
        chafa_canvas_config_set_canvas_mode(cfg, CHAFA_CANVAS_MODE_TRUECOLOR);
        chafa_canvas_config_set_symbol_map(cfg, map);
        ChafaCanvas *cv = chafa_canvas_new(cfg);
        chafa_canvas_draw_all_pixels(cv, CHAFA_PIXEL_RGBA8_UNASSOCIATED, px.rgba.data(), px.w, px.h, px.w * 4);
        std::vector<SymbolCell> cells(size_t(r.w) * size_t(r.h));
        for (int y = 0; y < r.h; ++y)
            for (int x = 0; x < r.w; ++x) {
                SymbolCell &c = cells[size_t(y) * size_t(r.w) + size_t(x)];
                const gunichar ch = chafa_canvas_get_char_at(cv, x, y);
                c.len = uint8_t(g_unichar_to_utf8(ch ? ch : ' ', c.glyph));
                c.fg = c.bg = -1;
                chafa_canvas_get_colors_at(cv, x, y, &c.fg, &c.bg);
            }
        chafa_canvas_unref(cv);
        chafa_canvas_config_unref(cfg);
        chafa_symbol_map_unref(map);
        it = m_symbols.emplace(key, std::move(cells)).first;
        m_symbolsLru.push_front(key);
        while (m_symbolsLru.size() > kSymbolsMax) {
            m_symbols.erase(m_symbolsLru.back());
            m_symbolsLru.pop_back();
        }
    }
    const std::vector<SymbolCell> &cells = it->second;
    for (int y = 0; y < r.h; ++y)
        for (int x = 0; x < r.w; ++x) {
            const SymbolCell &c = cells[size_t(y) * size_t(r.w) + size_t(x)];
            Style st;
            if (c.fg >= 0)
                st.fg = Color::of(uint32_t(c.fg) & 0xffffff);
            if (c.bg >= 0)
                st.bg = Color::of(uint32_t(c.bg) & 0xffffff);
            s.setCell(r.x + x, r.y + y, std::string_view(c.glyph, c.len), st);
        }
}

uint32_t Images::kittyImageFor(const std::string &url, const Pixels &px, int pw, int ph, std::string &out)
{
    const std::string key = url + "|" + std::to_string(pw) + "x" + std::to_string(ph);
    auto it = m_kittyIds.find(key);
    if (it != m_kittyIds.end()) {
        m_kittyLru.remove(key);
        m_kittyLru.push_front(key);
        return it->second;
    }
    const uint32_t id = m_nextKittyImage++;
    const Pixels scaled = resizeBox(px, pw, ph);
    // RGB (f=24) is three quarters of RGBA and covers are opaque.
    std::vector<uint8_t> rgb(size_t(pw) * size_t(ph) * 3);
    for (size_t i = 0, j = 0; i < scaled.rgba.size(); i += 4, j += 3) {
        rgb[j] = scaled.rgba[i];
        rgb[j + 1] = scaled.rgba[i + 1];
        rgb[j + 2] = scaled.rgba[i + 2];
    }
    const std::string b64 = base64(rgb.data(), rgb.size());
    constexpr size_t chunk = 4096;
    for (size_t off = 0; off < b64.size(); off += chunk) {
        const bool last = off + chunk >= b64.size();
        if (off == 0)
            out += "\x1b_Ga=t,f=24,t=d,s=" + std::to_string(pw) + ",v=" + std::to_string(ph) + ",i=" + std::to_string(id) + ",q=2,m="
                 + (last ? "0" : "1") + ";";
        else
            out += std::string("\x1b_Gm=") + (last ? "0" : "1") + ";";
        out.append(b64, off, chunk);
        out += "\x1b\\";
    }
    m_kittyIds[key] = id;
    m_kittyLru.push_front(key);
    while (m_kittyLru.size() > kKittyMax) {
        const std::string old = m_kittyLru.back();
        m_kittyLru.pop_back();
        // Free the image data unless a current placement still shows it.
        const uint32_t oldId = m_kittyIds[old];
        bool used = false;
        for (const auto &p : m_cur)
            used = used || p.kittyImage == oldId;
        if (used) {
            m_kittyLru.push_back(old);
            break;
        }
        m_kittyIds.erase(old);
        out += "\x1b_Ga=d,d=I,i=" + std::to_string(oldId) + ",q=2\x1b\\";
    }
    return id;
}

std::string Images::endFrame()
{
    std::string out;
    if (m_proto == ImageProtocol::Kitty) {
        // Placements that are gone, or all of them after a clear.
        for (const Placement &old : m_prev) {
            bool kept = false;
            for (const Placement &p : m_cur)
                kept = kept || (p.id == old.id && !m_invalid);
            if (!kept)
                out += "\x1b_Ga=d,d=i,i=" + std::to_string(old.kittyImage) + ",p=" + std::to_string(old.id) + ",q=2\x1b\\";
        }
    }
    char pos[32];
    for (Placement &p : m_cur) {
        bool isNew = m_invalid;
        if (!isNew) {
            isNew = true;
            for (const Placement &old : m_prev)
                if (old.id == p.id)
                    isNew = false;
        }
        if (!isNew)
            continue;
        auto it = m_decoded.find(p.url);
        if (it == m_decoded.end() || it->second.state != Entry::Ready)
            continue;
        std::snprintf(pos, sizeof pos, "\x1b[%d;%dH", p.r.y + 1, p.r.x + 1);
        if (m_proto == ImageProtocol::Kitty) {
            p.kittyImage = kittyImageFor(p.url, it->second.px, p.r.w * m_cellW, p.r.h * m_cellH, out);
            out += pos;
            out += "\x1b_Ga=p,i=" + std::to_string(p.kittyImage) + ",p=" + std::to_string(p.id) + ",c=" + std::to_string(p.r.w)
                 + ",r=" + std::to_string(p.r.h) + ",C=1,q=2\x1b\\";
        } else if (m_proto == ImageProtocol::Iterm && !it->second.jpeg.empty()) {
            const std::string &jpg = it->second.jpeg;
            out += pos;
            out += "\x1b]1337;File=inline=1;size=" + std::to_string(jpg.size()) + ";width=" + std::to_string(p.r.w) + ";height="
                 + std::to_string(p.r.h) + ";preserveAspectRatio=0:" + base64(reinterpret_cast<const uint8_t *>(jpg.data()), jpg.size()) + "\a";
        } else {
            out += pos;
            out += encoded(p.url, it->second.px, p.r.w, p.r.h);
        }
    }
    // LOOM_TUI_DEBUG=<file>: one line per frame with the image placements (tests).
    if (static FILE *dbg = std::getenv("LOOM_TUI_DEBUG") ? std::fopen(std::getenv("LOOM_TUI_DEBUG"), "a") : nullptr; dbg) {
        std::fprintf(dbg, "frame:");
        for (const Placement &p : m_cur)
            std::fprintf(dbg, " [%u %d,%d %dx%d %s]", p.id, p.r.x, p.r.y, p.r.w, p.r.h, p.url.c_str());
        std::fprintf(dbg, "\n");
        std::fflush(dbg);
    }
    m_prev = m_cur;
    m_invalid = false;
    return out;
}

std::string Images::clearAll()
{
    std::string out;
    if (m_proto == ImageProtocol::Kitty) {
        out += "\x1b_Ga=d,d=A,q=2\x1b\\";
        m_kittyIds.clear();
        m_kittyLru.clear();
    }
    m_prev.clear();
    m_invalid = true;
    return out;
}

} // namespace loom::tui
