#!/bin/bash
# libs.sh [names]: the libraries for Mac OS 9, from the sources in $LOOM_OS9/medialibs/src-* and mbedtls/src. Prints problems only.
# Names: zlib jpeg png webp taglib tiff gif fs mbedtls raat.
. "$(dirname "$0")/env.sh"
M=$B/medialibs; mkdir -p $M $B/tmp; export TMPDIR=$B/tmp
TC=$(find $T -name 'retrocarbon.toolchain.cmake' | head -1)
F="$CPU"
one() { n=$1; shift; local F="$F"; [ $n = tiff ] && F="$F -D__int64_t_defined=1"; [ $n = jpeg ] && F="$F -DNO_GETENV"; { cmake -G Ninja -S $M/src-$n -B $M/b-$n -DCMAKE_TOOLCHAIN_FILE=$TC -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
  "-DCMAKE_C_FLAGS=$F" "-DCMAKE_CXX_FLAGS=$F" -DCMAKE_C_FLAGS_RELEASE=-O2 -DCMAKE_CXX_FLAGS_RELEASE=-Os -DBUILD_SHARED_LIBS=OFF -DCMAKE_INSTALL_PREFIX=$M/out -DCMAKE_PREFIX_PATH=$M/out -DCMAKE_FIND_ROOT_PATH=$M/out -DCMAKE_POLICY_VERSION_MINIMUM=3.5 "$@" && cmake --build $M/b-$n -- -k 0 && cmake --install $M/b-$n; } > $M/$n.log 2>&1 && echo "ok   $n" || { echo "FAIL $n"; grep -E 'error|Error' $M/$n.log | sort | uniq -c | sort -rn | cut -c1-220 | head -${MAX:-6}; }; }
want() { [ -z "$LIST" ] || [[ " $LIST " == *" $1 "* ]]; }
LIST="$*"
# TagLib: 64-bit offsets (off_t is a 32-bit long here) and buffers that suit a disk; its own are 1 KB.
python3 -I - $M/src-taglib/taglib/toolkit <<'P'
import sys,re
def sub(f,a,b):
    p=sys.argv[1]+"/"+f; s=open(p).read()
    if b in s: return
    assert s.count(a)==1,(f,a); open(p,"w").write(s.replace(a,b))
sub("tfilestream.cpp","  return 128 * 1024;\n}","  return 512 * 1024;\n}")
sub("tfilestream.cpp","""    return fopen(path, readOnly ? "rb" : "rb+");""","""    FILE *f = fopen(path, readOnly ? "rb" : "rb+");
    if(f) setvbuf(f, nullptr, _IOFBF, 16 * 1024);
    return f;""")
# fread goes through the 16 KB buffer however much is asked for, 1 ms each; a big piece is read into its place in one go.
sub("tfilestream.cpp","""    return fread(buffer.data(), sizeof(char), buffer.size(), file);""","""    if(buffer.size() >= 64 * 1024) {
      const off_t at = ftello(file);
      if(at >= 0 && fflush(file) == 0) {
        const ssize_t n = pread(fileno(file), buffer.data(), buffer.size(), at);
        if(n >= 0 && fseeko(file, at + n, SEEK_SET) == 0)
          return static_cast<size_t>(n);
        fseeko(file, at, SEEK_SET);
      }
    }
    return fread(buffer.data(), sizeof(char), buffer.size(), file);""")
assert "using offset_t = long long;" in open(sys.argv[1]+"/taglib.h").read()
P
want zlib && one zlib -DZLIB_BUILD_EXAMPLES=OFF
want jpeg && one jpeg -DWITH_SIMD=0 -DENABLE_SHARED=0 -DWITH_TURBOJPEG=0 -DWITH_TOOLS=0 -DWITH_TESTS=0 -DCMAKE_SYSTEM_PROCESSOR=powerpc &
want png && one png -DPNG_SHARED=OFF -DPNG_TESTS=OFF -DPNG_TOOLS=OFF -DPNG_FRAMEWORK=OFF -DPNG_HARDWARE_OPTIMIZATIONS=OFF -DZLIB_INCLUDE_DIR=$M/out/include -DZLIB_LIBRARY=$M/out/lib/libz.a &
want webp && one webp -DWEBP_BUILD_ANIM_UTILS=OFF -DWEBP_BUILD_CWEBP=OFF -DWEBP_BUILD_DWEBP=OFF -DWEBP_BUILD_GIF2WEBP=OFF -DWEBP_BUILD_IMG2WEBP=OFF -DWEBP_BUILD_VWEBP=OFF -DWEBP_BUILD_WEBPINFO=OFF -DWEBP_BUILD_WEBPMUX=OFF -DWEBP_BUILD_EXTRAS=OFF -DWEBP_BUILD_LIBWEBPMUX=OFF -DWEBP_USE_THREAD=OFF -DWEBP_ENABLE_SIMD=OFF &
want taglib && one taglib -DBUILD_TESTING=OFF -DBUILD_EXAMPLES=OFF -DBUILD_BINDINGS=OFF -DWITH_ZLIB=OFF -DWITH_SHORTEN=OFF -DWITH_TRUEAUDIO=OFF -DWITH_MOD=OFF -DWITH_MATROSKA=OFF -DWITH_ASF=OFF -DTRACE_IN_RELEASE=OFF &
wait
want tiff && one tiff -Dtiff-tools=OFF -Dtiff-tests=OFF -Dtiff-contrib=OFF -Dtiff-docs=OFF -Dtiff-cxx=OFF -Dld-version-script=OFF -Dlzma=OFF -Dzstd=OFF -Dwebp=OFF -Djbig=OFF -Dlerc=OFF -Dlibdeflate=OFF -DZLIB_INCLUDE_DIR=$M/out/include -DZLIB_LIBRARY=$M/out/lib/libz.a -DJPEG_INCLUDE_DIR=$M/out/include -DJPEG_LIBRARY=$M/out/lib/libjpeg.a
want gif && { mkdir -p $M/b-gif; cd $M/src-gif; for f in dgif_lib gifalloc gif_err openbsd-reallocarray gif_hash egif_lib; do $CC $F -O2 -carbon -c $f.c -o $M/b-gif/$f.o 2>&1 | grep error; done; $T/bin/powerpc-apple-macos-ar rcs $M/out/lib/libgif.a $M/b-gif/*.o && cp gif_lib.h $M/out/include/ && echo "ok   gif"; }

# libstdc++'s filesystem again, now that there is a <dirent.h>. Linked before libstdc++.a.
want fs && { L=$B/Retro68/gcc/libstdc++-v3/src O=$M/fs; mkdir -p $O/bits; : > $O/bits/largefile-config.h
printf '%s\n' '#include <bits/c++config.h>' '#define _GLIBCXX_HAVE_DIRENT_H 1' '#define _GLIBCXX_HAVE_STRUCT_DIRENT_D_TYPE 1' '#undef _GLIBCXX_HAVE_OPENAT' '#undef _GLIBCXX_HAVE_UNLINKAT' \
  '#define _GLIBCXX_USE_SENDFILE 1' '#define NEED_DO_COPY_FILE' '#define NEED_DO_SPACE' > $O/fix.h
for f in fs_dir fs_ops; do $CXX -std=gnu++17 -Os $CPU -include $O/fix.h -I$O -I$W/src/base/os9/compat -I$L/filesystem -I$L/c++17 -c $L/c++17/$f.cc -o $O/$f.o 2>&1 | grep -E 'error|warning'; done; echo "ok   fs"; }

want mbedtls && { cd $B/mbedtls && mkdir -p o gen && ls src/library/*.c | xargs -P "$(nproc)" -n1 bash -c 'n=$(basename $0 .c); $CACHE $CC -O2 $CPU -carbon ${DBG:-} -DTARGET_API_MAC_CARBON=1 "-DMBEDTLS_CONFIG_FILE=\"base/os9/MbedConfig.h\"" -I$W/src -Isrc/include -Isrc/library -c $0 -o o/$n.o 2>o/$n.log || { echo "FAIL $n"; grep -m1 -E "error[: ]" o/$n.log; }'
[ -s gen/Roots.cpp ] || python3 -I $W/tools/os9-roots.py /etc/ssl/certs/ca-certificates.crt gen/Roots.cpp; echo "ok   mbedtls"; }
# The RAAT endpoint: all of it but what src/daemon2/raat-os9 replaces.
want raat && { cd $B/raat-endpoint && mkdir -p o && { printf 'src/%s.c\n' lib util ll stream session lbuffer lstream luv loutput devserver manager sood third_party/cjson/cJSON; ls src/third_party/lua-5.3.6/*.c | grep -vE '/luac?\.c$'; } |
  xargs -P "$(nproc)" -n1 bash -c 'n=$(basename $0 .c); case $0 in */lua-*) n=lua_$n; X=-DLUA_COMPAT_5_2;; */cjson/*) X=;; *) X="-I$W/src/daemon2/raat-os9/include -include raat_os9.h";; esac
    $CACHE $CC -std=gnu11 -Os -w $CPU -carbon -DTARGET_API_MAC_CARBON=1 $X -Isrc -c $0 -o o/$n.o 2>o/$n.log || { echo "FAIL $n"; grep -m3 -E "error[: ]" o/$n.log; }'; echo "ok   raat"; }
true
