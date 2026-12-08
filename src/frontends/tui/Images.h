// Cover art in the terminal: fetched from the Core's image server (client2::HttpClient), decoded
// with libjpeg-turbo, and shown with the protocol the terminal speaks:
//   Kitty graphics: our own sequences (transmit once per image and size, place by id, delete a
//                   placement by id when it scrolls away or the screen changes);
//   Sixel:          libchafa encodes the image for the cell rect; it is redrawn when it moves, and
//                   the text layer overwrites it when it goes;
//   iTerm2:         the Core's JPEG passed through (libchafa's iTerm2 encoder sends an uncompressed
//                   TIFF, ~1 MB per cover); placed and cleared like Sixel;
//   Symbols:        libchafa's block/sextant cells, drawn as ordinary text cells.
// Decoded images and encoded strings are cached (LRU).
#pragma once

#include "Screen.h"
#include "Term.h"

#include "client2/Http.h"

#include "base/Loop.h"

#include <functional>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

typedef struct ChafaTermInfo ChafaTermInfo;

namespace loom::tui {

struct Pixels {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
};
// JPEG -> RGBA, scaled down by libjpeg-turbo's DCT scaling to the smallest size >= (minW, minH).
bool decodeJpeg(const std::string &data, int minW, int minH, Pixels &out);
// Area-average resize to exactly w x h.
Pixels resizeBox(const Pixels &src, int w, int h);
std::string base64(const uint8_t *data, size_t n);

class Images {
public:
    Images(base::Loop &loop, client2::HttpClient &http, ImageProtocol proto, const Caps &caps);
    ~Images();

    ImageProtocol protocol() const { return m_proto; }
    void setProtocol(ImageProtocol p);
    void setCellSize(int w, int h);
    void setTruecolor(bool on) { m_truecolor = on; }

    // Frame protocol: beginFrame(); draw() for every visible image; screen.flush(); endFrame().
    void beginFrame();
    // Areas an overlay covers: images touching them are not shown this frame.
    void addOccluder(const Rect &r) { m_occluders.push_back(r); }
    // Show `url` in `r`. Returns false while it isn't available (the caller draws a placeholder).
    bool draw(Screen &s, const Rect &r, const std::string &url);
    // Sequences for placements that are new this frame (and deletions of gone Kitty placements).
    std::string endFrame();
    // The terminal was cleared (resize): every placement is drawn again next frame.
    void invalidate();
    // Delete everything this module showed (on exit / protocol change).
    std::string clearAll();

    // An image finished loading (redraw).
    std::function<void()> onLoaded;

    // Stats for tests / --debug.
    size_t decodedCount() const { return m_decoded.size(); }
    int requests() const { return m_requests; }

private:
    struct Entry {
        enum State { Loading, Ready, Failed } state = Loading;
        Pixels px;
        std::string jpeg;   // the Core's bytes, for iTerm2 (the terminal decodes them)
        uint64_t req = 0;
    };
    struct Placement {
        std::string url;
        Rect r;
        uint32_t id = 0;         // reservation id (cells) / Kitty placement id
        uint32_t kittyImage = 0;
        bool operator==(const Placement &o) const
        {
            return url == o.url && r.x == o.r.x && r.y == o.r.y && r.w == o.r.w && r.h == o.r.h;
        }
    };
    Entry *entry(const std::string &url);
    const std::string &encoded(const std::string &url, const Pixels &px, int cols, int rows);
    uint32_t kittyImageFor(const std::string &url, const Pixels &px, int pw, int ph, std::string &out);
    void drawSymbols(Screen &s, const Rect &r, const std::string &url, const Pixels &px);
    void touch(const std::string &url);

    base::Loop &m_loop;
    client2::HttpClient &m_http;
    ImageProtocol m_proto;
    int m_cellW = 8, m_cellH = 16;
    bool m_truecolor = true;
    ChafaTermInfo *m_termInfo = nullptr;

    std::unordered_map<std::string, Entry> m_decoded;
    std::list<std::string> m_lru;
    std::map<std::string, std::string> m_encoded;   // url|cols|rows|proto -> sequence
    std::list<std::string> m_encodedLru;
    // Symbols: libchafa's cells for an image at one size, kept so a redraw only copies them (converting a cover
    // takes milliseconds and libchafa's worker threads; a frame of an album grid draws twenty of them).
    struct SymbolCell {
        char glyph[7];
        uint8_t len;
        int32_t fg, bg;   // -1: none
    };
    std::map<std::string, std::vector<SymbolCell>> m_symbols;   // url|cols|rows|cell size -> row-major cells
    std::list<std::string> m_symbolsLru;
    std::map<std::string, uint32_t> m_kittyIds;      // url|pw|ph -> image id
    std::list<std::string> m_kittyLru;
    uint32_t m_nextKittyImage = 1000;
    uint32_t m_nextId = 1;

    std::vector<Placement> m_prev, m_cur;
    std::vector<Rect> m_occluders;
    std::string m_pendingDeletes;
    bool m_invalid = true;
    int m_requests = 0;
    base::Lifetime m_life;
};

} // namespace loom::tui
