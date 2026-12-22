# Guest scenario: prints the emulated DACs' raw configuration descriptors (hex) for the app's parser tests.
. "$USBVM_DIR/gadget.sh"
fn=$1 speed=$2 ssize=$3 rates=${4//+/,} sync=$5
load_hcd "$speed" || exit 1
node=$(gadget_up "$fn" "$ssize" "$rates" "$sync") || exit 1
for d in /sys/bus/usb/devices/*; do
    [ "$(cat "$d/idVendor" 2>/dev/null)" = 1209 ] || continue
    # sysfs "descriptors": the 18-byte device descriptor, then the raw configuration descriptor.
    echo "DESCRIPTORS $fn $speed $(tail -c +19 "$d/descriptors" | od -An -v -tx1 | tr -d ' \n')"
done
