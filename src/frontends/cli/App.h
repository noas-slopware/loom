// The CLI's run-time: options, one loomd connection, the mirrored store, output helpers and the
// exit path (flush the socket, then leave the loop with the command's exit code).
#pragma once

#include "client2/Ipc.h"
#include "client2/Store.h"
#include "client2/Text.h"

#include "base/Loop.h"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace loom::cli {

using base::Json;

enum Exit { Ok = 0, Failed = 1, Usage = 2, Unreachable = 3, TimedOut = 4 };

struct Options {
    std::string command;
    std::vector<std::string> args;            // positionals after the command
    std::map<std::string, std::string> values;
    std::map<std::string, std::vector<std::string>> multi;   // every value of an option given more than once
    std::set<std::string> flags;
    bool json = false;
    int color = -1;                           // -1 auto, 0 never, 1 always
    std::string socket;
    bool noSpawn = false;
    std::string zone;
    int timeoutMs = 10000;

    bool flag(const std::string &f) const { return flags.count(f) > 0; }
    std::string value(const std::string &k, const std::string &def = {}) const
    {
        auto it = values.find(k);
        return it == values.end() ? def : it->second;
    }
    std::string arg(size_t i) const { return i < args.size() ? args[i] : std::string(); }
    const std::vector<std::string> &all(const std::string &k) const
    {
        static const std::vector<std::string> none;
        auto it = multi.find(k);
        return it == multi.end() ? none : it->second;
    }
};

class App {
public:
    explicit App(Options o);

    Options o;
    base::Loop &loop;
    client2::IpcClient ipc;
    client2::Store store;
    bool color = false;
    bool truecolor = false;

    // Connect with `subscribe` ("full" waits for the snapshot, "mini" only for hello), then call
    // ready(). Returns the exit code.
    int run(const std::string &subscribe, std::function<void()> ready);
    // Flush, close and leave the loop with `code`.
    void done(int code);
    // Message to stderr ("loom: ..."), then done(code).
    void fail(int code, const std::string &message);
    // done(TimedOut) with `what` unless disarmed first.
    void armTimeout(int ms, const std::string &what);
    void disarmTimeout();
    // Called for every raw event (watch --json).
    std::function<void(const std::string &, const Json &)> rawEvent;

    // Output.
    void out(const std::string &line);            // + newline, flushed
    void printJson(const Json &v);
    std::string sgr(const char *codes, const std::string &text) const;
    std::string bold(const std::string &t) const { return sgr("1", t); }
    std::string dim(const std::string &t) const { return sgr("2", t); }
    std::string rgb(uint32_t hex, const std::string &text) const;
    // Roon's signal path dot for a tone (purple, blue, green, yellow, red, off).
    std::string toneDot(const std::string &tone) const;

    // The zone a command acts on: --zone NAME, else the selected one. Null with *error set.
    const Json &targetZone(std::string *error);
    bool targetsCurrentZone(const Json &zone) const;

    // Wait for the next `message` event (or `ms`), then run cb with its text ("" on timeout).
    void awaitMessage(int ms, std::function<void(const std::string &)> cb);

private:
    base::Timer m_timeout;
    base::Timer m_msgTimer;
    std::function<void(const std::string &)> m_msgCb;
    bool m_started = false;
    bool m_finishing = false;
    int m_code = 0;
};

// "now" | "next" | "queue" | "shuffle" | "radio" from --now/--next/... or --mode.
std::string playMode(const Options &o);
// Tone colours of Roon's signal path dot.
uint32_t toneColor(const std::string &tone);

int runCommand(App &a);

} // namespace loom::cli
