#!/bin/sh
set -eu

FRONTEND="${1:-loom-gtk}"
shift 2>/dev/null || true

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
