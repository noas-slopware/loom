#!/usr/bin/env bash
set -euo pipefail

# Build a self-contained Loom AppImage (x86_64 or aarch64).
# Usage: FRONTEND=gtk|kirigami|dms OUTDIR=dist ./packaging/appimage/build-appimage.sh

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
FRONTEND="${FRONTEND:-gtk}"
ARCH="${ARCH:-$(uname -m)}"
OUTDIR="${OUTDIR:-$ROOT/dist}"
WORKDIR="${WORKDIR:-$ROOT/build-appimage-$FRONTEND}"
APPDIR="$WORKDIR/AppDir"
RAAT_COMMIT="f8d54bb30507a649eb362e898dabd85d6b75f333"

mkdir -p "$WORKDIR" "$OUTDIR"
rm -rf "$APPDIR"

# 1. Build libraat-endpoint.so if not already provided
if [ -z "${RAAT_ENDPOINT_DIR:-}" ]; then
    RAAT_SRC="$WORKDIR/raat-endpoint"
    if [ ! -d "$RAAT_SRC/.git" ]; then
        git clone https://github.com/noas-slopware/raat-endpoint.git "$RAAT_SRC"
    fi
    git -C "$RAAT_SRC" fetch --depth 1 origin "$RAAT_COMMIT" 2>/dev/null || true
    git -C "$RAAT_SRC" checkout "$RAAT_COMMIT"
    make -C "$RAAT_SRC/src" -j"$(nproc)" lib PIPEWIRE=1 RAATFLECTOR=1
    RAAT_ENDPOINT_DIR="$RAAT_SRC/src"
fi

# 2. Configure & build loomd + chosen frontend + loom CLI
CMAKE_ARGS=(
    -B "$WORKDIR/build" -S "$ROOT" -G Ninja
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_INSTALL_PREFIX=/usr
    -DLOOM_BUILD_DAEMON=ON
    -DLOOM_BUILD_CLI_FRONTEND=ON
    -DLOOM_BUILD_TUI_FRONTEND=OFF
    -DLOOM_BUILD_TOOLS=OFF
    -DLOOM_BUILD_TESTS=OFF
    -DLOOM_ENABLE_RAAT_ENDPOINT=ON
    -DRAAT_ENDPOINT_DIR="$RAAT_ENDPOINT_DIR"
    -DLOOM_BUILD_GTK_FRONTEND=OFF
    -DLOOM_BUILD_KIRIGAMI_FRONTEND=OFF
    -DLOOM_BUILD_DMS_FRONTEND=OFF
)
case "$FRONTEND" in
    gtk)
        CMAKE_ARGS+=(-DLOOM_BUILD_GTK_FRONTEND=ON)
        BIN_NAME="loom-gtk"
        DESKTOP_SRC="$ROOT/codes.noa.LoomGtk.desktop"
        ;;
    kirigami)
        CMAKE_ARGS+=(-DLOOM_BUILD_KIRIGAMI_FRONTEND=ON)
        BIN_NAME="loom-kirigami"
        DESKTOP_SRC="$ROOT/codes.noa.LoomKirigami.desktop"
        ;;
    dms)
        CMAKE_ARGS+=(-DLOOM_BUILD_DMS_FRONTEND=ON)
        BIN_NAME="loom-dms"
        DESKTOP_SRC="$ROOT/codes.noa.Loom.desktop"
        ;;
    *)
        echo "Unknown FRONTEND: $FRONTEND (expected gtk, kirigami, or dms)" >&2
        exit 1
        ;;
esac

cmake "${CMAKE_ARGS[@]}"
cmake --build "$WORKDIR/build"
DESTDIR="$APPDIR" cmake --install "$WORKDIR/build"

# Install libraat-endpoint.so into AppDir
install -Dm755 "$RAAT_ENDPOINT_DIR/build/host/libraat-endpoint.so" "$APPDIR/usr/lib/libraat-endpoint.so"

# Desktop file, icon, and AppStream metadata
install -Dm644 "$ROOT/assets/icons/codes.noa.Loom.svg" "$APPDIR/codes.noa.Loom.svg"
ln -sf codes.noa.Loom.svg "$APPDIR/.DirIcon"
install -Dm644 "$ROOT/assets/icons/codes.noa.Loom.svg" "$APPDIR/usr/share/icons/hicolor/scalable/apps/codes.noa.Loom.svg"
install -Dm644 "$ROOT/packaging/flatpak/codes.noa.Loom.metainfo.xml" "$APPDIR/usr/share/metainfo/codes.noa.Loom.metainfo.xml"
install -Dm644 "$ROOT/packaging/flatpak/codes.noa.Loom.metainfo.xml" "$APPDIR/usr/share/metainfo/codes.noa.Loom.appdata.xml"
sed "s|^Exec=.*|Exec=AppRun|" "$DESKTOP_SRC" > "$APPDIR/codes.noa.Loom.desktop"

# Bundle AppRun launcher (starts bundled loomd if not already running)
cat > "$APPDIR/AppRun" <<EOF
#!/bin/sh
set -eu
HERE="\$(dirname "\$(readlink -f "\$0")")"
export PATH="\$HERE/usr/bin:\$PATH"
export LD_LIBRARY_PATH="\$HERE/usr/lib:\${LD_LIBRARY_PATH:-}"
export XDG_DATA_DIRS="\$HERE/usr/share:\${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"

SOCK="\${LOOM_DAEMON_SOCKET:-/tmp/codes.noa.Loomd-\$(id -u)}"
export LOOM_DAEMON_SOCKET="\$SOCK"

if [ ! -S "\$SOCK" ]; then
    "\$HERE/usr/bin/loomd" --socket "\$SOCK" >/dev/null 2>&1 &
    for _ in 1 2 3 4 5 6 7 8 9 10; do
        [ -S "\$SOCK" ] && break
        sleep 0.1
    done
fi

exec "\$HERE/usr/bin/$BIN_NAME" "\$@"
EOF
chmod +x "$APPDIR/AppRun"

# 3. Package with appimagetool
APPIMAGETOOL="${APPIMAGETOOL:-$(command -v appimagetool || true)}"
if [ -z "$APPIMAGETOOL" ]; then
    APPIMAGETOOL="$WORKDIR/appimagetool-$ARCH.AppImage"
    if [ ! -x "$APPIMAGETOOL" ]; then
        curl -fSL "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-${ARCH}.AppImage" -o "$APPIMAGETOOL"
        chmod +x "$APPIMAGETOOL"
    fi
fi

OUTFILE="$OUTDIR/Loom-${FRONTEND}-${ARCH}.AppImage"
APPIMAGE_EXTRACT_AND_RUN=1 ARCH="$ARCH" "$APPIMAGETOOL" "$APPDIR" "$OUTFILE"
ls -lh "$OUTFILE"
