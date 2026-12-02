# bash completion for loom (Loom's command-line Roon remote)

_loom_zones()
{
    # --no-spawn: completing never starts loomd.
    loom --no-spawn --timeout 2 zone list --names 2>/dev/null
}




_loom_verbs()
{
    case "$1" in
        zone) echo "pause-all outputs group ungroup transfer rename rename-output icon crossfade leveling leveling-target leveling-default settings standby sleep sleep-status auto-standby volume-limits volume-limits-reset setup" ;;
        volume) echo "mute-all unmute-all outputs" ;;
        queue) echo "loop shuffle undo skip" ;;
        radio) echo "library-only explicit-filter thumb feedback categories station add-station library-station" ;;
        bookmark) echo "list add rename delete move open" ;;
        profile) echo "list use new edit delete" ;;
        messages) echo "list" ;;
        alerts) echo "list" ;;
        history) echo "delete move" ;;
        listen-later) echo "mark-unplayed clear-played remove threshold prefs" ;;
        core) echo "settings name squeezebox remotes update-mode songcast-subnet hqplayer streaming-pref prefer-edited mqa arc arc-test arc-port updates update-install update-relaunch services service-quality service-sync list choose library roon-os-scan bridges" ;;
        edit) echo "hide unhide rescan reidentify reanalyze rating pick group-versions make-primary ungroup-version show set dismiss" ;;
        playlist) echo "list folders create rename delete folder-create sort show tracks save-local" ;;
        tag) echo "list create rename delete show" ;;
        storage) echo "list rescan enable disable remove drives ls add edit share import-locations import-location" ;;
        extension) echo "list enable pair disable authorizations revoke" ;;
        backup) echo "list status force manual find restore delete schedule-add schedule-edit schedule-remove" ;;
        audio) echo "list enable disable retry remove force-exit scan" ;;
        display) echo "list rename enable disable lyrics web" ;;
        album) echo "show tracks documents action versions complete" ;;
        artist) echo "show top-tracks discography similar members recommended latest appears-on prime top-performers works hide-essentials show-essentials" ;;
        genre) echo "show list" ;;
        work) echo "show parts conductors" ;;
        mix) echo "show save" ;;
        play) echo "genre tag work mix recording folder undo view" ;;
        now) echo "info" ;;
        home) echo "greeting counts recent added picks new-releases mixes roon-playlists stations recent-artists genres recommended-artists top-genres top-albums period featured top-artists listening-details" ;;
        discover) echo "shelves reload" ;;
        autocomplete) echo "query" ;;
        share) echo "link open" ;;
        export) echo "item queue status" ;;
        muse) echo "filters controls add-types save save-as revert apply auto-apply reset rename-preset delete-preset load-preset add-filter move-filter remove-filter enable-filter select-endpoint rename-endpoint convolution-load convolution-clear headphone-browse headphone-set headphone-clear headphone-export headphone-repo" ;;
        track) echo "credits file-info action" ;;
        folder) echo "ls" ;;
        shelf) echo "show" ;;
        signal-path) echo "stages" ;;
        library) echo "maintenance" ;;
    esac
}

_loom()
{
    local cur prev cmd i
    COMPREPLY=()
    cur=${COMP_WORDS[COMP_CWORD]}
    prev=${COMP_WORDS[COMP_CWORD-1]}
    local commands="status play pause toggle next previous stop seek volume zone queue radio search library favorite lyrics muse signal-path history listen-later open watch core raw setting delete bookmark profile messages alerts edit playlist tag storage extension backup audio display album artist genre work mix now home discover autocomplete share export track folder shelf help"
    local globals="--json --zone --socket --no-spawn --timeout --color --help --version"

    case "$prev" in
        --zone)
            local IFS=$'\n'
            COMPREPLY=($(compgen -W "$(_loom_zones)" -- "$cur"))
            return ;;
        --color) COMPREPLY=($(compgen -W "auto always never" -- "$cur")); return ;;
        --kind) COMPREPLY=($(compgen -W "album artist track playlist" -- "$cur")); return ;;
        --mode) COMPREPLY=($(compgen -W "now next queue shuffle radio" -- "$cur")); return ;;
        --socket|--timeout|--filter|--limit|--album|--artist|--search|--wait-prop|--send|--select) return ;;
    esac

    cmd=""
    local args=()
    for ((i = 1; i < COMP_CWORD; i++)); do
        case "${COMP_WORDS[i]}" in
            --zone|--socket|--timeout|--color|--kind|--filter|--limit|--mode|--album|--artist|--search|--wait-prop|--send|--select) ((i++)) ;;
            -*) ;;
            *) if [[ -z $cmd ]]; then cmd=${COMP_WORDS[i]}; else args+=("${COMP_WORDS[i]}"); fi ;;
        esac
    done

    if [[ $cur == -* ]]; then
        local extra=""
        case "$cmd" in
            play) extra="--now --next --queue --shuffle --radio --mode" ;;
            queue) extra="--all --limit" ;;
            search) extra="--kind --limit" ;;
            library) extra="--filter --limit" ;;
            history|listen-later) extra="--limit" ;;
            lyrics) extra="--follow" ;;
            zone) extra="--names" ;;
            open) extra="--album --artist --search" ;;
            raw) extra="--wait-prop --send" ;;
            delete) extra="--select --yes" ;;
            *) extra="--yes" ;;
            delete) extra="--select --yes" ;;
            *) extra="--yes" ;;
            delete) extra="--select --yes" ;;
            *) extra="--yes" ;;
            delete) extra="--select --yes" ;;
            *) extra="--yes" ;;
        esac
        COMPREPLY=($(compgen -W "$globals $extra" -- "$cur"))
        return
    fi

    if [[ -z $cmd ]]; then
        COMPREPLY=($(compgen -W "$commands" -- "$cur"))
        return
    fi

    local words=""
    case "$cmd" in
        help) words="$commands" ;;
        play) [[ ${#args[@]} -eq 0 ]] && words="album artist playlist track" ;;
        volume) words="mute unmute +5 -5" ;;
        zone)
            if [[ ${#args[@]} -eq 0 ]]; then
                words="list use"
            elif [[ ${args[0]} == use ]]; then
                local IFS=$'\n'
                COMPREPLY=($(compgen -W "$(_loom_zones)" -- "$cur"))
                return
            fi ;;
        queue) [[ ${#args[@]} -eq 0 ]] && words="list clear play remove move" ;;
        radio) words="on off end" ;;
        library) [[ ${#args[@]} -eq 0 ]] && words="albums artists tracks" ;;
        favorite) words="on off toggle show" ;;
        muse) [[ ${#args[@]} -eq 0 ]] && words="show bypass restore on off preset set" ;;
        listen-later) words="list add" ;;
        open) words="nowplaying queue home albums artists tracks playlists genres search settings" ;;
        core) words="status update-check" ;;
    esac
    if [[ ${#args[@]} -eq 0 ]]; then words="$words $(_loom_verbs "$cmd")"; fi
    [[ $cmd == setting ]] && words="list"
    [[ $cmd == delete ]] && words="album track"
    if [[ ${#args[@]} -eq 0 ]]; then words="$words $(_loom_verbs "$cmd")"; fi
    [[ $cmd == setting ]] && words="list"
    [[ $cmd == delete ]] && words="album track"
    if [[ ${#args[@]} -eq 0 ]]; then words="$words $(_loom_verbs "$cmd")"; fi
    [[ $cmd == setting ]] && words="list"
    [[ $cmd == delete ]] && words="album track"
    if [[ ${#args[@]} -eq 0 ]]; then words="$words $(_loom_verbs "$cmd")"; fi
    [[ $cmd == setting ]] && words="list"
    [[ $cmd == delete ]] && words="album track"
    COMPREPLY=($(compgen -W "$words" -- "$cur"))
}

complete -F _loom loom
