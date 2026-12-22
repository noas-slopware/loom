#!/usr/bin/env python3
"""ALAC through arcd's Decoder (Apple's reference decoder, docs/arc-protocol.md 15), against FFmpeg as the oracle.

  decode_test.py <arc-decode-test binary>

- Ordinary ALAC (ffmpeg -c:a alac of tests/arc/fixtures/sine-12s.flac, 16- and 24-bit) decodes bit-identically to what
  FFmpeg's ALAC decoder gives (arcd's PCM before the change), from the start, after a seek, and two tracks back to
  back (gapless: exactly twice the frames).
- The repro file (a library track FFmpeg n9.1 fails on), only when it is on this machine: never in the repo.
  Apple's decoder gets every frame of it; FFmpeg's drops some.

Files are served by a local HTTP server with Range support; the m4a files are made in <repo>/.tmp.
"""
import http.server, os, re, shutil, socketserver, subprocess, sys, tempfile, threading

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)   # tests/arc
TOOL = sys.argv[1]
REPRO = os.environ.get("ARC_ALAC_REPRO", "")   # a private file outside the repo that FFmpeg rejects; its test is skipped without one


class Range(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def do_GET(self):
        # The private repro file is served where it is (never copied anywhere).
        path = REPRO if self.path == "/repro.m4a" else self.translate_path(self.path)
        size = os.path.getsize(path)
        start, end, code = 0, size - 1, 200
        m = re.fullmatch(r"bytes=(\d*)-(\d*)", (self.headers.get("Range") or "").strip())
        if m and (m.group(1) or m.group(2)):
            code = 206
            if m.group(1):
                start = int(m.group(1))
                end = min(size - 1, int(m.group(2))) if m.group(2) else size - 1
            else:
                start = max(0, size - int(m.group(2)))
        with open(path, "rb") as f:
            f.seek(start)
            data = f.read(end - start + 1)
        self.send_response(code)
        self.send_header("Content-Type", "audio/mp4")
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Content-Length", str(len(data)))
        if code == 206:
            self.send_header("Content-Range", f"bytes {start}-{end}/{size}")
        self.end_headers()
        try:
            self.wfile.write(data)
        except (BrokenPipeError, ConnectionResetError):
            pass   # the decoder dropped this transfer (a seek starts another)


def ffmpeg_pcm(path):
    return subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", "f32le", "-"], capture_output=True).stdout


def decode(url, out, start=0.0, tracks=1):
    r = subprocess.run([TOOL, url, out, str(start), str(tracks)], capture_output=True, text=True, timeout=300)
    assert r.returncode == 0, r.stderr
    assert "did not decode" not in r.stderr, r.stderr
    frames = int(r.stdout.split()[1])
    return open(out, "rb").read(), frames


def main():
    tmp = tempfile.mkdtemp(prefix="arc-alac-", dir=os.path.join(ROOT, ".tmp") if os.path.isdir(os.path.join(ROOT, ".tmp")) else None)
    sine = os.path.join(ROOT, "fixtures", "sine-12s.flac")
    files = {"alac16.m4a": ["-sample_fmt", "s16p"], "alac24.m4a": ["-sample_fmt", "s32p"]}
    for name, fmt in files.items():
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", sine, "-c:a", "alac", *fmt, os.path.join(tmp, name)], check=True)
    srv = socketserver.ThreadingTCPServer(("127.0.0.1", 0), lambda *a: Range(*a, directory=tmp))
    srv.daemon_threads = True
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{srv.server_address[1]}/"
    try:
        for name in files:
            ref = ffmpeg_pcm(os.path.join(tmp, name))
            assert len(ref) > 0
            got, frames = decode(base + name, os.path.join(tmp, name + ".f32"))
            assert got == ref, f"{name}: not bit-identical to FFmpeg ({len(got)} vs {len(ref)} bytes)"
            got, _ = decode(base + name, os.path.join(tmp, name + ".seek.f32"), start=5.0)
            cut = 5 * 44100 * 2 * 4
            assert got == ref[cut:], f"{name}: seek to 5 s differs ({len(got)} vs {len(ref) - cut} bytes)"
            got, frames2 = decode(base + name, os.path.join(tmp, name + ".twice.f32"), tracks=2)
            assert got == ref + ref and frames2 == 2 * frames, f"{name}: two tracks back to back are not gapless"
            print(f"ok {name}: {frames} frames bit-identical to FFmpeg, seek, gapless")
        # Downloads play from local files (docs/arc-protocol.md 16.6): file:// through the same decoder. ALAC in MP4
        # (an Original download), Ogg FLAC (the FLAC packer) and Ogg Opus (the Opus packer), as the mock's ETDP makes them.
        sys.path.insert(0, os.path.join(ROOT, "mock"))
        import uidata
        open(os.path.join(tmp, "dl.ogg"), "wb").write(uidata.ogg_flac_from_flac(sine))
        segs = [os.path.join(ROOT, "fixtures", f"hls-{i:05}.opus") for i in range(3)]
        open(os.path.join(tmp, "dl.opus"), "wb").write(uidata.ogg_opus_from_segments(segs))
        for name in ("alac24.m4a", "dl.ogg"):
            ref = ffmpeg_pcm(os.path.join(tmp, name))
            got, frames = decode("file://" + os.path.join(tmp, name), os.path.join(tmp, name + ".file.f32"))
            assert got == ref and frames == 529200, f"{name} from a file: {len(got)} vs {len(ref)} bytes"
            got, _ = decode("file://" + os.path.join(tmp, name), os.path.join(tmp, name + ".fileseek.f32"), start=5.0)
            assert got == ref[5 * 44100 * 2 * 4:], f"{name} from a file: seek differs"
            print(f"ok {name} from a file (offline download): bit-identical, seek")
        ref = ffmpeg_pcm(os.path.join(tmp, "dl.opus"))
        got, frames = decode("file://" + os.path.join(tmp, "dl.opus"), os.path.join(tmp, "dl.opus.f32"))
        assert abs(len(got) - len(ref)) <= 8 * 960 and frames > 3 * 470000, (len(got), len(ref), frames)
        print(f"ok dl.opus from a file (offline download): {frames} frames at 48 kHz")
        if os.path.exists(REPRO):
            local = REPRO
            probe = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries", "stream=duration_ts,codec_name",
                                    "-of", "csv=p=0", local], capture_output=True, text=True).stdout.strip().split(",")
            assert probe[0] == "alac", probe
            total = int(probe[1])
            _, frames = decode(base + "repro.m4a", os.path.join(tmp, "repro.f32"))
            ff = len(ffmpeg_pcm(local)) // 8
            assert frames == total, f"repro: Apple's decoder gave {frames} of {total} frames"
            print(f"ok repro: all {frames} frames ({frames / 44100:.1f} s); FFmpeg's ALAC decoder gives {ff}")
        else:
            print("skip repro: the private file is not on this machine")
    finally:
        srv.shutdown()
        shutil.rmtree(tmp, ignore_errors=True)
    print("ok")


main()
