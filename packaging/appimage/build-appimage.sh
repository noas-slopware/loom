#!/usr/bin/env bash
set -euo pipefail

# Build a self-contained Loom AppImage (x86_64 or aarch64).
# Usage: FRONTEND=gtk|kirigami|dms OUTDIR=dist ./packaging/appimage/build-appimage.sh
#
# Build it on the oldest system it should run on: glibc can't be bundled, so the build system's glibc is the floor.
# CI builds on Debian 13 trixie (glibc 2.41: Debian stable, Raspberry Pi OS, Ubuntu 25.04+); debian-deps.sh installs
# what it needs there. MAX_GLIBC (default 2.41) is checked at the end: the build fails if any file in the AppImage asks
# for a newer glibc symbol, so an AppImage that would only start on a rolling distro is never published.

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
FRONTEND="${FRONTEND:-gtk}"
ARCH="${ARCH:-$(uname -m)}"
OUTDIR="${OUTDIR:-$ROOT/dist}"
WORKDIR="${WORKDIR:-$ROOT/build-appimage-$FRONTEND}"
APPDIR="$WORKDIR/AppDir"
RAAT_COMMIT="131afb7ce64c864bc219889aac403a2e477f6b06"
MAX_GLIBC="${MAX_GLIBC:-2.41}"
MAX_GLIBCXX="${MAX_GLIBCXX:-3.4.33}"   # libstdc++ is the system's too (gcc 14 on trixie)
# Libraries built newer than the build system's own (build-stack.sh: the GTK stack loom-gtk needs).
STACK_PREFIX="${STACK_PREFIX:-/opt/loom-stack}"
if [ -d "$STACK_PREFIX/lib" ]; then
    export PKG_CONFIG_PATH="$STACK_PREFIX/lib/pkgconfig:$STACK_PREFIX/share/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
    export LD_LIBRARY_PATH="$STACK_PREFIX/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
else
    STACK_PREFIX=""
fi
JOBS="${JOBS:-$(nproc)}"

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
    make -C "$RAAT_SRC/src" -j"$JOBS" lib PIPEWIRE=1 RAATFLECTOR=1
    RAAT_ENDPOINT_DIR="$RAAT_SRC/src"
fi

# 2. Configure & build loomd + chosen frontend + loom CLI
CMAKE_ARGS=(
    -B "$WORKDIR/build" -S "$ROOT" -G Ninja
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_INSTALL_PREFIX=/usr
    -DCMAKE_INSTALL_LIBDIR=lib
    -DLOOM_BUILD_DAEMON=ON
    -DLOOM_BUILD_ARC=ON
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
cmake --build "$WORKDIR/build" -j"$JOBS"
DESTDIR="$APPDIR" cmake --install "$WORKDIR/build"

# The release this is, for the "new version" note in Settings > About; a build of anything but a tag has none.
case "${GITHUB_REF:-}" in
refs/tags/v*)
    mkdir -p "$APPDIR/usr/share/loom"
    printf '%s\n' "$GITHUB_REF_NAME" > "$APPDIR/usr/share/loom/release"
    ;;
esac

# Install libraat-endpoint.so into AppDir
install -Dm755 "$RAAT_ENDPOINT_DIR/build/host/libraat-endpoint.so" "$APPDIR/usr/lib/libraat-endpoint.so"

# For Qt frontends, bundle Qt6 plugins and required QML modules. The build system's Qt says where they are
# (/usr/lib/qt6 on Arch, /usr/lib/<triplet>/qt6 on Debian); the AppImage always keeps them in usr/lib/qt6.
if [ "$FRONTEND" = "dms" ] || [ "$FRONTEND" = "kirigami" ]; then
    QTPATHS="$(command -v qtpaths6 || command -v qtpaths || true)"
    [ -z "$QTPATHS" ] && [ -x /usr/lib/qt6/bin/qtpaths ] && QTPATHS=/usr/lib/qt6/bin/qtpaths
    if [ -z "$QTPATHS" ]; then
        echo "qtpaths6 not found: can't locate the Qt plugins and QML modules to bundle" >&2
        exit 1
    fi
    QT_PLUGINS="$("$QTPATHS" --query QT_INSTALL_PLUGINS)"
    QT_QML="$("$QTPATHS" --query QT_INSTALL_QML)"
    QT_LIBEXEC="$("$QTPATHS" --query QT_INSTALL_LIBEXECS)"
    mkdir -p "$APPDIR/usr/lib/qt6/plugins" "$APPDIR/usr/lib/qt6/qml"
    for pdir in platforms wayland-shell-integration wayland-graphics-integration-client wayland-decoration-client xcbglintegrations imageformats iconengines tls multimedia platformthemes platforminputcontexts styles kf6; do
        if [ -d "$QT_PLUGINS/$pdir" ]; then
            cp -a "$QT_PLUGINS/$pdir" "$APPDIR/usr/lib/qt6/plugins/"
        fi
    done
    QML_MODS=(QtCore QtQml QtQuick QtMultimedia Qt5Compat)
    if [ "$FRONTEND" = "kirigami" ]; then
        QML_MODS+=(org/kde/kirigami org/kde/kirigamiaddons org/kde/desktop org/kde/qqc2desktopstyle org/kde/config org/kde/kconfig org/kde/iconthemes org/kde/i18n org/kde/sonnet)
        QML_SRC="$ROOT/src/frontends/kirigami/qml"
    else
        QML_SRC="$ROOT/src/frontends/dms/qml"
    fi
    # Every module the app's QML imports, with the modules those import in turn (what qmlimportscanner resolves).
    if [ -x "$QT_LIBEXEC/qmlimportscanner" ]; then
        while IFS= read -r qpath; do
            case "$qpath" in
                "$QT_QML"/*) QML_MODS+=("${qpath#"$QT_QML"/}") ;;
            esac
        done < <("$QT_LIBEXEC/qmlimportscanner" -rootPath "$QML_SRC" -importPath "$QT_QML" \
                 | sed -n 's/^ *"path": "\(.*\)",\{0,1\}$/\1/p' | sort -u)
    else
        echo "warning: qmlimportscanner not found in $QT_LIBEXEC; bundling the fixed QML module list only" >&2
    fi
    for qm in "${QML_MODS[@]}"; do
        if [ -d "$QT_QML/$qm" ] && [ ! -e "$APPDIR/usr/lib/qt6/qml/$qm" ]; then
            mkdir -p "$APPDIR/usr/lib/qt6/qml/$(dirname "$qm")"
            cp -a "$QT_QML/$qm" "$APPDIR/usr/lib/qt6/qml/$qm"
        fi
    done
    # Settings > Setup > Theme lists the KDE colour schemes it finds: off Plasma there are none unless they come along.
    if [ "$FRONTEND" = "kirigami" ]; then
        mkdir -p "$APPDIR/usr/share/color-schemes"
        cp /usr/share/color-schemes/Breeze*.colors "$APPDIR/usr/share/color-schemes/"
    fi
    if [ "$FRONTEND" = "kirigami" ] && [ ! -d "$APPDIR/usr/lib/qt6/qml/org/kde/kirigami" ]; then
        echo "Kirigami QML module missing from the AppDir (looked in $QT_QML)" >&2
        exit 1
    fi
fi

# Bundle non-core shared libraries so the AppImage runs across distros with different
# OpenSSL / TagLib / libadwaita / GTK4 / Qt6 / KF6 versions (skipping glibc/GPU/audio/Wayland/X11 base libs).
# GTK's and libadwaita's own icons on a desktop without an icon theme of its own (Raspberry Pi OS, ...); the icons Loom
# names are in loom-gtk itself, for the themes that lack some. The cursors stay the desktop's.
if [ "$FRONTEND" = "gtk" ] && [ -d /usr/share/icons/Adwaita ]; then
    mkdir -p "$APPDIR/usr/share/icons/Adwaita"
    (cd /usr/share/icons/Adwaita && find . -path ./cursors -prune -o -type f -print | cpio -pdm --quiet "$APPDIR/usr/share/icons/Adwaita")
fi

# The stack's GIO modules (glib-networking's TLS backend): the bundled GLib can't find them at its build prefix.
if [ -n "$STACK_PREFIX" ] && [ -d "$STACK_PREFIX/lib/gio/modules" ]; then
    mkdir -p "$APPDIR/usr/lib/gio/modules"
    cp -L "$STACK_PREFIX"/lib/gio/modules/*.so "$APPDIR/usr/lib/gio/modules/"
fi

bundle_deps() {
    local exclude_re='^(ld-linux|linux-vdso|libc\.so|libm\.so|libdl\.so|librt\.so|libpthread\.so|libresolv\.so|libutil\.so|libgcc_s\.so|libstdc\+\+\.so|libGL|libEGL|libGLES|libGLX|libGLdispatch|libOpenGL|libdrm|libgbm|libvulkan|libwayland-|libX11|libXext|libXrender|libXfixes|libXdamage|libXrandr|libXi|libXcursor|libXinerama|libxcb|libxkbcommon|libasound\.so|libpipewire-|libspa-|libsystemd\.so|libdbus-1\.so|libfontconfig\.so|libfreetype\.so|libharfbuzz\.so|libfribidi\.so|libexpat\.so|libz\.so)'
    local queue=("$APPDIR/usr/bin/loomd" "$APPDIR/usr/bin/arcd" "$APPDIR/usr/bin/$BIN_NAME" "$APPDIR/usr/bin/loom" "$APPDIR/usr/lib/libraat-endpoint.so")
    for plugdir in "$APPDIR/usr/lib/qt6" "$APPDIR/usr/lib/gio/modules"; do
        [ -d "$plugdir" ] || continue
        while IFS= read -r so; do
            queue+=("$so")
        done < <(find "$plugdir" -type f -name '*.so*')
    done
    local idx=0
    while [ $idx -lt ${#queue[@]} ]; do
        local bin="${queue[$idx]}"
        idx=$((idx + 1))
        while IFS= read -r lib; do
            [ -n "$lib" ] && [ -f "$lib" ] || continue
            local base
            base="$(basename "$lib")"
            # System libraries stay the host's; a library from the stack (newer than the build system's) always goes in.
            if echo "$base" | grep -qE "$exclude_re" && { [ -z "$STACK_PREFIX" ] || [[ "$lib" != "$STACK_PREFIX"/* ]]; }; then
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

# The stack's GSettings schemas (GTK's file chooser, color chooser...), compiled; AppRun puts usr/share in XDG_DATA_DIRS.
if [ -n "$STACK_PREFIX" ] && [ -f "$STACK_PREFIX/share/glib-2.0/schemas/gschemas.compiled" ]; then
    mkdir -p "$APPDIR/usr/share/glib-2.0/schemas"
    cp "$STACK_PREFIX"/share/glib-2.0/schemas/*.xml "$APPDIR/usr/share/glib-2.0/schemas/" 2>/dev/null || true
    "$STACK_PREFIX/bin/glib-compile-schemas" "$APPDIR/usr/share/glib-2.0/schemas"
fi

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

# An AppImage has one launcher entry. Loom ARC is the same file with --arc.
rm -f "$APPDIR"/usr/share/applications/*.Arc.desktop "$APPDIR/usr/share/applications/arcd.desktop" "$APPDIR/usr/share/applications/loomd-open.desktop"
rm -rf "$APPDIR/usr/lib/systemd"

# Bundle AppRun launcher (starts bundled loomd if not already running)
cat > "$APPDIR/AppRun" <<EOF
#!/bin/sh
set -eu
HERE="\$(dirname "\$(readlink -f "\$0")")"
export APPDIR="\$HERE"   # base/HostEnvironment.h: what a program of the host must not inherit starts with this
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

# GIO modules: the bundled ones (TLS) first, then the host's own (dconf, gvfs, and its native TLS module, which wins
# when present). Bundled libraries carry their build system's module and certificate paths, which differ per distro.
if [ -d "\$HERE/usr/lib/gio/modules" ]; then
    export GIO_MODULE_DIR="\$HERE/usr/lib/gio/modules"
    for d in /usr/lib/x86_64-linux-gnu/gio/modules /usr/lib/aarch64-linux-gnu/gio/modules /usr/lib64/gio/modules /usr/lib/gio/modules; do
        [ -d "\$d" ] && GIO_EXTRA_MODULES="\${GIO_EXTRA_MODULES:+\$GIO_EXTRA_MODULES:}\$d"
    done
    [ -n "\${GIO_EXTRA_MODULES:-}" ] && export GIO_EXTRA_MODULES
fi
# The host's CA bundle for the bundled OpenSSL (loomd's HTTPS, the TLS module), unless the user set one.
if [ -z "\${SSL_CERT_FILE:-}" ]; then
    for f in /etc/ssl/certs/ca-certificates.crt /etc/pki/tls/certs/ca-bundle.crt /etc/ssl/ca-bundle.pem /etc/ssl/cert.pem; do
        if [ -f "\$f" ]; then
            export SSL_CERT_FILE="\$f"
            break
        fi
    done
fi

# The browser ends a sign-in at a link (roon: for Loom, roonarc: for Loom ARC), which needs a handler on the host: a small
# desktop file, unless a package brought one already. link_handler <scheme> <name> <option>
link_handler() {
    [ -n "\${APPIMAGE:-}" ] && command -v xdg-mime >/dev/null 2>&1 || return 0
    file="loom-\$1-appimage.desktop"
    case "\$(xdg-mime query default "x-scheme-handler/\$1" 2>/dev/null)" in
    ""|"\$file"|loom-arc-appimage.desktop)
        apps="\${XDG_DATA_HOME:-\$HOME/.local/share}/applications"
        mkdir -p "\$apps"
        printf '[Desktop Entry]\nType=Application\nName=%s\nExec="%s" %s %%u\nNoDisplay=true\nMimeType=x-scheme-handler/%s;\n' "\$2" "\$APPIMAGE" "\$3" "\$1" > "\$apps/\$file"
        xdg-mime default "\$file" "x-scheme-handler/\$1" || true
        ;;
    esac
}
if [ "\${1:-}" = "--arc-callback" ]; then
    exec "\$HERE/usr/bin/arcd" --callback "\${2:-}"
fi
if [ "\${1:-}" = "--open-url" ]; then
    exec "\$HERE/usr/bin/loomd" --open-url "\${2:-}"
fi

# Loom ARC (--arc): the frontend starts the bundled arcd by itself, and loomd stays out of it.
for a in "\$@"; do
    [ "\$a" = "--arc" ] || continue
    export ARC_DAEMON_BINARY="\$HERE/usr/bin/arcd"
    link_handler roonarc "Loom ARC sign-in" --arc-callback
    exec "\$HERE/usr/bin/$BIN_NAME" "\$@"
done
link_handler roon "Loom links" --open-url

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

# glibc / libstdc++ floor: the newest GLIBC_x.y / GLIBCXX_x.y.z symbol version any ELF file in the AppDir needs must not
# exceed MAX_GLIBC / MAX_GLIBCXX (neither library can be bundled).
check_symver() {
    local tag="$1" max="$2" worst="0" worst_file="" f v
    while IFS= read -r -d '' f; do
        file -b "$f" | grep -q '^ELF' || continue
        v="$(objdump -T "$f" 2>/dev/null | grep -oE "\b${tag}_[0-9][0-9.]*" | sed "s/${tag}_//" | sort -V | tail -1 || true)"
        [ -n "$v" ] || continue
        if [ "$v" != "$worst" ] && [ "$(printf '%s\n%s\n' "$worst" "$v" | sort -V | tail -1)" = "$v" ]; then
            worst="$v"
            worst_file="$f"
        fi
    done < <(find "$APPDIR" -type f -print0)
    echo "Newest $tag symbol needed: ${tag}_$worst (${worst_file#"$APPDIR"/}); allowed: ${tag}_$max"
    if [ "$(printf '%s\n%s\n' "$worst" "$max" | sort -V | tail -1)" != "$max" ]; then
        echo "error: ${worst_file#"$APPDIR"/} needs ${tag}_$worst, newer than $max: build on an older system" >&2
        exit 1
    fi
}
check_symver GLIBC "$MAX_GLIBC"
check_symver GLIBCXX "$MAX_GLIBCXX"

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
# APPIMAGE_RUNTIME: a local type2 runtime file for offline builds (appimagetool downloads one otherwise).
RUNTIME_ARGS=()
[ -n "${APPIMAGE_RUNTIME:-}" ] && RUNTIME_ARGS=(--runtime-file "$APPIMAGE_RUNTIME")
# Update information for AppImageUpdate, Gear Lever and the like: they fetch only the changed parts through the .zsync file
# next to the AppImage in the release. latest-all: the newest release, a beta or not. appimagetool writes the .zsync into the
# directory it runs in.
UPDATE_INFORMATION="${UPDATE_INFORMATION-gh-releases-zsync|noas-slopware|loom|latest-all|Loom-${FRONTEND}-${ARCH}.AppImage.zsync}"
UPDATE_ARGS=()
[ -n "$UPDATE_INFORMATION" ] && UPDATE_ARGS=(--updateinformation "$UPDATE_INFORMATION")
APPDIR="$(realpath "$APPDIR")"
OUTFILE="$(realpath -m "$OUTFILE")"
[ -e "$APPIMAGETOOL" ] && APPIMAGETOOL="$(realpath "$APPIMAGETOOL")"
(cd "$(dirname "$OUTFILE")" && APPIMAGE_EXTRACT_AND_RUN=1 ARCH="$ARCH" "$APPIMAGETOOL" "${UPDATE_ARGS[@]}" "${RUNTIME_ARGS[@]}" "$APPDIR" "$OUTFILE")
ls -lh "$OUTFILE"
if [ -n "$UPDATE_INFORMATION" ] && [ ! -s "$OUTFILE.zsync" ]; then
    echo "error: no $OUTFILE.zsync: the AppImage could not be updated" >&2
    exit 1
fi
