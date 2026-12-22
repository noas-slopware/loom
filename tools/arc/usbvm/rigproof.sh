# Rig proof (no Loom code): does iso data flow host -> gadget through the patched dummy_hcd?
# The guest's own snd-usb-audio plays a counter pattern, the rig's recorder captures it on the gadget card.
. "$USBVM_DIR/gadget.sh"
fn=${1:-uac2}
load_hcd high || exit 1
node=$(gadget_up "$fn" 2 48000 async) || exit 1
echo "[rig] gadget at $node; uac1 attrs: $(ls /sys/kernel/config/usb_gadget/loomdac/functions/ | tr '\n' ' ')"
ls /sys/kernel/config/usb_gadget/loomdac/functions/*/
modprobe snd_usb_audio || exit 1
python3 -I "$USBVM_DIR/uevent_wait.py" add 5 >/dev/null
cat /proc/asound/cards
gcard=$(gadget_card)
hcard=$(sed -n 's/^ *\([0-9]\+\) \[\([^ ]*\) *\]: USB-Audio.*/\2/p' /proc/asound/cards | head -1)
echo "[rig] gadget card $gcard, host card $hcard"
python3 -I - <<'PY'
import struct
with open('/tmp/in.raw','wb') as f:
    f.write(b''.join(struct.pack('<hh', (i % 30000) + 1, -((i % 30000) + 1)) for i in range(48000 * 3)))
PY
# The rig's recorder (usbdac-test record), not arecord: a gadget's capture stalls until the host streams, which
# arecord's blocking read turns into EIO (README, "Capture").
mkfifo /tmp/rec.ready
"$USBVM_DIR/../../.tmp-usbvm/bin/usbdac-test" record --pcm "hw:CARD=$gcard,DEV=0" --slot 2 --rate 48000 --cap /tmp/cap.raw --ready /tmp/rec.ready &
rec=$!
read -r st </tmp/rec.ready
[ "$st" = recording ] || { echo "[rig] capture did not start: $st"; exit 1; }
aplay -q -D hw:CARD=$hcard,DEV=0 -f S16_LE -c 2 -r 48000 -t raw /tmp/in.raw
kill -INT $rec; wait $rec
ls -la /tmp/in.raw /tmp/cap.raw
python3 -I - <<'PY'
d = open('/tmp/cap.raw','rb').read(); src = open('/tmp/in.raw','rb').read()
nz = next((i for i in range(0, len(d), 4) if d[i:i+4] != b'\0\0\0\0'), None)
print('[rig] captured', len(d), 'bytes, first non-zero frame at', nz)
ok = nz is not None and d[nz:nz+len(src)] == src
print('[rig] bit-identical:', ok, 'nonzero bytes:', sum(1 for b in d if b))
raise SystemExit(0 if ok else 1)
PY
