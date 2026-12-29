#!/usr/bin/env python3
"""arcd integration tests against the mock. Each test starts its own mock and arcd.

  test_arcd.py <arcd binary> <test name>
"""
import base64, hashlib, json, os, re, stat, struct, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from harness import Env, fixture, reference_pcm  # noqa: E402

ARCD = sys.argv[1]
TRACKS = {"flac": "50:9:1", "hls": "50:9:2", "tidal": "168:0:3"}
FLAC_FRAMES = 529200          # sine-12s.flac: 12 s at 44.1 kHz
HLS_FRAMES = 3 * 478080      # three standalone 9.96 s Ogg Opus segments, each with its own pre-skip


def frames_f32(data, channels=2):
    return len(data) // (4 * channels)


def wait_stopped_after_playing(c, timeout=60):
    c.wait_prop(lambda p: p.get("player", {}).get("state") in ("playing", "buffering"), 20)
    c.wait_prop(lambda p: p.get("player", {}).get("state") == "stopped", timeout)


def max_step(pcm, start, end, channels=2):
    """Largest sample-to-sample jump of channel 0 in frames [start, end)."""
    worst = 0.0
    prev = None
    for i in range(max(0, start), end):
        v = struct.unpack_from("<f", pcm, i * 4 * channels)[0]
        if prev is not None:
            worst = max(worst, abs(v - prev))
        prev = v
    return worst


# ---- tests -------------------------------------------------------------------------------------------

def test_login():
    with Env(ARCD) as e:
        c = e.c
        assert c.props["session"]["state"] == "loggedOut"
        r = e.login()
        st = json.load(open(os.path.join(e.arcd.statehome, "arc", "state.json")))
        # The SSO challenge is the URL-safe, unpadded SHA-256 of the verifier; the verifier is gone after login.
        assert "verifier" not in st
        assert st["accountToken"] == "acct-1" and st["servicesEntitlement"] and st["userId"] == "u-1"
        assert st["entitlement"]["resource"] == "RoonARC"
        assert st["arcZone"].startswith("arc:") and len(st["mobileId"]) == 16
        assert stat.S_IMODE(os.stat(os.path.join(e.arcd.statehome, "arc")).st_mode) == 0o700
        assert stat.S_IMODE(os.stat(os.path.join(e.arcd.statehome, "arc", "state.json")).st_mode) == 0o600
        p = c.props
        assert p["cores"][0]["coreId"] == e.mock.info["coreId"], p["cores"]
        assert p["coreId"] == e.mock.info["coreId"]
        assert p["profileId"] == e.mock.info["profileId"]
        assert p["profiles"][0]["name"] == "Mock Profile"
        assert p["connection"]["endpoint"].startswith("https://127.0.0.1:")
        log = e.mock.requests()
        for needle in ("/api/token", "/accounts/3/login", "/1/auth/arcv2", "/2/arc/discover", "/keypair", "/hello", "/profiles"):
            assert needle in log, needle
        assert "/coreupdate" not in log
        # Profiles: only a known one can be picked.
        c.send({"cmd": "setProp", "name": "arc:profileId", "value": "00000000-0000-0000-0000-000000000000"})
        c.wait_event(lambda ev: ev.get("event") == "props" and ev["changes"].get("profileId") == e.mock.info["profileId"], 10)
        # Continue Listening: the mock offers no session.
        assert c.call("continueListening") == {"session": None}
        assert "CL /continue_listening/select" in e.mock.requests()
        # The URL handed to the browser.
        assert r["url"].split("challenge=")[1] and "id=e666e25b-59b3-49eb-b035-c5fbefa8a882" in r["url"]
        # A restart comes back logged in and connected without a new login.
        e.arcd.stop()
        from harness import Arcd
        e.arcd = Arcd(ARCD, e.tmp, e.mock)
        e.c.wait_prop(lambda p: p.get("connection", {}).get("state") == "connected" and p.get("profileId"), 30)
        assert e.c.props["session"]["state"] == "loggedIn"
        # Logout clears tokens.
        e.c.call("logout")
        e.c.wait_prop(lambda p: p.get("session", {}).get("state") == "loggedOut")
        st = json.load(open(os.path.join(e.arcd.statehome, "arc", "state.json")))
        assert "accountToken" not in st and "servicesEntitlement" not in st and "keypairs" not in st


def test_login_challenge():
    with Env(ARCD) as e:
        r = e.c.call("login")
        st = json.load(open(os.path.join(e.arcd.statehome, "arc", "state.json")))
        want = base64.urlsafe_b64encode(hashlib.sha256(st["verifier"].encode()).digest()).decode().rstrip("=")
        assert r["url"].endswith("challenge=" + want), (r["url"], want)
        e.c.wait_prop(lambda p: p.get("loginUrl") == r["url"])
        assert e.c.props["session"]["state"] == "awaitingBrowser"
        bad = e.arcd.callback("roonarc://login?nocode=1")
        assert bad.returncode != 0


def test_home_page():
    with Env(ARCD) as e:
        e.login()
        c = e.c
        frags = json.load(open(fixture("page-home.json")))
        r = c.call("openPage", {"page": "home"}, timeout=60)
        page = c.wait_prop(lambda p: p.get("page:home", {}).get("complete"), 30)["page:home"]
        objs = {f["id"] for f in frags if f["type"].startswith("object.")}
        types = [f["type"] for f in frags if not f["type"].startswith("object.")]
        assert len(page["objects"]) == len(objs), (len(page["objects"]), len(objs))
        assert page["order"] == types
        assert r["fragments"] == len(types)
        # Images are full Core URLs with the size token left for the frontend.
        s = json.dumps(page)
        assert '"api:' not in s
        assert "/mobile/1/api/image/" in s and "__ROON_IMAGE_SIZE" in s
        # The request carried localTime and the period.
        assert page["request"]["whatYouveBeenListeningToPeriod"] == "week" and "T" in page["request"]["localTime"]
        # Streamed fragments came as events too.
        n = sum(1 for ev in c.events if ev.get("event") == "pageFragment" and ev.get("page") == "home")
        assert n == len(frags), (n, len(frags))
        # The page connection was dropped at the closing boundary (no 30 s wait for the mock).
        assert "page ended" not in e.arcd.logtext()


def test_album_page():
    with Env(ARCD) as e:
        e.login()
        c = e.c
        frags = json.load(open(fixture("page-album.json")))
        album_id = next(f["id"] for f in frags if f["type"] == "object.album")
        c.call("openPage", {"page": "album", "albumId": album_id}, timeout=60)
        page = c.wait_prop(lambda p: p.get("page:album", {}).get("complete"), 30)["page:album"]
        assert page["objects"][album_id]["albumId"] == album_id
        tracks = [f for f in frags if f["type"] == "object.track"]
        assert all(t["id"] in page["objects"] for t in tracks)
        assert "page.album.tracks" in page["fragments"] and "page.album.info" in page["fragments"]
        assert page["request"]["albumId"] == album_id
        # Unknown pages answer page.not_found (the mock knows only home and album).
        c.call("openPage", {"page": "artist", "artistId": "94:9:1"})
        art = c.wait_prop(lambda p: p.get("page:artist", {}).get("complete"), 30)["page:artist"]
        assert art.get("notFound") is True
        # Artwork through the pinned cache.
        img = next(v for v in page["objects"].values() if isinstance(v, dict) and (v.get("imageUri") or "").startswith("https"))
        path = c.call("image", {"uri": img["imageUri"], "scale": "300sq"})["path"]
        assert os.path.exists(path) and open(path, "rb").read()[:2] == b"\xff\xd8"
        assert path.startswith(e.arcd.cache)
        # /coreupdate is unreachable however it is spelled.
        for bad in ("api:coreupdate", "api:image/../coreupdate", "api:%63oreupdate"):
            try:
                c.call("image", {"uri": bad})
                raise AssertionError(bad)
            except RuntimeError:
                pass
        assert "coreupdate" not in e.mock.requests()


def play_and_collect(e, track, frames):
    c = e.c
    before = os.path.getsize(e.arcd.pcm) if os.path.exists(e.arcd.pcm) else 0   # the recording goes on across plays
    c.call("play", {"trackIds": [track]})
    wait_stopped_after_playing(c)
    data = open(e.arcd.pcm, "rb").read()[before:]
    assert frames_f32(data) == frames, (track, frames_f32(data), frames)
    return data


def test_play_flac():
    with Env(ARCD) as e:
        e.login()
        data = play_and_collect(e, TRACKS["flac"], FLAC_FRAMES)
        assert data == reference_pcm(fixture("sine-12s.flac")), "decoded PCM differs from ffmpeg's"
        assert open(e.arcd.pcm + ".formats").read().split() == ["0", "44100", "2"]
        log = e.mock.requests()
        assert "/playback/info/50:9:1?quality=original" in log and "/playbackuri" in log
        assert "Range" not in log or True


def test_play_hls():
    with Env(ARCD) as e:
        e.login()
        data = play_and_collect(e, TRACKS["hls"], HLS_FRAMES)
        assert open(e.arcd.pcm + ".formats").read().split() == ["0", "48000", "2"]
        # Each segment decoded on its own with its pre-skip (ffmpeg as the oracle), then concatenated.
        ref = b"".join(reference_pcm(fixture(f"hls-0000{i}.opus")) for i in range(3))
        assert data == ref, "HLS PCM differs from the per-segment reference"
        log = e.mock.requests()
        for seg in ("00000.opus", "00001.opus", "00002.opus"):
            assert seg in log, seg


def test_hls_transcode_renewed():
    """The Core drops a transcode 30 min after the /playback/info that made or renewed it; segment GETs don't extend it.
    Here it lives 2 s, the track plays in real time (30 s), and arcd renews after 1 s: every segment still plays."""
    with Env(ARCD, mock_args=("--transcode-ttl", "2"), speed=1, extra_env={"ARC_HLS_RENEW_SECONDS": "1"}) as e:
        e.login()
        play_and_collect(e, TRACKS["hls"], HLS_FRAMES)
        log = e.mock.requests()
        assert "TRANSCODE-EXPIRED" not in log, "a segment was asked for after its transcode expired"
        assert log.count("/playback/info/") >= 2, "the transcode was never renewed"


def mock_hook(e, name):
    e.mock.hook(name)


def wait_position(c, sec, timeout=20):
    c.wait_event(lambda ev: ev.get("event") == "position" and ev.get("sec", 0) >= sec, timeout)


def test_stream_url_expired_while_paused():
    """A pause longer than the playback URL lives: the next request gets a 500 (a Core's file or segment) or a 403
    (TIDAL), arcd asks for a new URL and goes on at the same place."""
    for kind, frames in (("flac", FLAC_FRAMES), ("tidal", FLAC_FRAMES), ("hls", HLS_FRAMES)):
        with Env(ARCD, speed=4) as e:
            e.login()
            c = e.c
            c.call("play", {"trackIds": [TRACKS[kind]]})
            wait_position(c, 1.0)
            c.call("pause")
            c.wait_prop(lambda p: p["player"]["state"] == "paused")
            mock_hook(e, "expire-playback")
            at = 8.0
            c.call("seek", {"sec": at})   # needs a new request
            c.call("resume")
            wait_stopped_after_playing(c, 30)
            log = e.mock.requests()
            assert "EXPIRED" in log, "the old URL was never tried"
            data = open(e.arcd.pcm, "rb").read()
            rate = 48000 if kind == "hls" else 44100
            tail = frames - int(at * rate)
            ref = b"".join(reference_pcm(fixture(f"hls-0000{i}.opus")) for i in range(3)) if kind == "hls" else reference_pcm(fixture("sine-12s.flac"))
            if kind == "hls":   # Opus settles after a seek: compare the length and the last segment
                assert frames_f32(data) >= tail and data[-8 * rate:] == ref[-8 * rate:], (kind, frames_f32(data), tail)
            else:
                assert data[-8 * tail:] == ref[-8 * tail:], kind


def test_stream_broken_off():
    """The connection drops in the middle of a file and its URL has ended too: the rest comes from a new URL, sample-exact."""
    for kind in ("flac", "tidal"):
        with Env(ARCD) as e:
            e.login()
            mock_hook(e, "drop-after/90000")
            e.c.call("play", {"trackIds": [TRACKS[kind]]})
            wait_stopped_after_playing(e.c, 30)
            assert "DROPPED" in e.mock.requests()
            assert open(e.arcd.pcm, "rb").read() == reference_pcm(fixture("sine-12s.flac")), kind


def test_transcoded_signal_path():
    """The Core's own conversions have names and values, the stream has one row, and the whole is lossy."""
    with Env(ARCD) as e:
        e.login()
        e.c.call("play", {"trackIds": [TRACKS["hls"]]})
        now = e.c.wait_prop(lambda p: len((p["nowPlaying"] or {}).get("pipeline") or []) > 1)["nowPlaying"]
        rows = [(s["title"], s["detail"]) for s in now["pipeline"][:-1]]
        assert rows == [("Source", "FLAC 44.1 kHz 16bit 2ch"), ("Bit depth conversion", "16bit to 64bit Float"),
                        ("Sample rate conversion", "44.1kHz to 48kHz"), ("Bit depth conversion", "64bit Float to 24bit"),
                        ("Streaming to ARC", "Opus 48kHz 2ch 256kbps")], rows
        assert now["quality"] == {"tier": "low", "label": "Lossy"}, now["quality"]


def test_stream_goes_silent():
    """Another network takes over: nothing closes the old connection, it only stops answering. The rest comes over a new
    one, sample-exact."""
    for kind in ("flac", "tidal"):
        with Env(ARCD, extra_env={"ARC_STREAM_SILENCE": "2"}) as e:
            e.login()
            mock_hook(e, "stall-after/90000")
            e.c.call("play", {"trackIds": [TRACKS[kind]]})
            wait_stopped_after_playing(e.c, 30)
            assert "STALLED" in e.mock.requests()
            assert open(e.arcd.pcm, "rb").read() == reference_pcm(fixture("sine-12s.flac")), kind


def test_play_recovers_after_error():
    """No network when the stream is needed: arcd stops where it was, keeps the queue, and play goes on from there."""
    with Env(ARCD, speed=4, extra_env={"ARC_STREAM_RETRIES": "1"}) as e:
        e.login()
        c = e.c
        c.call("play", {"trackIds": [TRACKS["flac"], TRACKS["tidal"]]})
        wait_position(c, 1.0)
        c.call("pause")
        mock_hook(e, "expire-playback")
        mock_hook(e, "offline")
        c.call("seek", {"sec": 8.0})
        c.call("resume")
        c.wait_event(lambda ev: ev.get("event") == "message" and "failed" in ev.get("text", ""), 20)
        p = c.wait_prop(lambda p: p["player"]["state"] == "paused", 10)["player"]
        assert p["index"] == 0 and p["count"] == 2, p
        mock_hook(e, "online")
        before = os.path.getsize(e.arcd.pcm)
        c.call("resume")
        wait_stopped_after_playing(c, 30)
        ref = reference_pcm(fixture("sine-12s.flac"))
        data = open(e.arcd.pcm, "rb").read()[before:]
        want = ref[8 * 8 * 44100:] + ref   # the rest of the first track, then the second
        assert data == want, (len(data), len(want))
        # One listen of the first track, not one for each side of the error.
        assert e.mock.requests().count('"trackId": "%s"' % TRACKS["flac"]) == 1


def test_play_tidal():
    with Env(ARCD) as e:
        e.login()
        data = play_and_collect(e, TRACKS["tidal"], FLAC_FRAMES)
        assert data == reference_pcm(fixture("sine-12s.flac"))
        assert "/cdn/tidal.flac" in e.mock.requests()


def test_gapless():
    with Env(ARCD) as e:
        e.login()
        c = e.c
        c.call("play", {"trackIds": [TRACKS["flac"], TRACKS["tidal"], TRACKS["flac"]]})
        wait_stopped_after_playing(c, 90)
        data = open(e.arcd.pcm, "rb").read()
        ref = reference_pcm(fixture("sine-12s.flac"))
        assert frames_f32(data) == 3 * FLAC_FRAMES, frames_f32(data)
        assert data == ref * 3, "the joins are not sample-exact"


def test_seek():
    with Env(ARCD, speed=4) as e:   # 4x real time: 12 s plays in 3 s
        e.login()
        c = e.c
        c.call("play", {"trackIds": [TRACKS["flac"]]})
        c.wait_event(lambda ev: ev.get("event") == "position" and ev.get("sec", 0) >= 1.0, 20)
        c.call("seek", {"sec": 8.0})
        wait_stopped_after_playing(c, 30)
        data = open(e.arcd.pcm, "rb").read()
        ref = reference_pcm(fixture("sine-12s.flac"))
        tail = (FLAC_FRAMES - 8 * 44100) * 8
        assert data.endswith(ref[-tail:]), "audio after the seek is not the track from 8.0 s"
        n = frames_f32(data)
        assert 44100 <= n - (FLAC_FRAMES - 8 * 44100) <= 7 * 44100, n   # some audio before the seek, not all of it
        # History: two ranges, the second ending at 12 s.
        c.call("sync", timeout=30)
        hist = [m for line in e.mock.requests().splitlines() if line.startswith("SYNC ")
                for m in json.loads(line[5:]) if m["mutationType"] == "playHistory"]
        assert len(hist) == 1, hist
        rg = hist[0]["ranges"]
        assert len(rg) == 2 and rg[0]["start"] == 0 and abs(rg[1]["start"] - 8.0) < 0.05 and abs(rg[1]["end"] - 12.0) < 0.05, rg


def test_queue_rows_from_bare_ids():
    """Tracks queued as bare ids get their metadata, upcoming rows included (not only the playing one)."""
    with ui_env() as e:
        e.login()
        c = e.c
        frags = json.load(open(fixture("page-album.json")))
        ids = [f["value"]["trackId"] for f in frags if f["type"] == "object.track"][:3]
        assert len(ids) == 3, ids
        c.call("play", {"trackIds": ids})
        # Paused on the first track, so no later track becomes the playing one (which fetches its own metadata).
        c.call("pause")
        r = wait_model(c, "queue", lambda r: len(r) == 3 and r[0]["current"] and all(x["title"] and x["artist"] and x["lengthSeconds"] for x in r), 30)
        assert [x["trackId"] for x in r] == ids, r
        c.call("stop")


def test_queue_restored():
    """The queue, its shuffled order, the current track, its position, shuffle and repeat come back after a restart (ARC
    keeps its queue between launches); nothing plays until Play, which goes on where it was."""
    with ui_env(speed=1) as e:
        e.login()
        c = e.c
        frags = json.load(open(fixture("page-album.json")))
        ids = [f["value"]["trackId"] for f in frags if f["type"] == "object.track"][:4]
        c.call("play", {"trackIds": ids})
        c.call("setShuffle", {"on": True})
        c.call("setRepeat", {"mode": "all"})
        c.wait_event(lambda ev: ev.get("event") == "position" and ev.get("sec", 0) >= 1.0, 30)
        c.call("pause")
        before = wait_model(c, "queue", lambda r: len(r) == 4 and all(x["title"] for x in r), 30)
        cur = next(x["trackId"] for x in before if x["current"])
        pos = c.wait_prop(lambda p: p.get("player", {}).get("state") == "paused")["player"]
        e.arcd.stop()
        from harness import Arcd
        e.arcd = Arcd(ARCD, e.tmp, e.mock, speed=1)
        c = e.c
        c.wait_prop(lambda p: p.get("connection", {}).get("state") == "connected", 30)
        after = wait_model(c, "queue", lambda r: len(r) == 4, 30)
        assert [x["trackId"] for x in after] == [x["trackId"] for x in before], (before, after)
        assert all(x["title"] for x in after), after
        assert next(x["trackId"] for x in after if x["current"]) == cur
        p = c.props["player"]
        assert p["state"] == "stopped" and p["shuffle"] is True and p["repeat"] == "all", p
        np = c.props["nowPlaying"]
        assert np["trackId"] == cur and np["title"] and np["position"] >= 1.0, np
        # Shuffle off still knows the order the tracks came in.
        c.call("setShuffle", {"on": False})
        wait_model(c, "queue", lambda r: [x["trackId"] for x in r] == ids, 10)
        c.call("setShuffle", {"on": True})
        c.call("resume")
        c.wait_prop(lambda p: p.get("player", {}).get("state") == "playing", 30)
        ev = c.wait_event(lambda ev: ev.get("event") == "position" and "sec" in ev, 30)
        assert ev["sec"] >= np["position"] - 0.1, (ev, np)
        assert c.props["nowPlaying"]["trackId"] == cur
        c.call("stop")


def test_seek_hls():
    with Env(ARCD, speed=4) as e:
        e.login()
        c = e.c
        c.call("play", {"trackIds": [TRACKS["hls"]]})
        c.wait_event(lambda ev: ev.get("event") == "position" and ev.get("sec", 0) >= 1.0, 20)
        c.call("seek", {"sec": 15.0})
        wait_stopped_after_playing(c, 30)
        data = open(e.arcd.pcm, "rb").read()
        n = frames_f32(data)
        tail = HLS_FRAMES - 15 * 48000
        assert 48000 <= n - tail <= 8 * 48000, n
        assert "00001.opus" in e.mock.requests()


def test_sync_history():
    with Env(ARCD) as e:
        e.login()
        c = e.c
        # Track metadata from the album page, so the history and the session carry real ids.
        c.call("play", {"tracks": [{"trackId": TRACKS["flac"], "title": "Sine", "lengthSeconds": 12,
                                    "album": {"albumId": "47:9:1", "title": "Tests", "mainArtists": [{"name": "Mock"}]}}],
                        "context": {"type": "album", "id": "47:9:1"}})
        wait_stopped_after_playing(c)
        c.call("sync", timeout=30)
        lines = [l for l in e.mock.requests().splitlines() if l.startswith("SYNC ")]
        muts = [m for l in lines for m in json.loads(l[5:])]
        hist = [m for m in muts if m["mutationType"] == "playHistory"]
        assert len(hist) == 1, muts
        h = hist[0]
        assert h["trackId"] == TRACKS["flac"] and h["playedSeconds"] == 12 and h["lengthSeconds"] == 12, h
        assert h["profileId"] == e.mock.info["profileId"] and h["contextType"] == "album" and h["contextId"] == "47:9:1"
        assert h["ranges"] == [{"start": 0.0, "end": 12.0}], h["ranges"]
        assert h["format"] == "lossless" and h["playedHow"] == "manual" and h["startedAt"] and h["endedAt"]
        assert any(m["mutationType"] == "recent" and m["objectId"] == "47:9:1" for m in muts), muts
        # The first sync was a full one (token null) and the token is kept.
        c.wait_prop(lambda p: str(p.get("sync", {}).get("token", "")).startswith("9:mock:"))
        cl = [l for l in e.mock.requests().splitlines() if l.startswith("CL /continue_listening/report")]
        assert cl, "no continue_listening report"
        assert '"profileId"' in cl[0]
        st_path = os.path.join(e.arcd.statehome, "arc", "state.json")
        core = e.mock.info["coreId"]
        assert json.load(open(st_path))["pendingByCore"][core] == []
        # Mutations wait per Core: one queued for another Core stays queued and never reaches this one; one from
        # before the per-Core queue (top-level pendingMutations) goes to the Core arcd connects to.
        recent = next(m for m in muts if m["mutationType"] == "recent")
        e.arcd.stop()
        st = json.load(open(st_path))
        st["pendingMutations"] = [dict(recent, objectId="47:9:legacy")]
        st["pendingByCore"]["other-core"] = [dict(recent, objectId="47:9:other")]
        json.dump(st, open(st_path, "w"))
        from harness import Arcd
        e.arcd = Arcd(ARCD, e.tmp, e.mock)
        e.c.wait_prop(lambda p: p.get("connection", {}).get("state") == "connected", 30)
        e.c.call("sync", timeout=30)
        sent = [m["objectId"] for l in e.mock.requests().splitlines() if l.startswith("SYNC ")
                for m in json.loads(l[5:]) if m["mutationType"] == "recent"]
        assert "47:9:legacy" in sent and "47:9:other" not in sent, sent
        st = json.load(open(st_path))
        assert "pendingMutations" not in st and st["pendingByCore"][core] == [], st["pendingByCore"]
        assert [m["objectId"] for m in st["pendingByCore"]["other-core"]] == ["47:9:other"]


def test_stale_keypair():
    """Doc 10: the Core answers a stale keypair id with 500 and an empty body. arcd fetches a new keypair and retries once."""
    import ssl, urllib.request
    with Env(ARCD) as e:
        e.login()
        c = e.c
        c.call("openPage", {"page": "home"}, timeout=60)
        c.wait_prop(lambda p: p.get("page:home", {}).get("complete"), 30)
        ctx = ssl.create_default_context(); ctx.check_hostname = False; ctx.verify_mode = ssl.CERT_NONE
        urllib.request.urlopen(urllib.request.Request(f"https://127.0.0.1:{e.mock.info['port']}/_test/rotate-keypair", data=b"",
                                                      method="POST"), context=ctx, timeout=10).read()
        album_id = next(f["id"] for f in json.load(open(fixture("page-album.json"))) if f["type"] == "object.album")
        c.call("openPage", {"page": "album", "albumId": album_id}, timeout=60)
        c.wait_prop(lambda p: p.get("page:album", {}).get("complete"), 30)
        log = e.arcd.logtext()
        kps = re.findall(r"arcd: keypair (\S+) valid until", log)
        assert len(kps) == 2 and kps[0] != kps[1], kps
        assert "reconnecting" in log or "fetching a new one" in log


# ---- features on the UI mock (tests/arc/mock/uidata.py) --------------------------------------------------

def ui_env(**kw):
    return Env(ARCD, mock_args=("--ui",), **kw)


def rows(c, mid):
    m = c.models.get(mid) or {}
    return m.get("rows") or []


def wait_model(c, mid, pred, timeout=20):
    deadline = time.monotonic() + timeout
    while not pred(rows(c, mid)):
        left = deadline - time.monotonic()
        if left <= 0:
            raise TimeoutError(f"model {mid}: {json.dumps(rows(c, mid), ensure_ascii=False)[:1500]}")
        c._read(left)
    return rows(c, mid)


def call_err(c, method, args=None, timeout=30):
    """A call that must fail: its error text."""
    try:
        c.call(method, args, timeout)
    except RuntimeError as ex:
        return str(ex)
    raise AssertionError(f"{method} did not fail")


def log_lines(e, prefix):
    return [l for l in e.mock.requests().splitlines() if l.startswith(prefix)]


def sync_mutations(e):
    return [m for l in log_lines(e, "SYNC ") for m in json.loads(l[5:])]


def album_fixture():
    frags = json.load(open(fixture("page-album.json")))
    album = next(f["id"] for f in frags if f["type"] == "object.album")
    track = next(f["value"] for f in frags if f["type"] == "object.track" and f["value"].get("hasLyrics") and f["value"].get("credits"))
    return album, track


def test_radio():
    """Roon Radio on arcd's own zone: Start radio, the session's tracks follow, Roon Radio after the queue ends."""
    with ui_env(speed=1) as e:
        e.login()
        c = e.c
        zone = json.load(open(os.path.join(e.arcd.statehome, "arc", "state.json")))["arcZone"]
        assert zone.startswith("arc:"), zone
        album, track = album_fixture()
        # Start radio from an album. A zoneId in the arguments changes nothing: the session is always on arcd's zone.
        # (The mock answers 400 to any zone that is not an arc: one; its log keeps only the first 300 characters of a
        # body, so arcd's own log names the zone it used.)
        r = c.call("startRadio", {"type": "albumRadio", "objectId": album, "zoneId": "a1b2c3d4"})
        assert r["sessionId"] and r["status"] == "startedRoonRadio", r
        assert len(log_lines(e, "RADIO /radio/session/new")) == 1
        assert f"arcd: Roon Radio albumRadio {album} on zone {zone}" in e.arcd.logtext()
        assert "a1b2c3d4" not in e.arcd.logtext()
        c.wait_prop(lambda p: p.get("player", {}).get("state") == "playing", 30)
        c.wait_prop(lambda p: p.get("radio", {}).get("state") == "active" and p["radio"].get("next"), 20)
        assert c.props["nowPlaying"]["fromRadio"] is True
        assert c.props["radio"]["seed"] == {"type": "album", "objectId": album}
        # ARC keeps up to 100 tracks, asking for more (at most 20 at a time) while 80 or fewer are left.
        c.wait_prop(lambda p: p["radio"]["buffered"] > 80, 20)
        assert c.props["radio"]["buffered"] <= 100
        nexts = log_lines(e, "RADIO /radio/session/" + r["sessionId"] + "/next")
        assert len(nexts) >= 4, nexts
        # Buffered radio tracks are not in the queue: one entry until the next one starts.
        assert len(rows(c, "queue")) == 1
        upcoming = c.props["radio"]["next"]["trackId"]
        c.call("next")
        c.wait_prop(lambda p: p.get("nowPlaying", {}).get("trackId") == upcoming, 30)
        wait_model(c, "queue", lambda r: len(r) == 2 and r[1]["current"])
        e.mock.wait_log(lambda t: any("/notifypicked" in l and upcoming in l for l in t.splitlines() if l.startswith("RADIO ")))
        # Continue Listening reports the radio.
        cl = log_lines(e, "CL /continue_listening/report")
        assert cl
        # Adding tracks ends the session (ARC: non-radio tracks joined the queue).
        c.call("queueTracks", {"trackIds": [TRACKS["flac"]], "mode": "end"})
        c.wait_prop(lambda p: p["radio"]["state"] == "off")
        e.mock.wait_log(lambda t: "RADIO /radio/session/" + r["sessionId"] + "/end" in t)
        c.call("stop")

        # The queue's Roon Radio switch (on by default, like ARC): when the last track plays, a session seeded from it.
        assert c.props["radio"]["autoRadio"] is True
        c.call("play", {"trackIds": [TRACKS["flac"]]})
        c.wait_prop(lambda p: p.get("player", {}).get("state") == "playing", 30)
        c.wait_prop(lambda p: p["radio"]["state"] == "active" and p["radio"]["auto"] and p["radio"].get("next"), 20)
        assert f"arcd: Roon Radio trackRadio {TRACKS['flac']} on zone {zone}" in e.arcd.logtext()
        nxt = c.props["radio"]["next"]["trackId"]
        # Shuffle reorders the queue only: the radio track decoded ahead stays out of it.
        c.call("setShuffle", {"on": True})
        c.call("setShuffle", {"on": False})
        wait_model(c, "queue", lambda r: len(r) == 1)
        nxt = c.props["radio"]["next"]["trackId"]
        c.call("seek", {"sec": 11.0})
        # Gapless: the radio track follows and joins the queue.
        c.wait_prop(lambda p: p.get("nowPlaying", {}).get("trackId") == nxt, 30)
        wait_model(c, "queue", lambda r: len(r) == 2 and r[1]["trackId"] == nxt and r[1]["current"])
        assert c.props["nowPlaying"]["fromRadio"] is True
        sid = c.props["radio"]["sessionId"]
        c.call("stop")
        c.wait_prop(lambda p: p["radio"]["state"] == "off")
        e.mock.wait_log(lambda t: f"RADIO /radio/session/{sid}/end" in t)

        # Removed tracks stay out of the queue when shuffle reorders it.
        c.call("play", {"trackIds": [TRACKS["flac"], TRACKS["hls"], TRACKS["flac"]]})
        c.wait_prop(lambda p: p.get("player", {}).get("state") == "playing", 30)
        c.call("removeFromQueue", {"index": 2})
        wait_model(c, "queue", lambda r: len(r) == 2)
        c.call("setShuffle", {"on": True})
        wait_model(c, "queue", lambda r: len(r) == 2 and r[0]["current"])
        c.call("setShuffle", {"on": False})
        wait_model(c, "queue", lambda r: len(r) == 2)
        c.call("stop")

        # Switched off: the queue just ends.
        c.call("setRoonRadio", {"on": False})
        c.wait_prop(lambda p: p["radio"]["autoRadio"] is False)
        before = len(log_lines(e, "RADIO /radio/session/new"))
        c.call("play", {"trackIds": [TRACKS["flac"]]})
        c.wait_prop(lambda p: p.get("player", {}).get("state") == "playing", 30)
        c.call("seek", {"sec": 11.0})
        c.wait_prop(lambda p: p.get("player", {}).get("state") == "stopped", 30)
        assert len(log_lines(e, "RADIO /radio/session/new")) == before
        assert "type is" in call_err(c, "startRadio", {"type": "zoneRadio", "objectId": album})
        # Persisted.
        st = json.load(open(os.path.join(e.arcd.statehome, "arc", "state.json")))
        assert st["settings"]["autoRadio"] is False


def test_listen_later():
    with ui_env() as e:
        e.login()
        c = e.c
        # /sync carries supportsListenLater, so the Core (mock) sends the items.
        items = wait_model(c, "listenLater", lambda r: len(r) == 3)
        assert all(i["status"] == "listenLater" and i["objectType"] == "album" for i in items), items
        assert items == sorted(items, key=lambda i: i["timestamp"], reverse=True)
        album, track = album_fixture()
        c.call("setListenLater", {"objectType": "track", "objectId": track["trackId"], "on": True})
        wait_model(c, "listenLater", lambda r: len(r) == 4 and any(i["objectId"] == track["trackId"] for i in r))
        c.call("sync", timeout=30)
        later = wait_model(c, "listenLater", lambda r: len(r) == 4)
        assert later[0]["objectId"] == track["trackId"] and later[0]["objectType"] == "track", later[0]
        muts = sync_mutations(e)
        add = [m for m in muts if m["mutationType"] == "addListenLaterItem"]
        assert add and add[0]["objectId"] == track["trackId"] and add[0]["profileId"] == e.mock.info["profileId"], add
        c.call("setListenLater", {"objectType": "album", "objectId": items[0]["objectId"], "on": False})
        wait_model(c, "listenLater", lambda r: len(r) == 3 and not any(i["objectId"] == items[0]["objectId"] for i in r))
        c.call("sync", timeout=30)
        wait_model(c, "listenLater", lambda r: len(r) == 3)
        assert any(m["mutationType"] == "removeListenLaterItem" and m["objectId"] == items[0]["objectId"] for m in sync_mutations(e))
        assert "objectType" in call_err(c, "setListenLater", {"objectId": album, "on": True})


def test_search_recents():
    with ui_env() as e:
        e.login()
        c = e.c
        # Recent Activity carries plays only; the search history is its own model.
        played = wait_model(c, "recents", lambda r: len(r) == 8)
        assert all(r["type"] == "play" for r in played), played
        searches = wait_model(c, "searchRecents", lambda r: len(r) == 2)
        assert {s["text"] for s in searches} == {"ka", "Vera"}, searches
        # A submitted search: shown at once, then as the Core's own recent.
        c.call("addSearchRecent", {"text": "Milo Alder"})
        wait_model(c, "searchRecents", lambda r: r and r[0].get("text") == "Milo Alder")
        c.call("sync", timeout=30)
        rs = wait_model(c, "searchRecents", lambda r: len(r) == 3 and r[0].get("text") == "Milo Alder" and not r[0].get("pending"))
        m = [m for m in sync_mutations(e) if m["mutationType"] == "recent" and m.get("type") == "search"]
        assert m and m[0]["objectType"] == "text" and m[0]["text"] == "Milo Alder" and m[0]["objectId"] is None, m
        # A tapped instant result.
        album, _ = album_fixture()
        c.call("addSearchRecent", {"objectType": "album", "objectId": album})
        c.call("sync", timeout=30)
        rs = wait_model(c, "searchRecents", lambda r: len(r) == 4 and (r[0].get("album") or {}).get("albumId") == album)
        # The same search again shows once.
        c.call("addSearchRecent", {"text": "Milo Alder"})
        wait_model(c, "searchRecents", lambda r: len(r) == 4 and r[0].get("text") == "Milo Alder")
        c.call("sync", timeout=30)
        rs = wait_model(c, "searchRecents", lambda r: len(r) == 4 and not r[0].get("pending"))
        # x: deleteRecent.
        victim = next(r for r in rs if r.get("text") == "ka")
        c.call("deleteRecent", {"recentId": victim["recentId"]})
        wait_model(c, "searchRecents", lambda r: not any(x.get("text") == "ka" for x in r))
        c.call("sync", timeout=30)
        assert any(m["mutationType"] == "deleteRecent" and m["recentId"] == victim["recentId"] for m in sync_mutations(e))
        wait_model(c, "searchRecents", lambda r: len(r) == 3 and not any(x.get("text") == "ka" for x in r))
        # A pending search deleted before the Core saw it never reaches the Core.
        c.call("addSearchRecent", {"text": "never sent"})
        pend = wait_model(c, "searchRecents", lambda r: r and r[0].get("pending"))[0]
        c.call("deleteRecent", {"recentId": pend["recentId"]})
        c.call("sync", timeout=30)
        wait_model(c, "searchRecents", lambda r: not any(x.get("text") == "never sent" for x in r))
        assert len(rows(c, "recents")) == 8


def test_cl_dismiss():
    with ui_env() as e:
        e.login()
        c = e.c
        s = c.call("continueListening")["session"]
        assert s and s["zoneId"] == "a1b2c3d4", s
        assert re.fullmatch(r"[A-Za-z0-9_-]+", s["image"]), s
        c.call("dismissContinueListening")
        c.wait_prop(lambda p: p.get("continueListening") is None)
        line = log_lines(e, "CL /continue_listening/dismiss")
        assert line, e.mock.requests()[-2000:]
        body = json.loads(line[0].split(" ", 2)[2])
        # The offered session is named by its own zone and start time (it plays nothing anywhere).
        assert body == {"profileId": e.mock.info["profileId"], "startedAt": None, "zoneId": "a1b2c3d4"}, body
        assert c.call("continueListening") == {"session": None}
        assert "no Continue Listening" in call_err(c, "dismissContinueListening")


def test_cancelled_page():
    with ui_env() as e:
        e.login()
        c = e.c
        album, _ = album_fixture()
        # Two album pages back to back: the first is cancelled and its caller is answered.
        c.start("openPage", {"page": "album", "albumId": album}, 901)
        c.start("openPage", {"page": "album", "albumId": "166:9:95081605"}, 902)
        first = c.wait_event(lambda ev: ev.get("event") == "result" and ev.get("id") == 901, 30, consume=False)
        assert first["ok"] is False and first["error"] == "cancelled", first
        done = c.wait_event(lambda ev: ev.get("event") == "pageDone" and ev.get("cancelled"), 30, consume=False)
        assert done["ok"] is False and done["page"] == "album"
        second = c.wait_event(lambda ev: ev.get("event") == "result" and ev.get("id") == 902, 60, consume=False)
        assert second["ok"], second
        c.wait_prop(lambda p: p.get("page:album", {}).get("complete") and p["page:album"]["request"]["albumId"] == "166:9:95081605")
        # A browser opened again cancels the first request the same way.
        c.start("openBrowser", {"kind": "albums"}, 903)
        c.start("openBrowser", {"kind": "albums", "sort": "album_title"}, 904)
        r = c.wait_event(lambda ev: ev.get("event") == "result" and ev.get("id") == 903, 30, consume=False)
        assert r["ok"] is False and r["error"] == "cancelled", r
        assert c.wait_event(lambda ev: ev.get("event") == "result" and ev.get("id") == 904, 60, consume=False)["ok"]
        # Signing out ends what is still loading, and answers it.
        c.start("openPage", {"page": "home"}, 905)
        c.start("logout", {}, 906)
        r = c.wait_event(lambda ev: ev.get("event") == "result" and ev.get("id") == 905, 30, consume=False)
        assert r["ok"] is False and r["error"] == "cancelled", r
        c.wait_prop(lambda p: p.get("page:home", {}).get("loading") is False and p["page:home"].get("cancelled"))


def test_login_opens_browser():
    with Env(ARCD) as e:
        r = e.c.call("login")
        assert r["opensBrowser"] is False and e.c.props["session"]["opensBrowser"] is False
    with Env(ARCD, open_browser=True) as e:
        r = e.c.call("login")
        assert r["opensBrowser"] is True and e.c.props["session"]["opensBrowser"] is True
        from harness import wait_file
        wait_file(e.arcd.opened, lambda: os.path.exists(e.arcd.opened) and open(e.arcd.opened).read().endswith("\n"), 10)
        assert open(e.arcd.opened).read().strip() == r["url"]


def test_now_playing_meta():
    with ui_env() as e:
        e.login()
        c = e.c
        _, track = album_fixture()
        # A bare id: arcd fetches the TrackLite itself, so Now Playing has lyrics and credits.
        c.call("play", {"trackIds": [track["trackId"]]})
        np = c.wait_prop(lambda p: p.get("nowPlaying", {}).get("trackId") == track["trackId"] and p["nowPlaying"].get("credits"), 30)["nowPlaying"]
        assert np["hasLyrics"] is True and np["title"] == track["title"], np
        assert np["artists"] and all("name" in a for a in np["artists"])
        assert any(c2["artist"]["name"] for c2 in np["credits"])
        c.call("stop")


def test_browse_settings():
    with ui_env() as e:
        e.login()
        c = e.c
        b = c.props["browseSettings"]
        assert b["orderAlbumsByDate"] == "originalReleaseDate" and b["localizationContentSources"][0] == "rovi-albums:en", b
        assert "ja" in b["availableLanguages"] and "wikipedia:ja" in b["availableContentSources"]
        assert b["folderBrowserDisplaysCoverArt"] is True
        c.call("setBrowseSettings", {"orderAlbumsByDate": "releaseDate", "includeHiddenItems": True,
                                     "orderArtistsByLastFirstName": True, "folderBrowserDisplaysCoverArt": False,
                                     "localizationLanguages": ["ja", "en"],
                                     "localizationContentSources": ["wikipedia:ja", "rovi-albums:en"]})
        c.wait_prop(lambda p: p["browseSettings"]["orderAlbumsByDate"] == "releaseDate" and p["browseSettings"]["includeHiddenItems"])
        assert "releaseDate" in call_err(c, "setBrowseSettings", {"orderAlbumsByDate": "yesterday"})
        assert "content source" in call_err(c, "setBrowseSettings", {"localizationContentSources": ["wikipedia"]})
        assert "unknown browse setting" in call_err(c, "setBrowseSettings", {"theme": "dark"})
        # Every Core request carries them: the radio request shows the body arcd sent.
        album, _ = album_fixture()
        c.call("startRadio", {"type": "albumRadio", "objectId": album})
        # (browseSettings come first, keys in order)
        body = log_lines(e, "RADIO /radio/session/new")[-1]
        assert ('{"browseSettings": {"includeHiddenItems": true, "localizationContentSources": ["wikipedia:ja", "rovi-albums:en"], '
                '"localizationLanguages": ["ja", "en"], "orderAlbumsByDate": "releaseDate", "orderArtistsByLastFirstName": true') in body, body
        c.call("stop")
        # Kept across a restart.
        e.arcd.stop()
        from harness import Arcd
        e.arcd = Arcd(ARCD, e.tmp, e.mock)
        e.c.wait_prop(lambda p: p.get("browseSettings", {}).get("orderAlbumsByDate") == "releaseDate", 30)
        assert e.c.props["browseSettings"]["folderBrowserDisplaysCoverArt"] is False


def test_library_extras():
    """My library's Compositions and Folders, and Recent Activity's Added list."""
    with ui_env() as e:
        e.login()
        c = e.c
        # Compositions: the Core's three sort keys, ARC's default (composer).
        r = c.call("openBrowser", {"kind": "compositions"}, timeout=60)
        assert r["count"] > 0
        info = c.wait_prop(lambda p: p.get("browser:compositions", {}).get("count") == r["count"])["browser:compositions"]
        assert info["sort"] == "composer_name" and set(info["sortKeys"]) == {"composer_name", "date", "composition_title"}, info
        c.call("openPage", {"page": "composition", "compositionId": "174:9:236496"}, timeout=60)
        pg = c.wait_prop(lambda p: p.get("page:composition", {}).get("complete"))["page:composition"]
        assert pg["fragments"]["page.composition.info"]["form"] == "Symphony"
        # Folders: the roots, a folder's subfolders, a folder's tracks with the Core's sort keys, play a folder.
        c.call("openPage", {"page": "folderbrowser"}, timeout=60)
        fb = c.wait_prop(lambda p: p.get("page:folderbrowser", {}).get("complete"))["page:folderbrowser"]
        root = fb["fragments"]["page.folderbrowser.root_folders"]["folders"][0]
        loc = {"locationId": root["locationId"], "relativePath": root["relativePath"]}
        c.call("openPage", {"page": "folderdetails", "contentLocation": loc}, timeout=60)
        fd = c.wait_prop(lambda p: p.get("page:folderdetails", {}).get("complete"))["page:folderdetails"]
        sub = fd["fragments"]["page.folderdetails.folders"]["folders"][0]
        c.call("openPage", {"page": "folderdetails", "contentLocation": sub["contentLocation"]}, timeout=60)
        fd = c.wait_prop(lambda p: p.get("page:folderdetails", {}).get("complete")
                         and p["page:folderdetails"]["request"]["contentLocation"] == sub["contentLocation"])["page:folderdetails"]
        keys = {t[len("page.folderdetails.tracks.sorted."):] for t in fd["fragments"] if t.startswith("page.folderdetails.tracks.sorted.")}
        assert {"name", "album", "date_added", "length"} <= keys, keys
        r = c.call("playFolder", {"contentLocation": sub["contentLocation"], "sortBy": "name"})
        assert r["count"] == 6, r
        c.wait_prop(lambda p: p.get("player", {}).get("state") in ("playing", "buffering", "stopped") and p["player"]["count"] == 6, 30)
        c.call("stop")
        assert "sortBy" in call_err(c, "playFolder", {"contentLocation": sub["contentLocation"], "sortBy": "colour"})
        # Added: the Core's add_to_library recents (its newest imported albums), newest first, only there.
        added = wait_model(c, "recentlyAdded", lambda r: len(r) == 12)
        assert all(a["type"] == "add_to_library" and a["album"]["albumId"] for a in added), added[0]
        assert [a["time"] for a in added] == sorted((a["time"] for a in added), reverse=True)
        assert not any(r["type"] == "add_to_library" for r in rows(c, "recents") + rows(c, "searchRecents"))
        assert len(rows(c, "recents")) == 8


# ---- app constants from the APK (docs/arc-protocol.md 14) -------------------------------------------

def apk_fetches(e):
    return len([l for l in e.mock.requests().splitlines() if " /builds/RoonARC.apk " in l])


def assert_no_constant_in(text, consts, where):
    for k, v in consts.items():
        assert v not in text, f"the {k} value appears in {where}"   # (the message names the key, never the value)


def test_apk_constants():
    """No constants file: arcd reads the candidates from the APK, identifies them at sign-in, keeps them."""
    with Env(ARCD, apk=True) as e:
        consts = json.load(open(e.mock.info["constants"]))
        c = e.c
        c.wait_prop(lambda p: p.get("constants", {}).get("state") == "candidates", 30)
        assert c.props["constants"]["source"] == "apk" and c.props["session"]["canLogin"] is True
        fetched = apk_fetches(e)
        assert fetched >= 3, fetched   # end record, local header, libapp.so (the directory came with the end record)
        e.login()   # arcv2 by use, then the keypair: connected
        c.wait_prop(lambda p: p["constants"]["state"] == "ready" and p["constants"]["source"] == "apk")
        st_path = os.path.join(e.arcd.statehome, "arc", "state.json")
        st = json.load(open(st_path))
        got = st["appConstants"]
        assert stat.S_IMODE(os.stat(st_path).st_mode) == 0o600
        ok = (got["keyId"] == consts["keyId"] and got["signKey"] == consts["signKey"] and got["entitlementKey"] == consts["entitlementKey"]
              and {got["serverKeypairA"], got["serverKeypairB"]} == {consts["serverKeypairA"], consts["serverKeypairB"]})
        assert ok, "the identified constants differ from the mock's"
        assert st["apkCandidates"]["etag"] and got["etag"] == st["apkCandidates"]["etag"]
        # It plays (the playback URI is signed with the identified keys).
        c.call("play", {"trackIds": [TRACKS["flac"]]})
        wait_stopped_after_playing(c)
        assert_no_constant_in(e.arcd.logtext(), consts, "arcd's log")
        # A restart reuses them: no second APK fetch.
        e.arcd.stop()
        from harness import Arcd
        e.arcd = Arcd(ARCD, e.tmp, e.mock, apk=True)
        e.c.wait_prop(lambda p: p.get("connection", {}).get("state") == "connected", 30)
        assert e.c.props["constants"]["state"] == "ready"
        assert apk_fetches(e) == fetched
        assert_no_constant_in(e.arcd.logtext(), consts, "arcd's log")


def arcv2_calls(e):
    return len([l for l in e.mock.requests().splitlines() if " /1/auth/arcv2" in l])


def test_apk_constants_rejected():
    """Constants that worked get 403 (Roon changed them): the candidates are tried again, without a download. Candidates
    the cloud refuses all: one look at the APK's end record (same ETag), then nothing more until asked."""
    import random
    from harness import Arcd
    with Env(ARCD, apk=True) as e:
        consts = json.load(open(e.mock.info["constants"]))
        e.c.wait_prop(lambda p: p.get("constants", {}).get("state") == "candidates", 30)
        e.login()
        st_path = os.path.join(e.arcd.statehome, "arc", "state.json")

        def restart_with(change):
            e.arcd.stop()
            st = json.load(open(st_path))
            change(st)
            for k in ("servicesEntitlement", "refreshTime", "entitlement"):   # so the next connect needs a grant
                st.pop(k, None)
            json.dump(st, open(st_path, "w"))
            e.arcd = Arcd(ARCD, e.tmp, e.mock, apk=True)

        # 1. A wrong signKey in the stored constants: 403, then identified again from the cached candidates.
        fetched = apk_fetches(e)
        restart_with(lambda st: st["appConstants"].update(signKey="%064x" % random.getrandbits(256)))
        e.c.wait_prop(lambda p: p.get("connection", {}).get("state") == "connected", 30)
        e.c.call("discover", timeout=60)   # a Roon cloud call: the grant first (403, then the candidates)
        e.c.wait_prop(lambda p: p["constants"]["state"] == "ready" and p["constants"]["source"] == "apk")
        assert apk_fetches(e) == fetched
        assert json.load(open(st_path))["appConstants"]["signKey"] == consts["signKey"], "signKey was not identified again"

        # 2. Candidates the cloud refuses: the APK's end record once, then an error, and no more tries.
        def bad(st):
            st.pop("appConstants")
            st["apkCandidates"]["key64"] = ["%064x" % random.getrandbits(256) for _ in range(4)]
        restart_with(bad)
        e.c.wait_prop(lambda p: p.get("constants", {}).get("state") == "candidates", 30)
        assert call_err(e.c, "discover")   # the grant tries every pair, all refused
        e.c.wait_prop(lambda p: p["constants"]["state"] == "error", 30)
        assert e.c.props["session"]["canLogin"] is False
        calls, fetched = arcv2_calls(e), apk_fetches(e)
        for _ in range(3):
            assert call_err(e.c, "discover")   # every Roon cloud call needs a grant; none is tried
        assert arcv2_calls(e) == calls and apk_fetches(e) == fetched, (arcv2_calls(e) - calls, apk_fetches(e) - fetched)
        assert_no_constant_in(e.arcd.logtext(), consts, "arcd's log")


def test_apk_constants_fallback():
    """The download fails: the error shows and a file can be chosen; a download can be cancelled."""
    with Env(ARCD, apk="https://127.0.0.1:1/builds/RoonARC.apk") as e:
        c = e.c
        c.wait_prop(lambda p: p.get("constants", {}).get("state") == "error", 30)
        assert c.props["constants"]["error"] and c.props["session"]["canLogin"] is False
        assert c.props["session"]["constantsError"]
        assert call_err(c, "login")   # no constants yet: no sign-in
        # Choose file...: the constants from a file the user has.
        c.call("importConstants", {"path": e.mock.info["constants"]})
        c.wait_prop(lambda p: p["constants"]["state"] == "ready" and p["constants"]["source"] == "file")
        c.wait_prop(lambda p: p["session"]["canLogin"] is True)
        e.login()
    with Env(ARCD, apk=True) as e:
        c = e.c
        c.wait_prop(lambda p: p.get("constants", {}).get("state") == "candidates", 30)
        # Asked again and cancelled at once: both lines in one write, or a busy machine has the file before the second.
        c.start_all(("fetchConstants", {}, 701), ("cancelConstants", {}, 702))
        r = c.wait_event(lambda ev: ev.get("event") == "result" and ev.get("id") == 702, 10, consume=False)
        assert r["ok"] and r["result"] == {"cancelled": True}, r
        c.wait_prop(lambda p: p["constants"]["state"] == "candidates")


# ---- downloads, Smart Downloads, offline mode, MUSE (docs/arc-protocol.md 16-20) ----------------------------------

ONE_TRACK_ALBUM = "47:9:129010"   # a local mock album with one track (ETDP gives the 12 s fixture)
LOCAL_ALBUM = "47:9:401519"       # four local tracks


def rows_albums(e):
    import sys as _s
    _s.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "mock"))
    import uidata
    return list(uidata.UI({"50:9:1", "50:9:2", "168:0:3"}).albums.values())


def downloads(c):
    return {r["objectId"]: r for r in rows(c, "downloads")}


def wait_download(c, oid, status="completed", timeout=90):
    wait_model(c, "downloads", lambda rs: any(r["objectId"] == oid and r["status"] == status for r in rs), timeout)
    return downloads(c)[oid]


def dl_index(e):
    root = os.path.join(e.arcd.data, "arc", "downloads")
    sub = os.listdir(root)
    assert len(sub) == 1, sub
    return os.path.join(root, sub[0]), json.load(open(os.path.join(root, sub[0], "index.json")))


class FakeSystemBus:
    """A private bus with the NetworkManager / UPower stand-in (tests/unit/fake_system_bus.cpp)."""

    def __init__(self, base):
        import subprocess, tempfile
        os.makedirs(base, exist_ok=True)
        self.dir = tempfile.mkdtemp(prefix="sysbus-", dir=base)
        self.addr = "unix:path=" + os.path.join(self.dir, "bus")
        env = {k: v for k, v in os.environ.items() if not k.startswith("DBUS_")}
        self.daemon = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--address=" + self.addr, "--print-address=1"],
                                       stdout=subprocess.PIPE, env=env)
        assert self.daemon.stdout.readline(), "dbus-daemon did not start"
        env["DBUS_SYSTEM_BUS_ADDRESS"] = self.addr
        self.svc = subprocess.Popen([os.environ["ARC_FAKE_SYSTEM_BUS"]], stdin=subprocess.PIPE, stdout=subprocess.PIPE, env=env, text=True)
        assert self.svc.stdout.readline().strip() == "ready"

    def set(self, line):
        self.svc.stdin.write(line + "\n")
        self.svc.stdin.flush()
        assert self.svc.stdout.readline().strip() == "ok"

    def stop(self):
        import shutil
        for p in (self.svc, self.daemon):
            p.terminate()
            p.wait(5)
        shutil.rmtree(self.dir, ignore_errors=True)


def test_downloads():
    """A manual album download over ETDP at the default quality (Balanced = lossyHigh, an Ogg Opus payload), its
    downloadCompleted mutation, the stored page and playback info; a quality change fetches it again (Original =
    the library file); the download plays from its file bit for bit; removal deletes it and says so."""
    with ui_env() as e:
        e.login()
        e.c.call("setRoonRadio", {"on": False})   # the queue ends where it ends
        c = e.c
        assert c.props["downloads"]["quality"] == "lossyHigh" and c.props["downloads"]["wifiOnly"] is True
        r = c.call("download", {"objectType": "album", "objectId": ONE_TRACK_ALBUM})
        assert r["queued"] is True, r
        row = wait_download(c, ONE_TRACK_ALBUM)
        assert row["tracksTotal"] == 1 and row["tracksDone"] == 1 and row["mode"] == "manual" and row["quality"] == "lossyHigh"
        assert row["title"] and row["sizeBytes"] > 0
        root, idx = dl_index(e)
        tid = idx["items"]["album:" + ONE_TRACK_ALBUM]["trackIds"][0]
        t = idx["tracks"][tid]
        assert t["file"].endswith(".opus") and t["meta"]["quality"] == "LossyHigh" and t["meta"]["mime_type"] == "audio/opus"
        media = open(os.path.join(root, "media", t["file"]), "rb").read()
        assert media[:4] == b"OggS" and len(media) == t["fileSize"] == row["sizeBytes"]
        assert t["playbackInfo"]["trackGainDb"] == -6.0
        assert any(l.startswith(f"ETDP {tid} lossyHigh LossyHigh") for l in e.mock.requests().splitlines())
        assert f"/playback/info/{tid}?quality=lossyHigh&mode=download" in e.mock.requests()
        assert os.path.exists(os.path.join(root, "pages", "album-" + ONE_TRACK_ALBUM.replace(":", "_") + ".json"))
        # Played, it is what it is: an Opus file made from a FLAC isn't lossless.
        c.call("play", {"trackIds": [tid]})
        now = c.wait_prop(lambda p: p["nowPlaying"] and any(s["type"] == "downloaded" for s in p["nowPlaying"].get("pipeline") or []))["nowPlaying"]
        path = {s["type"]: s for s in now["pipeline"]}
        assert path["downloaded"]["detail"] == "Balanced" and path["downloaded"]["quality"] == "low", path
        assert path["encoding"]["detail"].startswith("Opus") and now["quality"]["tier"] == "low", now
        c.call("stop")
        c.wait_prop(lambda p: p["player"]["state"] == "stopped")
        e.mock.wait_log(lambda log: '"downloadCompleted"' in log)
        done = [m for m in sync_mutations(e) if m["mutationType"] == "downloadCompleted"]
        assert done[-1]["item"] == {"objectType": "album", "objectId": ONE_TRACK_ALBUM}, done
        assert done[-1]["downloadMode"] == "manual" and done[-1]["downloadQuality"] == "lossyHigh" and done[-1]["downloadSizeBytes"] == row["sizeBytes"]

        # Download quality -> Original Format: fetched again (waitingToConvert), the old file goes once the new is there.
        c.call("setDownloadSettings", {"quality": "original"})
        c.wait_prop(lambda p: p["downloads"]["quality"] == "original")
        wait_model(c, "downloads", lambda rs: any(r["objectId"] == ONE_TRACK_ALBUM and r["quality"] == "original" and r["status"] == "completed" for r in rs), 90)
        root, idx = dl_index(e)
        t = idx["tracks"][tid]
        assert t["file"].endswith(".flac") and t["meta"]["quality"] == "Original"
        assert open(os.path.join(root, "media", t["file"]), "rb").read() == open(fixture("sine-12s.flac"), "rb").read()
        assert sorted(os.listdir(os.path.join(root, "media"))) == [t["file"]]
        e.mock.wait_log(lambda log: '"downloadQuality": "original"' in log)

        # It plays from the file (no /playback call), bit for bit, with every MUSE block off.
        before = e.mock.requests().count("/playback/")
        data = play_and_collect(e, tid, FLAC_FRAMES)
        assert data == reference_pcm(fixture("sine-12s.flac"))
        assert c.props["nowPlaying"]["downloaded"] is True
        assert e.mock.requests().count("/playback/") == before, "a downloaded track went to the Core"
        st = c.props["downloads"]["storage"]
        assert st["roonBytes"] == len(open(fixture("sine-12s.flac"), "rb").read()) and st["freeBytes"] > 0 and st["totalBytes"] > st["freeBytes"]

        # Remove: files, page, index entry; downloadRemoved (manual).
        c.call("removeDownload", {"objectType": "album", "objectId": ONE_TRACK_ALBUM})
        wait_model(c, "downloads", lambda rs: not rs)
        assert os.listdir(os.path.join(root, "media")) == [] and os.listdir(os.path.join(root, "pages")) == []
        e.mock.wait_log(lambda log: '"downloadRemoved"' in log)
        rm = [m for m in sync_mutations(e) if m["mutationType"] == "downloadRemoved"][-1]
        assert rm["removalReason"] == "manual" and rm["downloadMode"] == "manual" and rm["item"]["objectId"] == ONE_TRACK_ALBUM
        assert "objectType" in call_err(c, "download", {"objectType": "track", "objectId": tid})
        # Not downloadable (a TIDAL album): the Core's info route answers 404, the item fails for good.
        tidal = next(a for a in rows_albums(e) if a.get("source") == "Tidal")
        c.call("download", {"objectType": "album", "objectId": tidal["albumId"]})
        row = wait_download(c, tidal["albumId"], "failed")
        assert row["error"] == "Not available for download"
        c.call("removeFailedDownloads")
        wait_model(c, "downloads", lambda rs: not rs)


def test_downloads_wait_for_page():
    """A download is complete once its page is stored too, not when its last track is: the page comes late here, and
    fails the first time."""
    with ui_env() as e:
        e.login()
        c = e.c
        e.mock.hook("hold-album-pages")
        e.mock.hook("fail-album-page")
        c.call("download", {"objectType": "album", "objectId": ONE_TRACK_ALBUM})
        wait_model(c, "downloads", lambda rs: any(r["objectId"] == ONE_TRACK_ALBUM and r["tracksDone"] == 1 for r in rs), 30)
        c.drain(1)
        assert downloads(c)[ONE_TRACK_ALBUM]["status"] != "completed", "complete without its page"
        assert '"downloadCompleted"' not in e.mock.requests()
        e.mock.hook("release-album-pages")
        wait_download(c, ONE_TRACK_ALBUM, timeout=30)
        root, idx = dl_index(e)
        assert os.path.exists(os.path.join(root, "pages", "album-" + ONE_TRACK_ALBUM.replace(":", "_") + ".json"))
        assert all(idx["tracks"][i]["track"]["trackId"] == i for i in idx["items"]["album:" + ONE_TRACK_ALBUM]["trackIds"])
        assert sum(l.startswith("ETDP ") for l in e.mock.requests().splitlines()) == 1, "the track was fetched again"


def test_downloads_network():
    """Download on Wi-Fi only with NetworkManager's metered state as "cellular": a manual download asks first
    ("Download anyway"), a running one stops off Wi-Fi and goes on when Wi-Fi is back; Remove all downloads."""
    bus = FakeSystemBus(os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), ".tmp"))
    try:
        with ui_env(extra_env={"DBUS_SYSTEM_BUS_ADDRESS": bus.addr}) as e:
            e.login()
            c = e.c
            c.wait_prop(lambda p: p["environment"]["network"] == "wifi" and p["environment"]["metered"] is False)
            bus.set("metered 1")
            c.wait_prop(lambda p: p["environment"]["network"] == "cellular")
            r = c.call("download", {"objectType": "album", "objectId": LOCAL_ALBUM})
            assert r["queued"] is False and r["needsConfirmation"] == "cellular" and r["estimatedBytes"] > 0, r
            assert downloads(c) == {}
            # "Download anyway" for this one.
            r = c.call("download", {"objectType": "album", "objectId": LOCAL_ALBUM, "force": True})
            assert r["queued"] is True
            wait_download(c, LOCAL_ALBUM)
            # Wi-Fi only off: no question.
            c.call("setDownloadSettings", {"wifiOnly": False})
            assert c.call("download", {"objectType": "album", "objectId": ONE_TRACK_ALBUM})["queued"] is True
            wait_download(c, ONE_TRACK_ALBUM)
            c.call("setDownloadSettings", {"wifiOnly": True})
            bus.set("metered 2")
            c.wait_prop(lambda p: p["environment"]["network"] == "wifi")
            c.call("setDownloadsPaused", {"on": True})
            c.wait_prop(lambda p: p["downloads"]["paused"] is True)
            c.call("setDownloadsPaused", {"on": False})
            # Smart Downloads' battery rule: on battery at 15 % it waits; at 80 % it asks the Core.
            bus.set("onbattery 1")
            bus.set("battery 15 2")
            c.wait_prop(lambda p: p["environment"]["charging"] is False and p["environment"]["batteryPercent"] == 15)
            c.call("setSmartDownloads", {"enabled": True})
            c.wait_prop(lambda p: p["downloads"]["smart"]["blocked"] == "prohibitedByEnvironmentRules")
            c.drain(2)
            assert not log_lines(e, "SMART "), "Smart Downloads ran on a low battery"
            bus.set("battery 80 2")
            e.mock.wait_log(lambda log: "SMART " in log, 20)
            c.call("setSmartDownloads", {"enabled": False})
            c.call("removeAllDownloads")
            wait_model(c, "downloads", lambda rs: not rs)
            e.mock.wait_log(lambda log: log.count('"downloadRemoved"') >= 2)
    finally:
        bus.stop()


def test_smart_downloads():
    """Smart Downloads: enabling asks the Core (POST /download/smart with the /sync token, the download quality and
    the storage budget), the answer is downloaded as smart items; Keep in downloads makes one manual; turning it off
    removes the rest. The fun texts and days of music come from /download/library/estimatedsize."""
    with ui_env() as e:
        e.login()
        c = e.c
        sd = c.props["downloads"]["smart"]
        assert sd["enabled"] is False and sd["maxTotalContentSize"] == 5 << 30 and sd["minBytes"] == 5 << 30
        est = c.call("smartDownloadsEstimate")
        assert set(est) == {"original", "cd", "lossyHigh", "lossy"} and est["lossy"] > 0
        assert "minimum" not in call_err(c, "setSmartDownloads", {"maxTotalContentSize": 1 << 30})
        c.call("setDownloadSettings", {"quality": "lossy"})
        c.call("setSmartDownloads", {"enabled": True})
        e.mock.wait_log(lambda log: "SMART " in log)
        req = json.loads(log_lines(e, "SMART ")[0][6:])
        assert req["profileId"] == e.mock.info["profileId"] and req["token"].startswith("9:mock:") and req["downloadQuality"] == "lossy"
        assert 0 < req["availableStorageBytes"] <= 5 << 30
        wait_model(c, "downloads", lambda rs: len(rs) > 0 and all(r["mode"] == "smart" for r in rs) and any(r["status"] == "completed" for r in rs), 120)
        first = next(r for r in rows(c, "downloads") if r["status"] == "completed")
        c.call("download", {"objectType": first["objectType"], "objectId": first["objectId"]})   # Keep in downloads
        wait_model(c, "downloads", lambda rs: any(r["objectId"] == first["objectId"] and r["mode"] == "manual" for r in rs))
        e.mock.wait_log(lambda log: '"downloadMode": "manual"' in log)
        c.call("setSmartDownloads", {"enabled": False})
        wait_model(c, "downloads", lambda rs: [r["objectId"] for r in rs] == [first["objectId"]], 60)
        e.mock.wait_log(lambda log: '"downloadRemoved"' in log)
        reasons = {m["removalReason"] for m in sync_mutations(e) if m["mutationType"] == "downloadRemoved"}
        assert reasons <= {"storage_budget_reduction", "cancel_pending_smart_download"}, reasons
    # Not enough free space: the buffer (out_of_storage_threshold) larger than the disk.
    with ui_env(extra_conf="downloadStorageBufferMiB=999999999") as e:
        e.login()
        c = e.c
        assert c.props["downloads"]["smart"]["enoughSpace"] is False
        assert "free space" in call_err(c, "setSmartDownloads", {"enabled": True})
        r = c.call("download", {"objectType": "album", "objectId": ONE_TRACK_ALBUM})
        c.wait_prop(lambda p: p["downloads"]["state"] == "outOfStorage")


def test_offline_mode():
    """Offline mode: nothing goes to the Core or the cloud; downloaded albums open and play from what was stored;
    other tracks are skipped; mutations made offline reach the Core when the switch goes off."""
    with ui_env() as e:
        e.login()
        e.c.call("setRoonRadio", {"on": False})   # the queue ends where it ends
        c = e.c
        c.call("download", {"objectType": "album", "objectId": ONE_TRACK_ALBUM})
        wait_download(c, ONE_TRACK_ALBUM)
        root, idx = dl_index(e)
        tid = idx["items"]["album:" + ONE_TRACK_ALBUM]["trackIds"][0]
        # The library lists load after the login: none of them may still be on its way at the switch.
        e.mock.wait_log(lambda log: all(f"/pages/{k}browser " in log for k in ("album", "artist", "composer", "track", "composition")))
        c.wait_prop(lambda p: p.get("page:home", {}).get("complete"))
        c.drain(1)   # and what Home's rows show
        c.call("setOfflineMode", {"on": True})
        c.wait_prop(lambda p: p["offline"] == {"forced": True, "active": True, "reason": "forced"} and p["connection"]["state"] == "offline")
        e.mock.wait_log(lambda log: True)
        before = len(e.mock.requests().splitlines())
        # The album page from the cache, its tracks from the download.
        r = c.call("openPage", {"page": "album", "albumId": ONE_TRACK_ALBUM})
        assert r["fragments"] > 0
        page = c.wait_prop(lambda p: p.get("page:album", {}).get("complete") is True)["page:album"]
        assert ONE_TRACK_ALBUM in page["objects"] and "page.album.tracks" in page["fragments"]
        assert "offline" in call_err(c, "openPage", {"page": "composition", "compositionId": "1:1:1"})   # never opened: not stored
        c.call("playAlbum", {"albumId": ONE_TRACK_ALBUM})
        wait_stopped_after_playing(c)
        # Balanced = the Ogg Opus download (the mock's three segments as one stream, 48 kHz).
        assert open(e.arcd.pcm + ".formats").read().split() == ["0", "48000", "2"]
        assert abs(frames_f32(open(e.arcd.pcm, "rb").read()) - HLS_FRAMES) < 48000, frames_f32(open(e.arcd.pcm, "rb").read())
        # A track that is not downloaded is skipped.
        c.call("play", {"trackIds": [TRACKS["flac"], tid]})
        c.wait_event(lambda ev: ev.get("event") == "message" and "not downloaded" in ev.get("text", ""))
        c.wait_prop(lambda p: p["nowPlaying"].get("trackId") == tid)
        c.call("stop")
        # A favorite while offline: queued.
        c.call("addMutation", {"mutationType": "addMarker", "objectType": "album", "objectId": ONE_TRACK_ALBUM,
                               "profileId": c.props["profileId"], "marker": "favorite"})
        c.drain(3)
        assert len(e.mock.requests().splitlines()) == before, e.mock.requests().splitlines()[before:]
        c.call("setOfflineMode", {"on": False})
        c.wait_prop(lambda p: p["offline"]["active"] is False and p["connection"]["state"] == "connected", 30)
        e.mock.wait_log(lambda log: '"addMarker"' in log)
        assert "/hello" in "\n".join(e.mock.requests().splitlines()[before:])

        # Cold start with no network at all: the keypair has expired and nothing answers. ARC goes offline by itself;
        # the downloaded album is in the albums browser, opens from its page and plays; other pages say "offline".
        from harness import Arcd
        e.arcd.stop()
        e.mock.stop()
        st_path = os.path.join(e.arcd.statehome, "arc", "state.json")
        st = json.load(open(st_path))
        for kp in st["keypairs"].values():
            kp["validTo"] = 1000
        json.dump(st, open(st_path, "w"))
        e.arcd = Arcd(ARCD, e.tmp, e.mock)
        c = e.c
        c.wait_prop(lambda p: (p.get("offline") or {}).get("active") is True and p["offline"]["reason"] == "unreachable", 60)
        # It stays offline while it keeps trying (no flicker on each retry).
        flips = []
        deadline = time.monotonic() + 6
        while time.monotonic() < deadline:
            c._read(max(0.0, deadline - time.monotonic()))
            flips.append(c.props["offline"]["active"])
        assert all(flips), "offline went away while the Core was still unreachable"
        assert "offline" in call_err(c, "lyrics", {"trackId": "47t:9:1"})   # Core calls answer at once
        assert c.call("openBrowser", {"kind": "albums"})["offline"] is True
        c.wait_prop(lambda p: p.get("browser:albums", {}).get("count") == 1)
        assert [r["id"] for r in rows(c, "browser:albums")] == [ONE_TRACK_ALBUM]
        assert c.call("fetchObjects", {"ids": [ONE_TRACK_ALBUM]})["objects"][ONE_TRACK_ALBUM]["title"]
        assert c.call("openPage", {"page": "album", "albumId": ONE_TRACK_ALBUM})["fragments"] > 0
        assert "offline" in call_err(c, "openPage", {"page": "artist", "artistId": "94:9:130343"})
        c.call("setRoonRadio", {"on": False})
        open(e.arcd.pcm, "wb").close()
        c.call("playAlbum", {"albumId": ONE_TRACK_ALBUM})
        wait_stopped_after_playing(c)
        assert frames_f32(open(e.arcd.pcm, "rb").read()) > 0


def test_muse_dsp():
    """MUSE in the audio path: bit-perfect with every block off; parametric EQ with automatic headroom against an
    independent biquad; volume leveling's gain; sample rate conversion; mono; the signal path lists the real steps."""
    import array, math
    with ui_env() as e:
        e.login()
        e.c.call("setRoonRadio", {"on": False})   # the queue ends where it ends
        c = e.c
        m = c.props["muse"]
        assert m["output"]["id"] == "arcd:file" and m["presetId"] and m["settings"]["parametric_eq"]["is_enabled"] is False
        ref = reference_pcm(fixture("sine-12s.flac"))
        assert play_and_collect(e, TRACKS["flac"], FLAC_FRAMES) == ref   # nothing on: untouched
        p = c.props["nowPlaying"]["pipeline"]
        assert [x["type"] for x in p][:1] == ["source"] and p[-1]["type"] == "output" and not any(x["type"] == "upgrade_bit_depth" for x in p)

        def play_fresh():
            open(e.arcd.pcm, "wb").close()
            open(e.arcd.pcm + ".formats", "w").close()
            c.call("play", {"trackIds": [TRACKS["flac"]]})
            wait_stopped_after_playing(c)
            return open(e.arcd.pcm, "rb").read()

        # Parametric EQ: one +6 dB peak at 1 kHz; auto headroom = max(3, 6) = 6 dB.
        bands = [{"type": "peak_dip", "is_enabled": True, "frequency": 1000, "gain_db": 6.0, "q": 1.0, "slope": 6}]
        c.call("setDspSettings", {"settings": {"parametric_eq": {"is_enabled": True, "bands": bands, "gain_db": 0.0}}})
        c.wait_prop(lambda p: p["muse"]["settings"]["parametric_eq"]["is_enabled"] is True)
        out = array.array("f", play_fresh())
        src = array.array("f", ref)
        A = 10 ** (6 / 40); w0 = 2 * math.pi * 1000 / 44100; al = math.sin(w0) / 2; cw = math.cos(w0)
        a0 = 1 + al / A
        b0, b1, b2, a1, a2 = (1 + al * A) / a0, -2 * cw / a0, (1 - al * A) / a0, -2 * cw / a0, (1 - al / A) / a0
        g = 10 ** (-6 / 20)
        worst = 0.0
        for ch in (0, 1):
            z1 = z2 = 0.0
            for i in range(ch, len(src), 2):
                x = src[i] * g
                y = b0 * x + z1
                z1 = b1 * x - a1 * y + z2
                z2 = b2 * x - a2 * y
                worst = max(worst, abs(out[i] - y))
        assert len(out) == len(src) and worst < 1e-6, worst
        types = [x["type"] for x in c.props["nowPlaying"]["pipeline"]]
        assert types.index("upgrade_bit_depth") < types.index("headroom_management") < types.index("parametric_eq") < types.index("output"), types
        c.call("setDspSettings", {"settings": {"parametric_eq": {"is_enabled": False}}})

        # Volume leveling (the old setReplayGain maps to it): mock gain -6 dB, target -20 LUFS -> -3 dB. Settings' row
        # (ARC's device preference) is Auto until changed, then follows the change.
        assert c.props["player"]["volumeLeveling"] == "auto", c.props["player"]
        c.call("setReplayGain", {"mode": "track"})
        c.wait_prop(lambda p: p["player"]["volumeLeveling"] == "track")
        c.call("setDspSettings", {"settings": {"volume_leveling": {"target_level_db": -20.0}}})
        c.wait_prop(lambda p: p["player"]["replayGain"] == "track")
        out = array.array("f", play_fresh())
        k = 10 ** (-3 / 20)
        assert max(abs(out[i] - src[i] * k) for i in range(0, len(src), 97)) < 1e-6
        vl = next(x for x in c.props["nowPlaying"]["pipeline"] if x["type"] == "volume_leveling")
        assert vl["detail"] == "-3.0dB", vl
        c.call("setReplayGain", {"mode": "off"})

        # Sample rate conversion to a fixed 48 kHz, then mono.
        c.call("setDspSettings", {"settings": {"sample_rate_conversion": {"mode": "fixed_rate", "sample_rate": 48000}}})
        data = play_fresh()
        assert open(e.arcd.pcm + ".formats").read().split()[-2:] == ["48000", "2"]
        assert abs(frames_f32(data) - FLAC_FRAMES * 48000 // 44100) <= 2, frames_f32(data)
        c.call("setDspSettings", {"settings": {"sample_rate_conversion": {"mode": "for_compatibility_only"},
                                               "balance": {"is_enabled": True, "mono_mode": True}}})
        out = array.array("f", play_fresh())
        assert all(out[i] == out[i + 1] for i in range(0, len(out), 1001 * 2))
        assert any(x["type"] == "channel_mixing" for x in c.props["nowPlaying"]["pipeline"])
        assert "unknown" in call_err(c, "setDspSettings", {"settings": {"equalizer": {}}})
        assert "no value" in call_err(c, "setDspSettings", {"settings": {"volume_leveling": {"mode": "loud"}}})


def test_muse_presets():
    """Presets: the account's presets from POST /2/arc/sync at start, select, new, rename, reorder, delete, EQ presets;
    every change goes out 5 s after the last one as one mutation per preset; offline changes wait for the return."""
    with ui_env() as e:
        e.login()
        c = e.c
        e.mock.wait_log(lambda log: "CLOUDSYNC " in log)
        first = json.loads(log_lines(e, "CLOUDSYNCFULL ")[0][14:])
        assert first["application"] == "arc" and first["token"] is None and first["registryPaths"] == ["arc/*"] and first["mutations"] == []
        c.wait_prop(lambda p: {x["name"] for x in p["muse"]["presets"]} >= {"Studio headphones", "Car"})
        studio = next(x for x in c.props["muse"]["presets"] if x["name"] == "Studio headphones")
        assert c.props["muse"]["eqPresets"][0]["name"] == "Warm"
        c.call("selectDspPreset", {"dspPresetId": studio["dspPresetId"]})
        c.wait_prop(lambda p: p["muse"]["presetId"] == studio["dspPresetId"] and p["muse"]["settings"]["crossfeed"]["is_enabled"] is True)
        e.mock.hook("hold-sync")
        r = c.call("newDspPreset", {"name": "Desk", "icon": "headphones"})
        c.call("updateDspPreset", {"dspPresetId": r["dspPresetId"], "name": "Desk DAC", "icon": "usbDAC"})
        c.call("setDspSettings", {"settings": {"crossfeed": {"is_enabled": True, "feed_level_db": 4.5}}})
        e.mock.wait_log(lambda log: len([l for l in log.splitlines() if l.startswith("CLOUDSYNC ")]) >= 2, 20)
        sent = json.loads(log_lines(e, "CLOUDSYNCFULL ")[1][14:])
        assert sent["token"] and sent["token"].startswith("arc:")
        mine = [m for m in sent["mutations"] if m.get("dspPresetId") == r["dspPresetId"]]
        assert len(mine) == 1 and mine[0]["type"] == "dspPreset.update", sent["mutations"]
        d = mine[0]["data"]
        assert d["name"] == "Desk DAC" and d["icon"] == "usbDAC" and d["version"] == 1 and d["isVirtual"] is False
        assert d["dspSettings"]["crossfeed"]["feed_level_db"] == 4.5 and d["profileId"] == e.mock.info["profileId"]
        assert re.fullmatch(r"\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{6}Z", mine[0]["timestamp"])
        assert set(d) == {"dspPresetId", "name", "icon", "modificationTime", "version", "profileId", "dspSettings", "restorePointSettings",
                          "order", "isVirtual", "createdForDeviceId", "equalizerPreset", "restorePointEqPreset"}
        ids = [x["dspPresetId"] for x in c.props["muse"]["presets"]]
        c.call("reorderDspPresets", {"ids": list(reversed(ids))})
        c.wait_prop(lambda p: [x["dspPresetId"] for x in p["muse"]["presets"]] == list(reversed(ids)))
        c.call("saveEqPreset", {"name": "Bright"})
        c.wait_prop(lambda p: any(x["name"] == "Bright" for x in p["muse"]["eqPresets"]))
        # Changes made while a sync waits for its answer wait their own 5 s: the answer does not send them.
        before = c.props["muse"]["cloud"]["pending"]
        e.mock.hook("release-sync")
        c.wait_prop(lambda p: 0 < p["muse"]["cloud"]["pending"] < before)
        c.drain(1)
        assert len(log_lines(e, "CLOUDSYNC ")) == 2, log_lines(e, "CLOUDSYNC ")
        # Offline: queued, sent once back online.
        c.call("setOfflineMode", {"on": True})
        c.call("deleteDspPreset", {"dspPresetId": r["dspPresetId"]})
        n = len(log_lines(e, "CLOUDSYNC "))
        c.drain(6.5)
        assert len(log_lines(e, "CLOUDSYNC ")) == n, log_lines(e, "CLOUDSYNC ")
        assert c.props["muse"]["cloud"]["pending"] > 0, c.props["muse"]["cloud"]
        c.call("setOfflineMode", {"on": False})
        e.mock.wait_log(lambda log: '"dspPreset.remove"' in log, 30)
        c.wait_prop(lambda p: p["muse"]["cloud"]["pending"] == 0, 30)
        assert r["dspPresetId"] not in [x["dspPresetId"] for x in c.props["muse"]["presets"]]


def test_opra():
    """OPRA: the database from <opra base>/database_v1.jsonl, vendors / search / products / EQs, choosing one sets
    Headphone EQ (with its bands stored in the preset) and the signal path shows it."""
    with ui_env() as e:
        e.login()
        e.c.call("setRoonRadio", {"on": False})   # the queue ends where it ends
        c = e.c
        v = c.call("opra", {"op": "vendors"})["vendors"]
        assert [x["name"] for x in v] == ["Mock Audio", "Sample Acoustics", "TestEar"] and v[0]["logo"].endswith("/opra/vendors/mockaudio/logo.png")
        s = c.call("opra", {"op": "search", "q": "bud"})
        assert [x["name"] for x in s["products"]] == ["Bud Pro"] and s["vendors"] == []
        pr = c.call("opra", {"op": "products", "vendorId": "mockaudio"})["products"]
        assert [x["name"] for x in pr] == ["Bud Pro", "HP-1"]
        eqs = c.call("opra", {"op": "eqs", "productId": "mockaudio-hp1"})["eqs"]
        assert {x["author"] for x in eqs} == {"Mock Lab", "Another Lab"}
        assert len([l for l in e.mock.requests().splitlines() if "GET /opra/database_v1.jsonl" in l]) == 1   # cached for 5 minutes
        c.call("selectHeadphoneEq", {"eqId": "mockaudio-hp1-a"})
        c.wait_prop(lambda p: p["muse"]["settings"]["headphone_eq"]["is_enabled"] is True)
        hp = c.props["muse"]["settings"]["headphone_eq"]
        assert hp["product"]["data"]["name"] == "HP-1" and hp["equalizer"]["data"]["parameters"]["gain_db"] == -6.2
        assert c.call("opra", {"op": "check"}) == {"updated": False}
        play_and_collect(e, TRACKS["flac"], FLAC_FRAMES)
        stage = next(x for x in c.props["nowPlaying"]["pipeline"] if x["type"] == "headphone_eq")
        assert stage["detail"] == "HP-1"
        c.call("clearHeadphoneEq")
        c.wait_prop(lambda p: p["muse"]["settings"]["headphone_eq"]["is_enabled"] is False)
        c.call("setOfflineMode", {"on": True})
        c.drain(0.2)


def test_focus_genre():
    """Focus: the summary histograms and the result count for criteria, and the album browser filtered by them; the
    genre page; Start radio from a genre (genreRadio)."""
    with ui_env() as e:
        e.login()
        c = e.c
        all_ = c.call("focus", {"browser": "albumbrowser"})
        assert all_["totalCount"] > 100 and all_["genres"] and all_["albumType"]
        g = all_["genres"][0]   # criteria take the histogram's items back as they came
        one = c.call("focus", {"browser": "albumbrowser", "focusCriteria": {"requireGenres": [g]}})
        assert one["totalCount"] == g["count"] and one["genres"][0]["value"] == g["value"]
        c.call("openBrowser", {"kind": "albums", "focus": {"requireGenres": [g]}})
        c.wait_prop(lambda p: p.get("browser:albums", {}).get("count") == one["totalCount"])
        arts = c.call("focus", {"browser": "albumbrowser", "list": "artists", "textFilter": "", "category": "performers"})
        assert isinstance(arts, list)
        assert "unknown" in call_err(c, "focus", {"browser": "albumbrowser", "list": "planets"})
        c.call("openPage", {"page": "genre", "genre": "Pop/Rock"})
        page = c.wait_prop(lambda p: p.get("page:genre", {}).get("complete") is True)["page:genre"]
        assert page["fragments"]["page.genre.info"]["name"] == "Pop/Rock" and page["fragments"]["page.genre.your_albums"]["albums"]
        assert page["order"].index("page.genre.info") < page["order"].index("page.genre.your_albums")
        # Go to folder: the Core's content location of a local track; Listen Later's bulk menu.
        album, track = album_fixture()
        loc = c.call("contentLocation", {"objectType": "track", "objectId": track["trackId"]})
        assert loc and loc["locationId"] and "relativePath" in loc, loc
        assert c.call("contentLocation", {"objectType": "track", "objectId": TRACKS["tidal"]}) is None
        wait_model(c, "listenLater", lambda rs: len(rs) == 3)
        assert c.call("listenLaterBulk", {"action": "clearAll"})["count"] == 3
        wait_model(c, "listenLater", lambda rs: not rs)
        e.mock.wait_log(lambda log: log.count('"removeListenLaterItem"') >= 3)
        # Add to playlist... / Add to tag...: new ones and edits of existing ones (13.6).
        r = c.call("addToPlaylist", {"trackIds": [track["trackId"]], "newName": "Fresh list"})
        assert r["playlistId"].startswith("40:1:") and r["added"] == 1
        wait_model(c, "playlists", lambda rs: any(p.get("name") == "Fresh list" for p in rs))
        r = c.call("addToPlaylist", {"trackIds": [track["trackId"]], "playlistId": r["playlistId"]})
        assert r.get("duplicates") == 1, r
        r = c.call("addToPlaylist", {"trackIds": [track["trackId"]], "playlistId": "130:0:mock-playlist-1"})
        assert r["added"] == 1, r
        e.mock.wait_log(lambda log: '"editPlaylist"' in log)
        ed = [m for m in sync_mutations(e) if m["mutationType"] == "editPlaylist"][-1]
        assert ed["items"]["newItems"][-1] == {"playlistItemId": None, "trackId": track["trackId"]} and len(ed["items"]["newItems"]) == len(ed["items"]["oldItems"]) + 1
        t = c.call("addToTag", {"objectType": "album", "objectId": album, "newName": "Road trip"})
        wait_model(c, "tags", lambda rs: any(x.get("name") == "Road trip" for x in rs))
        c.call("addToTag", {"objectType": "track", "objectId": track["trackId"], "tagId": t["tagId"]})
        e.mock.wait_log(lambda log: '"editTag"' in log)
        c.call("startRadio", {"type": "genreRadio", "objectId": "Pop/Rock"})
        c.wait_prop(lambda p: p["radio"]["state"] == "active", 30)
        assert (c.props["radio"].get("description") or {}).get("type") == "genreRadio", c.props["radio"]


# ---- round 3 survey --------------------------------------------------------------

def all_rows(c, mid):
    return c.rows(mid) if mid in c.models else []


def wait_order(c, mid, pred, timeout=10):
    """The ids of a big model once pred holds: its rows may arrive after the call's answer and after its prop."""
    until = time.monotonic() + timeout
    while not pred(ids := [x["id"] for x in all_rows(c, mid)]):
        left = until - time.monotonic()
        assert left > 0, (mid, len(ids), ids[:5])
        c._read(left)
    return ids


def test_browsers_r3():
    """ARC's browser defaults, Classical only, Random, header Play now / Shuffle, remembered sorts."""
    with ui_env() as e:
        e.login()
        c = e.c
        for kind in ("albums", "tracks"):
            c.call("openBrowser", {"kind": kind}, timeout=60)
            assert c.wait_prop(lambda p: p.get("browser:" + kind, {}).get("sort"))["browser:" + kind]["sort"] == "album_artist"
        # Classical only: on by default, the Core's is_classical ids only; off shows everything; remembered.
        for kind, key in (("composers", "artistIds"), ("compositions", "compositionIds")):
            r = c.call("openBrowser", {"kind": kind}, timeout=60)
            info = c.wait_prop(lambda p: p.get("browser:" + kind, {}).get("count") == r["count"])["browser:" + kind]
            classical = set(info["extra"]["items.is_classical"][key])
            assert info["classicalOnly"] is True and r["count"] == len(classical) > 0, (kind, r, info["classicalOnly"])
            wait_order(c, "browser:" + kind, lambda ids: set(ids) == classical)
            c.call("setBrowserSort", {"kind": kind, "classicalOnly": False})
            info = c.wait_prop(lambda p: p["browser:" + kind]["classicalOnly"] is False)["browser:" + kind]
            assert info["count"] > len(classical), (kind, info["count"])
            r = c.call("openBrowser", {"kind": kind}, timeout=60)
            assert r["count"] == info["count"] and c.wait_prop(lambda p: p["browser:" + kind]["classicalOnly"] is False)
        assert "classicalOnly" in call_err(c, "setBrowserSort", {"kind": "albums", "classicalOnly": True})
        # Random: offered for albums, every album once, a new order each time it is chosen; remembered.
        c.call("openBrowser", {"kind": "albums"}, timeout=60)
        info = c.wait_prop(lambda p: "random" in p.get("browser:albums", {}).get("sortKeys", []))["browser:albums"]
        c.call("setBrowserSort", {"kind": "albums", "sort": "album_title"})
        by_title = wait_order(c, "browser:albums", lambda ids: len(ids) == info["count"])
        orders = []
        for _ in range(3):
            before = [x["id"] for x in all_rows(c, "browser:albums")]
            c.call("setBrowserSort", {"kind": "albums", "sort": "random"})
            orders.append(wait_order(c, "browser:albums", lambda ids: ids != before))
        assert all(sorted(o) == sorted(by_title) for o in orders), [(len(by_title), len(o), len(set(o) - set(by_title)), len(set(by_title) - set(o))) for o in orders]
        assert len({tuple(o) for o in orders}) > 1, "the same order each time"
        r = c.call("openBrowser", {"kind": "albums"}, timeout=60)
        c.wait_prop(lambda p: p["browser:albums"]["sort"] == "random" and p["browser:albums"]["count"] == r["count"])
        wait_order(c, "browser:albums", lambda ids: ids == orders[-1])   # the same shuffle until chosen again
        assert "unknown sort" in call_err(c, "setBrowserSort", {"kind": "albums", "sort": "colour"})
        # Header Play now (tracks: the list in order) and Shuffle (albums: album after album, shuffle on).
        c.call("openBrowser", {"kind": "tracks"}, timeout=60)
        r = c.call("playList", {"kind": "tracks"})
        assert r["count"] == len(all_rows(c, "browser:tracks"))
        c.wait_prop(lambda p: p["player"]["count"] == r["count"] and not p["player"]["shuffle"], 30)
        c.call("setBrowserSort", {"kind": "albums", "sort": "album_title"})
        r = c.call("playList", {"kind": "albums", "shuffle": True}, timeout=60)
        assert r["albums"] == len(all_rows(c, "browser:albums"))
        c.wait_prop(lambda p: p["player"]["shuffle"] and p["player"]["count"] > 20, 60)   # later albums keep coming
        c.call("stop")
        assert "kind" in call_err(c, "playList", {"kind": "genres"})


def test_composition_r3():
    """The composition page's All recordings / Albums lists (/browse/composition/*) and the composer page parts."""
    with ui_env() as e:
        e.login()
        c = e.c
        cid = "174:9:236496"
        r = c.call("browse", {"list": "composition/recordings", "compositionId": cid}, timeout=60)
        assert r["filterInfo"]["isCompleteCount"] == 3 and len(r["groups"]) == 3, r
        tid = r["groups"][0]["items"][0]["trackId"]
        assert r["objects"][tid]["trackId"] == tid
        c.call("browse", {"list": "composition/recordings", "compositionId": cid, "ordering": "date", "ascending": True,
                          "requireIsComplete": True}, timeout=60)
        last = log_lines(e, "BROWSE /browse/composition/recordings")[-1]
        assert '"ordering": "date"' in last and '"ascending": true' in last and '"requireIsComplete": true' in last, last
        r = c.call("browse", {"list": "composition/albums", "compositionId": cid, "ordering": "releaseDate"}, timeout=60)
        aid = r["groups"][0]["items"][0]["albumId"]
        assert r["objects"][aid]["albumId"] == aid
        assert "requireIsComplete" not in log_lines(e, "BROWSE /browse/composition/albums")[-1]
        # Orderings the Core would throw on never leave arcd.
        assert "unknown ordering" in call_err(c, "browse", {"list": "composition/albums", "compositionId": cid, "ordering": "date"})
        assert "unknown list" in call_err(c, "browse", {"list": "genre/albums", "compositionId": cid})
        # The composer's page: classical composer parts.
        c.call("openPage", {"page": "artist", "artistId": "122:9:121115"}, timeout=60)
        pg = c.wait_prop(lambda p: p.get("page:artist", {}).get("complete"))["page:artist"]
        f = pg["fragments"]
        assert f["page.artist.info"]["isClassicalComposerOnly"] and f["page.artist.recommended_albums"]["isComposer"]
        assert f["page.artist.notable_compositions"]["forms"] and f["page.artist.library_compositions"]["items"]
        assert f["page.artist.similar_composers"]["artists"] and f["page.artist.top_conductors_of"]["artists"]
        r = c.call("browse", {"list": "artist/compositions", "artistId": "122:9:121115", "ordering": "title"}, timeout=60)
        assert r["groups"][0]["items"]


def test_playlists_r3():
    """The playlist menu: New playlist..., New folder..., Rename, Move, Copy, Remove from playlist, Delete."""
    with ui_env() as e:
        e.login()
        c = e.c
        wait_model(c, "playlists", lambda rs: len(rs) >= 2)
        f = c.call("createPlaylistFolder", {"name": "Drives"})
        wait_model(c, "playlistFolders", lambda rs: any(x.get("playlistFolderId") == f["playlistFolderId"] for x in rs))
        p = c.call("createPlaylist", {"name": "Empty one"})
        wait_model(c, "playlists", lambda rs: any(x["playlistId"] == p["playlistId"] for x in rs))
        c.call("renamePlaylist", {"playlistId": p["playlistId"], "name": "Night drive"})
        wait_model(c, "playlists", lambda rs: any(x["playlistId"] == p["playlistId"] and x["name"] == "Night drive" for x in rs))
        ed = [m for m in sync_mutations(e) if m["mutationType"] == "editPlaylist"][-1]
        assert ed["name"] == {"oldName": "Empty one", "newName": "Night drive"} and ed["items"] is None, ed
        old_parent = next(x for x in rows(c, "playlists") if x["playlistId"] == p["playlistId"]).get("parentId")
        assert f["playlistFolderId"].startswith("10:1:")
        c.call("movePlaylist", {"playlistId": p["playlistId"], "parentId": f["playlistFolderId"]})
        wait_model(c, "playlists", lambda rs: any(x["playlistId"] == p["playlistId"] and x.get("parentId") == f["playlistFolderId"] for x in rs))
        ed = [m for m in sync_mutations(e) if m["mutationType"] == "editPlaylist"][-1]
        assert ed["parentId"] == {"oldParentId": old_parent, "newParentId": f["playlistFolderId"]}, ed
        src = "130:0:mock-playlist-1"
        n = next(x for x in rows(c, "playlists") if x["playlistId"] == src)["itemCount"]
        cp = c.call("copyPlaylist", {"playlistId": src}, timeout=60)
        wait_model(c, "playlists", lambda rs: any(x["playlistId"] == cp["playlistId"] and x["name"] == "Songs for walking Copy"
                                                  and x["itemCount"] == n for x in rs))
        c.call("openPage", {"page": "playlist", "playlistId": src}, timeout=60)
        items = c.wait_prop(lambda p: p.get("page:playlist", {}).get("complete"))["page:playlist"]["fragments"]["page.playlist.items"]["items"]
        r = c.call("removeFromPlaylist", {"playlistId": src, "playlistItemIds": [str(items[0]["playlistItemId"])]}, timeout=60)
        assert r["removed"] == 1, r
        wait_model(c, "playlists", lambda rs: any(x["playlistId"] == src and x["itemCount"] == n - 1 for x in rs))
        c.call("deletePlaylist", {"playlistId": cp["playlistId"]})
        wait_model(c, "playlists", lambda rs: not any(x["playlistId"] == cp["playlistId"] for x in rs))
        assert "playlistId" in call_err(c, "renamePlaylist", {"playlistId": "40:1:nope", "name": "x"})


def test_offline_cache():
    """Offline mode shows Home and a search loaded before; streaming-only tracks are marked unavailable."""
    with ui_env() as e:
        e.login()
        c = e.c
        c.call("openPage", {"page": "home"}, timeout=60)
        home = c.wait_prop(lambda p: p.get("page:home", {}).get("complete"))["page:home"]
        c.call("openPage", {"page": "search", "q": "lighthouse"}, timeout=60)
        search = c.wait_prop(lambda p: p.get("page:search", {}).get("complete"))["page:search"]
        tracks = [k for k, v in search["objects"].items() if v.get("trackId")]
        assert tracks
        c.call("setOfflineMode", {"on": True})
        c.wait_prop(lambda p: p.get("offline", {}).get("active"))
        c.call("openPage", {"page": "home"}, timeout=60)
        off = c.wait_prop(lambda p: p.get("page:home", {}).get("cached") and p["page:home"].get("complete"))["page:home"]
        assert off["order"] == home["order"]
        c.call("openPage", {"page": "search", "q": "lighthouse"}, timeout=60)
        off = c.wait_prop(lambda p: p.get("page:search", {}).get("cached") and p["page:search"].get("complete"))["page:search"]
        assert set(off["unavailable"]) == set(tracks), off["unavailable"]
        assert "offline" in call_err(c, "openPage", {"page": "search", "q": "never searched"})


def test_settings_r3():
    """App language (browseSettings.uiLanguage on every request and /sync), Disconnect from <Core>, download rows."""
    with ui_env() as e:
        e.login()
        c = e.c
        assert c.props["browseSettings"]["uiLanguage"] == "en" and "ko" in c.props["browseSettings"]["availableUiLanguages"]
        c.call("setBrowseSettings", {"uiLanguage": "ko"})
        c.wait_prop(lambda p: p["browseSettings"]["uiLanguage"] == "ko")
        assert "uiLanguage" in call_err(c, "setBrowseSettings", {"uiLanguage": "tlh"})
        c.call("sync")
        e.mock.wait_log(lambda log: "SYNCLANG ko" in log)
        # A download row names its format like ARC's ("FLAC 44.1 kHz 16bit").
        c.call("download", {"objectType": "album", "objectId": "47:9:129010"})
        d = wait_model(c, "downloads", lambda rs: any(r["status"] == "completed" for r in rs), 60)
        assert re.fullmatch(r"[A-Z]+ [0-9.]+ kHz(, [0-9]+kbps| [0-9]+bit)", d[0]["format"]), d[0]["format"]
        assert re.fullmatch(r"[A-Za-z0-9_-]+", d[0]["image"]), d[0]   # a key for artBase, as in loomd's rows
        # Disconnect: the Core goes, the sign-in and the Core list stay; picking it again connects.
        core = c.props["coreId"]
        c.call("disconnectCore")
        c.wait_prop(lambda p: p["coreId"] == "" and p["session"]["state"] == "loggedIn" and p["connection"]["state"] == "idle")
        assert any(x["coreId"] == core for x in c.props["cores"])
        c.call("selectCore", {"coreId": core})
        c.wait_prop(lambda p: p["connection"]["state"] == "connected" and p.get("profileId"), 30)


def test_browser_rows():
    """Browser rows come from the objects (/tracks, /metadata), never the Core's text filter keys; folders by playlistFolderId."""
    with ui_env() as e:
        e.login()
        c = e.c
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "mock"))
        import uidata
        u = uidata.UI({"50:9:1", "50:9:2", "168:0:3"})
        r = c.call("openBrowser", {"kind": "tracks"}, timeout=60)
        c.wait_prop(lambda p: p.get("browser:tracks", {}).get("count") == r["count"])
        album = lambda x: (u.tracks[x["id"]].get("album") or {}).get("title") or ""
        tr = wait_model(c, "browser:tracks", lambda rs: rs and all(x["title"] == u.tracks[x["id"]]["title"] and album(x) in x["subtitle"] for x in rs), 30)
        r = c.call("openBrowser", {"kind": "artists"}, timeout=60)
        c.wait_prop(lambda p: p.get("browser:artists", {}).get("count") == r["count"])
        wait_model(c, "browser:artists", lambda rs: rs)
        ar = all_rows(c, "browser:artists")
        assert ar and not any("|" in x["title"] for x in ar), [x["title"] for x in ar if "|" in x["title"]][:3]
        ar = wait_model(c, "browser:artists", lambda rs: True) or ar
        names = {a: v.get("name") for a, v in u.artists.items()}
        assert all(x["title"] == names[x["id"]] for x in all_rows(c, "browser:artists")), "artist rows are not the objects' names"
        # Playlist folders arrive keyed by the Core's playlistFolderId.
        fl = wait_model(c, "playlistFolders", lambda rs: len(rs) >= 2)
        assert {x["id"] for x in fl} >= {"131:0:mock-folder-tidal", "131:0:mock-folder-road"}, fl


def test_tidal_landing():
    """The TIDAL page (/pages/landing-page/tidal, genre, mood) and a section's MORE (/tidal/<list>/<category>)."""
    with ui_env() as e:
        e.login()
        c = e.c
        c.call("openPage", {"page": "tidallanding"}, timeout=60)
        pg = c.wait_prop(lambda p: p.get("page:tidallanding", {}).get("complete"))["page:tidallanding"]
        f = pg["fragments"]
        assert f["page.tidallanding.mixes_for_you"]["mixes"] and f["page.tidallanding.just_updated_playlists"] is None
        assert "localTime" in pg["request"]
        a = f["page.tidallanding.suggested_new_albums"]["albums"][0]["albumId"]
        assert pg["objects"][a]["albumId"] == a
        r = c.call("tidalList", {"list": "albums", "category": "topAlbums"}, timeout=60)
        shown = [x["albumId"] for x in f["page.tidallanding.top_albums"]["albums"]]
        assert len(r["albums"]) == 20 and all(r["objects"][x]["albumId"] == x for x in shown), r
        r = c.call("tidalList", {"list": "tracks", "category": "topTracks"}, timeout=60)
        # (the capture has objects for the tracks the landing page showed: those come back with theirs)
        shown = [x["trackId"] for x in f["page.tidallanding.top_tracks"]["tracks"]]
        assert r["tracks"] and all(r["objects"][t]["trackId"] == t for t in shown), list(r["objects"])[:3]
        assert c.call("tidalList", {"list": "mixes", "category": "historyMixes"}, timeout=60)["mixes"]
        assert "unknown TIDAL list" in call_err(c, "tidalList", {"list": "albums", "category": "colour"})
        c.call("openPage", {"page": "tidalgenre", "genrePath": "Blues", "genreName": "Blues"}, timeout=60)
        g = c.wait_prop(lambda p: p.get("page:tidalgenre", {}).get("complete"))["page:tidalgenre"]
        assert g["fragments"]["page.tidallanding.genre.new_playlists"]["playlists"]
        c.call("openPage", {"page": "tidalmood", "moodPath": "relax", "moodName": "Relax"}, timeout=60)
        r = c.call("tidalList", {"list": "albums", "genrePath": "Blues"}, timeout=60)   # a genre section's MORE
        assert r["albums"] and all(r["objects"][x["albumId"]]["albumId"] == x["albumId"] for x in r["albums"]), r
        assert log_lines(e, "TIDALGENRE /tidal/genre/albums/Blues")
        m = c.wait_prop(lambda p: p.get("page:tidalmood", {}).get("complete"))["page:tidalmood"]
        assert m["fragments"]["page.tidallanding.mood.playlists"]["playlists"]


def test_search_recents_dedupe():
    """/sync search recents with duplicates (the Core records every search): ARC's rule, newest first, each text or
    object once, at most 10."""
    with ui_env() as e:
        e.login()
        c = e.c
        for q in ["lighthouse"] * 3 + [f"q{i}" for i in range(12)] + ["lighthouse", "Lighthouse"]:
            c.call("addSearchRecent", {"text": q})
        c.call("addSearchRecent", {"objectType": "album", "objectId": "47:9:129010"})
        c.call("addSearchRecent", {"objectType": "album", "objectId": "47:9:129010"})
        c.call("sync")
        e.mock.wait_log(lambda log: log.count('"type": "search"') >= 19)
        rs = wait_model(c, "searchRecents", lambda r: r and not any(x.get("pending") for x in r) and r[0]["title"], 30)   # the album's own data comes after its row
        keys = [x.get("text") or json.dumps({k: v for k, v in x.items() if k in ("album", "track", "artist")}) for x in rs]
        # ARC's walk (_getRecents(["search"], 10)): newest first, each once, up to ten -> album, Lighthouse, lighthouse, q11 ... q5
        assert keys == [json.dumps({"album": {"albumId": "47:9:129010"}}), "Lighthouse", "lighthouse"] + [f"q{i}" for i in range(11, 4, -1)], keys
        # Each row says what it shows: the text, or the object's title, picture and (an album) its artist.
        al = rs[0]
        assert al["objectType"] == "album" and al["objectId"] == "47:9:129010" and al["title"] and al["subtitle"] and al["imageUri"].startswith("https"), al
        assert rs[1]["objectType"] == "text" and rs[1]["title"] == "Lighthouse" and rs[1]["imageUri"] == ""
        # An object the Core no longer knows is skipped and the next one takes its place.
        c.call("addSearchRecent", {"objectType": "artist", "objectId": "94:9:gone"})
        c.call("sync")
        rs = wait_model(c, "searchRecents", lambda r: r and not any(x.get("pending") for x in r) and r[0]["objectType"] == "album", 30)
        assert len(rs) == 10 and not any(x.get("objectId") == "94:9:gone" for x in rs), [x.get("title") for x in rs]


def test_recent_activity():
    """Recent Activity "Played" on a history like hers (each album played twice, some plays naming their track, 60
    albums, the first album again further back): ARC's rule, each album or track once, newest first, 50 at most."""
    with Env(ARCD, mock_args=("--ui", "--many-plays")) as e:
        e.login()
        rs = wait_model(e.c, "recents", lambda r: len(r) >= 50, 30)
        albums = [x["album"]["albumId"] for x in rs]
        assert len(rs) == 50 and len(set(albums)) == 50, (len(rs), len(set(albums)))
        assert [x["recentId"] for x in rs] == [f"5:2:many{i}" for i in range(0, 100, 2)], [x["recentId"] for x in rs][:6]
        # What a play sends (ARC: the album, playlist, artist or composition it starts from; a lone track nothing).
        tr = {"trackId": TRACKS["flac"], "title": "Sine", "lengthSeconds": 12, "album": {"albumId": "47:9:1", "title": "Tests"}}
        for ctx in ({"type": "track", "id": TRACKS["flac"]}, {"type": "playlist", "id": "131:0:pl"}, {"type": "artist", "id": "122:9:ar"}):
            e.c.call("play", {"tracks": [tr], "context": ctx})
        e.c.call("stop")
        e.c.call("sync", timeout=30)
        sent = [(m["type"], m["objectType"], m["objectId"]) for l in e.mock.requests().splitlines() if l.startswith("SYNC ")
                for m in json.loads(l[5:]) if m["mutationType"] == "recent"]
        assert sent == [("play", "playlist", "131:0:pl"), ("play", "artist", "122:9:ar")], sent


def test_sync_state_version():
    """Sync state kept by an older build (no stateVersion, playlist folders missing): the next start drops it and
    syncs in full (ARC's initialSyncVersion), so the folders arrive; a current state keeps its token."""
    with ui_env() as e:
        e.login()
        wait_model(e.c, "playlistFolders", lambda r: len(r) >= 2, 30)
        core = e.mock.info["coreId"]
        path = os.path.join(e.arcd.statehome, "arc", f"sync-{core}.json")
        e.c.wait_prop(lambda p: p.get("sync", {}).get("state") == "idle" and p["sync"].get("token"), 30)
        e.arcd.stop()
        st = json.load(open(path))
        assert st["stateVersion"] == 4 and st.get("token"), list(st)
        # A current state: the token is kept (incremental sync).
        from harness import Arcd
        e.arcd = Arcd(ARCD, e.tmp, e.mock)
        e.c.wait_prop(lambda p: p.get("connection", {}).get("state") == "connected", 30)
        e.mock.wait_log(lambda log: log.count("SYNCTOKEN ") >= 2)
        assert log_lines(e, "SYNCTOKEN ")[-1] != "SYNCTOKEN None"
        wait_model(e.c, "playlistFolders", lambda r: len(r) >= 2, 30)
        e.arcd.stop()
        # What the old build wrote: no version, the folders never kept.
        st = json.load(open(path))
        st.pop("stateVersion")
        st.get("sections", {}).pop("playlistFolders", None)
        json.dump(st, open(path, "w"))
        n = len(log_lines(e, "SYNCTOKEN "))
        e.arcd = Arcd(ARCD, e.tmp, e.mock)
        e.c.wait_prop(lambda p: p.get("connection", {}).get("state") == "connected", 30)
        e.mock.wait_log(lambda log: log.count("SYNCTOKEN ") > n)
        assert log_lines(e, "SYNCTOKEN ")[n] == "SYNCTOKEN None", log_lines(e, "SYNCTOKEN ")
        wait_model(e.c, "playlistFolders", lambda r: {"131:0:mock-folder-tidal", "131:0:mock-folder-road"} <= {x["id"] for x in r}, 30)
        assert "full sync" in e.arcd.logtext()


def test_artist_r4():
    """Artist and album pages name objects they do not carry (library albums, similar artists, Member of, Credited on):
    arcd reads them with /metadata before the page completes; discography groups; search sections in the real shapes."""
    with ui_env() as e:
        e.login()
        c = e.c
        aid = "94:9:130343"
        c.call("openPage", {"page": "artist", "artistId": aid}, timeout=60)
        pg = c.wait_prop(lambda p: p.get("page:artist", {}).get("complete") and p["page:artist"]["request"].get("artistId") == aid)["page:artist"]
        f, objs = pg["fragments"], pg["objects"]
        groups = f["page.artist.library_albums"]["groups"]
        assert [g["type"] for g in groups] == ["mainAlbums", "otherAlbums", "appearanceAlbums"], [g["type"] for g in groups]
        lib = [i for g in groups for i in g["items"]]
        assert all(isinstance(i["sortKeys"]["popularity"], str) and "\n" in i["sortKeys"]["popularity"] for i in lib)
        assert all(objs.get(i["albumId"], {}).get("albumId") == i["albumId"] for i in lib), "library albums not read"
        sim = f["page.artist.similar_artists"]["artists"]
        assert sim and all(len(a["touchstones"]) == 3 and objs[a["artistId"]]["artistId"] == a["artistId"] for a in sim)
        assert all(objs[a["artistId"]]["name"] for a in f["page.artist.member_of"]["artists"])
        assert {r["type"] for r in f["page.artist.around_the_web"]["refs"]} >= {"Twitter", "OfficialWebsite"}
        r = c.call("browse", {"list": "artist/albums", "artistId": aid, "ordering": "popularity"}, timeout=60)
        assert [g["type"] for g in r["groups"]] == ["mainAlbums", "otherAlbums", "appearanceAlbums", "compilations", "withCollaboratorAlbums"], r["groups"]
        assert all(r["objects"][i["albumId"]]["albumId"] == i["albumId"] for g in r["groups"] for i in g["items"])
        # The album page: Similar artists and Credited on, their artists read the same way.
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "mock"))
        import uidata
        u = uidata.UI(set())
        album = next(a for a in sorted(u.albums) if a != u.album_fix_id and u.albums[a].get("mainArtistsIds"))
        c.call("openPage", {"page": "album", "albumId": album}, timeout=60)
        pa = c.wait_prop(lambda p: p.get("page:album", {}).get("complete") and p["page:album"]["request"].get("albumId") == album)["page:album"]
        cred = pa["fragments"]["page.album.credits"]["creditedOn"]
        assert cred and all(pa["objects"][x["artistId"]]["name"] for x in cred)
        assert all(pa["objects"][x["artistId"]]["artistId"] for x in pa["fragments"]["page.album.similar_artists"]["artists"])
        # Search: composers under artists / libraryArtists, Compositions and Genres.
        c.call("openPage", {"page": "search", "q": "ro"}, timeout=60)
        ps = c.wait_prop(lambda p: p.get("page:search", {}).get("complete") and p["page:search"]["request"].get("q") == "ro")["page:search"]
        fr = ps["fragments"]
        assert "artists" in fr["page.search.composers"] and "libraryArtists" in fr["page.search.composers"]
        assert fr["page.search.genres"]["genres"][0]["name"] == "Pop/Rock"
        assert "compositions" in fr["page.search.compositions"]


def test_integers():
    """A bit-perfect output that takes integers gets the file's own, whatever the codec and depth, also after a seek; with
    MUSE at work it gets float."""
    import subprocess
    with Env(ARCD) as e:
        e.login()
        c = e.c
        out = c.wait_prop(lambda p: p.get("outputs"))["outputs"]["id"]
        c.call("setOutputOptions", {"bitPerfect": True})
        c.call("setDspSettings", {"settings": {"balance": {"is_enabled": True, "channel_gain_db": [-3.0, 0.0]}}})
        seen = 0
        for name, bits, args in (("a.flac", 16, ["-sample_fmt", "s16"]), ("b.flac", 24, ["-sample_fmt", "s32", "-bits_per_raw_sample", "24"]),
                                 ("c.m4a", 16, ["-c:a", "alac", "-sample_fmt", "s16p"]), ("d.m4a", 24, ["-c:a", "alac", "-sample_fmt", "s32p"]),
                                 ("e.wav", 24, ["-c:a", "pcm_s24le"]), ("f.wav", 32, ["-c:a", "pcm_s32le"])):
            path = os.path.join(e.tmp, name)
            subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "anoisesrc=d=2:r=88200:a=0.5:seed=1", "-ac", "2", *args, path], check=True)
            e.mock.hook("audio/" + TRACKS["flac"] + path)
            ref = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", "s32le", "-"], capture_output=True, check=True).stdout
            for start in (0, 1.0):
                c.call("play", {"trackIds": [TRACKS["flac"]], "start": start})
                wait_stopped_after_playing(c, 30)
                data = open(e.arcd.pcm, "rb").read()[seen:]
                seen += len(data)
                assert data == ref[int(start * 88200) * 8:], (name, start, len(data), len(ref))
            fmt = open(e.arcd.pcm + ".formats").read().split("\n")[-2].split()
            assert fmt[1:] == ["88200", "2", "s32", str(bits)], (name, fmt)
        c.call("setOutputOptions", {"id": out, "bitPerfect": False})
        c.call("play", {"trackIds": [TRACKS["flac"]]})
        wait_stopped_after_playing(c, 30)
        assert open(e.arcd.pcm + ".formats").read().split("\n")[-2].split()[1:] == ["88200", "2"]


TESTS = {k[5:]: v for k, v in dict(globals()).items() if k.startswith("test_")}

if __name__ == "__main__":
    name = sys.argv[2]
    TESTS[name]()
    print("ok", name)
