#!/usr/bin/env python3
"""What the Year On Record music sounds like: tst_soundtrack plays a looped sine into a private PipeWire (never the user's session),
the sink's monitor is recorded, and the fades, the pause and the seams are measured.  soundtrack_pipewire.py <tst_soundtrack>"""
import array, math, os, subprocess, sys, tempfile

BIN = sys.argv[1]
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "arc", "integration"))
from test_desktop import PrivatePipeWire, dump_nodes  # noqa: E402

RATE = 48000
with tempfile.TemporaryDirectory(prefix="loom-soundtrack-") as tmp:
    pw = PrivatePipeWire(tmp)
    rec = None
    try:
        for _ in range(100):   # each pw-dump is a round trip; the sink is there after WirePlumber's first
            sinks = [n["info"]["props"]["node.name"] for n in dump_nodes(pw) if n["info"].get("props", {}).get("media.class") == "Audio/Sink"]
            if sinks:
                break
        raw = os.path.join(tmp, "rec.f32")
        rec = subprocess.Popen(["pw-record", "--target", sinks[0], "-P", "stream.capture.sink=true", "--rate", str(RATE), "--channels", "2",
                                "--format", "f32", "--raw", raw], env=pw.env)
        run = subprocess.run([BIN, "throughPipeWire"], env={**pw.env, "LOOM_SOUNDTRACK_PLAY": "12"}, capture_output=True, text=True, timeout=60)
        print(run.stdout.strip(), run.stderr.strip())
        assert run.returncode == 0
        rec.send_signal(2)
        rec.wait(10)
        data = array.array("f")
        data.frombytes(open(raw, "rb").read()[: os.path.getsize(raw) // 8 * 8])
        left = data[0::2]
        start = next(i for i, x in enumerate(left) if abs(x) > 1e-5)
        level = lambda t: max(abs(x) for x in left[start + int(t * RATE): start + int((t + 0.02) * RATE)])
        full = 16000 / 32768
        got = {t: level(t) for t in (0.1, 1.5, 2.9, 3.5, 4.5, 6.5, 7.5, 9.0, 11.2)}
        print("level, of full:", {t: round(v / full, 2) for t, v in got.items()})
        for t, want, slack in ((0.1, .03, .03), (1.5, .5, .05), (3.5, 1, .02), (4.5, 1, .02), (6.5, .5, .15), (7.5, 0, .001), (9.0, .33, .12), (11.2, 1, .05)):
            assert abs(got[t] / full - want) <= slack, (t, got[t] / full, want)
        step = max(abs(left[i] - left[i - 1]) for i in range(start + 1, len(left)))
        smooth = full * 2 * math.pi * 500 / RATE * math.sqrt(2)
        print(f"largest step {step:.4f}, a clean seam allows {smooth:.4f}")
        assert step <= smooth * 1.02, "a click"
    finally:
        if rec and rec.poll() is None:
            rec.kill()
        pw.stop()
print("ok")
