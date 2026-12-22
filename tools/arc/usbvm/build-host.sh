#!/usr/bin/bash
# Builds usbdac-test for this Linux host from the app's own native sources:
# android/app/src/main/cpp/usbdac (the driver) + android/app/src/main/cpp/libusb (vendored libusb 1.0.30).
# Output: .tmp-usbvm/bin/usbdac-test and usbdac-test-asan (AddressSanitizer, for the unplug run).
set -euo pipefail
here=$(dirname "$(readlink -f "$0")")
repo=$(readlink -f "$here/../..")
cpp=$repo/android/app/src/main/cpp
out=$repo/.tmp-usbvm/bin
mkdir -p "$out"
lu=$cpp/libusb/libusb
csrc=("$lu/core.c" "$lu/descriptor.c" "$lu/hotplug.c" "$lu/io.c" "$lu/strerror.c" "$lu/sync.c"
      "$lu/os/events_posix.c" "$lu/os/threads_posix.c" "$lu/os/linux_usbfs.c" "$lu/os/linux_netlink.c")
xsrc=("$cpp/usbdac/uac_desc.cpp" "$cpp/usbdac/usbdac.cpp" "$cpp/muse/muse.cpp" "$here/usbdac-test.cpp")
# MUSE (the app's libarcmuse sources) with the vendored libsoxr, for the converted-track scenarios.
sx=$cpp/soxr
ssrc=("$sx/soxr.c" "$sx/data-io.c" "$sx/dbesi0.c" "$sx/filter.c" "$sx/fft4g64.c" "$sx/cr.c" "$sx/cr32.c" "$sx/cr64.c" "$sx/fft4g32.c")
build() {   # build <name> <extra flags...>
    local name=$1; shift
    local o=$out/obj-$name; mkdir -p "$o"
    local objs=()
    for f in "${csrc[@]}"; do
        gcc -std=gnu11 -O2 -g -fPIC -pthread "$@" -I"$cpp/libusb/android" -I"$lu" -I"$lu/os" -w -c "$f" -o "$o/$(basename "$f").o"
        objs+=("$o/$(basename "$f").o")
    done
    for f in "${ssrc[@]}"; do
        gcc -O2 -g -fPIC "$@" -DSOXR_LIB -I"$sx" -w -c "$f" -o "$o/soxr-$(basename "$f").o"
        objs+=("$o/soxr-$(basename "$f").o")
    done
    for f in "${xsrc[@]}"; do
        g++ -std=c++17 -O2 -g -pthread -Wall -Wextra "$@" -I"$cpp/usbdac" -I"$cpp/muse" -I"$sx" -I"$lu" -c "$f" -o "$o/$(basename "$f").o"
        objs+=("$o/$(basename "$f").o")
    done
    g++ -pthread "$@" "${objs[@]}" -lasound -lm -o "$out/$name"
    echo "built $out/$name"
}
build usbdac-test
build usbdac-test-asan -fsanitize=address -fno-omit-frame-pointer
