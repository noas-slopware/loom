// Windows that only show: Now Playing, the signal path, activity, the Core's messages.
#pragma once

#include "AlbumParts.h"
#include "Controls.h"
#include "Page.h"

#include "base/Loop.h"
#include "client2/Text.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace loom::macos9 {

// A window of blocks, made anew when one of `props` changes.
class BlockWindow : public Window {
public:
    BlockWindow(const std::string &title, const Rect &where, std::set<std::string> props, std::function<std::vector<Block>()> blocks, std::string empty);
    void layout() override;
    ~BlockWindow() override;
    void refresh();
    std::function<void()> closed;

private:
    Page *m_page;
    std::set<std::string> m_props;
    std::function<std::vector<Block>()> m_blocks;
    base::Lifetime m_life;
};

std::vector<Block> signalPathBlocks();
std::vector<Block> activityBlocks();
int needAttention();   // how many of them are warnings
std::vector<Block> messageBlocks();

class Waveform;

class NowPlayingWindow : public Window {
public:
    explicit NowPlayingWindow(const Rect &where);
    ~NowPlayingWindow() override;
    void layout() override;
    void background() override;
    Chosen chosen() const override;
    bool otherKey(char c) override;   // left and right: the page before and after
    void opened() override { cycle(); }

private:
    void refresh();
    void choose(int page);
    void cycle();
    std::vector<Picture> pictures() const;   // the playing album's
    void readLyrics();
    void tick();
    std::vector<Block> blocks() const;

    PopUp *m_which;
    Button *m_customize;
    Waveform *m_wave;
    Page *m_page;
    std::vector<std::string> m_pages;   // the ones Roon shows, in its order
    std::string m_shown = "Nowplaying", m_track;
    std::vector<client2::LyricLine> m_lines;
    int m_line = -1;
    std::string m_picturesOf;   // the album they were asked for
    size_t m_picture = 0;       // the one shown while they take turns
    base::Timer m_turn;
    Rows m_queue;   // for the row that plays
    base::Lifetime m_life;
};

} // namespace loom::macos9
