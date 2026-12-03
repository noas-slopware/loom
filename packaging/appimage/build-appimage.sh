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
        METAINFO_SRC="$ROOT/packaging/flatpak/codes.noa.Loom.metainfo.xml"
        APP_ID="codes.noa.Loom"
        ;;
    kirigami)
        CMAKE_ARGS+=(-DLOOM_BUILD_KIRIGAMI_FRONTEND=ON)
        BIN_NAME="loom-kirigami"
        DESKTOP_SRC="$ROOT/codes.noa.LoomKirigami.desktop"
        METAINFO_SRC="$ROOT/packaging/flatpak/codes.noa.LoomKirigami.metainfo.xml"
        APP_ID="codes.noa.LoomKirigami"
        ;;
    dms)
        CMAKE_ARGS+=(-DLOOM_BUILD_DMS_FRONTEND=ON)
        BIN_NAME="loom-dms"
        DESKTOP_SRC="$ROOT/codes.noa.Loom.desktop"
        METAINFO_SRC="$ROOT/packaging/flatpak/codes.noa.LoomDms.metainfo.xml"
        APP_ID="codes.noa.LoomDms"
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

# For Qt frontends, bundle Qt6 plugins and required QML modules
if [ "$FRONTEND" = "dms" ] || [ "$FRONTEND" = "kirigami" ]; then
    QT_PLUGINS="/usr/lib/qt6/plugins"
    QT_QML="/usr/lib/qt6/qml"
    mkdir -p "$APPDIR/usr/lib/qt6/plugins" "$APPDIR/usr/lib/qt6/qml"
    for pdir in platforms wayland-shell-integration wayland-graphics-integration-client wayland-decoration-client imageformats iconengines tls multimedia platformthemes styles; do
        if [ -d "$QT_PLUGINS/$pdir" ]; then
            cp -a "$QT_PLUGINS/$pdir" "$APPDIR/usr/lib/qt6/plugins/"
        fi
    done
    QML_MODS=(Qt QtCore QtQml QtQuick QtMultimedia Qt5Compat)
    if [ "$FRONTEND" = "kirigami" ]; then
        QML_MODS+=(org/kde/kirigami org/kde/kirigamiaddons org/kde/desktop org/kde/qqc2desktopstyle org/kde/kconfig org/kde/iconthemes org/kde/i18n org/kde/sonnet)
    fi
    for qm in "${QML_MODS[@]}"; do
        if [ -d "$QT_QML/$qm" ]; then
            mkdir -p "$APPDIR/usr/lib/qt6/qml/$(dirname "$qm")"
            cp -a "$QT_QML/$qm" "$APPDIR/usr/lib/qt6/qml/$qm"
        fi
    done
fi

# Bundle non-core shared libraries so the AppImage runs across distros with different
# OpenSSL / TagLib / libadwaita / GTK4 / Qt6 / KF6 versions (skipping glibc/GPU/audio/Wayland/X11 base libs).
bundle_deps() {
    local exclude_re='^(ld-linux|linux-vdso|libc\.so|libm\.so|libdl\.so|librt\.so|libpthread\.so|libresolv\.so|libutil\.so|libgcc_s\.so|libstdc\+\+\.so|libGL|libEGL|libGLES|libGLX|libGLdispatch|libOpenGL|libdrm|libgbm|libvulkan|libwayland-|libX11|libXext|libXrender|libXfixes|libXdamage|libXrandr|libXi|libXcursor|libXinerama|libxcb|libxkbcommon|libasound\.so|libpipewire-|libspa-|libsystemd\.so|libdbus-1\.so|libfontconfig\.so|libfreetype\.so|libharfbuzz\.so|libfribidi\.so|libexpat\.so|libz\.so)'
    local queue=("$APPDIR/usr/bin/loomd" "$APPDIR/usr/bin/$BIN_NAME" "$APPDIR/usr/bin/loom" "$APPDIR/usr/lib/libraat-endpoint.so")
    if [ -d "$APPDIR/usr/lib/qt6" ]; then
        while IFS= read -r so; do
            queue+=("$so")
        done < <(find "$APPDIR/usr/lib/qt6" -type f -name '*.so*')
    fi
    local idx=0
    while [ $idx -lt ${#queue[@]} ]; do
        local bin="${queue[$idx]}"
        idx=$((idx + 1))
        while IFS= read -r lib; do
            [ -n "$lib" ] && [ -f "$lib" ] || continue
            local base
            base="$(basename "$lib")"
            if echo "$base" | grep -qE "$exclude_re"; then
                continue
            fi
            if [ ! -e "$APPDIR/usr/lib/$base" ]; then
                cp -L "$lib" "$APPDIR/usr/lib/$base"
                chmod 755 "$APPDIR/usr/lib/$base"
                queue+=("$APPDIR/usr/lib/$base")
            fi
        done < <(LD_LIBRARY_PATH="$APPDIR/usr/lib:${LD_LIBRARY_PATH:-}" ldd "$bin" 2>/dev/null | awk '/=> \//{print $3}')
    done
}
bundle_deps

# Desktop file, icon (PNG for .DirIcon), and AppStream metadata
install -Dm644 "$ROOT/assets/icons/codes.noa.Loom.png" "$APPDIR/${APP_ID}.png"
install -Dm644 "$ROOT/assets/icons/codes.noa.Loom.svg" "$APPDIR/usr/share/icons/hicolor/scalable/apps/${APP_ID}.svg"
install -Dm644 "$ROOT/assets/icons/codes.noa.Loom.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/${APP_ID}.png"
install -Dm644 "$METAINFO_SRC" "$APPDIR/usr/share/metainfo/${APP_ID}.metainfo.xml"
sed -e "s|^Exec=.*|Exec=AppRun|" -e "s|^Icon=.*|Icon=${APP_ID}|" "$DESKTOP_SRC" > "$APPDIR/${APP_ID}.desktop"
install -Dm644 "$APPDIR/${APP_ID}.desktop" "$APPDIR/usr/share/applications/${APP_ID}.desktop"
rm -f "$APPDIR/usr/share/applications/codes.noa.LoomGtk.desktop"
if [ "$APP_ID" != "codes.noa.Loom" ]; then
    rm -f "$APPDIR/usr/share/applications/codes.noa.Loom.desktop"
fi
if [ "$APP_ID" != "codes.noa.LoomKirigami" ]; then
    rm -f "$APPDIR/usr/share/applications/codes.noa.LoomKirigami.desktop"
fi

# Bundle AppRun launcher (starts bundled loomd if not already running)
cat > "$APPDIR/AppRun" <<EOF
#!/bin/sh
set -eu
HERE="\$(dirname "\$(readlink -f "\$0")")"
export PATH="\$HERE/usr/bin:\$PATH"
export LD_LIBRARY_PATH="\$HERE/usr/lib:\${LD_LIBRARY_PATH:-}"
export XDG_DATA_DIRS="\$HERE/usr/share:\${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
if [ -d "\$HERE/usr/lib/qt6/plugins" ]; then
    export QT_PLUGIN_PATH="\$HERE/usr/lib/qt6/plugins\${QT_PLUGIN_PATH:+:\$QT_PLUGIN_PATH}"
fi
if [ -d "\$HERE/usr/lib/qt6/qml" ]; then
    export QML_IMPORT_PATH="\$HERE/usr/lib/qt6/qml\${QML_IMPORT_PATH:+:\$QML_IMPORT_PATH}"
    export QML2_IMPORT_PATH="\$HERE/usr/lib/qt6/qml\${QML2_IMPORT_PATH:+:\$QML2_IMPORT_PATH}"
fi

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
