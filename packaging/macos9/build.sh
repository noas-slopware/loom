#!/bin/bash
# build.sh NAME main.cpp [more.cpp ...]: Loom's backend and Mac OS 9 parts with that main, as $LOOM_OS9/build/NAME.bin (MacBinary).
# FLAGS: more compiler flags; OUT: another place for the objects; TITLE: the file's name on the Mac (NAME). Prints problems only.
set -o pipefail
. "$(dirname "$0")/env.sh"
N=$1; shift
VERSION=${VERSION:-$(git -C "$W" describe --tags --abbrev=0 --match 'v*' | sed 's/^v//; s/-beta\./beta/')}   # 1.0.0beta10
O=${OUT:-$B/build/o}; mkdir -p "$O" $B/tmp; export O TMPDIR=$B/tmp
export DEFS="-DLOOM_OS9 -DLOOM_HAS_RAAT_ENDPOINT -DTARGET_API_MAC_CARBON=1 -D__TM_GMTOFF=tm_gmtoff -D__TM_ZONE=tm_zone -DLOOM_VERSION=\"$VERSION\" -DMBEDTLS_CONFIG_FILE=\"base/os9/MbedConfig.h\" $FLAGS"
export DIRS="-I$W/src/base/os9/compat -I$W/src -I$B/build/inc -I$B/mbedtls/src/include -I$B/medialibs/out/include"
export RAAT="-I$W/src/daemon2/raat-os9/include -I$B/raat-endpoint/src"
# Header only, and made for any system; the build machine's will do.
mkdir -p $B/build/gen $B/build/inc; ln -sfn "${NLOHMANN:-/usr/include/nlohmann}" $B/build/inc/nlohmann
one() {
    local f=$1 n opt=-Os
    n=${f#"$W"/}; n=${n//\//_}
    case $f in *ExportCover2.cpp) opt=-O2;; esac   # pixels
    case $f in */raat-os9/*) opt="$opt $RAAT";; */RaatEndpointManager2.cpp) opt="$opt -I$B/raat-endpoint/src";; esac
    $CACHE $CXX -std=gnu++23 $opt $CPU -carbon $DEFS $DIRS -c "$f" -o "$O/$n.o" > "$O/$n.log" 2>&1 || { echo "FAIL $n"; grep -m2 error "$O/$n.log"; }
}
export -f one
D=$W/src/roon/intern/data SCHEMA=$B/build/gen/SchemaData.cpp
[ $SCHEMA -nt $D/struct-schemas.json ] && [ $SCHEMA -nt $D/struct-schemas-extra.json ] ||
    cmake -DOUTPUT=$SCHEMA -DNAMESPACE=loom::intern2::schemadata "-DENTRIES=structSchemas=$D/struct-schemas.json;structSchemasExtra=$D/struct-schemas-extra.json" \
        -P $W/src/roon2/EmbedFiles.cmake || exit 1
EMOJI=$B/build/gen/EmojiData.cpp
[ $EMOJI -nt $W/third_party/serenity-emoji/emoji.png ] && [ $EMOJI -nt $W/tools/gen-macos9-emoji.py ] ||
    python3 $W/tools/gen-macos9-emoji.py code $W/third_party/serenity-emoji $EMOJI || exit 1
mapfile -t FILES < <(sed "s#^#$W/#" "$W/packaging/macos9/sources.txt"; echo "$SCHEMA"; echo $EMOJI; echo $B/mbedtls/gen/Roots.cpp; for f; do realpath "$f"; done)
E=$(printf '%s\n' "${FILES[@]}" | xargs -P "${JOBS:-$(nproc)}" -I{} bash -c 'one {}')
[ -z "$E" ] || { echo "$E"; exit 1; }
cd $B/build || exit 1
OBJ=(); for f in "${FILES[@]}"; do n=${f#"$W"/}; OBJ+=("$O/${n//\//_}.o"); done
$CXX -carbon -Wl,--gc-sections -o $N.xcoff "${OBJ[@]}" $B/mbedtls/o/*.o $B/raat-endpoint/o/*.o $B/medialibs/fs/*.o -L$B/medialibs/out/lib \
    -ltag -ltiff -ljpeg -llibpng16_static -lwebpdecoder -lgif -lzlibstatic $LIBS > $N.link.log 2>&1 ||
    { grep -E 'undefined|error|multiple' $N.link.log | head -20; echo "FAIL link"; exit 1; }
# 'vers': major, minor and bug fix, stage, number of the beta
[[ $VERSION =~ ^([0-9]+)\.([0-9])\.([0-9])(beta([0-9]+))?$ ]] || { echo "FAIL version $VERSION"; exit 1; }
V=("-DVERS_MAJOR=0x${BASH_REMATCH[1]}" "-DVERS_MINOR=0x${BASH_REMATCH[2]}${BASH_REMATCH[3]}" "-DVERS_STAGE=$([ -n "${BASH_REMATCH[4]}" ] && echo 0x60 || echo 0x80)" "-DVERS_BUILD=${BASH_REMATCH[5]:-0}" "-DVERS_SHORT=\"${VERSION/beta/b}\"")
$T/bin/MakePEF $N.xcoff -o $N.pef &&
python3 - $N.pef $B <<'P' &&   # the libraries' failed-assertion messages name this computer's folders
import sys
data = open(sys.argv[1], 'rb').read(); here = sys.argv[2].encode()
open(sys.argv[1], 'wb').write(data.replace(here, b'.'.ljust(len(here), b'/')))
P
$T/bin/Rez -DTARGET_API_MAC_CARBON=1 $W/packaging/macos9/app.r -I$T/powerpc-apple-macos/RIncludes "-DCFRAG_NAME=\"$N\"" "${V[@]}" -o $N.bin -t APPL -c "${CREATOR:-????}" --data $N.pef &&
python3 - $N.bin "${TITLE:-$N}" <<'P'   # the Finder looks for the icon when the bundle bit is set (MacBinary: name at 1, flags at 73, checksum at 124)
import sys, binascii
with open(sys.argv[1], 'r+b') as f:
    h = bytearray(f.read(128)); h[73] |= 0x20
    name = sys.argv[2].encode('mac_roman'); assert 0 < len(name) < 32
    h[1:65] = bytes([len(name)]) + name.ljust(63, b'\0')
    h[124:126] = binascii.crc_hqx(bytes(h[:124]), 0).to_bytes(2, 'big')
    f.seek(0); f.write(h)
P
