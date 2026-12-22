#!/usr/bin/env python3
"""arcd with real desktop pieces, all private to the test:

  audio  - a private PipeWire + WirePlumber (tests/arc/pipewire: a null sink on a dummy driver, every
           hardware monitor off), arcd pointed at it
           with PIPEWIRE_RUNTIME_DIR. Checks real-time pacing and ~0 idle CPU.
  outputs - the same with a second sink that comes and goes: the picker, volume, unplugging.
  exclusive - bit-perfect on PipeWire: the graph's rate, the samples that reach the sink, other apps.
  alsa   - a fake DAC (unit/fake_dac.c) and a private bus: what it plays, who has it, unplugging.
  mpris  - a private dbus-daemon; arcd's MPRIS player on it, driven with busctl.

  test_desktop.py <arcd binary> <audio|outputs|exclusive|alsa|mpris>
"""
import ctypes, json, os, select, shutil, struct, subprocess, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from harness import Env  # noqa: E402

ARCD = sys.argv[1]
AUDIO_CONF = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "pipewire")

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
    def __init__(self, base, conf=()):
        self.dir = os.path.join(base, "pw")
        self.run = os.path.join(self.dir, "run")
        os.makedirs(self.run, mode=0o700)
        shutil.copytree(AUDIO_CONF, os.path.join(self.dir, "config"))
        os.makedirs(os.path.join(self.dir, "state"))
        path = os.path.join(self.dir, "config", "pipewire", "pipewire.conf")
        text = open(path).read()
        for old, new in conf:
            assert old in text, old
            text = text.replace(old, new)
        open(path, "w").write(text)
        self.env = {k: v for k, v in os.environ.items() if not k.startswith(("XDG_", "DBUS_", "PIPEWIRE_"))}
        self.env.update({"XDG_RUNTIME_DIR": self.run, "PIPEWIRE_RUNTIME_DIR": self.run,
                         "XDG_CONFIG_HOME": os.path.join(self.dir, "config"), "XDG_STATE_HOME": os.path.join(self.dir, "state"),
                         "DBUS_SESSION_BUS_ADDRESS": "unix:path=" + os.path.join(self.run, "no-bus"),
                         "DBUS_SYSTEM_BUS_ADDRESS": "unix:path=" + os.path.join(self.run, "no-system-bus")})
        self.log = open(os.path.join(self.dir, "pw.log"), "w")
        self.start()

    def start(self):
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


def dump_nodes(pw):
    dump = json.loads(subprocess.run(["pw-dump"], env=pw.env, capture_output=True, text=True, timeout=20).stdout)
    return [o for o in dump if o.get("type") == "PipeWire:Interface:Node"]


def links_to(pw, sink):
    """Ids of the nodes linked into `sink`."""
    dump = json.loads(subprocess.run(["pw-dump"], env=pw.env, capture_output=True, text=True, timeout=20).stdout)
    ids = [o["id"] for o in dump if o.get("type") == "PipeWire:Interface:Node" and o["info"]["props"].get("node.name") == sink]
    return {o["info"]["output-node-id"] for o in dump if o.get("type") == "PipeWire:Interface:Link" and o["info"]["input-node-id"] in ids}


class ExtraSink:
    """A second null sink, there as long as this process is: stop() is the cable pulled out."""
    def __init__(self, pw, name, desc):
        self.proc = subprocess.Popen(["pw-cli"], env=pw.env, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, text=True)
        self.proc.stdin.write("create-node adapter { factory.name=support.null-audio-sink node.name=%s node.description=\"%s\" "
                              "media.class=Audio/Sink audio.position=[FL FR] priority.session=100 node.group=pipewire.dummy }\n" % (name, desc))
        self.proc.stdin.flush()

    def stop(self):
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()
        self.proc.stdin.close()


def graph(pw):
    """{node name: node}, and the names arcd's stream is linked to."""
    dump = json.loads(subprocess.run(["pw-dump"], env=pw.env, capture_output=True, text=True, timeout=20).stdout)
    nodes = {o["id"]: o for o in dump if o.get("type") == "PipeWire:Interface:Node"}
    name = lambda i: nodes[i]["info"]["props"].get("node.name") if i in nodes else None
    links = {name(o["info"]["input-node-id"]) for o in dump if o.get("type") == "PipeWire:Interface:Link" and name(o["info"]["output-node-id"]) == "arcd"}
    return {name(i): n for i, n in nodes.items()}, links


def set_volume(pw, node, value):
    """wpctl may quit before its request is out: until it is there."""
    for _ in range(10):
        subprocess.run(["wpctl", "set-volume", node, value], env=pw.env, check=True, timeout=20)
        time.sleep(0.1)
        if float(subprocess.run(["wpctl", "get-volume", node], env=pw.env, capture_output=True, text=True, timeout=20).stdout.split()[1]) == float(value):
            return
    raise AssertionError("the volume didn't change")


def test_outputs():
    from harness import Arcd, Client
    with Env(ARCD, sink="pipewire") as e:
        pw = PrivatePipeWire(e.tmp)
        extra = None
        try:
            e.arcd.stop()
            e.arcd = Arcd(ARCD, e.tmp, e.mock, sink="pipewire", extra_env={"PIPEWIRE_RUNTIME_DIR": pw.run})
            e.login()
            c, f = e.c, Client(e.arcd.socket, loom=True)
            rows = lambda p: {r["id"]: r for r in p["outputs"]["rows"]}
            first, second = "pipewire:arc-test-null", "pipewire:arc-test-dac"
            # The list is there before anything plays, and follows what is plugged in.
            c.wait_prop(lambda p: first in rows(p) and rows(p)[first]["isDefault"] and p["outputs"]["id"] == first, 20)
            assert c.props["outputs"]["selected"] == "default" and "arcd" not in graph(pw)[0]
            extra = ExtraSink(pw, "arc-test-dac", "Test DAC")
            c.wait_prop(lambda p: rows(p).get(second, {}).get("name") == "Test DAC", 20)
            c.call("setOutput", {"id": second})
            c.wait_prop(lambda p: p["outputs"]["selected"] == second and p["muse"]["output"] == {"id": second, "name": "Test DAC", "icon": "speaker"}, 10)
            c.call("setVolume", {"value": 50})
            c.call("play", {"trackIds": ["50:9:1", "50:9:2"]})
            c.wait_prop(lambda p: p["player"]["state"] == "playing", 30)
            nodes, links = graph(pw)
            assert links == {"arc-test-dac"}, links
            volume = lambda: graph(pw)[0]["arcd"]["info"]["params"]["Props"][0]
            assert all(abs(v - 0.125) < 1e-3 for v in volume()["channelVolumes"]) and not volume()["mute"], volume()   # 50 % on the usual cubic scale

            # A frontend's volume calls, and a mixer's change coming back.
            out = lambda p: p["zones"][0]["outputs"][0]
            f.wait_prop(lambda p: out(p)["hasVolume"] and out(p)["volume"] == 50 and out(p)["name"] == "Test DAC", 10)
            f.call("volumeStep", {"output": "arc", "dir": "up", "step": 10})
            f.wait_prop(lambda p: out(p)["volume"] == 60, 10)
            f.call("mute", {"output": "arc"})
            f.wait_prop(lambda p: out(p)["muted"], 10)
            f.call("volume", {"output": "arc", "value": 40})
            f.wait_prop(lambda p: out(p)["volume"] == 40 and not out(p)["muted"], 10)
            subprocess.run(["wpctl", "set-volume", str(graph(pw)[0]["arcd"]["id"]), "0.3"], env=pw.env, check=True, timeout=20)
            c.wait_prop(lambda p: p["outputs"]["volume"]["value"] == 30, 10)

            # Unplugged: paused, never on the other output, and Play says why it doesn't.
            extra.stop()
            c.wait_prop(lambda p: p["player"]["state"] == "paused" and not p["outputs"]["available"], 10)
            assert rows(c.props)[second] == {"id": second, "name": "Test DAC", "icon": "speaker", "kind": "pipewire", "isDefault": False, "available": False,
                                             "bitPerfect": False, "exclusive": False}
            assert "arcd" not in graph(pw)[0], "still a stream after the output went away"
            c.call("resume")
            c.drain(0.5)
            assert c.props["player"]["state"] == "paused" and "arcd" not in graph(pw)[0]
            said = [ev.get("text") for ev in c.events if ev.get("event") == "message"]
            assert said == ["Test DAC was disconnected.", "Test DAC isn't connected."], said
            # Back in: still paused until Play, then there again.
            extra = ExtraSink(pw, "arc-test-dac", "Test DAC")
            c.wait_prop(lambda p: p["outputs"]["available"], 20)
            assert c.props["player"]["state"] == "paused"
            c.call("resume")
            c.wait_prop(lambda p: p["player"]["state"] == "playing", 10)
            c.drain(0.5)
            assert graph(pw)[1] == {"arc-test-dac"}, graph(pw)[1]
            # Another one picked while it plays: it goes on there, with that output's own volume.
            c.call("setOutput", {"id": "default"})
            c.wait_prop(lambda p: p["outputs"]["id"] == first and p["outputs"]["volume"]["value"] == 100, 10)
            c.drain(0.5)
            assert graph(pw)[1] == {"arc-test-null"} and c.props["player"]["state"] == "playing", graph(pw)[1]
            try:
                c.call("setOutput", {"id": "pipewire:nothing"})
                raise AssertionError("an output that isn't there was picked")
            except RuntimeError as ex:
                assert "isn't connected" in str(ex)

            # PipeWire goes away while it plays, and starts again.
            pw.stop()
            c.wait_prop(lambda p: p["player"]["state"] == "paused" and not p["outputs"]["rows"], 10)
            pw.start()
            c.wait_prop(lambda p: p["outputs"]["id"] == first, 20)
            c.call("resume")
            c.wait_prop(lambda p: p["player"]["state"] == "playing", 10)
            c.drain(0.5)
            assert graph(pw)[1] == {"arc-test-null"}, graph(pw)[1]
        finally:
            if extra:
                extra.stop()
            pw.stop()


def test_exclusive():
    from harness import Arcd, fixture
    with Env(ARCD, sink="pipewire") as e:
        # A graph that only runs at 48 kHz unless a stream forces it.
        pw = PrivatePipeWire(e.tmp, [("node.name = arc-test-null", "node.name = arc-test-null device.api = alsa"),   # it stands for a sound card
                                     ("default.clock.allowed-rates = [ 44100 48000 88200 96000 176400 192000 ]", "default.clock.allowed-rates = [ 48000 ]")])
        other = rec = extra = None
        try:
            e.arcd.stop()
            hires = os.path.join(e.tmp, "hires.flac")   # white noise: every bit of the 24 counts
            subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "anoisesrc=d=6:r=96000:a=0.5:seed=1", "-ac", "2", "-sample_fmt", "s32", "-bits_per_raw_sample", "24", hires], check=True)
            e.mock.hook("audio/50:9:3" + hires)
            e.arcd = Arcd(ARCD, e.tmp, e.mock, sink="pipewire", extra_env={"PIPEWIRE_RUNTIME_DIR": pw.run})
            e.login()
            c = e.c
            stage = lambda p: (p.get("nowPlaying", {}).get("pipeline") or [{}])[-1]
            device = lambda p: p["outputs"]["device"] or {}
            c.wait_prop(lambda p: p["outputs"]["id"] == "pipewire:arc-test-null", 20)
            c.call("setDspSettings", {"settings": {"balance": {"is_enabled": True, "channel_gain_db": [-3.0, 0.0]}}})
            c.call("play", {"trackIds": ["50:9:1", "50:9:3"]})
            c.wait_prop(lambda p: p["player"]["state"] == "playing" and device(p).get("rate") == 48000 and "resampled from 44.1 kHz" in stage(p)["detail"], 30)
            assert stage(c.props)["quality"] == "high" and "bitPerfect" not in stage(c.props)
            before = [s["type"] for s in c.props["nowPlaying"]["pipeline"]]

            # The switch, while it plays: the graph runs at the track's rate and MUSE is out.
            c.call("setOutputOptions", {"bitPerfect": True})
            c.wait_prop(lambda p: device(p).get("rate") == 44100 and stage(p).get("bitPerfect"), 10)
            p = c.props
            assert p["outputs"]["volume"]["type"] == "none" and p["outputs"]["rows"][0]["exclusive"], p["outputs"]
            assert len(p["nowPlaying"]["pipeline"]) < len(before), (before, p["nowPlaying"]["pipeline"])
            assert stage(p)["detail"].endswith("44.1 kHz 24bit, bit-perfect"), stage(p)

            # Another app is refused while Loom has the sink.
            tone = fixture("sine-12s.flac")
            play = lambda: subprocess.Popen(["pw-play", "--target", "arc-test-null", tone], env=pw.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            linked = lambda: {o["info"]["props"].get("node.name") for o in dump_nodes(pw) if o["id"] in links_to(pw, "arc-test-null")}
            other = play()
            c.drain(1.5)
            assert linked() == {"arcd"}, linked()
            other.kill(); other.wait()

            # The sink's own volume in software: said, not hidden.
            sink = str(graph(pw)[0]["arc-test-null"]["id"])
            subprocess.run(["wpctl", "set-volume", sink, "0.5"], env=pw.env, check=True, timeout=20)
            c.wait_prop(lambda p: stage(p).get("bitPerfect") is False and "set in software" in stage(p)["why"], 10)
            subprocess.run(["wpctl", "set-volume", sink, "1.0"], env=pw.env, check=True, timeout=20)
            c.wait_prop(lambda p: stage(p).get("bitPerfect") is True, 10)

            # So is Loom turned down in a mixer.
            mine = str(graph(pw)[0]["arcd"]["id"])
            set_volume(pw, mine, "0.5")
            c.wait_prop(lambda p: stage(p).get("why") == "a mixer turned Loom down", 10)
            set_volume(pw, mine, "1.0")
            c.wait_prop(lambda p: stage(p).get("bitPerfect") is True, 10)

            # One track runs into the next at another rate, with nothing in between.
            c.events.clear()
            c.call("seek", {"sec": 11.0})
            c.wait_prop(lambda p: p["player"]["index"] == 1 and device(p).get("rate") == 96000 and stage(p).get("bitPerfect"), 15)
            c.drain(1.0)
            assert c.props["player"]["state"] == "playing" and not [x for x in c.events if x.get("event") == "message"], c.events
            c.call("previous", {"force": True})
            c.wait_prop(lambda p: p["player"]["index"] == 0 and device(p).get("rate") == 44100 and stage(p).get("bitPerfect"), 15)

            # The next track at 96 kHz / 24 bit, recorded where the sink gets it.
            raw = os.path.join(e.tmp, "sink.f32")
            c.call("pause")
            c.call("next")
            c.wait_prop(lambda p: p["player"]["index"] == 1 and p["player"]["state"] == "paused", 10)
            c.call("resume")
            c.wait_prop(lambda p: device(p).get("rate") == 96000 and stage(p).get("bitPerfect"), 10)
            rec = subprocess.Popen(["pw-record", "--target", "0", "--rate", "96000", "--channels", "2", "--format", "f32", "-P", "node.name=arc-test-rec", "--raw", raw],
                                   env=pw.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            for _ in range(50):
                if "arc-test-rec" in graph(pw)[0]:
                    break
                time.sleep(0.1)
            for ch in ("FL", "FR"):
                subprocess.run(["pw-link", "arc-test-null:monitor_" + ch, "arc-test-rec:input_" + ch], env=pw.env, check=True, timeout=20)
            c.drain(2.0)
            rec.terminate(); rec.wait()
            got = open(raw, "rb").read()
            ref = subprocess.run(["ffmpeg", "-v", "error", "-i", hires, "-f", "f32le", "-"], capture_output=True, check=True).stdout
            middle = got[len(got) // 2 // 8 * 8:][:8 * 48000]   # half a second
            assert len(middle) == 8 * 48000 and ref.find(middle) % 8 == 0 and ref.find(middle) >= 0, "the sink didn't get the file's samples"

            # Paused, the device goes back after a moment; someone else has it when Play comes.
            c.call("pause")
            c.drain(1.0)
            assert linked() == {"arcd"}, linked()
            c.drain(5.0)
            assert "arcd" not in graph(pw)[0] and c.props["outputs"]["device"] is None
            other = play()
            c.drain(1.5)
            assert linked() == {"pw-play"}, linked()
            seen = len(c.events)
            c.call("resume")
            ev = c.wait_event(lambda ev: ev.get("event") == "message", 10)
            assert ev["text"] == "pw-play is using arc-test-null. Bit-perfect playback needs it alone.", ev
            c.wait_prop(lambda p: p["player"]["state"] == "paused", 10)
            other.kill(); other.wait()
            c.drain(0.5)
            c.call("resume")
            c.wait_prop(lambda p: p["player"]["state"] == "playing" and device(p).get("rate") == 96000, 10)

            # Off again: as before, MUSE included.
            c.call("setOutputOptions", {"bitPerfect": False})
            c.wait_prop(lambda p: p["outputs"]["volume"]["type"] == "stream" and device(p).get("rate") == 48000 and "bitPerfect" not in stage(p), 10)

            # Something that isn't a sound card gets no such claim: what it does with the samples isn't known.
            extra = ExtraSink(pw, "arc-test-dac", "Test DAC")
            c.wait_prop(lambda p: any(r["id"] == "pipewire:arc-test-dac" for r in p["outputs"]["rows"]), 10)
            c.call("setOutputOptions", {"id": "pipewire:arc-test-dac", "bitPerfect": True})
            c.call("setOutput", {"id": "pipewire:arc-test-dac"})
            c.wait_prop(lambda p: stage(p).get("why") == "the output isn't a sound card", 10)
        finally:
            if extra:
                extra.stop()
            for p in (other, rec):
                if p and p.poll() is None:
                    p.kill(); p.wait()
            pw.stop()


FAKE_DAC = """
pcm_type.arcfake { lib "%s" }
pcm.arcdac { type arcfake file "%s" rates [ %s ] formats [ %s ] channels [ %s ] }
"""


def test_dsd():
    """DSD through PipeWire's own sound card sink, onto the fake DAC: `pw-play`'s bytes, and then the same from Loom."""
    from harness import Arcd, fixture
    with Env(ARCD, sink="pipewire") as e:
        dac, conf = os.path.join(e.tmp, "dac"), os.path.join(e.tmp, "asound.conf")
        open(conf, "w").write(FAKE_DAC % (sys.argv[3], dac, "44100 48000 88200", "S32_LE DSD_U32_BE", "2"))
        sink = ("{ factory = adapter args = { factory.name = api.alsa.pcm.sink node.name = arc-dsd node.description = \"DSD DAC\" media.class = Audio/Sink device.api = alsa"
                " api.alsa.path = arcdac audio.position = [ FL FR ] priority.driver = 1100 priority.session = 1100 } }\n")
        os.environ["ALSA_CONFIG_PATH"] = conf
        pw = PrivatePipeWire(e.tmp, [("context.objects = [\n", "context.objects = [\n" + sink),
                                     ("support.* = support/libspa-support", "support.* = support/libspa-support api.alsa.* = alsa/libspa-alsa")])
        try:
            e.arcd.stop()
            dsf = os.path.abspath(fixture("dsd64-tones.dsf"))
            for _ in range(100):
                if "arc-dsd" in graph(pw)[0]:
                    break
                time.sleep(0.1)
            heard = lambda: open(dac, "rb").read() if os.path.exists(dac) else b""
            formats = lambda: [x for x in open(dac + ".log").read().split("\n") if "DSD" in x]
            data = open(dsf, "rb").read()
            count, blocks = int.from_bytes(data[64:72], "little") // 8, data[92:]
            swap = bytes(int(f"{i:08b}"[::-1], 2) for i in range(256))
            ch = [b"".join(blocks[i:i + 4096] for i in range(k * 4096, len(blocks), 8192))[:count].translate(swap) for k in (0, 1)]
            want = b"".join(ch[k][i:i + 4] for i in range(0, count // 4 * 4, 4) for k in (0, 1))   # the sink's layout: big-endian words
            start = want[:4096]
            subprocess.run(["pw-dsdplay", "--target", "arc-dsd", dsf], env=pw.env, check=True, timeout=30)
            assert formats() == ["88200 2 DSD_U32_BE"] and heard().find(start) >= 0, formats()

            e.arcd = Arcd(ARCD, e.tmp, e.mock, sink="pipewire", extra_env={"PIPEWIRE_RUNTIME_DIR": pw.run})
            e.login()
            c = e.c
            stage = lambda p: (p.get("nowPlaying", {}).get("pipeline") or [{}])[-1]
            c.wait_prop(lambda p: p["outputs"]["id"] == "pipewire:arc-dsd", 20)
            e.mock.hook("audio/50:9:1" + dsf)
            e.mock.hook("audio/50:9:3" + os.path.abspath(fixture("sine-12s.flac")))
            c.call("play", {"trackIds": ["50:9:1"]})   # as anywhere else: PCM, in the graph
            c.wait_prop(lambda p: p["player"]["state"] == "playing", 20)
            c.wait_prop(lambda p: p["player"]["state"] == "stopped", 20)
            assert len(formats()) == 1, formats()
            c.call("setOutputOptions", {"bitPerfect": True})
            c.drain(0.5)
            n = len(heard())
            c.call("play", {"trackIds": ["50:9:1", "50:9:3"]})
            c.wait_prop(lambda p: stage(p).get("detail") == "DSD DAC, DSD64, bit-perfect", 10)
            c.wait_prop(lambda p: p["player"]["index"] == 1 and stage(p).get("bitPerfect") and stage(p)["detail"].startswith("DSD DAC, 44.1 kHz"), 15)
            c.call("stop")
            assert len(formats()) == 2, formats()
            got = heard()[n:]
            at = got.find(start)
            same = next((i for i in range(0, len(want), 8) if got[at + i:at + i + 8] != want[i:i + 8]), len(want))
            assert at >= 0 and same == len(want), (at, same, len(want), got[at + same:at + same + 32].hex())

            # Asked for PCM: it is.
            c.call("setDeviceSettings", {"dsd_playback_strategy": "convert_to_pcm"})
            c.call("play", {"trackIds": ["50:9:1"]})
            c.wait_prop(lambda p: "DSD is converted to PCM" in stage(p).get("why", ""), 10)
        finally:
            del os.environ["ALSA_CONFIG_PATH"]
            pw.stop()


def test_alsa():
    from harness import Arcd, fixture
    with Env(ARCD, sink="pipewire") as e:
        dac = os.path.join(e.tmp, "dac")
        conf = os.path.join(e.tmp, "asound.conf")
        stamp = [1000000000]

        def formats(rates, names, channels="2"):
            with open(conf, "w") as f:
                f.write(FAKE_DAC % (sys.argv[3], dac, rates, names, channels))
            stamp[0] += 1
            os.utime(conf, (stamp[0], stamp[0]))   # alsa-lib reads it again when the second it was written in is another

        formats("44100 48000 96000", "S24_3LE S16_LE")
        steer = lambda name, on: open(dac + "." + name, "w").close() if on else os.unlink(dac + "." + name)
        log = lambda: open(dac + ".log").read().split("\n")[:-1]
        heard = lambda: open(dac, "rb").read()

        def closed():   # its thread does that, a moment after the state says so
            for _ in range(100):
                if log()[-1] == "closed":
                    return
                time.sleep(0.05)
            raise AssertionError("the device is still open: %s" % log())

        def noise(name, seconds, rate, *args, src="anoisesrc=d={d}:r={r}:a=0.5:seed=1", channels=2):
            path = os.path.join(e.tmp, name)
            subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", src.format(d=seconds, r=rate), "-ac", str(channels), *args, path], check=True)
            return path

        def raw(path, fmt):
            return subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", fmt, "-"], capture_output=True, check=True).stdout

        env = {"ALSA_CONFIG_PATH": conf, "ARC_ALSA_DEVICES": "arcdac=Fake DAC"}
        e.arcd.stop()
        e.arcd = Arcd(ARCD, e.tmp, e.mock, sink="pipewire", extra_env=env)
        e.login()
        c = e.c
        stage = lambda p: (p.get("nowPlaying", {}).get("pipeline") or [{}])[-1]
        playing = lambda: c.wait_prop(lambda p: p["player"]["state"] == "playing", 20)
        stopped = lambda: c.wait_prop(lambda p: p["player"]["state"] == "stopped", 30)
        c.wait_prop(lambda p: p["outputs"]["rows"], 10)
        row = c.props["outputs"]["rows"][0]
        assert (row["id"], row["name"], row["kind"], row["bitPerfect"], row["exclusive"]) == ("alsa:arcdac", "Fake DAC", "alsa", True, True), row
        c.call("setOutput", {"id": "alsa:arcdac"})
        c.wait_prop(lambda p: p["muse"]["output"]["name"] == "Fake DAC" and p["outputs"]["volume"]["type"] == "none", 10)

        # 16 bit, then 24 bit at another rate, with a pause and the change between them: every sample once, in order.
        a = noise("a.flac", 2, 44100, "-sample_fmt", "s16")
        b = noise("b.flac", 2, 96000, "-sample_fmt", "s32", "-bits_per_raw_sample", "24")
        e.mock.hook("audio/50:9:1" + a)
        e.mock.hook("audio/50:9:3" + b)
        c.call("play", {"trackIds": ["50:9:1", "50:9:3"]})
        playing()
        c.wait_prop(lambda p: stage(p).get("bitPerfect") and p["outputs"]["device"] and p["outputs"]["device"]["rate"] == 44100, 10)
        assert stage(c.props)["detail"] == "Fake DAC, 44.1 kHz 16bit, bit-perfect", stage(c.props)
        c.drain(0.7)
        c.call("pause")
        c.drain(0.5)
        n = len(heard())
        c.drain(0.5)
        assert len(heard()) == n, "it plays on while paused"
        c.call("resume")
        c.wait_prop(lambda p: stage(p).get("bitPerfect") and p["outputs"]["device"] and p["outputs"]["device"]["rate"] == 96000, 10)
        stopped()
        closed()
        assert log() == ["44100 2 S16_LE", "closed", "96000 2 S24_3LE", "closed"], log()
        assert heard() == raw(a, "s16le") + raw(b, "s24le"), (len(heard()), len(raw(a, "s16le")) + len(raw(b, "s24le")))

        # A pause gives the device back after a while; play goes on exactly there.
        n = len(heard())
        c.call("play", {"trackIds": ["50:9:1"]})
        playing()
        c.drain(0.7)
        c.call("pause")
        c.drain(5.7)
        closed()
        c.wait_prop(lambda p: p["outputs"]["device"] is None, 5)
        c.call("resume")
        stopped()
        assert heard()[n:] == raw(a, "s16le")

        # A seek: from the new place, nothing of the old left.
        n = len(heard())
        c.call("play", {"trackIds": ["50:9:1"]})
        playing()
        c.drain(0.3)
        c.call("seek", {"sec": 1.5})
        stopped()
        tail = raw(a, "s16le")[int(1.5 * 44100) * 4:]
        got = heard()[n:]
        assert got.endswith(tail) and raw(a, "s16le").startswith(got[:-len(tail)]), (len(got), len(tail))

        # A rate it doesn't have, and one channel: converted, or played on both, and said.
        mono, high = noise("mono.flac", 1, 48000, "-sample_fmt", "s16", channels=1), noise("high.flac", 1, 192000, "-sample_fmt", "s16")
        e.mock.hook("audio/50:9:1" + mono)
        e.mock.hook("audio/50:9:3" + high)
        n = len(heard())
        c.call("play", {"trackIds": ["50:9:1"]})
        playing()
        stopped()
        m = raw(mono, "s16le")
        assert heard()[n:] == b"".join(m[i:i + 2] * 2 for i in range(0, len(m), 2))
        c.call("play", {"trackIds": ["50:9:3"]})
        c.wait_prop(lambda p: "pcm_sample_rate_conversion" in [s["type"] for s in p.get("nowPlaying", {}).get("pipeline") or []]
                    and stage(p).get("bitPerfect") is False, 10)
        assert log()[-1] == "96000 2 S24_3LE", log()
        stopped()

        # DSD: converted, then (the device's setting) as it is, both containers. The markers alternate through both tracks.
        formats("44100 176400", "S24_3LE")
        dff, dsf = open(fixture("dsd64-tones.dff"), "rb").read(), open(fixture("dsd64-tones.dsf"), "rb").read()
        e.mock.hook("audio/50:9:1" + os.path.abspath(fixture("dsd64-tones.dff")))
        e.mock.hook("audio/50:9:3" + os.path.abspath(fixture("dsd64-tones.dsf")))
        c.call("play", {"trackIds": ["50:9:1"]})
        c.wait_prop(lambda p: "DSD is converted to PCM" in stage(p).get("why", ""), 10)
        stopped()
        c.call("setDeviceSettings", {"dsd_playback_strategy": "dop"})
        n = len(heard())
        c.call("play", {"trackIds": ["50:9:1", "50:9:3"]})
        c.wait_prop(lambda p: stage(p).get("detail") == "Fake DAC, DSD64 over PCM (DoP, 176.4 kHz), bit-perfect", 10)
        stopped()
        got = heard()[n:]
        words = [got[i:i + 3] for i in range(0, len(got), 3)]
        assert all(w[2] == (0x05, 0xFA)[(i // 2 + (words[0][2] == 0xFA)) % 2] for i, w in enumerate(words)), "markers"
        at = dff.index(b"DSD ", dff.index(b"CMPR") + 20)
        size = int.from_bytes(dff[at + 4:at + 12], "big")
        one = dff[at + 12:at + 12 + size]                                        # bytes in turn per channel, first bit on top
        count, blocks = int.from_bytes(dsf[64:72], "little") // 8, dsf[92:]
        swap = bytes(int(f"{i:08b}"[::-1], 2) for i in range(256))
        ch = [b"".join(blocks[i:i + 4096] for i in range(k * 4096, len(blocks), 8192))[:count].translate(swap) for k in (0, 1)]
        two = bytes(x for pair in zip(*ch) for x in pair)
        sent = lambda k: b"".join(bytes((words[i][1], words[i][0])) for i in range(k, len(words), 2))
        want = [one[k::2] + two[k::2] for k in (0, 1)]
        assert [sent(0), sent(1)] == want, (len(sent(0)), len(want[0]))

        # An interface that only opens with all its channels: the first two play, the others are silent.
        formats("44100", "S16_LE", "8")
        e.mock.hook("audio/50:9:1" + a)
        n = len(heard())
        c.call("play", {"trackIds": ["50:9:1"]})
        c.wait_prop(lambda p: stage(p).get("bitPerfect") and p["outputs"]["device"]["channels"] == 8, 10)
        stopped()
        s = raw(a, "s16le")
        assert heard()[n:] == b"".join(s[i:i + 4] + bytes(12) for i in range(0, len(s), 4)), len(heard()) - n

        # One that only knows an odd rate gets that. One nothing can be converted for is named, once, and playback pauses.
        formats("50000", "S16_LE")
        c.call("play", {"trackIds": ["50:9:1"]})
        c.wait_prop(lambda p: (p["outputs"]["device"] or {}).get("rate") == 50000 and stage(p).get("bitPerfect") is False, 10)
        c.call("stop")
        formats("44100", "S16_LE", "1")
        c.events.clear()
        c.call("play", {"trackIds": ["50:9:1"]})
        ev = c.wait_event(lambda ev: ev.get("event") == "message", 10)
        assert "Fake DAC doesn't take this track's rate or channels." in ev["text"], ev
        c.wait_prop(lambda p: p["player"]["state"] == "paused", 10)
        c.drain(1.0)
        assert len([x for x in c.events if x.get("event") == "message"]) <= 1, c.events
        c.call("stop")

        # In use, by an app that doesn't answer to reservations.
        formats("44100 48000 96000", "S24_3LE S16_LE")
        e.mock.hook("audio/50:9:1" + a)
        steer("busy", True)
        c.events.clear()
        c.call("play", {"trackIds": ["50:9:1"]})
        ev = c.wait_event(lambda ev: ev.get("event") == "message", 10)
        assert ev["text"] == "Another app is using Fake DAC. ALSA playback needs it alone.", ev
        c.wait_prop(lambda p: p["player"]["state"] == "paused", 10)
        steer("busy", False)
        c.call("resume")
        playing()

        # Unplugged.
        c.drain(0.3)
        steer("gone", True)
        ev = c.wait_event(lambda ev: ev.get("event") == "message", 10)
        c.wait_prop(lambda p: p["player"]["state"] == "paused", 10)
        steer("gone", False)
        c.call("resume")
        playing()

        # Not bit-perfect any more: MUSE works on it, still alone on the device.
        c.call("setOutputOptions", {"id": "alsa:arcdac", "bitPerfect": False})
        c.call("setDspSettings", {"settings": {"balance": {"is_enabled": True, "channel_gain_db": [-3.0, 0.0]}}})
        c.wait_prop(lambda p: "balance" in [s["type"] for s in p.get("nowPlaying", {}).get("pipeline") or []] and "bitPerfect" not in stage(p), 10)
        c.call("stop")


def test_reserved():
    """The card's reservation as arcd's output uses it, for a card number no machine has, on a bus of its own."""
    from harness import Arcd, fixture
    with Env(ARCD, sink="pipewire") as e:
        dac, conf = os.path.join(e.tmp, "dac"), os.path.join(e.tmp, "asound.conf")
        open(conf, "w").write(FAKE_DAC % (sys.argv[3], dac, "44100", "S16_LE", "2"))
        bus = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--nopidfile", "--print-address=1", "--address=unix:path=" + os.path.join(e.tmp, "bus")],
                               stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        holder = None
        try:
            addr = bus.stdout.readline().strip()
            assert addr.startswith("unix:path=" + e.tmp), addr
            name = "org.freedesktop.ReserveDevice1.Audio97"
            owned = lambda: json.loads(subprocess.run(["busctl", "--address=" + addr, "--json=short", "call", "org.freedesktop.DBus", "/org/freedesktop/DBus",
                                                       "org.freedesktop.DBus", "NameHasOwner", "s", name], capture_output=True, text=True, check=True, timeout=20).stdout)["data"][0]

            def hold(grants):
                p = subprocess.Popen([sys.argv[4], "hold", grants], env={**os.environ, "DBUS_SESSION_BUS_ADDRESS": addr}, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
                while p.stdout.readline().strip() != "holding":
                    assert p.poll() is None
                return p

            def let_go(p):
                p.stdin.close()
                p.wait(10)

            def freed():
                for _ in range(100):
                    if not owned():
                        return
                    time.sleep(0.05)
                raise AssertionError("still reserved")

            e.arcd.stop()
            e.arcd = Arcd(ARCD, e.tmp, e.mock, sink="pipewire", extra_env={"ALSA_CONFIG_PATH": conf, "ARC_ALSA_DEVICES": "arcdac@97=Fake DAC", "DBUS_SESSION_BUS_ADDRESS": addr})
            e.login()
            c = e.c
            e.mock.hook("audio/50:9:1" + os.path.abspath(fixture("sine-12s.flac")))
            c.wait_prop(lambda p: p["outputs"]["rows"], 10)
            c.call("setOutput", {"id": "alsa:arcdac"})
            opened = lambda: c.wait_prop(lambda p: p["player"]["state"] == "playing" and p["outputs"]["device"], 15)

            # Kept by someone: named, paused, and the device isn't touched.
            holder = hold("0")
            c.call("play", {"trackIds": ["50:9:1"]})
            ev = c.wait_event(lambda ev: ev.get("event") == "message", 10)
            assert ev["text"] == "Other Player is using Fake DAC. ALSA playback needs it alone.", ev
            c.wait_prop(lambda p: p["player"]["state"] == "paused", 10)
            assert not os.path.exists(dac), "it was opened all the same"
            let_go(holder)
            freed()

            # Handed over when asked; given back on stop, and some seconds after a pause.
            holder = hold("1")
            c.call("resume")
            opened()
            let_go(holder)
            assert owned()
            c.call("stop")
            freed()
            c.call("play", {"trackIds": ["50:9:1"]})
            opened()
            c.call("pause")
            c.drain(1.0)
            assert owned()
            c.drain(4.5)
            freed()
            c.call("resume")
            opened()
            assert owned()
        finally:
            if holder and holder.poll() is None:
                holder.kill(); holder.wait()
            bus.terminate(); bus.wait()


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
    {"audio": test_audio, "outputs": test_outputs, "exclusive": test_exclusive, "alsa": test_alsa, "dsd": test_dsd, "reserved": test_reserved, "mpris": test_mpris}[sys.argv[2]]()
    print("ok", sys.argv[2])
