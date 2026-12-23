#!/usr/bin/env bash
# Build the GTK stack loom-gtk needs on top of Debian 13 "trixie", into STACK_PREFIX (default /opt/loom-stack).
#
# Why: the AppImage is built on trixie so it runs on glibc 2.41 systems (Debian 13, Raspberry Pi OS, Ubuntu 25.04+),
# but loom-gtk uses libadwaita 1.10 (AdwSidebar, adw_sidebar_section_set_suffix, AdwShortcutsDialog), and trixie ships
# libadwaita 1.7. libadwaita 1.10 needs GLib >= 2.89.3 and GTK >= 4.23.1; GTK 4.24 needs Pango >= 1.58, libwayland >=
# 1.24, wayland-protocols >= 1.48 and meson >= 1.8 (fontconfig 2.18: >= 1.11); Pango 1.58 needs HarfBuzz >= 11 and
# fontconfig >= 2.17. Everything here is built against trixie's own libraries and goes
# into the AppImage, so the AppImage keeps every feature and still asks for nothing newer than trixie's glibc.
# The versions are the ones loom-gtk is developed and tested against.
#
# FFmpeg for arcd (Loom ARC) comes from here too, with its own decoders only: Debian's would bring some 80 video codec
# libraries. (The Kirigami AppImage has Debian's anyway, through Qt Multimedia.)
#
# Usage (as root, after debian-deps.sh with FRONTEND=gtk): ./packaging/appimage/build-stack.sh
# SRC_DIR (default /var/cache/loom-stack-src) keeps the downloads; CI caches STACK_PREFIX keyed on this file.
set -euo pipefail

STACK_PREFIX="${STACK_PREFIX:-/opt/loom-stack}"
SRC_DIR="${SRC_DIR:-/var/cache/loom-stack-src}"
JOBS="${JOBS:-$(nproc)}"
MESON_VERSION="1.12.1"   # fontconfig 2.18 needs >= 1.11, GTK 4.24 >= 1.8

# name  url  sha256 (GNOME ones match download.gnome.org's .sha256sum files)
SOURCES=(
    "glib-2.90.2 https://download.gnome.org/sources/glib/2.90/glib-2.90.2.tar.xz edf473b4f5ee70a31d2410622ee605dc4a2c8c46dbc0ec53c9abbaf3960232fd"
    "wayland-1.26.0 https://gitlab.freedesktop.org/wayland/wayland/-/releases/1.26.0/downloads/wayland-1.26.0.tar.xz 64176eaa46e4969903e286f8e5ef8331affc17fdf03ac9b58381d2b23162b7a3"
    "wayland-protocols-1.50 https://gitlab.freedesktop.org/wayland/wayland-protocols/-/releases/1.50/downloads/wayland-protocols-1.50.tar.xz 4460c20cfcf68b994a5ee206ed15fc19ad312f16c96075186e83b0e3f4aa48a5"
    "harfbuzz-15.2.0 https://github.com/harfbuzz/harfbuzz/releases/download/15.2.0/harfbuzz-15.2.0.tar.xz e2ec49090744383cdbe7df808c1cedaafba06a97be8dc4211fe546ba585f12cb"
    "fontconfig-2.18.4 https://gitlab.freedesktop.org/api/v4/projects/890/packages/generic/fontconfig/2.18.4/fontconfig-2.18.4.tar.xz 95013637eff5f81d4871dd16cd098c273264c16d0f9f0b27cc43b81b2794bee3"
    "pango-1.58.2 https://download.gnome.org/sources/pango/1.58/pango-1.58.2.tar.xz 342385b6ca3b7c73455d7c80a13b7dbe4489e00bc3bd4c5bd6ed4dce421e374a"
    "gtk-4.24.2 https://download.gnome.org/sources/gtk/4.24/gtk-4.24.2.tar.xz 05561abc25d1b1400136bf79ab68830cb4b053d1922ae97e551b3f19755bf3cb"
    "glib-networking-2.90.1 https://download.gnome.org/sources/glib-networking/2.90/glib-networking-2.90.1.tar.xz ea95636590098355a05e3027579dba1a9a950b05e456b2488ea03d82e4b6c18a"
    "libadwaita-1.10.0 https://download.gnome.org/sources/libadwaita/1.10/libadwaita-1.10.0.tar.xz b1bf56239269d101a6391ad4553c910eff9cc6170b803916405477ef60a66c84"
)
declare -A OPTS=(
    [glib]="-Dtests=false -Dinstalled_tests=false -Dintrospection=disabled -Ddocumentation=false -Dman-pages=disabled -Dnls=disabled -Dselinux=disabled -Dsysprof=disabled -Dlibelf=disabled -Ddtrace=disabled -Dsystemtap=disabled -Dglib_debug=disabled"
    [wayland]="-Dtests=false -Ddocumentation=false -Ddtd_validation=false"
    [wayland-protocols]="-Dtests=false"
    [harfbuzz]="-Dglib=enabled -Dgobject=enabled -Dfreetype=enabled -Dcairo=disabled -Dicu=disabled -Dchafa=disabled -Dtests=disabled -Ddocs=disabled -Dintrospection=disabled -Dutilities=disabled -Dbenchmark=disabled"
    # The bundled fontconfig reads the host's own configuration and cache (/etc/fonts, /var/cache/fontconfig).
    [fontconfig]="--sysconfdir=/etc --localstatedir=/var -Dtools=disabled -Dtests=disabled -Ddoc=disabled -Dnls=disabled -Dcache-build=disabled"
    [pango]="-Dintrospection=disabled -Ddocumentation=false -Dman-pages=false -Dbuild-testsuite=false -Dbuild-examples=false -Dsysprof=disabled -Dxft=disabled"
    [gtk]="-Dx11-backend=true -Dwayland-backend=true -Dbroadway-backend=false -Dmedia-gstreamer=disabled -Dprint-cpdb=disabled -Dprint-cups=disabled -Dvulkan=disabled -Dcloudproviders=disabled -Dsysprof=disabled -Dtracker=disabled -Dcolord=disabled -Daccesskit=disabled -Dintrospection=disabled -Ddocumentation=false -Dscreenshots=false -Dman-pages=false -Dbuild-demos=false -Dbuild-testsuite=false -Dbuild-examples=false -Dbuild-tests=false"
    # GIO's TLS module for the bundled GLib (libsoup's HTTPS, TIDAL art): OpenSSL, which honours SSL_CERT_FILE (AppRun).
    [glib-networking]="-Dgnutls=disabled -Dopenssl=enabled -Dlibproxy=disabled -Dgnome_proxy=disabled -Denvironment_proxy=enabled -Dtests=false -Dinstalled_tests=false"
    [libadwaita]="-Dintrospection=disabled -Dvapi=false -Dtests=false -Dexamples=false -Ddocumentation=false"
)

mkdir -p "$SRC_DIR" "$STACK_PREFIX"

# meson from PyPI (trixie has 1.7), from PyPI into its own venv.
if [ "$("$STACK_PREFIX/meson-venv/bin/meson" --version 2>/dev/null)" != "$MESON_VERSION" ]; then
    [ -x "$STACK_PREFIX/meson-venv/bin/pip" ] || python3 -m venv "$STACK_PREFIX/meson-venv"
    "$STACK_PREFIX/meson-venv/bin/pip" install --quiet "meson==$MESON_VERSION"
fi
MESON="$STACK_PREFIX/meson-venv/bin/meson"

export PKG_CONFIG_PATH="$STACK_PREFIX/lib/pkgconfig:$STACK_PREFIX/share/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
export LD_LIBRARY_PATH="$STACK_PREFIX/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export PATH="$STACK_PREFIX/bin:$PATH"

for entry in "${SOURCES[@]}"; do
    read -r name url sum <<<"$entry"
    project="${name%-*}"
    stamp="$STACK_PREFIX/.built-$name"
    [ -e "$stamp" ] && continue
    tarball="$SRC_DIR/$name.tar.xz"
    [ -s "$tarball" ] || curl -fSL "$url" -o "$tarball"
    echo "$sum  $tarball" | sha256sum -c -
    work="$(mktemp -d)"
    tar -xJf "$tarball" -C "$work"
    # shellcheck disable=SC2086
    "$MESON" setup "$work/build" "$work/$name" --prefix="$STACK_PREFIX" --libdir=lib --buildtype=release \
        --wrap-mode=nodownload ${OPTS[$project]}
    "$MESON" compile -C "$work/build" -j "$JOBS"
    "$MESON" install -C "$work/build" --quiet
    rm -rf "$work"
    touch "$stamp"
done
# FFmpeg: signed by ffmpeg.org's release key (FCF986EA15E6E293A5644F10B4322F04D67658D8), checked when the sum was taken.
ffmpeg=ffmpeg-8.1.4
if [ ! -e "$STACK_PREFIX/.built-$ffmpeg" ]; then
    tarball="$SRC_DIR/$ffmpeg.tar.xz"
    [ -s "$tarball" ] || curl -fSL "https://ffmpeg.org/releases/$ffmpeg.tar.xz" -o "$tarball"
    echo "8155bdaf6640bfcec206d543a152832d1737a225eb64edf7d9e4f912f0f04bac  $tarball" | sha256sum -c -
    work="$(mktemp -d)"
    tar -xJf "$tarball" -C "$work"
    (cd "$work/$ffmpeg" && ./configure --prefix="$STACK_PREFIX" --libdir="$STACK_PREFIX/lib" --enable-shared --disable-static \
        --disable-programs --disable-doc --disable-debug --disable-avdevice --disable-avfilter --disable-swscale \
        --disable-encoders --disable-muxers --disable-autodetect --enable-zlib --enable-version3 --enable-openssl
     make -j"$JOBS" && make install)
    rm -rf "$work"
    touch "$STACK_PREFIX/.built-$ffmpeg"
fi

# GTK's and libadwaita's settings schemas, compiled where the AppImage picks them up (XDG_DATA_DIRS).
"$STACK_PREFIX/bin/glib-compile-schemas" "$STACK_PREFIX/share/glib-2.0/schemas"
echo "loom stack ready in $STACK_PREFIX"
