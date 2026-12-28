// What the pages with tables and icons offer beside their rows: playing the whole of a playlist, a mix or a folder, new
// tags and playlists, playlist folders, a smart playlist's Focus.
#pragma once

#include "Page.h"

#include <string>
#include <vector>

namespace loom::macos9 {

class Browser;

struct PageBar {
    std::vector<Action> actions = {};
    std::string note = {};   // for the status line
    // A strip under the buttons: what a playlist or mix looks like and is about.
    std::vector<std::string> pictures = {};   // one, or up to four for a square of them
    std::string about = {};
    std::function<void()> press = {};         // a click on the picture
};

class PageHead : public View {
public:
    explicit PageHead(Window &w);
    ~PageHead() override { Images::get().forget(this); }
    static constexpr int kHeight = 72;
    // False: as it was.
    bool set(const std::vector<std::string> &pictures, const std::string &about, std::function<void()> press);
    bool empty() const { return m_pictures.empty() && m_about.empty(); }
    void paint() override;
    bool click(const EventRecord &e, Point p) override;

private:
    int side() const { return m_pictures.size() > 1 ? 32 : 64; }
    std::vector<std::string> m_pictures;
    std::string m_about;
    std::function<void()> m_press;
    base::Lifetime m_life;
};

PageBar pageBar(const Browser &b);
void improvePlaylist(const std::string &oid);
void removeFromPlaylist(const std::vector<std::string> &items);

} // namespace loom::macos9
