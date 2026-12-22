#!/usr/bin/env python3
"""Boot a throwaway QEMU/KVM guest on the host kernel and run one test scenario inside it.

The guest sees the host's root filesystem read-only through virtiofs (no writes ever reach the host),
gets its own devtmpfs, sysfs and tmpfs, and powers itself off when the scenario ends. QEMU runs with
-nodefaults: no network, no USB host controller, no audio backend, so nothing in the guest can reach
the host's USB devices or sound stack. See README.md.

usage: run-vm.py <scenario.sh> [args for the scenario...]
"""
import os
import socket
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
WORK = os.path.join(REPO, ".tmp-usbvm")


def runqueue_ms(pid):
    """Sum of the run-queue wait (second field of /proc/<pid>/task/*/schedstat, ns) of every thread of the process."""
    total = 0
    for t in os.listdir(f"/proc/{pid}/task"):
        try:
            with open(f"/proc/{pid}/task/{t}/schedstat") as f:
                total += int(f.read().split()[1])
        except (OSError, IndexError, ValueError):
            pass
    return total / 1e6


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    scenario = os.path.abspath(sys.argv[1])
    args = sys.argv[2:]
    kernel = f"/lib/modules/{os.uname().release}/vmlinuz"
    os.makedirs(os.path.join(WORK, "logs"), exist_ok=True)
    name = os.path.splitext(os.path.basename(scenario))[0] + ("-" + "-".join(args) if args else "")
    log_path = os.path.join(WORK, "logs", name + ".log")

    # virtiofsd gets an already listening socket, so QEMU can connect without waiting for anything.
    sock_path = os.path.join(WORK, f"vfs-{os.getpid()}.sock")
    if os.path.exists(sock_path):
        os.unlink(sock_path)
    listener = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    listener.bind(sock_path)
    listener.listen(1)
    vfs = subprocess.Popen(
        ["virtiofsd", "--fd", str(listener.fileno()), "--shared-dir", "/", "--readonly",
         "--sandbox", "none", "--cache", "auto", "--log-level", "error"],
        pass_fds=[listener.fileno()])
    listener.close()

    # Scenario arguments travel on the kernel command line (usbvm.args=a,b,c).
    cmdline = " ".join([
        "console=ttyS0", "rootfstype=virtiofs", "root=hostroot", "ro", "panic=-1", "loglevel=4",
        f"init={HERE}/guest-init.sh", "usbvm.test=1", f"usbvm.scenario={scenario}",
        f"usbvm.args={','.join(args)}" if args else "",
    ])
    qemu = [
        "qemu-system-x86_64", "-nodefaults", "-no-user-config", "-no-reboot", "-display", "none",
        "-machine", "q35,accel=kvm", "-cpu", "host", "-smp", "4", "-m", "3G",
        "-object", "memory-backend-memfd,id=mem,size=3G,share=on", "-numa", "node,memdev=mem",
        "-chardev", f"socket,id=vfs,path={sock_path}",
        "-device", "vhost-user-fs-pci,chardev=vfs,tag=hostroot",
        "-serial", "stdio", "-kernel", kernel, "-append", cmdline,
    ]
    started = time.monotonic()
    with open(log_path, "wb") as log:
        proc = subprocess.Popen(qemu, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
        base = None
        for line in proc.stdout:
            if base is None and line.startswith(b"[dac]"):
                base = runqueue_ms(proc.pid)   # the scenario starts: boot is over
            if b"USBVM-RESULT" in line:
                # How long the guest's threads were runnable but not running on the host (host load) during the scenario.
                note = f"[run-vm] qemu threads waited {runqueue_ms(proc.pid) - (base or 0):.0f} ms on the host's run queues during the scenario\n".encode()
                log.write(note); sys.stdout.buffer.write(note)
            log.write(line)
            sys.stdout.buffer.write(line)
            sys.stdout.flush()
        rc = proc.wait()
    vfs.wait()
    os.unlink(sock_path)
    print(f"[run-vm] qemu exit {rc} after {time.monotonic() - started:.1f} s, log {log_path}")
    with open(log_path, "rb") as log:
        text = log.read().decode(errors="replace")
    # The guest prints USBVM-RESULT PASS|FAIL as its last word.
    sys.exit(0 if "USBVM-RESULT PASS" in text else 1)


if __name__ == "__main__":
    main()
