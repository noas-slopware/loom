// loom-tui: Loom's full-screen terminal Roon remote (a client of loomd, or of arcd with --arc).
#include "App.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#ifndef LOOM_VERSION
#define LOOM_VERSION "0.1.0"
#endif

namespace {
const char *kHelp =
    "Usage: loom-tui [OPTIONS]\n"
    "\n"
    "Loom's terminal Roon remote: now playing with cover art, queue and Roon Radio, library,\n"
    "search, album and artist pages, synced lyrics, MUSE. Press ? inside for the keys.\n"
    "\n"
    "Options:\n"
    "  --arc            Loom ARC: play your library on this device over ROON ARC, at home or away\n"
    "  --images MODE    kitty, iterm, sixel, symbols or none (default: detected; also $LOOM_TUI_IMAGES)\n"
    "  --theme THEME    auto (default: from the terminal background), light or dark\n"
    "  --socket NAME    loomd socket name or path (default: $LOOM_DAEMON_SOCKET or codes.noa.Loomd-<uid>)\n"
    "  --no-spawn       Don't start loomd when it isn't running\n"
    "  --probe          Print what the terminal supports and which image protocol would be used\n"
    "  -h, --help       This help\n"
    "  --version        Version\n";
} // namespace

int main(int argc, char **argv)
{
    loom::tui::Options o;
    if (const char *env = std::getenv("LOOM_TUI_IMAGES"); env && *env) {
        loom::tui::ImageProtocol p;
        if (loom::tui::parseProtocol(env, p))
            o.images = p;
    }
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        std::string value;
        auto takeValue = [&](const char *name) -> bool {
            const std::string pfx = std::string(name) + "=";
            if (a.starts_with(pfx)) {
                value = a.substr(pfx.size());
                return true;
            }
            if (a == name) {
                if (i + 1 >= argc) {
                    std::fprintf(stderr, "loom-tui: %s needs a value\n", name);
                    std::exit(2);
                }
                value = argv[++i];
                return true;
            }
            return false;
        };
        if (a == "-h" || a == "--help") {
            std::fputs(kHelp, stdout);
            return 0;
        }
        if (a == "--version") {
            std::printf("loom-tui %s\n", LOOM_VERSION);
            return 0;
        }
        if (a == "--arc") {
            o.arc = true;
        } else if (a == "--no-spawn") {
            o.noSpawn = true;
        } else if (a == "--probe") {
            o.probeOnly = true;
        } else if (takeValue("--images")) {
            loom::tui::ImageProtocol p;
            if (!loom::tui::parseProtocol(value, p)) {
                std::fprintf(stderr, "loom-tui: --images takes kitty, iterm, sixel, symbols or none\n");
                return 2;
            }
            o.images = p;
        } else if (takeValue("--theme")) {
            if (value != "auto" && value != "light" && value != "dark") {
                std::fprintf(stderr, "loom-tui: --theme takes auto, light or dark\n");
                return 2;
            }
            o.theme = value;
        } else if (takeValue("--socket")) {
            o.socket = value;
        } else {
            std::fprintf(stderr, "loom-tui: unknown option %s\nTry 'loom-tui --help'.\n", a.c_str());
            return 2;
        }
    }
    loom::tui::App app(std::move(o));
    return app.run();
}
