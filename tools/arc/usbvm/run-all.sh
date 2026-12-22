#!/usr/bin/bash
# Runs the whole USB DAC VM test matrix (one throwaway guest per scenario) and prints a summary.
# Needs: KVM, qemu-system-x86_64, virtiofsd, the host kernel's vmlinuz/modules, clang/kernel headers
# for the iso-capable dummy_hcd. Nothing touches the host's USB, ALSA or PipeWire.
set -uo pipefail
here=$(dirname "$(readlink -f "$0")")
cd "$here"
./build-kmod.sh >/dev/null || exit 1
./build-host.sh >/dev/null || exit 1
declare -A runs=(
  [01-uac2-hs-44k1-16-gapless]="uac2 high 2 44100 async track=44100:2:int:1:3 track=44100:2:int:2:2"
  [02-uac2-hs-48k-96k-24-ratechange-volume]="uac2 high 3 48000+96000 async volume=0.6 track=48000:3:int:3:3 track=48000:3:int:4:2 track=96000:3:int:5:3 track=48000:2:int:6:2"
  [03-uac2-hs-192k-32]="uac2 high 4 192000 async track=192000:4:int:7:3 track=192000:3:int:8:2"
  [04-uac2-hs-48k-float]="uac2 high 3 48000 async track=48000:3:float24:9:3 track=48000:2:float16:10:2"
  [05-uac2-hs-dop-dcs]="uac2 high 3 176400 async track=176400:2:dop:11:3 track=176400:2:dcs:12:2"
  [06-uac2-hs-48k-24-60s-pitch]="uac2 high 3 48000 async pitch=1001000 track=48000:3:int:13:60"
  [07-uac1-hs-44k1-48k-16-volume]="uac1 high 2 44100+48000 adaptive volume=0.6 track=44100:2:int:14:3 track=48000:2:int:15:3"
  [08-uac2-fs-48k-16]="uac2 full 2 48000 async track=48000:2:int:16:3 track=48000:2:int:17:2"
  [09-uac2-hs-adaptive-44k1-24]="uac2 high 3 44100 adaptive track=44100:3:int:18:3"
  [11-uac2-fs-48k-16-pitch]="uac2 full 2 48000 async pitch=1002000 track=48000:2:int:20:10"
  [12-uac2-hs-pause-flush]="uac2 high 3 48000 async pause=1.5 flush=3 track=48000:3:int:21:5 track=48000:3:int:22:2"
  [13-uac1-fs-interval8-6k-resample]="uac1 full 2 44100+6000 adaptive realtime cap=6000 track=6000:2:int:23:2 track=44100:2:sine:440:3"
  [14-uac2-hs-48k-only-src]="uac2 high 3 48000 async cap=48000 track=44100:3:sine:1000:3 track=96000:2:sine:500:2"
  [15-uac2-hs-16bit-dither]="uac2 high 2 48000 async cap=48000 track=48000:4:sine:1000:3 track=48000:3:sine:700:2"
  [16-uac2-hs-dsd-to-pcm-96k]="uac2 high 3 96000+48000 async cap=96000 track=2822400:2:dsd:1000:3"
  [17-uac2-hs-96k-late-start]="uac2 high 3 96000 async startdelay=1 track=96000:3:int:24:2"
  [10-uac2-hs-unplug-asan]="uac2 high 3 48000 async unplug=2 track=48000:3:int:19:6"
)
only=${1:-}
summary=()
for name in $(printf '%s\n' "${!runs[@]}" | sort); do
    [ -n "$only" ] && [[ $name != *$only* ]] && continue
    args=${runs[$name]}
    echo "=== $name: $args"
    log=$(mktemp -p "$here/../../.tmp-usbvm")
    timeout 600 ./run-vm.py dac.sh $(tr " " "," <<<"$args") >"$log" 2>&1
    rc=$?
    res=$(grep -E '^RESULT' "$log" | tail -1)
    grep -E '^(VOLUME|CONFIGURED|SEGMENT|RESULT|UNPLUG|PAUSE|FLUSH|FEEDBACK|INEXACT|ON-START|CLOSED|TRACK|  |CHECK|PLAYABLE|CONVERT|TONE|REALTIME|MUSE)|\[capture\] |\[dac\]|USBVM-RESULT|\[run-vm\] qemu threads|ERROR|AddressSanitizer' "$log"
    cp "$log" "$here/../../.tmp-usbvm/logs/$name.log"; rm -f "$log"
    summary+=("$( [ $rc = 0 ] && echo PASS || echo FAIL )  $name")
done
echo; echo "=== summary"; printf '%s\n' "${summary[@]}"
