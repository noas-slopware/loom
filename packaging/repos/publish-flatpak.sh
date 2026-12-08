#!/usr/bin/env bash
# Build Loom's Flatpak repository from CI's bundles (needs flatpak and ostree, and the repo key in GnuPG).
# Usage: LOOM_REPO_GPG_KEY_ID=<fingerprint> publish-flatpak.sh <artifacts dir> <site dir>
#   <artifacts dir>/loom-flatpak-*/*.flatpak  ->  <site dir>/flatpak/repo (OSTree, signed, static deltas)
#   plus loom.flatpakrepo and one .flatpakref per app. Runtimes come from Flathub (RuntimeRepo).
# Users: `flatpak install https://noas-slopware.github.io/loom/flatpak/codes.noa.Loom.flatpakref` (or LoomKirigami);
# `flatpak update` then follows every release.
set -euo pipefail
IN="$1"
OUT="$2"
KEY="${LOOM_REPO_GPG_KEY_ID:?LOOM_REPO_GPG_KEY_ID is not set}"
BASE_URL="${LOOM_REPO_BASE_URL:-https://noas-slopware.github.io/loom}"
GPGHOME="${GNUPGHOME:-$HOME/.gnupg}"

repo="$OUT/flatpak/repo"
mkdir -p "$OUT/flatpak"
ostree init --mode=archive-z2 --repo="$repo"
found=0
for b in "$IN"/loom-flatpak-*/*.flatpak; do
    [ -e "$b" ] || continue
    flatpak build-import-bundle --gpg-sign="$KEY" --gpg-homedir="$GPGHOME" "$repo" "$b"
    found=1
done
[ "$found" = 1 ] || { echo "no Flatpak bundles in $IN" >&2; exit 1; }
flatpak build-update-repo --gpg-sign="$KEY" --gpg-homedir="$GPGHOME" --generate-static-deltas --prune \
    --title="Loom" "$repo"

gpgkey="$(gpg --batch --export "$KEY" | base64 -w0)"
cat > "$OUT/flatpak/loom.flatpakrepo" <<REPO
[Flatpak Repo]
Title=Loom
Url=$BASE_URL/flatpak/repo/
Homepage=https://github.com/noas-slopware/loom
GPGKey=$gpgkey
REPO
for app in codes.noa.Loom codes.noa.LoomKirigami; do
    ostree refs --repo="$repo" | grep -q "^app/$app/" || continue
    branch="$(ostree refs --repo="$repo" | sed -n "s|^app/$app/[^/]*/||p" | head -1)"
    cat > "$OUT/flatpak/$app.flatpakref" <<REF
[Flatpak Ref]
Name=$app
Branch=$branch
Title=Loom
Url=$BASE_URL/flatpak/repo/
SuggestRemoteName=loom
RuntimeRepo=https://dl.flathub.org/repo/flathub.flatpakrepo
IsRuntime=false
GPGKey=$gpgkey
REF
done
