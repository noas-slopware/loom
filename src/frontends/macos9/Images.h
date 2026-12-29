// Covers and photos by the Core's image key, fetched at the size they are shown in and kept as long as there is room.
#pragma once

#include "Covers.h"
#include "Icons.h"
#include "Ui.h"
#include "Window.h"

#include "base/Signal.h"

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace loom::macos9 {

using ImageKey = std::pair<std::string, int>;   // key (or a web address, or "file:" and a path), side in pixels

class Images {
public:
    explicit Images(size_t bytes);
    ~Images();
    static Images &get();

    // What `who` shows now, in the order it is needed. What is no longer wanted by anyone isn't fetched.
    void want(const void *who, std::vector<ImageKey> keys);
    void forget(const void *who) { want(who, {}); }
    // Centred in `r`, in its own shape. False: not there yet, nothing was drawn.
    bool draw(const ImageKey &key, const Rect &r, Rect *where = nullptr);   // `where`: the part of `r` it took
    bool copy(const ImageKey &key);   // to the clipboard, as large as it was fetched

    base::Signal<const ImageKey &> arrived;   // also when there is no such picture

private:
    struct Image {
        Cover cover;
        GWorldPtr world = nullptr;
        uint64_t used = 0;
        size_t bytes() const { return size_t(cover.width) * size_t(cover.height) * 4 + 64; }
    };
    void next();
    void done(const ImageKey &key, Cover cover);
    void makeRoom();

    std::map<ImageKey, Image> m_images;
    std::map<const void *, std::vector<ImageKey>> m_wanted;
    std::set<ImageKey> m_loading;
#ifdef LOOM_STEP_TRACE
    void look(const char *kind, const char *what) const;
#endif
    size_t m_limit, m_bytes = 0;
    uint64_t m_clock = 0;
    CoverDecoder m_decoder;
    base::Lifetime m_life;
};

// A cover or photo in a thin frame with a shadow, `icon`'s own drawing until it is there. Up to 3 pixels outside `r`.
void drawCover(const ImageKey &key, const Rect &r, Icon icon = Icon::Album);
void drawFrame(const Rect &picture);   // the frame and shadow around it

// One of them on white, fetched when it is wanted.
class PictureView : public View {
public:
    PictureView(Window &w, std::string key, int side);
    ~PictureView() override { Images::get().forget(this); }
    void set(const std::string &key);
    void paint() override;

private:
    ImageKey m_key;
    base::Lifetime m_life;
};

} // namespace loom::macos9
