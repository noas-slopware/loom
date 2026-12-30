#!/bin/bash
# licenses.sh: the notices of everything that is linked into Loom Legacy, as $LOOM_OS9/build/LoomLegacy-licenses.txt.
. "$(dirname "$0")/env.sh"
O=$B/build/LoomLegacy-licenses.txt M=$B/medialibs L=$B/raat-endpoint/src/third_party G=$B/Retro68
mkdir -p $B/licenses
[ -s $B/licenses/unicode.txt ] || curl -fsSL https://www.unicode.org/license.txt -o $B/licenses/unicode.txt
[ -s $B/licenses/newlib.txt ] || curl -fsSL "https://sourceware.org/git/?p=newlib-cygwin.git;a=blob_plain;f=COPYING.NEWLIB;hb=HEAD" -o $B/licenses/newlib.txt
part() {   # title, where it comes from, files
    printf '\n%s\n%s\n%s\n%s\n\n' "$(printf '=%.0s' {1..78})" "$1" "$2" "$(printf '=%.0s' {1..78})"
    shift 2
    for f; do [ -r "$f" ] || { echo "FAIL $f" >&2; exit 1; }; cat "$f"; echo; done
}
{
    echo "Loom Legacy is free software under the GNU General Public License, version 3 or later."
    echo "Source: https://github.com/noas-slopware/loom, branch macos9. It contains the works below."
    part "Loom" "GPL 3 or later" "$W/LICENSE"
    part "raat-endpoint 1.0.0" "https://github.com/noas-slopware/raat-endpoint" "$B/raat-endpoint/LICENSE"
    part "Lua 5.3.6" "https://www.lua.org" <(sed -n '/^\* Copyright (C)/,/^\*\*\*/p' "$L/lua-5.3.6/lua.h" | grep -v '^\*\*\*' | sed 's/^\* \?//')
    part "cJSON" "https://github.com/DaveGamble/cJSON" "$L/cjson/LICENSE"
    part "JSON for Modern C++" "https://github.com/nlohmann/json" "${NLOHMANN_LICENSE:-/usr/share/licenses/nlohmann-json/LICENSE.MIT}"
    part "Mbed TLS 3.6.8" "https://github.com/Mbed-TLS/mbedtls" "$B/mbedtls/src/LICENSE"
    part "TagLib 2.3.2" "https://taglib.org" "$M/src-taglib/COPYING.LGPL" "$M/src-taglib/COPYING.MPL"
    part "libjpeg-turbo 3.2.1" "https://libjpeg-turbo.org. This software is based in part on the work of the Independent JPEG Group." "$M/src-jpeg/LICENSE.md" "$M/src-jpeg/README.ijg"
    part "libpng 1.6.59" "http://www.libpng.org/pub/png/libpng.html" "$M/src-png/LICENSE"
    part "libwebp 1.6.0" "https://chromium.googlesource.com/webm/libwebp" "$M/src-webp/COPYING"
    part "libtiff 4.7.2" "https://libtiff.gitlab.io/libtiff" "$M/src-tiff/LICENSE.md"
    part "giflib 5.2.2" "https://giflib.sourceforge.net" "$M/src-gif/COPYING"
    part "zlib 1.3.1" "https://zlib.net" "$M/src-zlib/LICENSE"
    part "SerenityOS emoji" "https://github.com/SerenityOS/serenity" "$W/third_party/serenity-emoji/LICENSE"
    part "Lucide (the icon)" "https://lucide.dev" "$W/assets/icons/LICENSE.lucide"
    part "Certificates of Mozilla's CA program" "MPL 2.0, https://www.mozilla.org/MPL/2.0/" <(echo "https://wiki.mozilla.org/CA")
    part "Unihan data" "https://www.unicode.org/license.txt" "$B/licenses/unicode.txt"
    part "newlib" "https://sourceware.org/newlib" "$B/licenses/newlib.txt"
    part "GCC's libraries and Retro68's runtime" "GPL 3 with the GCC Runtime Library Exception" "$G/COPYING.RUNTIME"
} > "$O" && echo "$O"
