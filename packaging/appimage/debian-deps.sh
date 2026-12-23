#!/bin/sh
# Install the build dependencies of a Loom AppImage on Debian 13 "trixie" (run as root).
# Usage: FRONTEND=gtk|kirigami ./packaging/appimage/debian-deps.sh
#
# The AppImages are built on trixie on purpose: an AppImage runs on any system whose glibc is at least the one it
# was built against, so the build distro sets the floor. trixie has glibc 2.41, which is also what Raspberry Pi OS
# (trixie based) and every newer distro (Ubuntu 25.04+, Fedora 42+, Arch...) have. build-appimage.sh checks the
# result and fails if anything in the AppDir asks for more than MAX_GLIBC.
set -eu
FRONTEND="${FRONTEND:-gtk}"

COMMON="ca-certificates cmake ninja-build pkgconf git curl file desktop-file-utils g++ make
    cpio libsystemd-dev nlohmann-json3-dev libasound2-dev libpipewire-0.3-dev
    libtag-dev libutfcpp-dev libjpeg-dev libpng-dev libgif-dev libtiff-dev libwebp-dev libssl-dev
    libsodium-dev libcurl4-openssl-dev libsoxr-dev libbs2b-dev zlib1g-dev"

case "$FRONTEND" in
    gtk)
        # trixie's GTK 4.18 / libadwaita 1.7 are too old for loom-gtk: build-stack.sh builds GLib, wayland, Pango,
        # GTK and libadwaita on top of these (libgtk-4-dev pulls in most of their build dependencies), and FFmpeg (nasm).
        EXTRA="libgtk-4-dev libjson-glib-dev libsoup-3.0-dev
            python3-venv libffi-dev libpcre2-dev libmount-dev zlib1g-dev libexpat1-dev libxml2-dev
            libfribidi-dev libthai-dev libharfbuzz-dev libcairo2-dev libfontconfig-dev libfreetype-dev
            libgraphene-1.0-dev libepoxy-dev libxkbcommon-dev libgdk-pixbuf-2.0-dev libdrm-dev libegl-dev
            libx11-dev libxrandr-dev libxi-dev libxext-dev libxcursor-dev libxdamage-dev libxfixes-dev libxinerama-dev
            sassc gperf nasm xz-utils adwaita-icon-theme"
        ;;
    kirigami)
        # Build: Qt 6.8 + KF6 6.13. Runtime QML modules too: build-appimage.sh copies what the app imports
        # from the build system's Qt into the AppImage. The last line is for build-style.sh.
        EXTRA="qt6-base-dev qt6-base-private-dev qt6-declarative-dev qt6-declarative-private-dev qt6-multimedia-dev
            qt6-wayland qt6-wayland-dev qt6-tools-dev-tools qt6-qpa-plugins qt6-image-formats-plugins qt6-svg-plugins
            libkirigami-dev kirigami-addons-dev libkf6config-dev libkf6colorscheme-dev libkf6iconthemes-dev
            libkf6configwidgets-dev libkf6i18n-dev libgl-dev
            libavformat-dev libavcodec-dev libswresample-dev libavutil-dev
            qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts qml6-module-qtquick-templates
            qml6-module-qtquick-window qml6-module-qtquick-dialogs qml6-module-qtquick-effects qml6-module-qtcore
            qml6-module-qtqml-workerscript qml6-module-qtmultimedia qml6-module-qt5compat-graphicaleffects
            qml6-module-org-kde-kirigami qml6-module-org-kde-kirigamiaddons-formcard
            qml6-module-org-kde-kirigamiaddons-components qml6-module-org-kde-desktop
            kde-style-breeze-data
            extra-cmake-modules patch xz-utils"
        ;;
    *)
        echo "debian-deps.sh: unknown FRONTEND $FRONTEND (gtk or kirigami)" >&2
        exit 1
        ;;
esac

export DEBIAN_FRONTEND=noninteractive
apt-get update
# shellcheck disable=SC2086
apt-get install -y --no-install-recommends $COMMON $EXTRA
