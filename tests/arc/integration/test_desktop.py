#!/usr/bin/env python3
"""arcd with real desktop pieces, all private to the test:

  audio  - a private PipeWire + WirePlumber (null sink on a dummy driver, every hardware monitor
           off: the config is a copy of ~/.local/share/arc-test-audio/config), arcd pointed at it
           with PIPEWIRE_RUNTIME_DIR. Checks real-time pacing and ~0 idle CPU.
  mpris  - a private dbus-daemon; arcd's MPRIS player on it, driven with busctl.

  test_desktop.py <arcd binary> <audio|mpris>
"""
import ctypes, json, os, select, shutil, struct, subprocess, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from harness import Env  # noqa: E402

ARCD = sys.argv[1]
AUDIO_CONF = os.path.expanduser("~/.local/share/arc-test-audio/config")

_libc = ctypes.CDLL(None, use_errno=True)
IN_CREATE, IN_MOVED_TO = 0x100, 0x80


def wait_for_file(path, timeout):
    """inotify on the directory: returns once `path` exists (no polling)."""
    d, name = os.path.split(path)
    fd = _libc.inotify_init1(os.O_CLOEXEC | os.O_NONBLOCK)
    try:
        _libc.inotify_add_watch(fd, d.encode(), IN_CREATE | IN_MOVED_TO)
        deadline = time.monotonic() + timeout
        while not os.path.exists(path):
            left = deadline - time.monotonic()
            if left <= 0:
                raise TimeoutError(path)
            r, _, _ = select.select([fd], [], [], left)
            if r:
                os.read(fd, 4096)
    finally:
        os.close(fd)


def cpu_ticks(pid):
    f = open(f"/proc/{pid}/stat").read().rsplit(")", 1)[1].split()
    return int(f[11]) + int(f[12])   # utime + stime


class PrivatePipeWire:
    def __init__(self, base):
        self.dir = os.path.join(base, "pw")
        self.run = os.path.join(self.dir, "run")
        os.makedirs(self.run, mode=0o700)
        shutil.copytree(AUDIO_CONF, os.path.join(self.dir, "config"))
        os.makedirs(os.path.join(self.dir, "state"))
        self.env = {k: v for k, v in os.environ.items() if not k.startswith(("XDG_", "DBUS_", "PIPEWIRE_"))}
        self.env.update({"XDG_RUNTIME_DIR": self.run, "PIPEWIRE_RUNTIME_DIR": self.run,
                         "XDG_CONFIG_HOME": os.path.join(self.dir, "config"), "XDG_STATE_HOME": os.path.join(self.dir, "state"),
                         "DBUS_SESSION_BUS_ADDRESS": "unix:path=" + os.path.join(self.run, "no-bus"),
                         "DBUS_SYSTEM_BUS_ADDRESS": "unix:path=" + os.path.join(self.run, "no-system-bus")})
        self.log = open(os.path.join(self.dir, "pw.log"), "w")
        self.procs = []
        self.procs.append(subprocess.Popen(["pipewire"], env=self.env, stdout=self.log, stderr=subprocess.STDOUT))
        wait_for_file(os.path.join(self.run, "pipewire-0"), 15)
        self.procs.append(subprocess.Popen(["wireplumber"], env=self.env, stdout=self.log, stderr=subprocess.STDOUT))

    def stop(self):
        for p in reversed(self.procs):   # only what this test started
            if p.poll() is None:
                p.terminate()
                try:
                    p.wait(5)
                except subprocess.TimeoutExpired:
                    p.kill()
                    p.wait()
        self.log.close()


def test_audio():
    with Env(ARCD, sink="pipewire") as e:
        pw = PrivatePipeWire(e.tmp)
        try:
            e.arcd.stop()
            from harness import Arcd
            e.arcd = Arcd(ARCD, e.tmp, e.mock, sink="pipewire", extra_env={"PIPEWIRE_RUNTIME_DIR": pw.run})
            e.login()
            c = e.c
            c.call("play", {"trackIds": ["50:9:1"]})
            c.wait_prop(lambda p: p["player"]["state"] == "playing", 30)
            t0 = time.monotonic()
            # Our node is in the private graph while it plays.
            dump = subprocess.run(["pw-dump"], env=pw.env, capture_output=True, text=True, timeout=20).stdout
            nodes = [o for o in json.loads(dump) if o.get("type") == "PipeWire:Interface:Node"]
            arcd = [n for n in nodes if n.get("info", {}).get("props", {}).get("node.name") == "arcd"]
            assert arcd, "arcd's stream is not in the private graph"
            # MUSE's output: the default sink as PipeWire names it (the "default" metadata), not the placeholder.
            sinks = {n["info"]["props"].get("node.name"): n["info"]["props"].get("node.description") for n in nodes
                     if n.get("info", {}).get("props", {}).get("media.class") == "Audio/Sink"}
            c.wait_prop(lambda p: p["muse"]["output"]["id"].removeprefix("pipewire:") in sinks, 20)
            out = c.props["muse"]["output"]
            node = out["id"].removeprefix("pipewire:")
            assert out["name"] in (sinks[node], node) and out["icon"] == "speaker", (out, sinks)   # the registry may not carry the description
            c.wait_prop(lambda p: p["player"]["state"] == "stopped", 40)
            took = time.monotonic() - t0
            assert 11.0 <= took <= 13.5, f"12 s of audio took {took:.2f} s"
            # Idle: no stream left, and the daemon does not wake up.
            dump = subprocess.run(["pw-dump"], env=pw.env, capture_output=True, text=True, timeout=20).stdout
            assert not [o for o in json.loads(dump) if o.get("type") == "PipeWire:Interface:Node"
                        and o.get("info", {}).get("props", {}).get("node.name") == "arcd"], "stream still there after stop"
            before = cpu_ticks(e.arcd.proc.pid)
            c.drain(5.0)
            used = cpu_ticks(e.arcd.proc.pid) - before
            hz = os.sysconf("SC_CLK_TCK")
            print(f"playback took {took:.2f} s; idle CPU over 5 s: {used} ticks ({used / hz * 1000:.0f} ms)")
            assert used <= 1, f"idle arcd used {used} ticks in 5 s"
        finally:
            pw.stop()


def test_mpris():
    with Env(ARCD) as e:
        busdir = os.path.join(e.tmp, "bus")
        os.makedirs(busdir)
        sock = os.path.join(busdir, "bus")
        bus = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--nopidfile", "--print-address=1", f"--address=unix:path={sock}"],
                               stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        try:
            addr = bus.stdout.readline().strip()
            assert addr.startswith("unix:"), addr
            e.arcd.stop()
            from harness import Arcd
            e.arcd = Arcd(ARCD, e.tmp, e.mock, speed=2, extra_conf="mpris=true",
                          extra_env={"DBUS_SESSION_BUS_ADDRESS": addr, "ARC_NO_MPRIS": "0"})
            e.login()
            c = e.c
            assert c.props["daemon"]["mpris"] is True

            def busctl(*args):
                r = subprocess.run(["busctl", f"--address={addr}", "--json=short", *args], capture_output=True, text=True, timeout=20)
                assert r.returncode == 0, r.stderr
                return json.loads(r.stdout) if r.stdout.strip() else None

            obj = ("org.mpris.MediaPlayer2.Arc", "/org/mpris/MediaPlayer2")
            assert busctl("get-property", *obj, "org.mpris.MediaPlayer2", "Identity")["data"] == "Loom ARC"
            assert busctl("get-property", *obj, "org.mpris.MediaPlayer2.Player", "PlaybackStatus")["data"] == "Stopped"
            c.call("play", {"tracks": [{"trackId": "50:9:1", "title": "Sine", "lengthSeconds": 12, "album": {"title": "Tests"}}]})
            c.wait_prop(lambda p: p["player"]["state"] == "playing", 20)
            assert busctl("get-property", *obj, "org.mpris.MediaPlayer2.Player", "PlaybackStatus")["data"] == "Playing"
            meta = busctl("get-property", *obj, "org.mpris.MediaPlayer2.Player", "Metadata")["data"]
            assert meta["xesam:title"]["data"] == "Sine" and meta["mpris:length"]["data"] == 12_000_000, meta
            busctl("call", *obj, "org.mpris.MediaPlayer2.Player", "Pause")
            c.wait_prop(lambda p: p["player"]["state"] == "paused", 10)
            busctl("call", *obj, "org.mpris.MediaPlayer2.Player", "PlayPause")
            c.wait_prop(lambda p: p["player"]["state"] == "playing", 10)
            busctl("set-property", *obj, "org.mpris.MediaPlayer2.Player", "LoopStatus", "s", "Track")
            c.wait_prop(lambda p: p["player"]["repeat"] == "one", 10)
            busctl("call", *obj, "org.mpris.MediaPlayer2.Player", "Stop")
            c.wait_prop(lambda p: p["player"]["state"] == "stopped", 10)

            # The switch in Settings: off the bus at once, and still off after a restart.
            from harness import Client
            name = lambda: busctl("call", "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner", "s", obj[0])["data"][0]
            f = Client(e.arcd.socket, loom=True)
            assert name() and f.props["mprisStatus"]["enabled"] and f.props["mprisStatus"]["active"], f.props["mprisStatus"]
            f.call("setMprisEnabled", {"enabled": False})
            f.wait_prop(lambda p: not p["mprisStatus"]["enabled"] and not p["mprisStatus"]["active"], 10)
            assert not name()
            e.arcd.stop()
            e.arcd = Arcd(ARCD, e.tmp, e.mock, speed=2, extra_conf="mpris=true",
                          extra_env={"DBUS_SESSION_BUS_ADDRESS": addr, "ARC_NO_MPRIS": "0"})
            f = Client(e.arcd.socket, loom=True)
            assert not name() and not f.props["mprisStatus"]["enabled"]
            f.call("setMprisEnabled", {"enabled": True})
            f.wait_prop(lambda p: p["mprisStatus"]["active"], 10)
            assert name()
        finally:
            e.arcd.stop()
            bus.terminate()
            bus.wait(5)


if __name__ == "__main__":
    {"audio": test_audio, "mpris": test_mpris}[sys.argv[2]]()
    print("ok", sys.argv[2])
