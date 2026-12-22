# Sourced by the guest scenarios: the emulated USB DAC (configfs gadget on dummy_hcd).
# Guest only: refuses to run outside the test VM.
grep -qw usbvm.test=1 /proc/cmdline || { echo "gadget.sh: not in the usbvm guest, refusing" >&2; exit 2; }

KMOD=${USBVM_KMOD:-$USBVM_DIR/../../.tmp-usbvm/kmod/dummy_hcd.ko}
G=/sys/kernel/config/usb_gadget/loomdac

# load_hcd <high|full>: libcomposite + the iso-capable dummy_hcd build (tools/usbvm/dummy_hcd-iso.patch).
load_hcd() {
    modprobe libcomposite || return 1
    modprobe snd_pcm || return 1
    local hs=1; [ "$1" = full ] && hs=0
    insmod "$KMOD" is_high_speed=$hs || return 1
}

# gadget_up <uac1|uac2> <ssize bytes> <rates a,b,c> [sync async|adaptive] [extra attr=value ...]
# One playback path host -> gadget (the DAC side, "capture" in gadget words); no gadget -> host audio.
gadget_up() {
    local fn=$1 ssize=$2 rates=$3 sync=${4:-async}; shift 4 2>/dev/null || shift $#
    modprobe "usb_f_$fn" || return 1
    mkdir -p $G/strings/0x409 $G/configs/c.1/strings/0x409 || return 1
    echo 0x1209 >$G/idVendor; echo 0x10ad >$G/idProduct; echo 0x0100 >$G/bcdDevice
    echo "Loom Test" >$G/strings/0x409/manufacturer
    echo "Loom ${fn^^} Test DAC" >$G/strings/0x409/product
    echo "usbvm" >$G/strings/0x409/serialnumber
    echo "Loom test" >$G/configs/c.1/strings/0x409/configuration
    local F=$G/functions/$fn.dac
    mkdir -p $F || return 1
    echo 3 >$F/c_chmask
    echo "$rates" >$F/c_srate || return 1
    echo "$ssize" >$F/c_ssize
    echo 0 >$F/p_chmask
    [ -e $F/c_sync ] && echo "$sync" >$F/c_sync
    [ -e $F/c_volume_present ] && echo 1 >$F/c_volume_present
    [ -e $F/c_mute_present ] && echo 1 >$F/c_mute_present
    local kv; for kv in "$@"; do echo "${kv#*=}" >"$F/${kv%%=*}" || return 1; done
    ln -s $F $G/configs/c.1/ || return 1
    echo dummy_udc.0 >$G/UDC || return 1
    # Enumeration runs in the hub thread: wait for the device's uevent, then print its node.
    python3 -I "$USBVM_DIR/uevent_wait.py" add 20
}

# Prints the host-side /dev/bus/usb node of the gadget (found through sysfs, no bus scan).
dac_node() {
    local d
    for d in /sys/bus/usb/devices/*; do
        [ -e "$d/idVendor" ] || continue
        if [ "$(cat "$d/idVendor")" = 1209 ] && [ "$(cat "$d/idProduct")" = 10ad ]; then
            printf '/dev/bus/usb/%03d/%03d\n' "$(cat "$d/busnum")" "$(cat "$d/devnum")"
            return 0
        fi
    done
    return 1
}

# The gadget's ALSA card (UAC2Gadget / UAC1Gadget) for the recorder.
gadget_card() { sed -n 's/^ *\([0-9]\+\) \[\(UAC[12]Gadget\) *\].*/\2/p' /proc/asound/cards | head -1; }

gadget_unplug() { echo "" >$G/UDC; }
gadget_wait_gone() { python3 -I "$USBVM_DIR/uevent_wait.py" remove 20; }

# Kernel-side timeline of the gadget's capture path (ftrace, guest only), for the stall analysis (README "Capture"):
# the host starting/stopping the stream (u_audio_start/stop_capture), every OUT packet reaching u_audio
# (u_audio_iso_complete), every ALSA read returning (__snd_pcm_lib_xfer), ALSA's own "capture read timeout"
# (dynamic debug of pcm_lib.c) and markers the scenario writes. trace_mark <text> adds one.
T=/sys/kernel/tracing
trace_on() {
    mountpoint -q $T || mount -t tracefs tracefs $T || return 1
    mountpoint -q /sys/kernel/debug || mount -t debugfs debugfs /sys/kernel/debug
    echo mono >$T/trace_clock
    echo 65536 >$T/buffer_size_kb
    echo 'p:usbvm/cstart u_audio_start_capture' >>$T/kprobe_events || return 1
    echo 'p:usbvm/cstop u_audio_stop_capture' >>$T/kprobe_events
    echo 'p:usbvm/iso u_audio_iso_complete' >>$T/kprobe_events
    echo 'r:usbvm/read __snd_pcm_lib_xfer ret=$retval:s64' >>$T/kprobe_events
    echo 'p:usbvm/trig uac_pcm_trigger cmd=%si:s32' >>$T/kprobe_events
    echo 'p:usbvm/tick dummy_timer' >>$T/kprobe_events
    echo 1 >$T/events/usbvm/enable
    echo 'file pcm_lib.c +p' >/sys/kernel/debug/dynamic_debug/control
    echo 1 >$T/tracing_on
}
trace_mark() { [ -w $T/trace_marker ] && echo "$*" >$T/trace_marker; }
# Prints the timeline, condensed: markers, starts/stops, failed reads, the first and last OUT packet of each run of
# packets and every gap between packets longer than 20 ms, plus ALSA's timeout messages from the kernel log.
trace_report() {
    echo 0 >$T/tracing_on
    awk '
      /^#/ { next }
      { t = ""; for (i = 1; i <= NF; i++) if ($i ~ /^[0-9]+\.[0-9]+:$/) { t = substr($i, 1, length($i) - 1); break } }
      t == "" { next }
      / iso: \(/ { if (last == "" || t - last > 0.020) { if (last != "") printf "TRACE %.6f packets stop (%d), next after %.1f ms\n", last, n, (t - last) * 1000; printf "TRACE %.6f packets run\n", t; n = 0 } last = t; n++; next }
      / read: \(/ { if (!reads++) printf "TRACE %.6f first read returned\n", t; if ($0 ~ /ret=-/ && $0 !~ /ret=-11$/) { sub(/.*ret=/, ""); printf "TRACE %.6f read returned %s\n", t, $0 } next }
      / tick: \(/ { if (!ticks++) t0 = t; t1 = t; next }
      / trig: \(/ { sub(/.*cmd=/, ""); printf "TRACE %.6f trigger %s (1 start, 0 stop)\n", t, $0; next }
      / cstart: \(/ { printf "TRACE %.6f u_audio_start_capture\n", t; next }
      / cstop: \(/ { printf "TRACE %.6f u_audio_stop_capture\n", t; next }
      /tracing_mark_write:/ { sub(/.*tracing_mark_write: /, ""); printf "TRACE %.6f mark %s\n", t, $0; next }
      END { if (last != "") printf "TRACE %.6f packets stop (%d)\n", last, n
            if (ticks > 1) printf "TRACE bus: %d dummy_hcd ticks in %.3f s = %.0f per second (USB: 8000)\n", ticks, t1 - t0, (ticks - 1) / (t1 - t0) }
    ' $T/trace
    dmesg | grep -E 'timeout \(DMA or IRQ trouble' | sed 's/^/TRACE-KERNEL /'
}
