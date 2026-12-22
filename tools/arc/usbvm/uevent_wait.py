#!/usr/bin/env python3
"""Guest helper: block on kernel uevents until the test DAC (1209:10ad) shows up or goes away.

usage: uevent_wait.py add|remove [timeout_s]
add: prints /dev/bus/usb/BBB/DDD once the device node exists. remove: returns once it is gone.
Event driven (NETLINK_KOBJECT_UEVENT), the timeout only bounds a broken run.
"""
import glob
import os
import select
import socket
import sys
import time

NETLINK_KOBJECT_UEVENT = 15
VID, PID = "1209", "10ad"


def present():
    for d in glob.glob("/sys/bus/usb/devices/*"):
        try:
            if open(d + "/idVendor").read().strip() == VID and open(d + "/idProduct").read().strip() == PID:
                node = "/dev/bus/usb/%03d/%03d" % (int(open(d + "/busnum").read()), int(open(d + "/devnum").read()))
                if os.path.exists(node):
                    return node
        except OSError:
            pass
    return None


def main():
    want = sys.argv[1]
    timeout = float(sys.argv[2]) if len(sys.argv) > 2 else 20.0
    s = socket.socket(socket.AF_NETLINK, socket.SOCK_DGRAM, NETLINK_KOBJECT_UEVENT)
    s.bind((0, 1))  # subscribe first, then look, so no event is missed
    deadline = time.monotonic() + timeout
    while True:
        node = present()
        if want == "add" and node:
            print(node)
            return 0
        if want == "remove" and not node:
            return 0
        left = deadline - time.monotonic()
        if left <= 0 or not select.select([s], [], [], left)[0]:
            print(f"uevent_wait: timeout waiting for {want}", file=sys.stderr)
            return 1
        s.recv(65536)


if __name__ == "__main__":
    sys.exit(main())
