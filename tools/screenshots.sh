#!/bin/sh
# Render every Loom page in light and dark inside a private headless weston
# (GL renderer, so MultiEffect and friends work; nothing appears on screen),
# then merge them into one PDF. weston runs the render loop as its client and
# exits when it's done.
#
# Usage: tools/screenshots.sh <out-dir> [WxH]
# Mock data by default (LOOM_MOCK=<json> uses real titles from
# `loom-probe --dump-mock`); LIVE=1 renders against the real Core, read-only.
set -eu

if [ "${1:-}" = "--inner" ]; then
    # Running inside weston: WAYLAND_DISPLAY points at it.
    for mode in light dark; do
        for page in $PAGES; do
            # shellcheck disable=SC2086
            QT_QPA_PLATFORM=wayland LOOM_THEME_MODE="$mode" \
                QT_FORCE_STDERR_LOGGING=1 QT_LOGGING_RULES="*.warning=true" \
                "$APP" $MOCKFLAG --screenshot "$page:$OUT/$mode-$page.png" --size "$SIZE" \
                >>"$OUT/app.log" 2>&1 || echo "$mode-$page failed" >>"$OUT/app.log"
        done
    done
    exit 0
fi

OUT=$1
SIZE=${2:-1440x900}
APP="$(cd "$(dirname "$0")/.." && pwd)/build/src/frontends/dms/loom-dms"
PAGES="home albums artists album search playlists tidal nowplaying queue lyrics zones volume profile settings rail"
MOCKFLAG=--mock
[ "${LIVE:-0}" = 1 ] && MOCKFLAG="--delay 6000"
export OUT SIZE APP PAGES MOCKFLAG

mkdir -p "$OUT"
: >"$OUT/app.log"
weston --backend=headless --renderer=gl --shell=kiosk --socket="loom-shots-$$" \
    --width="${SIZE%x*}" --height="${SIZE#*x}" --idle-time=0 \
    -- "$0" --inner >"$OUT/weston.log" 2>&1

files=""
for mode in light dark; do
    for page in $PAGES; do
        [ -f "$OUT/$mode-$page.png" ] || { echo "missing $OUT/$mode-$page.png (see $OUT/app.log)" >&2; exit 1; }
        files="$files $OUT/$mode-$page.png"
    done
done
# shellcheck disable=SC2086
magick $files "$OUT/loom-pages.pdf"
echo "$OUT/loom-pages.pdf"
