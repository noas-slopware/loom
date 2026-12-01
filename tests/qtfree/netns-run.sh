#!/bin/sh
# netns-run.sh <program> [args...]: run a test inside a private network namespace (only a loopback,
# brought up) with the caller's own uid, so a daemon under test can bind the Roon ports on 127.0.0.1
# and its SOOD multicast / broadcast reaches nothing outside. Exits 77 (ctest SKIP) when unprivileged
# user namespaces are not available: such a test never runs on the host's network.
if ! command -v unshare >/dev/null 2>&1 || ! command -v ip >/dev/null 2>&1; then
    echo "netns-run: unshare/ip missing: skipped" >&2
    exit 77
fi
export LOOM_NETNS=1   # tests check they really got a private network when this is set
uid=$(id -u)
gid=$(id -g)
unshare -rn true 2>/dev/null || { echo "netns-run: no user namespaces: skipped" >&2; exit 77; }
exec unshare -rn sh -c 'ip link set lo up || exit 77; u=$1; g=$2; shift 2; exec unshare -U --map-user="$u" --map-group="$g" -- "$@"' netns "$uid" "$gid" "$@"
