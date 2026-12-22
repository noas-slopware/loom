#!/usr/bin/bash
# PID 1 inside the test guest (run-vm.py). The root filesystem is the host's, read-only over virtiofs;
# everything writable here is guest-private tmpfs. Runs one scenario, prints USBVM-RESULT, powers off.
export PATH=/usr/bin:/usr/sbin:/bin:/sbin
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev          # the guest's own device nodes, never the host's
mount -t tmpfs tmpfs /tmp
mount -t tmpfs tmpfs /run
mount -t configfs configfs /sys/kernel/config
mkdir -p /dev/pts /dev/shm && mount -t devpts devpts /dev/pts && mount -t tmpfs tmpfs /dev/shm
export HOME=/tmp TMPDIR=/tmp
mkfifo /run/hold   # see the end

arg() { tr ' ' '\n' </proc/cmdline | sed -n "s/^$1=//p"; }
SCENARIO=$(arg usbvm.scenario)
IFS=, read -r -a ARGS <<<"$(arg usbvm.args)"
USBVM_DIR=$(dirname "$(readlink -f "$0")")
export USBVM_DIR

echo "[guest] kernel $(uname -r), scenario $SCENARIO ${ARGS[*]}"
result=FAIL
if bash "$SCENARIO" "${ARGS[@]}"; then result=PASS; fi
echo "USBVM-RESULT $result"
sync
echo o >/proc/sysrq-trigger
# PID 1 must not exit while the power-off runs: block on a tmpfs fifo (a bash builtin, no host filesystem access).
read -r _ </run/hold
