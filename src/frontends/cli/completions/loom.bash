# bash completion for loom (Loom's command-line Roon remote)

_loom_zones()
{
    # --no-spawn: completing never starts loomd.
    loom --no-spawn --timeout 2 zone list --names 2>/dev/null
}

_loom()
{
    local cur prev cmd i
    COMPREPLY=()
    cur=${COMP_WORDS[COMP_CWORD]}
    prev=${COMP_WORDS[COMP_CWORD-1]}
    local commands="status play pause toggle next previous stop seek volume zone queue radio search library favorite lyrics muse signal-path history listen-later open watch core raw help"
    local globals="--json --zone --socket --no-spawn --timeout --color --help --version"

    case "$prev" in
        --zone)
            local IFS=$'\n'
            COMPREPLY=($(compgen -W "$(_loom_zones)" -- "$cur"))
            return ;;
        --color) COMPREPLY=($(compgen -W "auto always never" -- "$cur")); return ;;
        --kind) COMPREPLY=($(compgen -W "album artist track playlist" -- "$cur")); return ;;
        --mode) COMPREPLY=($(compgen -W "now next queue shuffle radio" -- "$cur")); return ;;
        --socket|--timeout|--filter|--limit|--album|--artist|--search|--wait-prop|--send) return ;;
    esac

    cmd=""
    local args=()
    for ((i = 1; i < COMP_CWORD; i++)); do
        case "${COMP_WORDS[i]}" in
            --zone|--socket|--timeout|--color|--kind|--filter|--limit|--mode|--album|--artist|--search|--wait-prop|--send) ((i++)) ;;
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
    COMPREPLY=($(compgen -W "$words" -- "$cur"))
}

complete -F _loom loom
