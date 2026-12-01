# fish completion for loom (Loom's command-line Roon remote)

set -l loom_cmds status play pause toggle next previous stop seek volume zone queue radio search library favorite lyrics muse signal-path history listen-later open watch core raw help

function __loom_zones
    # --no-spawn: completing never starts loomd.
    loom --no-spawn --timeout 2 zone list --names 2>/dev/null
end

function __loom_muse_presets
    loom --no-spawn --timeout 2 muse show --json 2>/dev/null | string match -r '"name":\s*"[^"]*"' | string replace -r '"name":\s*"([^"]*)"' '$1' | sort -u
end

complete -c loom -f
complete -c loom -l json -d 'Machine-readable output'
complete -c loom -l zone -x -a '(__loom_zones)' -d 'Act on this zone'
complete -c loom -l socket -x -d 'loomd socket name or path'
complete -c loom -l no-spawn -d "Don't start loomd"
complete -c loom -l timeout -x -d 'Seconds to wait for loomd'
complete -c loom -l color -x -a 'auto always never' -d 'Colour output'
complete -c loom -s h -l help -d 'Help'
complete -c loom -l version -d 'Version'

complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a status -d 'Zone, now playing, volume, signal path'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a play -d 'Resume, or play an album/artist/playlist/track'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a pause -d 'Pause'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a toggle -d 'Play or pause'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a next -d 'Next track'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a previous -d 'Previous track'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a stop -d 'Stop'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a seek -d 'Seek (90, 1:30, +10, -10)'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a volume -d 'Show or change the volume'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a zone -d 'List or pick zones'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a queue -d 'Show or edit the queue'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a radio -d 'Roon Radio'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a search -d 'Search'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a library -d 'List albums, artists or tracks'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a favorite -d 'Heart the playing track'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a lyrics -d 'Lyrics of the playing track'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a muse -d 'MUSE (zone DSP)'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a signal-path -d 'Signal path'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a history -d 'Play history'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a listen-later -d 'Listen Later'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a open -d 'Raise a Loom window'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a watch -d 'Print changes'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a core -d 'Roon Core'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a raw -d 'Send any IPC call'
complete -c loom -n "not __fish_seen_subcommand_from $loom_cmds" -a help -d 'Help'

complete -c loom -n "__fish_seen_subcommand_from help" -a "$loom_cmds"
complete -c loom -n "__fish_seen_subcommand_from play; and not __fish_seen_subcommand_from album artist playlist track" -a 'album artist playlist track'
complete -c loom -n "__fish_seen_subcommand_from play" -l now -d 'Play now'
complete -c loom -n "__fish_seen_subcommand_from play" -l next -d 'Add next'
complete -c loom -n "__fish_seen_subcommand_from play" -l queue -d 'Add to queue'
complete -c loom -n "__fish_seen_subcommand_from play" -l shuffle -d 'Shuffle'
complete -c loom -n "__fish_seen_subcommand_from play" -l radio -d 'Start radio'
complete -c loom -n "__fish_seen_subcommand_from play" -l mode -x -a 'now next queue shuffle radio'
complete -c loom -n "__fish_seen_subcommand_from volume" -a 'mute unmute +5 -5'
complete -c loom -n "__fish_seen_subcommand_from zone; and not __fish_seen_subcommand_from list use" -a 'list use'
complete -c loom -n "__fish_seen_subcommand_from zone; and __fish_seen_subcommand_from use" -a '(__loom_zones)'
complete -c loom -n "__fish_seen_subcommand_from zone" -l names -d 'Names only'
complete -c loom -n "__fish_seen_subcommand_from queue; and not __fish_seen_subcommand_from list clear play remove move" -a 'list clear play remove move'
complete -c loom -n "__fish_seen_subcommand_from queue" -l all -d 'clear: the whole queue'
complete -c loom -n "__fish_seen_subcommand_from queue history listen-later search library" -l limit -x -d 'At most N rows'
complete -c loom -n "__fish_seen_subcommand_from radio" -a 'on off end'
complete -c loom -n "__fish_seen_subcommand_from search" -l kind -x -a 'album artist track playlist'
complete -c loom -n "__fish_seen_subcommand_from library; and not __fish_seen_subcommand_from albums artists tracks" -a 'albums artists tracks'
complete -c loom -n "__fish_seen_subcommand_from library" -l filter -x -d 'Keep rows containing TEXT'
complete -c loom -n "__fish_seen_subcommand_from favorite" -a 'on off toggle show'
complete -c loom -n "__fish_seen_subcommand_from lyrics" -l follow -d 'Follow the song'
complete -c loom -n "__fish_seen_subcommand_from muse; and not __fish_seen_subcommand_from show bypass restore on off preset set" -a 'show bypass restore on off preset set'
complete -c loom -n "__fish_seen_subcommand_from muse; and __fish_seen_subcommand_from preset" -a '(__loom_muse_presets)'
complete -c loom -n "__fish_seen_subcommand_from listen-later" -a 'list add'
complete -c loom -n "__fish_seen_subcommand_from open" -a 'nowplaying queue home albums artists tracks playlists genres search settings'
complete -c loom -n "__fish_seen_subcommand_from open" -l album -x
complete -c loom -n "__fish_seen_subcommand_from open" -l artist -x
complete -c loom -n "__fish_seen_subcommand_from open" -l search -x
complete -c loom -n "__fish_seen_subcommand_from core" -a 'status update-check'
complete -c loom -n "__fish_seen_subcommand_from raw" -l wait-prop -x -d 'Print this prop after it changes'
complete -c loom -n "__fish_seen_subcommand_from raw" -l send -x -d 'Send a whole command object'
