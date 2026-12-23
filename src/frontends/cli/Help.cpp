#include "Arc.h"
#include "Help.h"
#include "Verbs.h"

namespace loom::cli {

const std::vector<CommandHelp> &commands()
{
    static std::vector<CommandHelp> list = {
        {"status", "status [--zone NAME]", "Show the zone, what plays, the volume and the signal path quality.", ""},
        {"play", "play [--zone NAME]\n       loom play album|artist|playlist|track KEY|TITLE [--now|--next|--queue|--shuffle|--radio]",
         "Resume playback, or play an album, artist, playlist or track.",
         "Without a kind, resumes the zone (nothing is sent when it already plays).\n"
         "With a kind, KEY is the ID column of `loom search` / `loom library` (album and artist\n"
         "keys, playlist and track object ids). Anything that is not a number is searched for and\n"
         "the best title match of that kind is played.\n"
         "Play modes: --now (default), --next (add next), --queue (add to the end), --shuffle,\n"
         "--radio (start Roon Radio from it; not for playlists). Or --mode now|next|queue|shuffle|radio.\n"
         "Artists play through the artist page: loomd opens it first (every Loom window that shows\n"
         "the artist page follows)."},
        {"pause", "pause [--zone NAME]", "Pause (nothing is sent when the zone is not playing).", ""},
        {"toggle", "toggle [--zone NAME]", "Play or pause.", ""},
        {"next", "next [--zone NAME]", "Skip to the next track.", ""},
        {"previous", "previous [--zone NAME]", "Go back to the previous track (or the start of this one).", ""},
        {"stop", "stop [--zone NAME]", "Stop playback.", ""},
        {"seek", "seek POSITION [--zone NAME]", "Seek to POSITION: seconds (90), m:ss (1:30), or relative (+10, -10).", ""},
        {"volume", "volume [+N|-N|N|mute|unmute] [--zone NAME]", "Show or change the volume of every output of the zone.",
         "N sets the volume, +N / -N change it by N, mute / unmute set the mute state.\n"
         "Outputs without volume control are skipped."},
        {"zone", "zone [list|use NAME] [--names]", "List the zones, or pick the zone every Loom frontend controls.",
         "NAME matches the zone name (case-insensitive, a unique prefix is enough) or its id.\n"
         "--names prints only the names, one per line (for shell completion)."},
        {"queue", "queue [list|clear|play N|remove N|move N M] [--all] [--limit N]", "Show or edit the queue of the selected zone.",
         "N is the position `loom queue` prints. play N plays from that item, remove N takes it out,\n"
         "move N M moves item N to position M. clear does what Roon's Clear link does (Clear upcoming /\n"
         "Clear all); clear --all empties the whole queue."},
        {"radio", "radio [on|off|end] [--zone NAME]", "Show Roon Radio, switch it on or off for the zone, or end the running radio.", ""},
        {"search", "search TEXT [--kind album|artist|track|playlist] [--limit N]", "Search the library and the streaming services.",
         "Prints the ID column that `loom play KIND ID` takes. Note: the search shows in every Loom\n"
         "frontend's search page, like a search typed there."},
        {"library", "library albums|artists|tracks [--filter TEXT] [--limit N]", "List the library.",
         "--filter keeps rows whose title, artist or album contains TEXT (case-insensitive, matched\n"
         "here, so the library views of the other frontends are not changed)."},
        {"favorite", "favorite [on|off|toggle]", "Show or change the heart of the playing track (default: toggle).", ""},
        {"lyrics", "lyrics [--follow]", "Print the lyrics of the playing track.",
         "--follow prints each synced line as it is sung, and the next song's lyrics, until interrupted."},
        {"muse", "muse [show|bypass|restore|on|off|preset NAME|set OID PROP VALUE]", "Show or change MUSE (zone DSP).",
         "bypass / restore are Roon's Bypass all and Restore. preset NAME loads a saved preset.\n"
         "set changes one control (the oid and prop come from `loom muse show --json`); VALUE is\n"
         "JSON (true, 3.5, \"text\") or a plain string."},
        {"signal-path", "signal-path [--zone NAME]", "Show the signal path of the selected zone, stage by stage.", ""},
        {"history", "history [--limit N]", "Show the play history (newest first, default 30 rows).", ""},
        {"listen-later", "listen-later [list|add] [--limit N]", "Show the Listen Later list, or add the playing track to it.", ""},
        {"open", "open [PAGE] [--album KEY] [--artist KEY] [--search TEXT] [--zone NAME]", "Raise a Loom window, on PAGE.",
         "Goes through loomd's open request: a running Loom frontend comes to the front, or loomd\n"
         "starts one. PAGE is a page name (nowplaying, queue, albums, artists, ...)."},
        {"watch", "watch", "Print what changes (track, play state, zone, volume, signal path, messages) until interrupted.",
         "With --json every event loomd sends is printed as one JSON line."},
        {"setting", "setting [list|KEY [VALUE]]", "List, show or change a Loom setting (the ones Settings has).",
         "Without arguments lists every setting with its value. KEY shows one; KEY VALUE changes it\n"
         "(VALUE is JSON: true, 3, \"text\", or a plain word). Roon's General preferences are\n"
         "prefs.NAME (prefs.showHidden, prefs.albumFormat, ...). loomd checks the type and sends the\n"
         "new value back to every client."},
        {"delete", "delete album|track OID [--select N,N] [--yes]", "Delete albums or tracks from disk and streaming favorites (Roon's delete flow).",
         "Shows what would be deleted: the summary lines and the items that can't be. Without --yes\n"
         "that is all that happens (exit status 1). --yes stands for Roon's \"This action cannot be\n"
         "undone\" box and the Yes button. --select takes the index column of `--json` to delete only\n"
         "those items. Streaming-only items are removed from the library or your favorites instead."},
        {"core", "core [status|update-check]", "Show the Roon Core, or ask it to check for updates.", ""},
        {"raw", "raw METHOD [ARGS_JSON] [--wait-prop NAME]\n       loom raw --send COMMAND_JSON",
         "Send any IPC call (docs/ipc-protocol.md).",
         "--wait-prop NAME waits for the prop NAME to change and prints its new value.\n"
         "--send sends a whole command object ({\"cmd\": ...}) as it is."},
        {"help", "help [COMMAND]", "Show help.", ""},
    };
    static bool merged = false;
    if (!merged) {
        merged = true;
        if (arcMode()) {   // ARC has its own muse and core
            std::erase_if(list, [](const CommandHelp &c) { return findArcVerb(c.name, "") || !arcMissing(c.name, "").empty(); });
        }
        applyVerbHelp(list);
        if (arcMode())
            for (CommandHelp &c : list)
                for (const ExtNoun &n : arcNouns())
                    if (!std::string(c.name).compare(n.name))
                        c.summary = n.summary;
    }
    return list;
}

const CommandHelp *findCommand(const std::string &name)
{
    for (const auto &c : commands())
        if (name == c.name)
            return &c;
    return nullptr;
}

std::string globalHelp()
{
    std::string s =
        "Usage: loom [OPTIONS] COMMAND [ARGS]\n"
        "\n"
        "Control Roon from the command line through loomd (started when it isn't running).\n"
        "\n"
        "Commands:\n";
    for (const auto &c : commands()) {
        std::string n = c.name;
        n.resize(14, ' ');
        s += "  " + n + c.summary + "\n";
    }
    s += "\n"
         "Options (any command):\n"
         "  --json              Machine-readable output (JSON)\n"
         "  --zone NAME         Act on this zone instead of the selected one\n"
         "  --arc               Loom ARC: play your Roon library on this machine (loom --arc --help)\n"
         "  --socket NAME       loomd socket name or path (default: $LOOM_DAEMON_SOCKET or codes.noa.Loomd-<uid>)\n"
         "  --no-spawn          Don't start loomd when it isn't running\n"
         "  --timeout SECONDS   How long to wait for loomd (default 10)\n"
         "  --color WHEN        auto (default), always or never; NO_COLOR is honoured\n"
         "  -h, --help          Help (loom COMMAND --help for one command)\n"
         "  --version           Version\n"
         "\n"
         "Exit status: 0 done, 1 loomd or the Core refused or found nothing, 2 usage error,\n"
         "3 loomd not reachable, 4 timed out waiting for an answer.\n";
    if (arcMode()) {
        s = forMode(s);
        for (const auto &[from, to] : {std::pair<std::string, std::string>{"$LOOM_DAEMON_SOCKET or codes.noa.Loomd", "$ARC_DAEMON_SOCKET or codes.noa.Arcd"},
                                       {"Control Roon from", "Play your Roon library on this machine from"},
                                       {"Loom ARC: play your Roon library on this machine (loom --arc --arc --help)", "ARC mode, this help. Without it loom controls Roon's zones through loomd"}})
            if (const size_t at = s.find(from); at != std::string::npos)
                s.replace(at, from.size(), to);
    }
    return s;
}

std::string commandHelp(const CommandHelp &c)
{
    std::string s = "Usage: loom " + std::string(c.usage) + "\n\n" + c.summary + "\n";
    if (c.details && *c.details)
        s += "\n" + std::string(c.details) + "\n";
    s += "\nCommon options: --json, --zone NAME, --socket NAME, --no-spawn, --timeout SECONDS, --color WHEN.\n";
    return forMode(s);
}

} // namespace loom::cli
