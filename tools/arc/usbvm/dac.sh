# Guest scenario: the Loom driver (usbdac-test, built from the app's native sources) against the
# emulated DAC. Args (comma separated on run-vm.py's command line):
#   <uac1|uac2> <high|full> <ssize bytes> <rates a+b+c> <async|adaptive> [option...]
#   options: startdelay=SEC (start the host side this much after the capture), trace (kernel timeline), track=RATE:BYTES:KIND:SEED:SECONDS (repeatable), pitch=N (gadget Capture Pitch, 1000000 = nominal),
#            volume=L (0..1), pause=SEC (pause 0.5 s, resume), flush=SEC (flush during track 1, then track 2),
#            unplug=SEC (clear the UDC mid-stream; ASan build), cap=RATE (capture rate when MUSE converts the first
#            track), realtime (the bus must carry the audio in real time: packet scheduling per bInterval)
. "$USBVM_DIR/gadget.sh"
fn=$1 speed=$2 ssize=$3 rates=${4//+/,} sync=$5; shift 5
BIN=$USBVM_DIR/../../.tmp-usbvm/bin/usbdac-test
tracks=() play=() check=() pitch= unplug= cap= trace= startdelay= arecord=
for o in "$@"; do
    case $o in
        track=*) tracks+=(--track "${o#track=}") ;;
        pitch=*) pitch=${o#pitch=} ;;
        volume=*) play+=(--volume "${o#volume=}") ;;
        pause=*) play+=(--pause-at "${o#pause=}") ;;
        flush=*) play+=(--flush-at "${o#flush=}"); check+=(--cut 1) ;;
        unplug=*) unplug=${o#unplug=}; BIN=$BIN-asan; play+=(--unplug-at "$unplug" --udc "$G/UDC") ;;
        cap=*) cap=${o#cap=} ;;
        realtime) play+=(--realtime) ;;
        trace) trace=1 ;;
        arecord) arecord=1 ;;
        startdelay=*) startdelay=${o#startdelay=} ;;
    esac
done
load_hcd "$speed" || exit 1
node=$(gadget_up "$fn" "$ssize" "$rates" "$sync") || { echo "gadget did not enumerate"; exit 1; }
card=$(gadget_card)
case $ssize in 2) fmt=S16_LE ;; 3) fmt=S24_3LE ;; 4) fmt=S32_LE ;; esac
first=${cap:-${tracks[1]%%:*}}
echo "[dac] $fn $speed speed, ${ssize}-byte slots, rates $rates, $sync; device $node, gadget card $card"
[ -n "$pitch" ] && play+=(--on-start "amixer -q -c $card cset iface=PCM,name='Capture Pitch 1000000' $pitch")
[ -n "$trace" ] && { trace_on || echo "[dac] tracing unavailable"; }
trace_mark "capture start"
REC=$USBVM_DIR/../../.tmp-usbvm/bin/usbdac-test
if [ -n "$arecord" ]; then   # the old capture, kept to show its failure (README, Capture)
    arecord -D "hw:CARD=$card,DEV=0" -f "$fmt" -c 2 -r "$first" -t raw /tmp/cap.raw 2>/tmp/arecord.err &
    rec=$!
else
    # The DAC side records until SIGINT and tells the scenario when it is capturing (a blocking fifo read, no polling).
    mkfifo /tmp/rec.ready
    "$REC" record --pcm "hw:CARD=$card,DEV=0" --slot "$ssize" --rate "$first" --cap /tmp/cap.raw --ready /tmp/rec.ready 2>/tmp/arecord.err &
    rec=$!
    read -r st </tmp/rec.ready
    [ "$st" = recording ] || { echo "[dac] capture did not start: $st"; wait $rec; sed 's/^/[capture] /' /tmp/arecord.err; exit 1; }
fi
[ -n "$startdelay" ] && sleep "$startdelay"   # the host starts streaming this much later (README, Capture)
trace_mark "play exec"
"$BIN" play --dev "$node" "${play[@]}" "${tracks[@]}" | tee /tmp/play.out
prc=${PIPESTATUS[0]}
trace_mark "play exit"
# The DAC's playable rates and depth as the driver read them: the checker plans converted tracks the same way.
playable=$(sed -n 's/^PLAYABLE rates \(.*\) bits \([0-9]*\)$/\1/p' /tmp/play.out | tr ' ' '+')
dacbits=$(sed -n 's/^PLAYABLE rates .* bits \([0-9]*\)$/\1/p' /tmp/play.out)
[ -n "$playable" ] && check+=(--dac-rates "$playable" --dac-bits "$dacbits")
rrc=0
if kill -INT $rec 2>/dev/null; then wait $rec; rrc=$?; else wait $rec; rrc=$?; echo "[dac] the capture ended before playback did (rc $rrc)"; fi
[ -n "$arecord" ] && rrc=0   # arecord's own status after SIGINT says nothing; its capture is checked below
[ -n "$trace" ] && trace_report
[ -s /tmp/arecord.err ] && sed 's/^/[capture] /' /tmp/arecord.err
if [ -n "$unplug" ]; then
    gadget_wait_gone && echo "[dac] device node gone after unplug"
    "$BIN" check --prefix --cap /tmp/cap.raw --slot "$ssize" "${tracks[@]}"
    crc=$?
else
    amixer -c "$card" contents | grep -A2 -i volume | head -6
    "$BIN" check --cap /tmp/cap.raw --slot "$ssize" "${check[@]}" "${tracks[@]}"
    crc=$?
fi
echo "[dac] play rc=$prc capture rc=$rrc check rc=$crc"
[ $prc = 0 ] && [ $rrc = 0 ] && [ $crc = 0 ]
