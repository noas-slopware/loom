#!/usr/bin/env bash
# Build Loom's pacman repository from CI's package artifacts (run on Arch, with the repo key in GnuPG).
# Usage: LOOM_REPO_GPG_KEY_ID=<fingerprint> publish-arch.sh <artifacts dir> <site dir>
#   <artifacts dir>/loom-arch-<arch>/*.pkg.tar.zst  ->  <site dir>/arch/<arch>/ (packages, .sig files, loom.db, loom.files)
# Users: [loom] / Server = https://noas-slopware.github.io/loom/arch/$arch, after `pacman-key --add loom-repo.asc` and
# `pacman-key --lsign-key <fingerprint>`; then `pacman -Syu` upgrades Loom with the system.
set -euo pipefail
IN="$1"
OUT="$2"
KEY="${LOOM_REPO_GPG_KEY_ID:?LOOM_REPO_GPG_KEY_ID is not set}"

found=0
for dir in "$IN"/loom-arch-*/; do
    arch="$(basename "$dir")"
    arch="${arch#loom-arch-}"
    d="$OUT/arch/$arch"
    mkdir -p "$d"
    cp "$dir"*.pkg.tar.zst "$d/"
    for p in "$d"/*.pkg.tar.zst; do
        gpg --batch --yes --detach-sign --no-armor --local-user "$KEY" "$p"
    done
    repo-add --sign --key "$KEY" "$d/loom.db.tar.gz" "$d"/*.pkg.tar.zst
    # GitHub Pages serves no symlinks: loom.db / loom.files (and their .sig) become copies of what they point to.
    for n in loom.db loom.files loom.db.sig loom.files.sig; do
        if [ -L "$d/$n" ]; then
            cp --remove-destination "$(readlink -f "$d/$n")" "$d/$n"
        fi
    done
    found=1
done
[ "$found" = 1 ] || { echo "no loom-arch-* artifacts in $IN" >&2; exit 1; }
gpg --batch --export --armor "$KEY" > "$OUT/loom-repo.asc"
