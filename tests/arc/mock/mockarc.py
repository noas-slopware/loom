#!/usr/bin/env python3
"""Mock Roon cloud + Core for ARC client tests (docs/arc-protocol.md, sections 2-3, 5, 9-11).

One HTTPS server on 127.0.0.1 plays every host. It behaves like the real services where a client can tell:
ROONv1 signatures are checked, bodies are sealed with libsodium, pages are streamed multipart with the real
framing (closing boundary, then no chunk terminator and no close), playback URIs support Range.

It uses its OWN constants (written to <state>/test-constants.json), never the app's. A client under test is
pointed at it with that constants file plus base-URL overrides (printed at start as JSON).

  mockarc.py [--port 0] [--state DIR]
"""
import argparse, base64, gzip, hashlib, http.server, json, os, re, socketserver, ssl, subprocess, sys, threading, time, uuid, ctypes
from email.utils import formatdate
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import apk as APK  # noqa: E402
import struct  # noqa: E402  (ETDP, --ui)

HERE = os.path.dirname(os.path.abspath(__file__)); FIX = os.path.join(HERE, "..", "fixtures")
def sodium():
    for v in ("26", "23"):   # Arch, Debian 13 / Ubuntu 24.04: the calls used here are the same in both
        try: return ctypes.CDLL("libsodium.so." + v)
        except OSError: pass
    raise SystemExit("mockarc.py needs libsodium")
na = sodium(); assert na.sodium_init() >= 0
def ub(n): return (ctypes.c_ubyte * n)()
def kp():
    pk, sk = ub(32), ub(32); na.crypto_box_keypair(pk, sk); return bytes(pk), bytes(sk)
def seal(m, pk):
    c = ub(len(m) + 48); na.crypto_box_seal(c, m, ctypes.c_ulonglong(len(m)), pk); return bytes(c)
def seal_open(c, pk, sk):
    m = ub(len(c) - 48)
    if na.crypto_box_seal_open(m, c, ctypes.c_ulonglong(len(c)), pk, sk) != 0: raise ValueError("seal_open")
    return bytes(m)
def box(m, pk, sk):
    n = os.urandom(24); c = ub(len(m) + 16); na.crypto_box_easy(c, m, ctypes.c_ulonglong(len(m)), n, pk, sk); return n + bytes(c)
def mac(m, k):
    o = ub(32); na.crypto_auth(o, m, ctypes.c_ulonglong(len(m)), k); return bytes(o)

CORE_ID = "5f1d2c3b-4a59-4e6f-8a7b-9c0d1e2f3a4b"
PROFILE = "11111111-2222-4333-8444-555555555555"
TRACK_FLAC, TRACK_HLS, TRACK_TIDAL = "50:9:1", "50:9:2", "168:0:3"

class State:
    def __init__(self, d):
        os.makedirs(d, exist_ok=True); self.dir = d
        self.sign_key = os.urandom(32); self.key_id = uuid.uuid4().hex
        self.srv_pk, self.srv_sk = kp()             # "openServerKeypair" pair: client opens with (A=srv_pk, B=cli_sk)
        self.cli_pk, self.cli_sk = kp()
        self.ent_pk, self.ent_sk = kp()             # entitlement: client opens with (entitlementKey=ent_pk, grant sk)
        self.core_rx_pk, self.core_rx_sk = kp()     # client -> Core (client's transmitKey)
        self.cli_rx_pk, self.cli_rx_sk = kp()       # Core -> client (client's receiveKey)
        self.play_pk, self.play_sk = kp()
        self.keypair_id = str(uuid.uuid4()); self.play_kp_id = str(uuid.uuid4())
        self.cdn_token = "t"; self.offline = ""; self.drop_after = None; self.stall_after = None; self.audio = {}   # the /_test/ hooks below
        self.sync_answers = threading.Event(); self.sync_answers.set()
        self.track_answers = threading.Event(); self.track_answers.set()
        self.album_pages = threading.Event(); self.album_pages.set(); self.album_page_failures = 0
        self.services = base64.b64encode(os.urandom(64)).decode(); self.sync_seq = 1
        # openServerKeypair takes two constants; the real app's are (pk, sk) of different pairs. Here A = srv_pk, B = cli_sk:
        # box_open(c, n, pk=A, sk=B) succeeds for box(m, n, pk=cli_pk, sk=srv_sk).
        self.constants = {"keyId": self.key_id, "signKey": self.sign_key.hex(), "serverKeypairA": self.srv_pk.hex(),
                          "serverKeypairB": self.cli_sk.hex(), "entitlementKey": self.ent_pk.hex()}
        json.dump(self.constants, open(os.path.join(d, "test-constants.json"), "w"), indent=1)
        self.apk_path = os.path.join(d, "RoonARC.apk"); self.apk_etag = APK.build(self.constants, self.apk_path)
        self.log = open(os.path.join(d, "requests.log"), "a")

TRANSCODE_TTL = None   # --transcode-ttl: seconds; None keeps every transcode forever
TRANSCODES = {}        # (track, quality) -> [transcodeId, expires]

def transcode_for(track, route):
    """TranscodeManager.GetOrCreateTranscode: the live transcode of this track and quality gets 30 more minutes (here
    TRANSCODE_TTL), an expired one is replaced by a new id. Without a TTL the id stays the one the fixtures always had."""
    if TRANSCODE_TTL is None: return "0123456789abcdef0123456789abcdef"
    key = (track, route.split("quality=")[-1] if "quality=" in route else ""); now = time.monotonic(); t = TRANSCODES.get(key)
    if t is None or t[1] < now: t = TRANSCODES[key] = [uuid.uuid4().hex, 0]
    t[1] = now + TRANSCODE_TTL
    return t[0]

def transcode_alive(tid):
    if TRANSCODE_TTL is None: return True
    return any(t[0] == tid and t[1] >= time.monotonic() for t in TRANSCODES.values())

def frag_stream(frags, pk):
    """Exact Core multipart bytes: '--B' first, '\\r\\n' + headers + blank + body, '\\r\\n--B' after each, final '--'."""
    b = uuid.uuid4().hex; yield ("--" + b).encode()
    for f in frags:
        v = f.get("value"); h = [f"X-Roonlabs-Fragment-Type: {f['type']}"]
        if f.get("id"): h.append(f"X-Roonlabs-Fragment-Id: {f['id']}")
        h.append("Content-Encoding: gzip"); body = b""
        if v is not None:
            h += ["Content-Type: application/json", f"X-RoonMobile-Keypair-Id: {S.keypair_id}"]
            body = seal(gzip.compress(json.dumps(v, ensure_ascii=False).encode()), pk)
        yield ("\r\n" + "\r\n".join(h) + "\r\n\r\n").encode() + body + ("\r\n--" + b).encode()
    yield b"--"
    yield ("BOUNDARY", b)

_ASPECT_KEYS = None
def aspect_keys():
    """Image keys the fixtures (a real Core's own pages) give as __ROON_IMAGE_SIZE_ASPECT__ URIs."""
    global _ASPECT_KEYS
    if _ASPECT_KEYS is None:
        _ASPECT_KEYS = set()
        for f in os.listdir(FIX):
            if f.endswith(".json"):
                _ASPECT_KEYS |= set(re.findall(r"api:image/([a-z]+)\.__ROON_IMAGE_SIZE_ASPECT__", open(os.path.join(FIX, f), encoding="utf-8", errors="replace").read()))
    return _ASPECT_KEYS


class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, fmt, *a): S.log.write(f"{time.strftime('%T')} {self.command} {self.path} {fmt % a}\n"); S.log.flush()
    def body(self):
        n = int(self.headers.get("Content-Length") or 0); return self.rfile.read(n) if n else b""
    def send(self, code, data=b"", ctype=None, extra=None):
        self.send_response(code)
        if ctype: self.send_header("Content-Type", ctype)
        for k, v in (extra or {}).items(): self.send_header(k, v)
        self.send_header("Content-Length", str(len(data))); self.end_headers(); self.wfile.write(data)
    def check_sig(self, raw, need_token=True):
        a = self.headers.get("Authorization", ""); m = re.fullmatch(r"ROONv1 ([0-9a-f]{32}):([^:]*):(\S+)", a)
        if not m or m.group(1) != S.key_id: return False
        if need_token and m.group(2) != S.services: return False
        msg = "\n".join([self.command, hashlib.sha1(raw).hexdigest(), self.headers.get("Content-Type", ""),
                         self.headers.get("Roon-Date", ""), self.path]).encode()
        return base64.b64encode(mac(msg, S.sign_key)).decode() == m.group(3)
    def sealed_json(self, obj):
        self.send(200, seal(json.dumps(obj, ensure_ascii=False).encode(), S.cli_rx_pk), "application/json",
                  {"X-RoonMobile-Keypair-Id": S.keypair_id})
    def core_body(self, raw):
        if self.headers.get("X-RoonMobile-Keypair-Id") != S.keypair_id: return None
        return json.loads(seal_open(raw, S.core_rx_pk, S.core_rx_sk)) if raw else {}

    def do_GET(self): self.route(b"")
    def do_HEAD(self): self.route(b"")
    def do_POST(self): self.route(self.body())

    def route(self, raw):
        p = self.path; port = self.server.server_address[1]; ep = f"https://127.0.0.1:{port}/mobile/1/api"
        # ---- account / auth (unsigned except arcv2) ----
        if p.startswith("/api/token"): return self.send(200, json.dumps({"v": 1, "userid": "u-1", "groups": None, "access_token": "at-1", "logout_token": "lt-1", "confirmed": {}}).encode(), "application/json")
        if p == "/accounts/3/login": return self.send(200, json.dumps({"status": "Success", "userid": "u-1", "token": "acct-1", "expiration": 30, "email": "test@example.invalid", "groups": []}).encode(), "application/json")
        if p.startswith("/1/auth/arcv2"):
            if not self.check_sig(raw, need_token=False): return self.send(403)
            req = json.loads(raw); gpk = base64.b64decode(req["publicKey"])
            ent = {"resource": "RoonARC", "user_id": "u-1", "mobile_id": req["mobileId"], "start": time.time(), "end": time.time() + 14 * 86400, "token": "ent-token", "machine_ids": [CORE_ID], "access_key": "x"}
            # client opens with (pk = entitlementKey = ent_pk, sk = grant sk): seal with (pk = grant pk, sk = ent_sk)
            me = base64.b64encode(box(json.dumps(ent).encode(), gpk, S.ent_sk)).decode()
            return self.send(200, json.dumps({"mobileAppEntitlement": me, "servicesEntitlement": S.services, "refreshTime": time.strftime("%Y-%m-%dT%H:%M:%S", time.gmtime(time.time() + 10800)) + ".5411528Z"}).encode(), "application/json")
        if p.startswith("/1/events/push") or p.startswith("/1/q/"): return self.send(200, b"{}", "application/json")
        # ---- roonservice ----
        if p.startswith("/2/arc/"):
            if not self.check_sig(raw): return self.send(401, b"Unauthorized")
            if p.startswith("/2/arc/discover"):
                core = {"coreId": CORE_ID, "name": "Mock Core", "displayVersion": "2.76 (build 1732) earlyaccess", "endpoints": [ep], "localEndpoints": [ep], "publicEndpoints": [],
                        "clientData": {"accessStatus": "ok", "accountStatus": "loggedIn", "machineStatus": "licensed", "loadStatus": "ready", "updateStatus": "upToDate", "currentSyncApiVersion": 8, "minSyncApiVersion": 4}}
                cores = [core] + ([UI.SECOND_CORE] if UI else [])
                return self.send(200, json.dumps({"cores": cores}).encode(), "application/json")
            if p == f"/2/arc/{CORE_ID}/keypair":
                f = lambda k: box(k, S.cli_pk, S.srv_sk).hex()
                vt = time.strftime("%Y-%m-%dT%H:%M:%S.000Z", time.gmtime(time.time() + 7200))
                return self.send(200, json.dumps({"keypairId": S.keypair_id, "transmitKey": {"publicKey": f(S.core_rx_pk), "validTo": vt},
                                                  "receiveKey": {"publicKey": f(S.cli_rx_pk), "privateKey": f(S.cli_rx_sk), "validTo": vt}}).encode(), "application/json")
            if p == f"/2/arc/{CORE_ID}/playbackuri":
                if S.offline == "all": return self.send(503)
                req = json.loads(raw); t = req["trackId"]
                if t == TRACK_TIDAL: uris = [f"https://127.0.0.1:{port}/cdn/tidal.flac?token={S.cdn_token}"]
                else: uris = [f"{ep}/playback/{S.play_kp_id}/{seal(f'version=1&track={t}'.encode(), S.play_pk).hex()}"]
                return self.send(200, json.dumps({"status": "Success", "playbackUris": uris}).encode(), "application/json")
            if UI and p == "/2/arc/sync" and raw:   # doc 19.6: preset sync, in memory per account (--ui)
                try: creq = json.loads(raw)
                except ValueError: creq = None
                if isinstance(creq, dict) and ("mutations" in creq or "application" in creq):
                    S.log.write("CLOUDSYNC " + json.dumps(creq, ensure_ascii=False)[:300] + "\n")
                    S.log.write("CLOUDSYNCFULL " + json.dumps(creq, ensure_ascii=False) + "\n")   # the whole request (tests)
                    S.log.flush(); S.sync_answers.wait(30)
                    try: return self.send(200, json.dumps(U.cloud_sync(creq, "u-1", PROFILE), ensure_ascii=False).encode(), "application/json")
                    except ValueError as e: return self.send(400, str(e).encode(), "text/plain")
            if p == "/2/arc/sync": return self.send(200, b"{}", "application/json")
            return self.send(404)
        if p in ("/builds/RoonARC.apk", "/builds/earlyaccess/RoonARC.apk"):   # doc 14: public APK stand-in
            return APK.serve(self, S.apk_path, S.apk_etag)
        if p.startswith("/cdn/tidal.flac"):   # a signed URL that ran out is a 403
            if p.partition("token=")[2] != S.cdn_token: S.log.write("CDN-EXPIRED\n"); return self.send(403)
            return self.file(os.path.join(FIX, "sine-12s.flac"), "audio/flac")
        if UI and p.startswith("/radio/"):   # a station's own server: Shoutcast-style titles between the audio, then silence
            if p != "/radio/live" and p != "/radio/other": return self.send(404)
            audio, step = open(os.path.join(FIX, "sine-12s.flac"), "rb").read(), 8192
            self.send_response(200); self.send_header("Content-Type", "audio/flac"); self.send_header("icy-metaint", str(step)); self.send_header("Connection", "close"); self.end_headers()
            title = b"StreamTitle='Vera Penrose - Tide Table';"
            title = bytes([(len(title) + 15) // 16]) + title.ljust((len(title) + 15) // 16 * 16, b"\0")
            try:
                for i in range(0, len(audio), step):
                    part = audio[i:i + step]
                    self.wfile.write(part + (b"" if len(part) < step else title if i == 0 else b"\0"))
                self.wfile.flush()
                self.connection.recv(1)   # the listener hangs up
            except OSError: pass
            self.close_connection = True
            return
        if UI and p.startswith("/opra/"):   # doc 19.5: OPRA stand-in (--ui)
            f = UI.opra_file(p[len("/opra/"):].split("?")[0])
            return self.send(200, b"" if self.command == "HEAD" else f[1], f[0]) if f else self.send(404)
        # ---- Core ----
        if p == "/_test/rotate-keypair":   # test hook: the keypair expired; the cloud issues a new id with new keys
            S.keypair_id = str(uuid.uuid4()); S.core_rx_pk, S.core_rx_sk = kp(); S.cli_rx_pk, S.cli_rx_sk = kp()
            return self.send(200, b"{}", "application/json")
        # Playback URLs live as long as the cloud's playback keypair (TIDAL's as long as their signature): all the ones
        # handed out so far end now.
        if p == "/_test/expire-playback":
            S.play_kp_id = str(uuid.uuid4()); S.play_pk, S.play_sk = kp(); S.cdn_token = uuid.uuid4().hex
            return self.send(200, b"{}", "application/json")
        # The next media answer breaks off after this many bytes, like a connection a server closed during a pause.
        if p.startswith("/_test/drop-after/"): S.drop_after = int(p.rsplit("/", 1)[1]); return self.send(200, b"{}", "application/json")
        # The next media answer goes silent after this many bytes and stays open, like a connection whose network went away.
        if p.startswith("/_test/stall-after/"): S.stall_after = int(p.rsplit("/", 1)[1]); return self.send(200, b"{}", "application/json")
        # /_test/audio/<track id>/<path>: that track's file is this one.
        if p.startswith("/_test/audio/"): S.audio[p.split("/")[3]] = "/" + p.split("/", 4)[4]; return self.send(200, b"{}", "application/json")
        # The cloud preset sync's answers wait between these two.
        if p == "/_test/hold-sync": S.sync_answers.clear(); return self.send(200, b"{}", "application/json")
        if p == "/_test/release-sync": S.sync_answers.set(); return self.send(200, b"{}", "application/json")
        # The Core's track lists (an album's, a playlist's...) wait between these two.
        if p == "/_test/hold-tracks": S.track_answers.clear(); return self.send(200, b"{}", "application/json")
        if p == "/_test/hold-album-pages": S.album_pages.clear(); return self.send(200, b"{}", "application/json")
        if p == "/_test/release-album-pages": S.album_pages.set(); return self.send(200, b"{}", "application/json")
        if p == "/_test/fail-album-page": S.album_page_failures += 1; return self.send(200, b"{}", "application/json")
        if p == "/_test/release-tracks": S.track_answers.set(); return self.send(200, b"{}", "application/json")
        # The network is gone (media, playback info and playback URIs fail; or only the media) and comes back.
        if p in ("/_test/offline", "/_test/media-offline", "/_test/online"): S.offline = {"offline": "all", "media-offline": "media"}.get(p.split("/")[-1], ""); return self.send(200, b"{}", "application/json")
        if not p.startswith("/mobile/1/api/"): return self.send(404)
        r = p[len("/mobile/1/api"):]
        hid = self.headers.get("X-RoonMobile-Keypair-Id")
        if hid is not None and hid != S.keypair_id and not r.startswith("/playback/"):
            return self.send(500)   # measured on the real Core: a stale keypair id gets 500 with an empty body
        if r.startswith("/coreupdate"): return self.send(418, b"never call /coreupdate")
        if UI and r.startswith("/playback/") and not r.startswith("/playback/info/") and "mode=download" in r:
            return self.etdp(r)   # doc 16.2/16.3 (--ui)
        if S.offline and r.startswith("/playback/") and not r.startswith("/playback/info/"): return self.send(503)
        if r.startswith("/playback/") and not r.startswith("/playback/info/"):
            parts = r.split("/")
            if len(parts) >= 4 and parts[2] == S.play_kp_id:   # /playback/<kp>/<hex>[/<transcodeId>/<seg>]
                q = seal_open(bytes.fromhex(parts[3]), S.play_pk, S.play_sk).decode(); track = dict(x.split("=") for x in q.split("&"))["track"]
                if len(parts) == 6:
                    if not transcode_alive(parts[4]):
                        S.log.write(f"TRANSCODE-EXPIRED {parts[4]}\n")
                        return self.send(404)   # the Core: "transcode <id> not found. Maybe it expired"
                    return self.file(os.path.join(FIX, "hls-" + parts[5].replace(".opus", "") + ".opus"), "audio/ogg")
                return self.file(S.audio.get(track, os.path.join(FIX, "sine-12s.flac")), "audio/flac")
            if len(parts) >= 4: S.log.write("PLAYBACK-KEY-EXPIRED\n"); return self.send(500)   # the Core: "couldn't get keypair"
            return self.send(404)
        if r.startswith("/image/"):
            # Like the Core: an image whose URI carries __ROON_IMAGE_SIZE_ASPECT__ is served only in the aspect form
            # <a>by<b>_<n>[w|h|sq]; any other scale there is a 404 (a real Core, 2026-12-12).
            name = r[len("/image/"):]; key, _, rest = name.partition("."); scale = rest.rsplit(".", 1)[0]
            if key in aspect_keys() and not re.fullmatch(r"\d+by\d+_\d+(w|h|sq)?", scale): return self.send(404)
            return self.send(200, U.image(name) if UI else b"\xff\xd8\xff\xd9", "image/jpeg")
        try: req = self.core_body(raw)
        except ValueError: return self.send(500, b"decrypt failed")
        if req is None:
            if self.command == "GET" and r == "/profiles": return self.send(200, json.dumps(PROFILES).encode(), "application/json")
            return self.send(500)
        if r == "/hello": return self.sealed_json({}) if req.get("coreId") == CORE_ID else self.send(401)
        if r == "/profiles": return self.sealed_json(PROFILES)
        if r.startswith("/playback/info/"):
            if S.offline == "all": return self.send(503)
            t = r[len("/playback/info/"):].split("?")[0]; lossy = "quality=lossy" in r
            info = {"playbackTrackId": t, "noiseStartMs": 0, "noiseEndMs": 12000, "trackGainDb": -6.0, "trackPeakDb": 0.0, "albumGainDb": -6.0, "albumPeakDb": 0.0,
                    "hlsPlaylist": None, "sourceSignalPath": None if t == TRACK_TIDAL else [{"type": "source", "format": "Flac", "content_source": "Local", "quality": "lossless", "sample_rate": 44100, "bits_per_sample": 16, "channels": 2}], "lossyBitrate": None}
            if t == TRACK_HLS or (lossy and t != TRACK_TIDAL):
                info["hlsPlaylist"] = "#EXTM3U\n#EXT-X-PLAYLIST-TYPE:VOD\n#EXT-X-TARGETDURATION:9.960\n#EXT-X-VERSION:4\n#EXT-X-MEDIA-SEQUENCE:0\n#EXT-X-ROON-MEDIA-FORMAT:ogg/opus\n" + \
                    "".join(f"#EXTINF:9.960,\n__PLAYBACK_URI__/{transcode_for(t, r)}/{i:05}.opus\n" for i in range(3)) + "#EXT-X-ENDLIST\n"
                info["sourceSignalPath"] += [   # its TranscodeStream's steps, 44.1/16 to Opus
                    {"type": "upgrade_bit_depth", "quality": "lossless", "from_bits_per_sample": 16, "to_bits_per_sample": 64},
                    {"type": "pcm_sample_rate_conversion", "quality": "high", "from_sample_rate": 44100, "to_sample_rate": 48000},
                    {"type": "truncate", "quality": "lossless", "from_bits_per_sample": 64, "to_bits_per_sample": 24},
                    {"type": "encoding", "quality": "low", "description": "Opus 48kHz 2ch 256kbps"}]
            return self.sealed_json(info)
        if r.startswith("/link/"):   # API_link_generate: albums and tracks, a bare URL that isn't sealed
            what = {"47": "album", "50": "track"}.get(r[len("/link/"):].split(":")[0])
            if not what: return self.send(400)
            return self.send(200, f"https://roon.app/{what}/{r[len('/link/'):]}?linkId=mock".encode(), "text/plain")
        if UI and r.startswith("/shows/"):   # nugs (API_shows_by_venue, _by_song, API_artists_shows_by_year): GET, ids only
            if r.startswith("/shows/artists/by_year/"):
                return self.sealed_json({"artists": [{"artistId": x, "nugsArtistId": i, "artistName": f"Tour Act {i}", "numShows": i + 2, "numAlbums": 0} for i, x in enumerate(sorted(U.artists)[:2])]})
            return self.sealed_json({"shows": [{"albumId": x} for x in sorted(U.albums)[:3]]})
        if r == "/sync":
            S.sync_seq += 1; S.log.write("SYNC " + json.dumps(req.get("mutations", []), ensure_ascii=False) + "\n")
            S.log.write(f"SYNCLANG {req.get('uiLanguage')}\n")   # addition: Settings' app language (tests)
            S.log.write(f"SYNCTOKEN {req.get('token')}\n")   # addition: full (None) or incremental sync (tests)
            resp = {"status": None, "token": f"9:mock:{S.sync_seq}", "reset": req.get("token") is None, "isPartial": False, "profiles": {"added": PROFILES["profiles"] if req.get("token") is None else [], "updated": [], "removed": []}}
            if UI:
                for mu in req.get("mutations", []):
                    if mu.get("mutationType") in ("downloadCompleted", "downloadRemoved"): U.note_download_mutation(mu)   # doc 16.5
                try: U.sync(req, resp, PROFILE)
                except ValueError as e: S.log.write(f"SYNC-ERROR {e}\n"); return self.send(500, b"")
            return self.sealed_json(resp)
        if r.startswith("/continue_listening/"):
            S.log.write("CL " + r + " " + json.dumps(req, ensure_ascii=False)[:300] + "\n")
            if UI and r == "/continue_listening/dismiss":
                U.cl_dismissed = True; return self.sealed_json({})
            if UI and r == "/continue_listening/select": return self.sealed_json({"session": None if U.cl_dismissed else U.continue_session()})
            return self.sealed_json({"session": None})
        if UI and r.startswith("/radio/session/"):
            S.log.write("RADIO " + r + " " + json.dumps(req, ensure_ascii=False) + "\n")
            rest = r[len("/radio/session/"):]
            code, body = U.radio_new(req) if rest == "new" else U.radio_op(*(rest.split("/", 1) + [""])[:2], req)
            if code == 200 and body is not None: return self.sealed_json(body)
            return self.send(code, json.dumps(body).encode() if body else b"")
        if UI and r.startswith("/download/"): return self.download(r, req)   # doc 16.1, 17.1 (--ui)
        if UI and r.startswith("/focus/"):   # doc 5.5 (--ui, addition)
            path = r[len("/focus/"):]
            if "/" in path:
                if path not in ("albumbrowser/artists", "albumbrowser/labels", "trackbrowser/artists", "artistbrowser/countries",
                                "composerbrowser/countries", "composerbrowser/birthplaces", "composerbrowser/deathplaces",
                                "compositionbrowser/instrumentations", "compositionbrowser/forms", "compositionbrowser/composers") or not isinstance(req.get("textFilter"), str):
                    return self.send(400)
                return self.sealed_json(U.focus_list(path, req))
            try: info = U.focus(path, req)
            except ValueError as e: S.log.write(f"FOCUS-ERROR {e}\n"); return self.send(400)   # criteria of the wrong type
            return self.sealed_json(info) if info is not None else self.send(404)
        if UI and r.startswith("/stations/"):
            info = U.station_info(r[len("/stations/"):])
            return self.sealed_json(info) if info else self.send(404)
        if UI and r.startswith("/contentlocation/track/"):
            loc = U.content_location(r[len("/contentlocation/track/"):])
            return self.sealed_json(loc) if loc else self.send(404)
        if UI and r in ("/browse/composition/recordings", "/browse/composition/albums"):
            # The Core's ordering factories throw (500) on a name they don't know (Module.cs ParseTrackBrowserSpec).
            kind = r.rsplit("/", 1)[1]
            S.log.write("BROWSE " + r + " " + json.dumps({k: v for k, v in req.items() if k != "browseSettings"}, ensure_ascii=False, sort_keys=True) + "\n")
            if not U.ordering_ok(kind, req.get("ordering")): return self.send(500)
            body = U.browse_composition(kind, req.get("compositionId"), req)
            return self.sealed_json(body) if body else self.send(404)
        if UI and r in ("/browse/artist/albums", "/browse/artist/compositions", "/browse/artist/recordings", "/browse/artist/shows"):   # doc 13.8 (--ui, addition)
            kind = r.rsplit("/", 1)[1]
            S.log.write("BROWSE " + r + " " + json.dumps({k: v for k, v in req.items() if k != "browseSettings"}, ensure_ascii=False, sort_keys=True) + "\n")
            if kind != "shows" and not U.ordering_ok(kind, req.get("ordering")): return self.send(500)
            body = U.browse_artist(kind, req.get("artistId"), req)
            return self.sealed_json(body) if body else self.send(404)
        if UI and r == "/folder/tracks": return self.sealed_json({"tracks": U.folder_tracks(req.get("contentLocation") or {})})
        if UI and r in ("/browse/carlibrary/albums", "/browse/carlibrary/artists"):   # doc 21.1 (--ui, addition)
            code, body = U.car_library(r.rsplit("/", 1)[1], req)
            return self.sealed_json(body) if code == 200 else self.send(code, body.encode(), "text/plain")
        # TIDAL landing (Android agent, addition): the landing pages, the view-all lists, and the landing's own objects.
        if UI and re.fullmatch(r"/tidal/genre/(playlists|albums|tracks)/[^/]+", r):   # a TIDAL genre's MORE (doc 13.9, addition)
            kind = r.split("/")[3]
            S.log.write("TIDALGENRE " + r + "\n")
            v = next((f.get("value") for f in U.tidal_landing("landing-page/tidal/genre") if f["type"] == "page.tidallanding.genre.new_" + kind), None)
            return self.sealed_json({kind: (v or {}).get(kind) or []})
        if UI and re.fullmatch(r"/pages/landing-page/(qobuz|nugs)", r): return self.stream(U.service_landing(r.split("/")[3]))
        if UI and re.fullmatch(r"/(qobuz|kkbox)/(playlists|albums|tracks|artists)/[A-Za-z]+", r):
            body = U.service_list(*r.split("/")[1:4], req)
            return self.sealed_json(body) if body is not None else self.send(404)
        if UI and r.startswith("/pages/landing-page/tidal"): return self.stream(U.tidal_landing(r[len("/pages/"):]))
        if UI and re.fullmatch(r"/tidal/(mixes|playlists|albums|tracks)/[A-Za-z]+", r):
            body = U.tidal_list(*r.split("/")[2:4], req)
            return self.sealed_json(body) if body is not None else self.send(404)
        if UI and r == "/metadata" and U.tidal_objects(req.get("objectIds", [])):
            extra = U.tidal_objects(req.get("objectIds", []))
            return self.stream(U.objects_for([i for i in req.get("objectIds", []) if i not in extra]) + [{"type": "object." + k, "id": i, "value": v} for i, (k, v) in extra.items()])
        if UI and r == "/tracks" and U.tidal_objects(req.get("trackIds", [])):
            extra = U.tidal_objects(req.get("trackIds", []))
            return self.sealed_json({"tracks": [U.tracks[t] if t in U.tracks else extra[t][1] for t in req.get("trackIds", []) if t in U.tracks or t in extra]})
        browse = req.get("browseSettings") or {}
        if r == "/pages/album":
            S.album_pages.wait(30)
            if S.album_page_failures > 0:
                S.album_page_failures -= 1
                return self.send(500)
        if UI and r.startswith("/pages/"): return self.stream(UI.localized(U.page(r[len("/pages/"):], req), browse))
        if UI and r == "/metadata": return self.stream(UI.localized(U.objects_for(req.get("objectIds", [])) + [{"type": "object.unknown", "id": i, "value": None} for i in req.get("objectIds", []) if not U.obj(i)[0]], browse))
        if UI and r == "/tracks": return self.sealed_json({"tracks": UI.localized([U.tracks[t] for t in req.get("trackIds", []) if t in U.tracks], browse)})
        if r.endswith("/tracks"): S.track_answers.wait(30)
        if UI and U.tracks_for(r) is not None: return self.sealed_json({"tracks": U.tracks_for(r)})
        if UI and re.fullmatch(r"/tracks/[^/]+/(lyrics|lrc)", r):
            t = r.split("/")[2]
            if not (U.tracks.get(t) or {}).get("hasLyrics"): return self.send(404)
            text = "\n".join(["(mock lyrics)", "first line", "second line", "", "third line"])
            return self.sealed_json({"lrcText": "[00:01.00]first line\n[00:04.00]second line", "author": None, "publisher": None} if r.endswith("/lrc") else {"text": text, "author": None, "publisher": "Mock Lyrics"})
        if r.startswith("/pages/"):
            name = {"/pages/home": "page-home.json", "/pages/album": "page-album.json"}.get(r)
            frags = json.load(open(os.path.join(FIX, name))) if name and os.path.exists(os.path.join(FIX, name)) else [{"type": "page.not_found", "id": None, "value": None}]
            return self.stream(frags)
        return self.send(404)

    def stream(self, frags):
        gen = list(frag_stream(frags, S.cli_rx_pk)); b = gen[-1][1]
        self.send_response(200); self.send_header("Content-Type", f"Multipart/Related; boundary={b}"); self.send_header("Transfer-Encoding", "chunked"); self.end_headers()
        for chunk in gen[:-1]: self.wfile.write(f"{len(chunk):x}\r\n".encode() + chunk + b"\r\n")
        self.wfile.flush(); time.sleep(30)   # like the Core: no 0-chunk, connection left open
        self.close_connection = True

    def file(self, path, ctype):
        size = os.path.getsize(path); rng = self.headers.get("Range"); start, end = 0, size - 1; code = 200
        if rng:
            m = re.fullmatch(r"bytes=(\d*)-(\d*)", rng.strip())
            if m: start = int(m.group(1) or 0); end = int(m.group(2)) if m.group(2) else size - 1; code = 206
        with open(path, "rb") as f: f.seek(start); data = f.read(end - start + 1)
        extra = {"Accept-Ranges": "bytes"}
        if code == 206: extra["Content-Range"] = f"bytes {start}-{end}/{size}"
        if S.drop_after is not None and len(data) > S.drop_after:
            n, S.drop_after = S.drop_after, None
            self.send_response(code)
            for k, v in dict(extra, **{"Content-Type": ctype, "Content-Length": str(len(data))}).items(): self.send_header(k, v)
            self.end_headers(); self.wfile.write(data[:n]); self.wfile.flush(); self.close_connection = True
            S.log.write(f"DROPPED {start}+{n}\n"); S.log.flush(); return
        if S.stall_after is not None and len(data) > S.stall_after:
            n, S.stall_after = S.stall_after, None
            self.send_response(code)
            for k, v in dict(extra, **{"Content-Type": ctype, "Content-Length": str(len(data))}).items(): self.send_header(k, v)
            self.end_headers(); self.wfile.write(data[:n]); self.wfile.flush(); self.close_connection = True
            S.log.write(f"STALLED {start}+{n}\n"); S.log.flush()
            self.connection.settimeout(60)
            try: self.rfile.read(1)   # until the client hangs up
            except OSError: pass
            return
        self.send(code, b"" if self.command == "HEAD" else data, ctype, extra)

    # ---- downloads (--ui; doc 16, 17) ----

    def download(self, r, req):
        path, _, query = r.partition("?")
        qs = dict(x.partition("=")[::2] for x in query.split("&") if x)
        quality = qs.get("quality") if qs.get("quality") in ("cd", "lossyHigh", "lossy") else "original"
        size = os.path.getsize(os.path.join(FIX, "sine-12s.flac"))
        if path == "/download/smart" and self.command == "POST":
            S.log.write("SMART " + json.dumps(req, ensure_ascii=False)[:300] + "\n")
            return self.sealed_json(U.download_smart(req, S.sync_seq, size))
        if path == "/download/album/all/info" and self.command == "POST":
            if not isinstance(req.get("albumIds"), list): return self.send(500)
            return self.sealed_json(U.quick_sizes(req["albumIds"], size))
        if path == "/download/library/estimatedsize" and self.command == "POST":
            t = U.quick_sizes(U.downloadable_albums(), size); d = t.pop("duration")
            return self.sealed_json({k: (v / d if d else 0.0) for k, v in t.items()})
        m = re.fullmatch(r"/download/(album|playlist)/(.+)/info", path)
        if m and self.command == "GET":
            info = U.download_info(m.group(1), m.group(2), quality, size)
            return self.sealed_json(info) if info else self.send(404)
        return self.send(404)

    def etdp(self, r):
        """GET /playback/<kp>/<hex>?mode=download&quality=<q>: an ETDP stream (doc 16.3) of the fixture audio.
        Local tracks: original/cd -> Original packer (the FLAC file), except the HLS test track (stands for a hi-res file)
        whose cd goes through the FLAC packer (Ogg FLAC); lossyHigh/lossy -> Opus packer (one Ogg Opus stream re-muxed
        from the HLS segments). Non-local tracks: 406. Range is ignored, like the Core."""
        path, _, query = r.partition("?")
        qs = dict(x.partition("=")[::2] for x in query.split("&") if x)
        parts = path.split("/")
        if len(parts) != 4 or parts[2] != S.play_kp_id: return self.send(404)
        try: track = dict(x.split("=", 1) for x in seal_open(bytes.fromhex(parts[3]), S.play_pk, S.play_sk).decode().split("&"))["track"]
        except (ValueError, KeyError): return self.send(404)
        quality = qs.get("quality") if qs.get("quality") in ("cd", "lossyHigh", "lossy") else "original"
        t = U.tracks.get(track) or {}
        if track == TRACK_TIDAL or (t and t.get("source") != "Local"): return self.send(406)
        hires = track == TRACK_HLS
        src = {"format": "Flac", "quality": "lossless", "bitrate": None, "sample_rate": 96000 if hires else 44100,
               "bits_per_sample": 24 if hires else 16, "channels": 2, "mqa_original_sample_rate": None, "is_dts": False}
        el = dict({"type": "source", "content_source": "Local"}, **src)
        tid = int(track.rsplit(":", 1)[-1]) if track.rsplit(":", 1)[-1].isdigit() else 0
        cache = getattr(U, "_etdp_cache", None) or {}; U._etdp_cache = cache
        if quality in ("lossyHigh", "lossy"):
            br = 256000 if quality == "lossyHigh" else 96000
            if "opus" not in cache: cache["opus"] = UI.ogg_opus_from_segments([os.path.join(FIX, f"hls-{i:05}.opus") for i in range(3)])
            payload = cache["opus"]
            meta = {"track_id": tid, "quality": "LossyHigh" if quality == "lossyHigh" else "Lossy", "mime_type": "audio/opus", "file_extension": ".opus",
                    "track_format": {"format": "Opus", "quality": "low", "bit_rate": br, "sample_rate": 48000, "bits_per_sample": 24, "channels": 2,
                                     "mqa_original_sample_rate": 0, "is_dts": False},
                    "track_format_original": src,
                    "signal_path": [el, {"type": "encoding", "quality": "low", "description": f"Opus 48kHz 2ch {br // 1000}kbps"}]}
        elif hires and quality == "cd":
            if "flac" not in cache: cache["flac"] = UI.ogg_flac_from_flac(os.path.join(FIX, "sine-12s.flac"))
            payload = cache["flac"]
            meta = {"track_id": tid, "quality": "CD", "mime_type": "audio/ogg", "file_extension": ".ogg",
                    "track_format": {"format": "Flac", "quality": "lossless", "bit_rate": 0, "sample_rate": 44100, "bits_per_sample": 16, "channels": 2,
                                     "mqa_original_sample_rate": 0, "is_dts": False},
                    "track_format_original": src,
                    "signal_path": [el, {"type": "pcm_sample_rate_conversion", "quality": "high", "description": "96kHz to 44.1kHz"},
                                    {"type": "encoding", "quality": "lossless", "description": "FLAC 44.1kHz 16bit 2ch"}]}
        else:
            payload = open(os.path.join(FIX, "sine-12s.flac"), "rb").read()
            meta = {"track_id": tid, "quality": "Original", "mime_type": "audio/flac", "file_extension": ".flac", "track_format": src, "track_format_original": src}
        S.log.write(f"ETDP {track} {quality} {meta['quality']} {len(payload)}\n")
        mj = json.dumps(meta, separators=(",", ":"), ensure_ascii=False).encode()
        pkts = [b"meta" + struct.pack(">I", len(mj)) + mj]
        pkts += [b"data" + struct.pack(">I", len(c)) + c for c in (payload[i:i + 1048576] for i in range(0, len(payload), 1048576))] or [b"data\0\0\0\0"]
        pkts.append(b"end \0\0\0\0")
        self.send_response(200); self.send_header("Content-Type", "roon/etdp"); self.send_header("Transfer-Encoding", "chunked"); self.end_headers()
        if self.command != "HEAD":
            for c in pkts: self.wfile.write(f"{len(c):x}\r\n".encode() + c + b"\r\n")
            self.wfile.write(b"0\r\n\r\n")
        self.wfile.flush()

PROFILES = {"profiles": [{"profileId": PROFILE, "name": "Mock Profile", "imageUrl": None}]}
UI = None; U = None   # --ui: uidata.py

class TS(socketserver.ThreadingMixIn, http.server.HTTPServer): daemon_threads = True

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("--port", type=int, default=0); ap.add_argument("--state", default=os.path.join(HERE, "state"))
    ap.add_argument("--ui", action="store_true", help="UI mode (uidata.py): data for every frontend screen")
    ap.add_argument("--many-plays", action="store_true", help="UI mode: a long real play history (repeats, plays naming their track, more than 50 albums)")
    ap.add_argument("--transcode-ttl", type=float, help="transcodes expire this many seconds after the /playback/info that made or renewed them")
    a = ap.parse_args()
    S = State(a.state); TRANSCODE_TTL = a.transcode_ttl
    if a.ui:
        sys.path.insert(0, HERE); import uidata as UI
        U = UI.UI({TRACK_FLAC, TRACK_HLS, TRACK_TIDAL}); U.many_plays = a.many_plays; PROFILES["profiles"].append(UI.SECOND_PROFILE)
    crt, key = os.path.join(a.state, "cert.pem"), os.path.join(a.state, "key.pem")
    if not os.path.exists(crt):
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", key, "-out", crt, "-days", "3650", "-subj", "/CN=RoonBroker"], check=True, capture_output=True)
    srv = TS(("127.0.0.1", a.port), H)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain(crt, key); srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
    port = srv.server_address[1]
    der = ssl.PEM_cert_to_DER_cert(open(crt).read())
    base = f"https://127.0.0.1:{port}"
    if U:   # a radio station's server isn't the Core's: plain HTTP, its own port
        radio = TS(("127.0.0.1", 0), H); radio.daemon_threads = True
        threading.Thread(target=radio.serve_forever, daemon=True).start()
        U.stream_base = f"http://127.0.0.1:{radio.server_address[1]}"
    bases = {"account": base, "accounts": base, "auth": base, "roonservice": base, "events": base, "bits": base, "download": base}
    if a.ui: bases["opra"] = base + "/opra/"   # doc 19.5 OPRA stand-in
    print(json.dumps({"port": port, "coreId": CORE_ID, "profileId": PROFILE, "coreCertSha256": hashlib.sha256(der).hexdigest(),
                      "constants": os.path.join(a.state, "test-constants.json"),
                      "bases": bases,
                      "apkUrl": base + "/builds/RoonARC.apk",
                      "tracks": {"flac": TRACK_FLAC, "hls": TRACK_HLS, "tidal": TRACK_TIDAL}}), flush=True)
    srv.serve_forever()
