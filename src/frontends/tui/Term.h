// The terminal: raw mode, alternate screen, mouse, size, start-up capability probe, and the input
// byte stream turned into key / mouse events. Everything is restored on every exit path
// (normal exit, signals through the loop, fatal signals, atexit).
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace loom::tui {

enum class ImageProtocol { None, Symbols, Sixel, Iterm, Kitty };
const char *protocolName(ImageProtocol p);
bool parseProtocol(const std::string &s, ImageProtocol &out);

struct Caps {
    int cols = 80, rows = 24;
    int cellW = 0, cellH = 0;         // pixels per cell, 0 when unknown
    bool kittyGraphics = false;       // answered the Kitty graphics query with OK
    bool sixel = false;               // DA1 lists 4
    bool iterm = false;               // iTerm2 inline images (env or ReportCellSize answer)
    int sixelMaxW = 0, sixelMaxH = 0; // XTSMGRAPHICS geometry
    bool haveBg = false;
    uint32_t bg = 0, fg = 0xffffff;   // OSC 10 / 11 answers
    bool truecolor = false;
    bool inTmux = false;
    std::string da1;                  // raw DA1 parameters
    std::string termName, termProgram;
    std::vector<std::string> notes;   // what the probe saw (for --probe)
};

class Term {
public:
    Term();
    ~Term();

    // Raw mode + alternate screen + mouse + hidden cursor + no autowrap. False when stdin/stdout
    // is not a terminal.
    bool enter();
    void leave();
    bool active() const { return s_active; }
    // Send the queries and read the answers (up to timeoutMs; DA1 ends it). Fills caps.
    void probe(Caps &caps, int timeoutMs = 600);
    void updateSize(Caps &caps);
    // Write everything now (blocking on a full pipe).
    static void write(const std::string &s);

private:
    static void restore();
    static void fatalSignal(int sig);
    static bool s_active;
};

// --- input ---------------------------------------------------------------------------------------

enum Key : int {
    KeyNone = 0,
    KeyEnter = 0x110000, KeyEscape, KeyTab, KeyBackTab, KeyBackspace, KeyUp, KeyDown, KeyLeft, KeyRight,
    KeyHome, KeyEnd, KeyPageUp, KeyPageDown, KeyInsert, KeyDelete,
    KeyF1, KeyF2, KeyF3, KeyF4, KeyF5, KeyF6, KeyF7, KeyF8, KeyF9, KeyF10, KeyF11, KeyF12,
};
enum Mod : int { ModShift = 1, ModAlt = 2, ModCtrl = 4 };

struct InputEvent {
    enum Type { Key, Mouse, Response } type = Key;
    // Key: a Key value or a Unicode code point (Ctrl+letter arrives as 'a'..'z' with ModCtrl).
    int key = KeyNone;
    int mods = 0;
    // Mouse: 0-based cell; button 0 left, 1 middle, 2 right, 64 wheel up, 65 wheel down;
    // press true / release false; motion with a button held sets drag.
    int x = 0, y = 0, button = 0;
    bool press = true, drag = false;
    // Response: the raw sequence of a terminal reply (OSC 11 after a theme change, late answers).
    std::string raw;
};

class InputParser {
public:
    // Feed bytes; complete events go to `out`. A lone ESC stays pending: call flushEscape() after
    // a short wait (pendingEscape()).
    void feed(const char *data, size_t n, std::vector<InputEvent> &out);
    bool pendingEscape() const { return m_buf == "\x1b"; }
    void flushEscape(std::vector<InputEvent> &out);
    bool hasPending() const { return !m_buf.empty(); }

private:
    size_t parseOne(std::vector<InputEvent> &out);   // bytes used, 0 = need more
    std::string m_buf;
};

// Answers seen by the probe (exposed for tests).
void parseResponses(const std::string &data, Caps &caps, bool &sawDa1);

} // namespace loom::tui
