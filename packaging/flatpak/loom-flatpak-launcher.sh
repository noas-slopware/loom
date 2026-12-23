#!/bin/sh
set -eu

# Auto-detect the bundled GUI frontend unless explicitly passed as first arg.
case "${1:-}" in
    loom-gtk|loom-dms|loom-kirigami)
        FRONTEND="$1"
        shift
        ;;
    *)
        if [ -x /app/bin/loom-gtk ]; then
            FRONTEND="loom-gtk"
        elif [ -x /app/bin/loom-dms ]; then
            FRONTEND="loom-dms"
        elif [ -x /app/bin/loom-kirigami ]; then
            FRONTEND="loom-kirigami"
        else
            echo "No Loom frontend found in /app/bin" >&2
            exit 1
        fi
        ;;
esac

# Loom ARC: the frontend starts arcd by itself, and loomd stays out of it.
for a in "$@"; do
    [ "$a" = "--arc" ] && exec "$FRONTEND" "$@"
done

SOCK="${LOOM_DAEMON_SOCKET:-/tmp/codes.noa.Loomd-$(id -u)}"
export LOOM_DAEMON_SOCKET="$SOCK"

if [ ! -S "$SOCK" ]; then
    loomd --socket "$SOCK" >/dev/null 2>&1 &
    for _ in 1 2 3 4 5 6 7 8 9 10; do
        [ -S "$SOCK" ] && break
        sleep 0.1
    done
fi

exec "$FRONTEND" "$@"
