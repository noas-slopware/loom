#!/usr/bin/env bash
# Rebuild trixie's qqc2-desktop-style 6.13 (the KDE look of the Kirigami AppImage's controls) with KDE's own fix from
# KF 6.17, and put its plugin in place of the installed one, where build-appimage.sh picks it up.
#
# Why: until 6.17 every styled control puts an event filter on the whole application. Loom has a few thousand controls,
# so each of the tens of thousands of events of a new page went through a few thousand filters: opening a folder kept a
# fast PC busy for seconds and froze slower ones (#27). The patch is commit 1b0dbb2c, unchanged.
#
# Usage (as root, after debian-deps.sh with FRONTEND=kirigami): ./packaging/appimage/build-style.sh
set -euo pipefail

VERSION=6.13.0
SHA256=a8a5a8ce343ea77cb1d0b300c12e86829c913e036c6ff8ad5d21b8f96218426a
URL="https://download.kde.org/Attic/frameworks/6.13/qqc2-desktop-style-$VERSION.tar.xz"
PATCH="$(cd "$(dirname "$0")" && pwd)/patches/qqc2-desktop-style-6.17-event-listeners.patch"

INSTALLED="$(dpkg-query -W -f '${Version}' qml6-module-org-kde-desktop)"
if [ "${INSTALLED%%-*}" != "$VERSION" ]; then
    echo "qqc2-desktop-style is $INSTALLED here, this script patches $VERSION: update or drop it (6.17 has the fix)" >&2
    exit 1
fi
QT_QML="$(/usr/lib/qt6/bin/qtpaths --query QT_INSTALL_QML)"
PLUGIN=org/kde/qqc2desktopstyle/private/libqqc2desktopstyleplugin.so
test -f "$QT_QML/$PLUGIN"

WORK="$(mktemp -d)"
cd "$WORK"
curl -fsSL --retry 3 -o style.tar.xz "$URL"
echo "$SHA256  style.tar.xz" | sha256sum -c -
tar xf style.tar.xz
patch -d "qqc2-desktop-style-$VERSION" -p1 < "$PATCH"
cmake -S "qqc2-desktop-style-$VERSION" -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
install -m644 "$(find build -name libqqc2desktopstyleplugin.so -print -quit)" "$QT_QML/$PLUGIN"
echo "patched $QT_QML/$PLUGIN"
