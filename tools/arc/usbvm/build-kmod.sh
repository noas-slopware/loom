#!/usr/bin/bash
# Builds the iso-capable dummy_hcd for the test guest only (never loaded on the host):
# upstream dummy_hcd.c of the running kernel + dummy_hcd-iso.patch, out of tree, into .tmp-usbvm/kmod.
# Upstream dummy_hcd fails every isochronous URB ("We don't support isochronous"), so a USB Audio
# gadget enumerates but no audio would ever flow without this.
set -euo pipefail
here=$(dirname "$(readlink -f "$0")")
out=$here/../../.tmp-usbvm/kmod
rel=$(uname -r)
ver=v${rel%%-*}                      # 7.3.7-2-cachyos -> v7.3.7
mkdir -p "$out"
src=$out/dummy_hcd-$ver.c
[ -s "$src" ] || curl -sfL -o "$src" "https://raw.githubusercontent.com/gregkh/linux/$ver/drivers/usb/gadget/udc/dummy_hcd.c"
cp "$src" "$out/dummy_hcd.c"
patch -s -d "$out" -p0 dummy_hcd.c <"$here/dummy_hcd-iso.patch"
echo 'obj-m := dummy_hcd.o' >"$out/Kbuild"
llvm=; grep -q '^CONFIG_CC_IS_CLANG=y' "/lib/modules/$rel/build/.config" && llvm=LLVM=1
make -s -C "/lib/modules/$rel/build" M="$(readlink -f "$out")" $llvm modules
echo "built $out/dummy_hcd.ko"
