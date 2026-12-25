# bash completion for loom (Loom's command-line Roon remote)

_loom_zones()
{
    # --no-spawn: completing never starts loomd.
    loom --no-spawn --timeout 2 zone list --names 2>/dev/null
}







_loom_verbs()
{
    case "$1" in
        play) echo "genre tag work mix recording folder undo view" ;;
        volume) echo "mute-all unmute-all outputs step" ;;
        zone) echo "pause-all outputs group ungroup transfer rename rename-output icon crossfade leveling leveling-target leveling-default settings standby sleep sleep-status auto-standby volume-limits volume-limits-reset setup device device-set device-defaults device-vendors device-products device-identify device-identify-bridged candidates" ;;
        queue) echo "loop shuffle undo skip parts part-play" ;;
        radio) echo "library-only explicit-filter thumb feedback categories station add-station library-station recent local popular library languages category category-stations stream-play stream-default dj dj-add dj-skip dj-reload edit-station new-station load-error" ;;
        library) echo "maintenance unmerge-list unmerge genre-mappings genre-map import-settings cleanup analysis skipped skipped-export" ;;
        muse) echo "filters controls add-types save save-as revert apply auto-apply reset rename-preset delete-preset load-preset add-filter move-filter remove-filter enable-filter select-endpoint rename-endpoint convolution-load convolution-clear headphone-browse headphone-set headphone-clear headphone-export headphone-repo eq eq-band eq-gain eq-zoom eq-preset peq peq-add peq-op peq-set peq-mix control speaker src-rule headphone-search headphone-status" ;;
        signal-path) echo "stages" ;;
        history) echo "delete move list" ;;
        listen-later) echo "mark-unplayed clear-played remove threshold prefs played" ;;
        core) echo "settings name squeezebox remotes update-mode songcast-subnet hqplayer streaming-pref prefer-edited mqa arc arc-test arc-port updates update-install update-relaunch services service-quality service-sync account login logout service-login service-logout service-retry service-enable list choose library roon-os-scan bridges mismatch version-check version-update" ;;
        bookmark) echo "list add rename delete move open" ;;
        profile) echo "list use new edit delete scrobble-radio" ;;
        messages) echo "list" ;;
        alerts) echo "list toasts snooze" ;;
        edit) echo "hide unhide rescan reidentify reanalyze rating pick group-versions make-primary ungroup-version show set dismiss fields change revert disc import-date picker identify disc-suggest regroup" ;;
        playlist) echo "list folders create rename delete folder-create sort show tracks save-local move copy folder-rename folder-delete folder-move remove-items move-item improve improve-save duplicates" ;;
        tag) echo "list create rename delete show" ;;
        storage) echo "list rescan enable disable remove drives ls add edit share import-locations import-location new-folder" ;;
        extension) echo "list enable pair disable authorizations revoke settings settings-set settings-button" ;;
        backup) echo "list status force manual find restore delete schedule-add schedule-edit schedule-remove" ;;
        audio) echo "list enable disable retry remove force-exit scan rename-zone enable-as groups info" ;;
        display) echo "list rename enable disable lyrics web mode active" ;;
        album) echo "show tracks documents action versions complete sections section review discs disc-versions" ;;
        artist) echo "show top-tracks discography similar members recommended latest appears-on prime top-performers works hide-essentials show-essentials show-all-essentials hidden-essentials view library-sort sections section find bio concerts" ;;
        genre) echo "show list edit sections section" ;;
        work) echo "show parts conductors view sections section text" ;;
        mix) echo "show save" ;;
        now) echo "info page" ;;
        home) echo "greeting counts recent added picks new-releases mixes roon-playlists stations recent-artists genres recommended-artists top-genres top-albums period featured top-artists listening-details more" ;;
        discover) echo "shelves reload" ;;
        autocomplete) echo "query" ;;
        share) echo "link open card card-lyrics" ;;
        export) echo "item queue status support sheet" ;;
        track) echo "credits file-info action" ;;
        folder) echo "ls" ;;
        shelf) echo "show pages tab genre-page nugs genres" ;;
        item) echo "action report-junk menu playlist goto-folder tag untag lyrics" ;;
        merge) echo "show do" ;;
        view) echo "show set focus unfocus clear columns more sorts sort smart-create smart-update smart-edit smart-show" ;;
        searches) echo "find recent forget clear" ;;
        import) echo "files status duplicates dismiss" ;;
    esac
}

# Loom ARC (--arc): its own commands and verbs.
_loom_arc_verbs()
{
    case "$1" in
        play) echo "genre tag work mix recording folder view" ;;
        volume) echo "mute-all unmute-all outputs step" ;;
        zone) echo "pause-all outputs" ;;
        queue) echo "loop shuffle" ;;
        radio) echo "library-only explicit-filter thumb feedback categories station recent local popular library languages category category-stations stream-play stream-default dj dj-add dj-skip dj-reload load-error" ;;
        signal-path) echo "stages" ;;
        listen-later) echo "mark-unplayed clear-played remove played" ;;
        account) echo "show login logout keys language" ;;
        core) echo "status reconnect disconnect discover sync list choose library" ;;
        offline) echo "show on off" ;;
        output) echo "list use bit-perfect" ;;
        streaming) echo "show auto wifi metered leveling" ;;
        continue) echo "show play dismiss" ;;
        download) echo "list add remove pause resume retry clear quality metered smart" ;;
        muse) echo "show on off settings set eq eq-band eq-add eq-remove eq-presets eq-load eq-save eq-delete headphone-vendors headphone-search headphone-products headphone-eqs headphone-use headphone-clear presets preset preset-new preset-rename preset-move preset-delete device sync" ;;
        profile) echo "list use" ;;
        edit) echo "rating" ;;
        playlist) echo "list folders create rename delete folder-create sort show tracks save-local move copy folder-rename folder-delete folder-move remove-items move-item duplicates" ;;
        tag) echo "list create rename delete show" ;;
        album) echo "show tracks documents action versions complete sections section review discs disc-versions" ;;
        artist) echo "show top-tracks discography similar members recommended latest appears-on prime top-performers works view library-sort sections section bio" ;;
        genre) echo "show list sections section" ;;
        work) echo "show parts conductors view sections section text" ;;
        mix) echo "show save" ;;
        now) echo "info page" ;;
        home) echo "greeting counts recent added picks new-releases mixes roon-playlists stations recent-artists genres recommended-artists top-genres top-albums period featured top-artists more" ;;
        autocomplete) echo "query" ;;
        share) echo "link" ;;
        track) echo "credits file-info action" ;;
        folder) echo "ls" ;;
        shelf) echo "show pages tab genre-page nugs genres" ;;
        item) echo "action menu playlist goto-folder tag untag lyrics" ;;
        view) echo "show set focus unfocus clear columns more sorts sort" ;;
        searches) echo "find recent forget clear" ;;
    esac
}

_loom()
{
    local cur prev cmd i
    COMPREPLY=()
    cur=${COMP_WORDS[COMP_CWORD]}
    prev=${COMP_WORDS[COMP_CWORD-1]}
    local commands="status play pause toggle next previous stop seek volume zone queue radio search library favorite lyrics muse signal-path history listen-later open watch core raw setting delete bookmark profile messages alerts edit playlist tag storage extension backup audio display album artist genre work mix now home discover autocomplete share export track folder shelf item merge view searches import help"
    local arc=""
    for ((i = 1; i < COMP_CWORD; i++)); do [[ ${COMP_WORDS[i]} == --arc ]] && arc=1; done
    [[ -n $arc ]] && commands="status play pause toggle next previous stop seek volume zone queue radio search library favorite lyrics signal-path listen-later open watch setting delete raw help account core offline output streaming continue download muse profile edit playlist tag album artist genre work mix now home autocomplete share track folder shelf item view searches"
    local globals="--arc --json --zone --socket --no-spawn --timeout --color --help --version"

    case "$prev" in
        --zone)
            local IFS=$'\n'
            COMPREPLY=($(compgen -W "$(_loom_zones)" -- "$cur"))
            return ;;
        --color) COMPREPLY=($(compgen -W "auto always never" -- "$cur")); return ;;
        --kind) COMPREPLY=($(compgen -W "album artist track playlist" -- "$cur")); return ;;
        --mode) COMPREPLY=($(compgen -W "now next queue shuffle radio" -- "$cur")); return ;;
        --socket|--timeout|--filter|--limit|--album|--artist|--search|--wait-prop|--send|--select|--focus|--match|--sort|--text|--favorites|--set|--add|--remove|--pref|--image|--dir) return ;;
    esac

    cmd=""
    local args=()
    for ((i = 1; i < COMP_CWORD; i++)); do
        case "${COMP_WORDS[i]}" in
            --zone|--socket|--timeout|--color|--kind|--filter|--limit|--mode|--album|--artist|--search|--wait-prop|--send|--select|--focus|--match|--sort|--text|--favorites|--set|--add|--remove|--pref|--image|--dir) ((i++)) ;;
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

    if [[ -n $arc && ${#args[@]} -eq 0 && -n $(_loom_arc_verbs "$cmd") ]]; then
        COMPREPLY=($(compgen -W "$(_loom_arc_verbs "$cmd")" -- "$cur"))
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
