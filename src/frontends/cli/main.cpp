// loom: the command-line client of loomd. Arguments are parsed (and --help answered) before
// anything connects, so help never starts loomd.
#include "App.h"
#include "Arc.h"
#include "Help.h"

#include "base/Strings.h"

#include <cstdio>
#include <cstring>

#ifndef LOOM_VERSION
#define LOOM_VERSION "0.1.0"
#endif

using namespace loom::cli;

namespace {

const std::set<std::string> kValueOpts = {"socket", "zone", "timeout", "color", "kind", "filter", "limit", "mode",
                                          "album", "artist", "search", "wait-prop", "send", "page", "select",
                                          "focus", "match", "sort", "text", "favorites", "set", "add", "remove", "pref", "image", "dir"};
const std::set<std::string> kFlagOpts = {"json", "no-spawn", "help", "version", "follow", "all", "names",
                                         "now", "next", "queue", "shuffle", "radio", "yes", "advanced", "library", "remove-image", "dry-run", "arc"};

bool looksNumeric(const std::string &s)
{
    if (s.size() < 2 || (s[0] != '-' && s[0] != '+'))
        return false;
    for (size_t i = 1; i < s.size(); ++i)
        if (!loom::base::isAsciiDigit(s[i]) && s[i] != '.' && s[i] != ':')
            return false;
    return true;
}

int usage(const std::string &msg)
{
    std::fprintf(stderr, "loom: %s\nTry 'loom --help'.\n", msg.c_str());
    return Usage;
}

} // namespace

int main(int argc, char **argv)
{
    loom::client2::initLocale();
    Options o;
    bool onlyPositional = false;
    std::vector<std::string> pos;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (onlyPositional || a.empty() || a[0] != '-' || a == "-" || looksNumeric(a)) {
            pos.push_back(a);
            continue;
        }
        if (a == "--") {
            onlyPositional = true;
            continue;
        }
        if (a == "-h") {
            o.flags.insert("help");
            continue;
        }
        if (!a.starts_with("--"))
            return usage("unknown option " + a);
        std::string name = a.substr(2), value;
        bool hasValue = false;
        if (const size_t eq = name.find('='); eq != std::string::npos) {
            value = name.substr(eq + 1);
            name.resize(eq);
            hasValue = true;
        }
        if (kFlagOpts.count(name)) {
            if (hasValue)
                return usage("--" + name + " takes no value");
            o.flags.insert(name);
        } else if (kValueOpts.count(name)) {
            if (!hasValue) {
                if (i + 1 >= argc)
                    return usage("--" + name + " needs a value");
                value = argv[++i];
            }
            o.values[name] = value;
            o.multi[name].push_back(value);
        } else {
            return usage("unknown option --" + name);
        }
    }

    setArcMode(o.flag("arc"));
    if (o.flag("version")) {
        std::printf("loom %s\n", LOOM_VERSION);
        return Ok;
    }
    if (pos.empty()) {
        if (o.flag("help")) {
            std::fputs(globalHelp().c_str(), stdout);
            return Ok;
        }
        std::fputs(globalHelp().c_str(), stderr);
        return Usage;
    }
    o.command = pos[0];
    o.args.assign(pos.begin() + 1, pos.end());
    if (o.command == "help") {
        if (o.args.empty()) {
            std::fputs(globalHelp().c_str(), stdout);
            return Ok;
        }
        const CommandHelp *c = findCommand(o.args[0]);
        if (!c)
            return usage("unknown command '" + o.args[0] + "'");
        std::fputs(commandHelp(*c).c_str(), stdout);
        return Ok;
    }
    // Aliases.
    if (o.command == "prev")
        o.command = "previous";
    if (o.command == "play-pause")
        o.command = "toggle";
    if (o.command == "fav")
        o.command = "favorite";
    if (o.command == "listenlater")
        o.command = "listen-later";
    if (o.command == "signal" || o.command == "signalpath")
        o.command = "signal-path";
    const CommandHelp *cmd = findCommand(o.command);
    if (!cmd && arcMode() && !arcMissing(o.command, o.arg(0)).empty()) {
        std::fprintf(stderr, "loom: Roon ARC doesn't have '%s'. Without --arc, loom uses loomd, which does.\n", o.command.c_str());
        return Failed;
    }
    if (!cmd)
        return usage("unknown command '" + o.command + "'");
    if (o.flag("help")) {
        std::fputs(commandHelp(*cmd).c_str(), stdout);
        return Ok;
    }

    o.json = o.flag("json");
    o.noSpawn = o.flag("no-spawn");
    o.socket = o.value("socket");
    o.zone = o.value("zone");
    if (o.values.count("timeout")) {
        const auto t = loom::base::parseDouble(o.value("timeout"));
        if (!t || *t <= 0)
            return usage("--timeout needs a number of seconds");
        o.timeoutMs = int(*t * 1000);
    }
    if (o.values.count("color")) {
        const std::string c = o.value("color");
        o.color = c == "always" ? 1 : c == "never" ? 0 : c == "auto" ? -1 : -2;
        if (o.color == -2)
            return usage("--color takes auto, always or never");
    }
    if (o.values.count("limit")) {
        const auto l = loom::base::parseInt32(o.value("limit"));
        if (!l || *l < 0)
            return usage("--limit needs a number");
    }

    App app(std::move(o));
    return runCommand(app);
}
