#include "Term.h"

#include "base/Strings.h"

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

namespace loom::tui {

namespace {
termios g_saved;
bool g_haveSaved = false;
bool g_usedKitty = false;

void writeAll(int fd, const char *p, size_t n)
{
    while (n > 0) {
        const ssize_t w = ::write(fd, p, n);
        if (w < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN) {
                pollfd pfd{fd, POLLOUT, 0};
                ::poll(&pfd, 1, 100);
                continue;
            }
            return;
        }
        p += w;
        n -= size_t(w);
    }
}

uint32_t parseRgbSpec(const std::string &spec, bool &ok)
{
    // rgb:RRRR/GGGG/BBBB (1 to 4 hex digits each), or #RRGGBB.
    ok = false;
    if (spec.starts_with("#") && spec.size() == 7) {
        ok = true;
        return uint32_t(std::strtoul(spec.c_str() + 1, nullptr, 16));
    }
    if (!spec.starts_with("rgb:"))
        return 0;
    const auto parts = base::split(spec.substr(4), '/');
    if (parts.size() != 3)
        return 0;
    uint32_t out = 0;
    for (const auto &p : parts) {
        if (p.empty() || p.size() > 4)
            return 0;
        const unsigned long v = std::strtoul(p.c_str(), nullptr, 16);
        const unsigned long max = (1ul << (4 * p.size())) - 1;
        out = out << 8 | uint32_t(v * 255 / max);
    }
    ok = true;
    return out;
}
} // namespace

bool Term::s_active = false;

const char *protocolName(ImageProtocol p)
{
    switch (p) {
    case ImageProtocol::Kitty: return "kitty";
    case ImageProtocol::Iterm: return "iterm";
    case ImageProtocol::Sixel: return "sixel";
    case ImageProtocol::Symbols: return "symbols";
    case ImageProtocol::None: return "none";
    }
    return "none";
}

bool parseProtocol(const std::string &s, ImageProtocol &out)
{
    if (s == "kitty")
        out = ImageProtocol::Kitty;
    else if (s == "iterm" || s == "iterm2")
        out = ImageProtocol::Iterm;
    else if (s == "sixel" || s == "sixels")
        out = ImageProtocol::Sixel;
    else if (s == "symbols" || s == "blocks" || s == "unicode")
        out = ImageProtocol::Symbols;
    else if (s == "none" || s == "off")
        out = ImageProtocol::None;
    else
        return false;
    return true;
}

Term::Term() = default;
Term::~Term() { leave(); }

void Term::write(const std::string &s)
{
    if (s.find("\x1b_G") != std::string::npos)
        g_usedKitty = true;
    writeAll(STDOUT_FILENO, s.data(), s.size());
}

void Term::restore()
{
    if (!s_active)
        return;
    s_active = false;
    std::string s;
    if (g_usedKitty)
        s += "\x1b_Ga=d,d=A,q=2\x1b\\";
    s += "\x1b[?1006l\x1b[?1002l\x1b[?1000l\x1b[?2004l\x1b[?7h\x1b[0m\x1b[?25h\x1b[?1049l";
    writeAll(STDOUT_FILENO, s.data(), s.size());
    if (g_haveSaved)
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_saved);
}

void Term::fatalSignal(int sig)
{
    restore();
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}

bool Term::enter()
{
    if (s_active)
        return true;
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO))
        return false;
    if (tcgetattr(STDIN_FILENO, &g_saved) == 0)
        g_haveSaved = true;
    termios raw = g_saved;
    raw.c_iflag &= ~tcflag_t(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_oflag &= ~tcflag_t(OPOST);
    raw.c_cflag |= CS8;
    raw.c_lflag &= ~tcflag_t(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
    s_active = true;
    static bool hooked = false;
    if (!hooked) {
        hooked = true;
        std::atexit(restore);
        for (int s : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL})
            std::signal(s, fatalSignal);
    }
    write("\x1b[?1049h\x1b[?25l\x1b[?7l\x1b[?1000h\x1b[?1002h\x1b[?1006h\x1b[H\x1b[2J");
    return true;
}

void Term::leave()
{
    restore();
}

void Term::updateSize(Caps &caps)
{
    winsize ws{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
        caps.cols = ws.ws_col;
        caps.rows = ws.ws_row;
        if (ws.ws_xpixel > 0 && ws.ws_ypixel > 0 && (caps.cellW <= 0 || caps.cellH <= 0)) {
            caps.cellW = ws.ws_xpixel / ws.ws_col;
            caps.cellH = ws.ws_ypixel / ws.ws_row;
        }
    }
}

void parseResponses(const std::string &d, Caps &caps, bool &sawDa1)
{
    for (size_t i = 0; i < d.size(); ++i) {
        if (d[i] != '\x1b' || i + 1 >= d.size())
            continue;
        const char kind = d[i + 1];
        if (kind == '[') {
            size_t j = i + 2;
            while (j < d.size() && !(d[j] >= 0x40 && d[j] <= 0x7e))
                ++j;
            if (j >= d.size())
                break;
            const std::string params = d.substr(i + 2, j - i - 2);
            const char fin = d[j];
            if (fin == 'c' && params.starts_with("?")) {
                caps.da1 = params.substr(1);
                for (const auto &p : base::split(caps.da1, ';'))
                    if (p == "4")
                        caps.sixel = true;
                sawDa1 = true;
                caps.notes.push_back("DA1 ?" + caps.da1 + "c" + (caps.sixel ? " (sixel)" : ""));
            } else if (fin == 'S' && params.starts_with("?2;")) {
                const auto p = base::split(params.substr(1), ';');
                if (p.size() >= 4 && p[1] == "0") {
                    caps.sixelMaxW = base::parseInt32(p[2]).value_or(0);
                    caps.sixelMaxH = base::parseInt32(p[3]).value_or(0);
                    caps.notes.push_back("XTSMGRAPHICS sixel geometry " + p[2] + "x" + p[3]);
                }
            } else if (fin == 't') {
                const auto p = base::split(params, ';');
                if (p.size() >= 3 && p[0] == "6") {
                    caps.cellH = base::parseInt32(p[1]).value_or(0);
                    caps.cellW = base::parseInt32(p[2]).value_or(0);
                    caps.notes.push_back("cell size " + p[2] + "x" + p[1] + " (CSI 16t)");
                }
            }
            i = j;
        } else if (kind == ']' || kind == '_' || kind == 'P') {
            size_t j = i + 2, end = std::string::npos, termLen = 0;
            for (; j < d.size(); ++j) {
                if (d[j] == '\a') {
                    end = j;
                    termLen = 1;
                    break;
                }
                if (d[j] == '\x1b' && j + 1 < d.size() && d[j + 1] == '\\') {
                    end = j;
                    termLen = 2;
                    break;
                }
            }
            if (end == std::string::npos)
                break;
            const std::string body = d.substr(i + 2, end - i - 2);
            if (kind == '_' && body.starts_with("G")) {
                if (body.find("i=31") != std::string::npos) {
                    caps.kittyGraphics = body.ends_with(";OK");
                    caps.notes.push_back("Kitty graphics query: " + body);
                }
            } else if (kind == ']') {
                if (body.starts_with("11;") || body.starts_with("10;")) {
                    bool ok = false;
                    const uint32_t c = parseRgbSpec(body.substr(3), ok);
                    if (ok) {
                        if (body[1] == '1') {
                            caps.bg = c;
                            caps.haveBg = true;
                        } else {
                            caps.fg = c;
                        }
                        caps.notes.push_back(std::string(body[1] == '1' ? "OSC 11 background " : "OSC 10 foreground ") + body.substr(3));
                    }
                } else if (body.starts_with("1337;ReportCellSize=")) {
                    caps.iterm = true;
                    const auto p = base::split(body.substr(20), ';');
                    if (p.size() >= 2 && (caps.cellW <= 0 || caps.cellH <= 0)) {
                        const double scale = p.size() >= 3 ? base::parseDouble(p[2]).value_or(1) : 1;
                        caps.cellH = int(base::parseDouble(p[0]).value_or(0) * scale);
                        caps.cellW = int(base::parseDouble(p[1]).value_or(0) * scale);
                    }
                    caps.notes.push_back("iTerm2 ReportCellSize " + body.substr(20));
                }
            }
            i = end + termLen - 1;
        }
    }
}

void Term::probe(Caps &caps, int timeoutMs)
{
    const auto env = [](const char *n) {
        const char *v = std::getenv(n);
        return std::string(v ? v : "");
    };
    caps.termName = env("TERM");
    caps.termProgram = env("TERM_PROGRAM");
    caps.inTmux = !env("TMUX").empty();
    const std::string ct = base::toLowerAscii(env("COLORTERM"));
    caps.truecolor = ct == "truecolor" || ct == "24bit" || caps.termName.find("direct") != std::string::npos
                  || !env("KITTY_WINDOW_ID").empty() || !env("GHOSTTY_RESOURCES_DIR").empty() || !env("WEZTERM_EXECUTABLE").empty()
                  || caps.termProgram == "iTerm.app" || caps.termProgram == "WezTerm" || caps.termProgram == "vscode"
                  || caps.termProgram == "ghostty";
    // iTerm2 inline images from the environment (the ReportCellSize answer also sets it).
    if (caps.termProgram == "iTerm.app" || caps.termProgram == "WezTerm" || caps.termProgram == "mintty"
        || !env("WEZTERM_EXECUTABLE").empty() || caps.termName == "mintty")
        caps.iterm = true;
    if (caps.termProgram == "vscode")
        caps.iterm = true;   // VS Code's terminal: iTerm2 images (and sixel) when image support is on
    updateSize(caps);

    // Queries, DA1 last: every terminal answers DA1 and answers in order, so DA1 ends the wait.
    write("\x1b_Gi=31,s=1,v=1,a=q,t=d,f=24;AAAA\x1b\\"
          "\x1b[?2;1;0S"
          "\x1b[16t"
          "\x1b]1337;ReportCellSize\x1b\\"
          "\x1b]10;?\x1b\\"
          "\x1b]11;?\x1b\\"
          "\x1b[c");
    std::string got;
    bool sawDa1 = false;
    int left = timeoutMs;
    while (left > 0 && !sawDa1) {
        pollfd pfd{STDIN_FILENO, POLLIN, 0};
        const int r = ::poll(&pfd, 1, left > 50 ? 50 : left);
        left -= 50;
        if (r <= 0)
            continue;
        char buf[1024];
        const ssize_t n = ::read(STDIN_FILENO, buf, sizeof buf);
        if (n > 0)
            got.append(buf, size_t(n));
        Caps tmp = caps;
        bool da = false;
        parseResponses(got, tmp, da);
        sawDa1 = da;
    }
    parseResponses(got, caps, sawDa1);
    if (!sawDa1)
        caps.notes.push_back("no DA1 answer within " + std::to_string(timeoutMs) + " ms");
    // Answers to queries the terminal ignored may never come; that's fine.
    // Kitty answers its graphics query; Ghostty, Konsole and WezTerm do too.
    if (!env("KITTY_WINDOW_ID").empty() || !env("GHOSTTY_RESOURCES_DIR").empty())
        caps.notes.push_back("env: kitty-family terminal (KITTY_WINDOW_ID / GHOSTTY_RESOURCES_DIR)");
    if (caps.cellW <= 0 || caps.cellH <= 0)
        updateSize(caps);
}

// --- input ---------------------------------------------------------------------------------------

void InputParser::feed(const char *data, size_t n, std::vector<InputEvent> &out)
{
    m_buf.append(data, n);
    while (!m_buf.empty()) {
        const size_t used = parseOne(out);
        if (!used)
            break;
        m_buf.erase(0, used);
    }
    if (m_buf.size() > 8192)
        m_buf.clear();
}

void InputParser::flushEscape(std::vector<InputEvent> &out)
{
    if (m_buf == "\x1b") {
        InputEvent e;
        e.key = KeyEscape;
        out.push_back(e);
        m_buf.clear();
    }
}

size_t InputParser::parseOne(std::vector<InputEvent> &out)
{
    const std::string &b = m_buf;
    auto key = [&out](int k, int mods = 0) {
        InputEvent e;
        e.key = k;
        e.mods = mods;
        out.push_back(e);
    };
    const unsigned char c0 = static_cast<unsigned char>(b[0]);
    if (c0 != 0x1b) {
        if (c0 == '\r' || c0 == '\n') {
            key(KeyEnter);
            return 1;
        }
        if (c0 == '\t') {
            key(KeyTab);
            return 1;
        }
        if (c0 == 0x7f || c0 == 0x08) {
            key(KeyBackspace);
            return 1;
        }
        if (c0 == 0) {
            key(' ', ModCtrl);
            return 1;
        }
        if (c0 < 0x20) {
            key('a' + c0 - 1, ModCtrl);
            return 1;
        }
        // One UTF-8 code point (wait for the rest of a split sequence).
        const size_t len = c0 < 0x80 ? 1 : (c0 >> 5) == 6 ? 2 : (c0 >> 4) == 14 ? 3 : (c0 >> 3) == 30 ? 4 : 1;
        if (b.size() < len)
            return 0;
        size_t i = 0;
        const char32_t cp = base::utf8Next(std::string_view(b).substr(0, len), i);
        key(int(cp));
        return len;
    }
    if (b.size() < 2)
        return 0;   // a lone ESC: Escape, or the start of a sequence (flushEscape decides)
    const char k = b[1];
    if (k == '[') {
        size_t j = 2;
        while (j < b.size() && !(b[j] >= 0x40 && b[j] <= 0x7e))
            ++j;
        if (j >= b.size())
            return b.size() > 64 ? b.size() : 0;
        const std::string params = b.substr(2, j - 2);
        const char fin = b[j];
        const size_t used = j + 1;
        if (params.starts_with("<") && (fin == 'M' || fin == 'm')) {
            const auto p = base::split(params.substr(1), ';');
            if (p.size() == 3) {
                InputEvent e;
                e.type = InputEvent::Mouse;
                const int cb = base::parseInt32(p[0]).value_or(0);
                e.x = base::parseInt32(p[1]).value_or(1) - 1;
                e.y = base::parseInt32(p[2]).value_or(1) - 1;
                e.drag = (cb & 32) != 0;
                e.button = cb & ~(32 | 4 | 8 | 16);
                e.mods = ((cb & 4) ? ModShift : 0) | ((cb & 8) ? ModAlt : 0) | ((cb & 16) ? ModCtrl : 0);
                e.press = fin == 'M';
                out.push_back(e);
            }
            return used;
        }
        if (params.starts_with("?") || (fin == 't' && params.starts_with("6;")) || (fin == 'R')) {
            InputEvent e;
            e.type = InputEvent::Response;
            e.raw = b.substr(0, used);
            out.push_back(e);
            return used;
        }
        // Modifiers: "1;5A" or "5;5~".
        int mods = 0;
        const auto p = base::split(params, ';');
        if (p.size() >= 2) {
            const int m = base::parseInt32(p[1]).value_or(1) - 1;
            mods = ((m & 1) ? ModShift : 0) | ((m & 2) ? ModAlt : 0) | ((m & 4) ? ModCtrl : 0);
        }
        switch (fin) {
        case 'A': key(KeyUp, mods); break;
        case 'B': key(KeyDown, mods); break;
        case 'C': key(KeyRight, mods); break;
        case 'D': key(KeyLeft, mods); break;
        case 'H': key(KeyHome, mods); break;
        case 'F': key(KeyEnd, mods); break;
        case 'Z': key(KeyBackTab); break;
        case 'P': key(KeyF1, mods); break;
        case 'Q': key(KeyF2, mods); break;
        case 'S': key(KeyF4, mods); break;
        case '~': {
            const int n = p.empty() ? 0 : base::parseInt32(p[0]).value_or(0);
            static const std::pair<int, int> map[] = {{1, KeyHome}, {2, KeyInsert}, {3, KeyDelete}, {4, KeyEnd}, {5, KeyPageUp},
                                                      {6, KeyPageDown}, {7, KeyHome}, {8, KeyEnd}, {11, KeyF1}, {12, KeyF2},
                                                      {13, KeyF3}, {14, KeyF4}, {15, KeyF5}, {17, KeyF6}, {18, KeyF7},
                                                      {19, KeyF8}, {20, KeyF9}, {21, KeyF10}, {23, KeyF11}, {24, KeyF12}};
            for (const auto &[code, kk] : map)
                if (code == n)
                    key(kk, mods);
            break;
        }
        default: break;
        }
        return used;
    }
    if (k == 'O') {
        if (b.size() < 3)
            return 0;
        switch (b[2]) {
        case 'A': key(KeyUp); break;
        case 'B': key(KeyDown); break;
        case 'C': key(KeyRight); break;
        case 'D': key(KeyLeft); break;
        case 'H': key(KeyHome); break;
        case 'F': key(KeyEnd); break;
        case 'P': key(KeyF1); break;
        case 'Q': key(KeyF2); break;
        case 'R': key(KeyF3); break;
        case 'S': key(KeyF4); break;
        case 'M': key(KeyEnter); break;
        default: break;
        }
        return 3;
    }
    if (k == ']' || k == '_' || k == 'P') {
        for (size_t j = 2; j < b.size(); ++j) {
            if (b[j] == '\a' || (b[j] == '\x1b' && j + 1 < b.size() && b[j + 1] == '\\')) {
                const size_t used = j + (b[j] == '\a' ? 1 : 2);
                InputEvent e;
                e.type = InputEvent::Response;
                e.raw = b.substr(0, used);
                out.push_back(e);
                return used;
            }
            if (b[j] == '\x1b' && j + 1 >= b.size())
                return 0;
        }
        return b.size() > 65536 ? b.size() : 0;
    }
    if (k == '\x1b') {
        key(KeyEscape);
        return 1;
    }
    // Alt+key.
    const unsigned char c1 = static_cast<unsigned char>(k);
    if (c1 == '\r') {
        key(KeyEnter, ModAlt);
        return 2;
    }
    if (c1 == 0x7f) {
        key(KeyBackspace, ModAlt);
        return 2;
    }
    if (c1 < 0x20) {
        key('a' + c1 - 1, ModAlt | ModCtrl);
        return 2;
    }
    const size_t len = c1 < 0x80 ? 1 : (c1 >> 5) == 6 ? 2 : (c1 >> 4) == 14 ? 3 : (c1 >> 3) == 30 ? 4 : 1;
    if (b.size() < 1 + len)
        return 0;
    size_t i = 0;
    const char32_t cp = base::utf8Next(std::string_view(b).substr(1, len), i);
    key(int(cp), ModAlt);
    return 1 + len;
}

} // namespace loom::tui
