#!/usr/bin/env python3
"""arcd as a Loom frontend sees it: loomd's IPC (docs/arc-ipc.md) against the mock.

  test_loom.py <arcd binary> <test name>
"""
import http.client, json, os, re, subprocess, sys, urllib.parse

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "mock"))
from harness import Client, Env  # noqa: E402
import uidata  # noqa: E402

FIX = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "fixtures")

ARCD = sys.argv[1]
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..")


def loom(e):
    """A frontend's connection, next to the harness's own (raw) one."""
    c = Client(e.arcd.socket, loom=True)
    return c


def refused(c, method, args=None):
    try:
        c.call(method, args)
    except RuntimeError as ex:
        return str(ex)
    raise AssertionError(f"{method} was not refused")


def arc_names(kind):
    """The names of one kind in docs/arc-ipc.md: {name: state}."""
    text = open(os.path.join(ROOT, "docs", "arc-ipc.md")).read()
    section = "\n".join(re.findall(r"^##+ [^\n]*\(" + kind + r"\)\n(.*?)(?=^#|\Z)", text, re.M | re.S))
    out = {}
    for line in section.splitlines():
        cells = [x.strip() for x in line.strip("|").split("|")]
        if line.startswith("| `"):
            out.update({n: cells[1] for n in re.findall(r"`([^`]+)`", cells[0])})
    return out


def test_contract():
    """hello, the snapshot, who sees arcd's raw data, and what ARC can't do."""
    with Env(ARCD) as e:
        c = loom(e)
        assert c.hello["backend"] == "arc" and "arcAccount" in c.hello["features"], c.hello
        assert "zoneDsp" not in c.hello["features"], c.hello
        # loomd's props are all there; of arcd's own only the public ones.
        assert {"zones", "nowPlayingInfo", "sorts", "prefs", "cores", "home"} <= set(c.props), sorted(c.props)
        own = {n[4:] for n in c.props if n.startswith("arc:")}
        public = {n for n, s in arc_names("arc prop").items() if s == "public"}
        assert own <= public and {"session", "offline", "muse", "outputs", "downloads", "player"} <= own, own ^ public
        assert {"queue", "albums", "playlists", "arc:downloads"} <= set(c.models), sorted(c.models)
        assert not [m for m in c.models if m.startswith("arc:") and m != "arc:downloads"], sorted(c.models)
        # ... and that stays so after changes: the raw client sees them, this one doesn't.
        e.login()
        c.wait_prop(lambda p: p.get("arc:session", {}).get("state") == "loggedIn")
        e.c.call("openPage", {"page": "home"})
        e.c.wait_prop(lambda p: "page:home" in p)
        c.call("clearTrackSheet")
        assert not [n for n in c.props if n.startswith(("arc:page:", "arc:markers", "arc:nowPlaying"))], sorted(c.props)
        assert not [ev for ev in c.events if ev.get("event") in ("pageFragment", "pageDone")]
        assert "notInArc" in refused(c, "dspSet")
        # The map is the truth: what it calls same or translated is answered, what it calls absent isn't.
        calls, answered = arc_names("call"), set(e.c.call("calls"))
        assert len(calls) > 400 and {n for n, s in calls.items() if s != "absent"} == answered & set(calls), (
            sorted({n for n, s in calls.items() if s != "absent"} - answered), sorted(n for n in answered if calls.get(n) == "absent"))
        assert answered <= set(calls), sorted(answered - set(calls))
        assert "unknown method" in refused(c, "arc:nothing")
        # A client that wants no pushes.
        quiet = Client(e.arcd.socket, loom=True, subscribe="none")
        quiet.call("clearTrackSheet")
        assert not quiet.props and not quiet.events, (quiet.props, quiet.events)


def test_settings():
    """The settings every frontend has work, in ARC mode's own file."""
    with Env(ARCD) as e:
        c = loom(e)
        pref, was = next((k, v) for k, v in c.props["prefs"].items() if isinstance(v, bool))
        c.call("setPref", {"key": pref, "value": not was})
        c.wait_prop(lambda p: p["prefs"][pref] is not was)
        page, options = next((k, v) for k, v in c.props["sortOptionsAll"].items() if len(v) > 1)
        key = next(o["key"] for o in options if o["key"] != c.props["sorts"][page]["key"])
        c.call("chooseSort", {"page": page, "key": key})
        c.wait_prop(lambda p: p["sorts"][page]["key"] == key)
        conf = os.path.join(e.arcd.cfg, "noa.codes")
        assert os.listdir(conf) == ["LoomArc.conf"], os.listdir(conf)


def test_one_daemon():
    """One arcd per socket, one per state directory; --replace and --quit."""
    with Env(ARCD) as e:
        run = lambda *a: subprocess.run([ARCD, *a], env=e.arcd.env, capture_output=True, text=True, timeout=20)
        r = run("--socket", e.arcd.socket)
        assert r.returncode == 0 and "listening on" not in r.stdout + r.stderr, r
        r = run("--socket", e.arcd.socket + "2")
        assert r.returncode == 1 and "already runs" in r.stdout + r.stderr, r
        assert e.arcd.proc.poll() is None
        run("--socket", e.arcd.socket, "--quit")
        assert e.arcd.proc.wait(10) == 0


def ids(c):
    return [r["id"] for r in c.rows("queue")]


def test_playback():
    """The zone, now playing, transport and queue as loomd's frontends use them."""
    with Env(ARCD, mock_args=("--ui",), speed=1) as e:
        c = loom(e)
        zone = lambda p: p["zones"][0]
        assert [z["id"] for z in c.props["zones"]] == ["arc"] and c.props["currentZoneId"] == "arc", c.props["zones"]
        assert zone(c.props)["name"] and zone(c.props)["state"] == "stopped" and zone(c.props)["nowPlaying"] == {}
        assert c.props["internalLink"] == "searching"
        e.login()
        c.wait_prop(lambda p: p["internalLink"] == "connected" and p["profileId"] and p["profiles"])
        core = next(x for x in c.props["cores"] if x["id"] == c.props["coreId"])
        assert core["name"] == c.props["coreName"] and core["host"] == "" and c.props["coreVersion"], core
        assert set(c.props["profiles"][0]) == {"id", "oid", "name", "image"}, c.props["profiles"]

        lite = [f["value"] for f in json.load(open(os.path.join(ROOT, "tests/arc/fixtures/page-album.json"))) if f["type"] == "object.track"][:4]
        tracks = [dict(t, trackId=i) for t, i in zip(lite, ("50:9:1", "50:9:2", "168:0:3", "50:9:1"))]
        e.c.call("play", {"tracks": tracks, "index": 0})
        c.wait_prop(lambda p: zone(p)["state"] in ("playing", "loading") and p["nowPlayingInfo"].get("oid") == "50:9:1", 30)
        z, info = zone(c.props), c.props["nowPlayingInfo"]
        assert z["nowPlaying"]["title"] == lite[0]["title"] and z["nowPlaying"]["length"] > 0 and z["canPause"] and z["canNext"], z
        assert info["mainPerformers"] and info["composedBy"] and all(set(x) == {"key", "oid", "name"} for x in info["mainPerformers"]), info
        assert info["albumKey"] == lite[0]["album"]["albumId"] and info["favorite"] is False, info
        c.wait_prop(lambda p: (p["signalPath"].get("endpoints") or [{}])[0].get("stages"), 30)
        stages = c.props["signalPath"]["endpoints"][0]["stages"]
        assert stages[-1]["kind"] == "Output" and all(s["title"] and s["tone"] for s in stages), stages

        # The queue: rows, order, and a playing row that stays.
        c.wait_prop(lambda p: p["queueInfo"].get("count") == 4)
        c.drain(0.2)
        a, b, d, f = ids(c)
        row = c.rows("queue")[1]
        assert row["kind"] == "upcoming" and not row["current"] and row["artists"] and c.rows("queue")[0]["current"], row
        assert c.props["queueInfo"]["clearLabel"] == "Clear upcoming" and c.props["queueInfo"]["trackCountRemaining"] == 4
        c.call("moveQueueItem", {"id": f, "on": b})
        wait_ids(c, [a, f, b, d])
        c.call("queueMoveItems", {"ids": [f, b], "where": "after", "relativeTo": d})
        wait_ids(c, [a, d, f, b])
        c.call("queueMoveTo", {"ids": [b], "to": "next"})
        wait_ids(c, [a, b, d, f])
        c.call("moveQueueItem", {"id": a, "on": f})   # the playing row
        c.call("removeQueueItem", {"id": d})
        wait_ids(c, [a, b, f])
        # Shuffle on and off again keeps the order the rows were put in.
        c.call("shuffle", {"on": True})
        c.wait_prop(lambda p: zone(p)["shuffle"])
        c.call("shuffle", {"on": False})
        c.wait_prop(lambda p: not zone(p)["shuffle"])
        wait_ids(c, [a, b, f])

        for mode in ("loop", "loop_one", "disabled"):
            c.call("loop", {"mode": mode})
            c.wait_prop(lambda p: zone(p)["loop"] == mode)
        c.call("seek", {"seconds": 5})
        c.call("playpause")
        c.wait_prop(lambda p: zone(p)["state"] == "paused")
        assert "this machine only" in refused(c, "playpause", {"zone": "0110203040"})
        c.call("queueFrom", {"id": b})
        c.wait_prop(lambda p: p["nowPlayingInfo"].get("oid") == "50:9:2", 30)
        c.call("clearQueueAuto")
        wait_ids(c, [a, b])
        c.wait_prop(lambda p: p["queueInfo"]["clearLabel"] == "Clear all" and p["queueInfo"]["count"] == 2)
        c.call("clearQueueAuto")
        wait_ids(c, [])
        c.wait_prop(lambda p: p["nowPlayingInfo"] == {} and zone(p)["nowPlaying"] == {})


def test_now_playing():
    """The pages beside the player: read while they show, for the track that plays."""
    with Env(ARCD, mock_args=("--ui",), speed=1) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        wait_model(c, "albums", lambda m: m["count"] > 3)
        album = next(r for r in fetch(c, "albums", 0, 40) if r["key"].startswith("47:"))
        c.call("playAlbum", {"key": album["key"], "how": "now"})
        c.wait_prop(lambda p: p["nowPlayingInfo"].get("albumKey") == album["key"], 30)
        pages = lambda: e.mock.requests().count("POST /mobile/1/api/pages/album HTTP")
        before = pages()
        assert not c.props.get("nowPlayingFile") and "review" not in c.props["nowPlayingInfo"]

        c.call("nowPlayingDetails", {"on": True})
        c.wait_prop(lambda p: p.get("nowPlayingFile", {}).get("album") and p["nowPlayingFile"]["file"]["sampleRate"] and p["nowPlayingInfo"].get("review") and p.get("nowPlayingBio", {}).get("trackOid"), 20)
        f, info = c.props["nowPlayingFile"], c.props["nowPlayingInfo"]
        # Every member loomd sets (LiveDetail2.cpp: loadNowPlayingFile and extendedFileInfo).
        code = open(os.path.join(ROOT, "src/daemon2/live/LiveDetail2.cpp")).read()
        body = lambda name: code[code.index(name + "("):].split("\n}\n", 1)[0]
        for part, want in ((f, re.findall(r'\bout\["(\w+)"\] = ', body("void LiveSource2::loadNowPlayingFile"))),
                           (f["file"], re.findall(r'\bf\["(\w+)"\] = ', body("Json LiveSource2::extendedFileInfo")))):
            assert len(want) > 10 and set(want) <= set(part), sorted(set(want) - set(part))
        assert f["file"]["lossless"] is True
        assert f["trackKey"] == info["oid"] and f["albumKey"] == album["key"] and f["album"]["title"] == album["title"], f
        assert "tracks" not in f["album"] and f["releaseInformation"] == [{"label": "Label", "value": "Mock Records"}], f["releaseInformation"]
        assert f["file"]["format"] and f["file"]["inLibrary"] and f["album"]["typeName"] in ("Album", "Single", "EP", "Soundtrack") and f["credits"] and f["performers"], f
        assert info["review"][0]["author"] == "Ben Mock" and info["review"][0]["text"].startswith(album["title"])
        assert pages() == before + 1
        # The person whose biography there is; one without it is not in the list.
        c.wait_prop(lambda p: p.get("nowPlayingArtist", {}).get("name"), 20)
        c.wait_prop(lambda p: p["nowPlayingBio"]["performers"] and p["nowPlayingArtist"].get("bioSources"), 20)
        people = c.props["nowPlayingBio"]["performers"]
        assert c.props["nowPlayingArtist"]["key"] == people[0]["key"] and "popularTracks" not in c.props["nowPlayingArtist"]
        c.call("nowPlayingBioIndex", {"index": 99})
        c.wait_prop(lambda p: p["nowPlayingBio"]["index"] == max(0, len(p["nowPlayingBio"]["performers"]) - 1))

        # The next track of the album: its own file, and the album isn't read again.
        c.call("next")
        c.wait_prop(lambda p: p["nowPlayingInfo"].get("oid") not in ("", info["oid"], None) and p.get("nowPlayingFile", {}).get("trackKey") == p["nowPlayingInfo"]["oid"], 20)
        assert c.props["nowPlayingInfo"]["review"] == info["review"] and pages() == before + 1
        c.call("nowPlayingFile")
        c.wait_prop(lambda p: pages() == before + 2 and p.get("nowPlayingFile", {}).get("album"), 20)


def wait_ids(c, want):
    import time
    until = time.monotonic() + 10
    while ids(c) != want:
        left = until - time.monotonic()
        assert left > 0, (ids(c), want)
        c._read(left)


def test_lyrics():
    with Env(ARCD, mock_args=("--ui",), speed=1) as e:
        c = loom(e)
        e.login()
        lite = next(f["value"] for f in json.load(open(os.path.join(ROOT, "tests/arc/fixtures/page-album.json")))
                    if f["type"] == "object.track" and f["value"]["hasLyrics"] and f["value"]["hasLRC"])
        e.c.call("play", {"tracks": [lite]})
        ev = c.wait_event(lambda x: x.get("event") == "lyrics" and x["plain"], 20)
        assert "first line" in ev["plain"] and ev["source"] == "Roon" and "[00:" in ev["lrc"], ev
        c.wait_prop(lambda p: p.get("lyricsCredit", {}).get("trackOid") == lite["trackId"])


def test_no_lyrics():
    """A track without lyrics: a plain notice, not a failure, and the Core isn't asked."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        lite = next(f["value"] for f in json.load(open(os.path.join(ROOT, "tests/arc/fixtures/page-album.json")))
                    if f["type"] == "object.track" and not f["value"]["hasLyrics"] and not f["value"]["hasLRC"])
        c.call("trackAction", {"oid": lite["trackId"], "action": "lyrics"})   # raises if it fails
        ev = c.wait_event(lambda x: x.get("event") == "message", 10)
        assert "no lyrics" in json.dumps(ev), ev
        log = e.mock.requests()
        assert f"{lite['trackId']}/lyrics" not in log and f"{lite['trackId']}/lrc" not in log, log[-1500:]


def test_images():
    """artBase: only Core images, only with the token; the same key at home and away."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        lite = next(f["value"] for f in json.load(open(os.path.join(ROOT, "tests/arc/fixtures/page-album.json")))
                    if f["type"] == "object.track" and f["value"]["composition"])
        track = dict(lite, trackId="50:9:1")
        track["album"] = dict(track["album"], imageUri="api:image/umlaaaaa.__ROON_IMAGE_SIZE__.jpg")
        e.c.call("play", {"tracks": [track]})
        c.wait_prop(lambda p: p["zones"][0]["nowPlaying"].get("image"), 20)
        key = c.props["zones"][0]["nowPlaying"]["image"]
        assert re.fullmatch(r"[A-Za-z0-9_-]+", key), key
        url = urllib.parse.urlsplit(c.props["artBase"])
        assert url.hostname == "127.0.0.1" and len(url.path) == 33, c.props["artBase"]
        h = http.client.HTTPConnection(url.hostname, url.port, timeout=10)

        def get(path, method="GET"):
            h.request(method, path)
            r = h.getresponse()
            return r.status, r.read(), r.headers

        for path in (f"/image/{key}.jpg", f"/image/{key}.1by1_300.jpg", f"/image/{key}.16by7_1000.jpg", f"/api/image/{key}?scale=fit&width=96&height=96"):
            status, body, headers = get(url.path + path)
            assert status == 200 and body and headers["Content-Type"].startswith("image/"), (path, status)
        assert get(url.path + f"/image/{key}.1by1_300.jpg", "HEAD")[1] == b""
        import base64
        evil = [base64.urlsafe_b64encode(x).decode().rstrip("=") for x in (b"../hello", b"https://example.org/a.jpg", b"x/../../etc")]
        for path in [url.path + "/image/" + x + ".jpg" for x in evil] + [url.path + "/", url.path + "/image/", url.path + "/hello"]:
            assert get(path)[0] == 404, path
        assert get("/" + "0" * 32 + f"/image/{key}.jpg")[0] == 404


def fetch(c, model, start=0, count=100):
    """The rows a page shows: asked for with fetchRows, there when none of them is empty."""
    import time
    until, asked = time.monotonic() + 15, None
    while True:
        if c.models[model] is not asked:   # new, or its order changed under the request
            c.send({"cmd": "fetchRows", "id": model, "start": start, "count": count})
            asked = c.models[model]
        rows = c.models[model].get("rows", [])[start:start + count]
        if rows and all(rows):
            return rows
        left = until - time.monotonic()
        assert left > 0, (model, rows[:3])
        c._read(left)


def wait_model(c, model, check):
    import time
    until = time.monotonic() + 15
    while not (model in c.models and check(c.models[model])):
        left = until - time.monotonic()
        assert left > 0, (model, {k: v for k, v in c.models.get(model, {}).items() if k != "rows"})
        c._read(left)
    return c.models[model]


def test_browsers():
    """My Albums, Artists, Composers, Tracks and Compositions: orders, filter, hearts, letters and jumps."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        for model in ("albums", "artists", "library:composers", "library:tracks", "library:works"):
            m = wait_model(c, model, lambda m: m["total"] > 0 and not m["loading"])
            rows = fetch(c, model, 0, min(30, m["total"]))
            assert all(r["key"] and (r.get("title") or r.get("name")) for r in rows), (model, rows[0])
        # A composition is in the list once per composer, and both of its rows come.
        fetch(c, "library:works", 50, 100)
        assert {o["key"] for o in c.props["sortOptionsAll"]["tracks"]} == {"album_artist", "album", "title", "plays"}
        assert c.props["composerCounts"]["all"] == c.models["library:composers"]["total"] or c.props["composerCounts"]["classical"] > 0
        pages = lambda: e.mock.requests().count("POST /mobile/1/api/pages/albumbrowser HTTP")
        before = pages()
        assert before == 1, before

        def titles(model="albums"):
            m = c.models[model]
            return [r["title"] for r in fetch(c, model, 0, min(200, m["total"]))]

        def view(**v):
            c.call("albumsView", v)
            c.drain(0.3)

        c.call("chooseSort", {"page": "albums", "key": "title"})
        c.wait_prop(lambda p: p["sorts"]["albums"]["key"] == "title")
        c.drain(0.3)
        up, total = titles(), c.models["albums"]["total"]
        c.call("chooseSort", {"page": "albums", "key": "title"})
        c.wait_prop(lambda p: p["sorts"]["albums"]["asc"] is False)
        c.drain(0.3)
        if total <= 200:
            assert titles() == up[::-1]
        c.call("chooseSort", {"page": "albums", "key": "title"})
        c.drain(0.3)

        # The strip, the sections and a jump agree with the rows.
        c.call("browserSections", {"page": "albums"})
        c.wait_prop(lambda p: p.get("browserSections", {}).get("page") == "albums")
        s = c.props["browserSections"]
        assert s["jumpType"] == "string" and sum(x["count"] for x in s["sections"]) == total, s
        last = s["sections"][-1]
        c.call("browserAlphaNavJump", {"page": "albums", "prefix": last["label"]})
        c.wait_prop(lambda p: p.get("browserJump", {}).get("text") == last["label"])
        assert c.props["browserJump"]["index"] == last["start"], (c.props["browserJump"], last)
        c.call("browserAlphaNav", {"page": "albums", "prefix": ""})
        c.wait_prop(lambda p: p.get("browserAlphaNav", {}).get("page") == "albums")
        assert {x["char"] for x in c.props["browserAlphaNav"]["chars"]} == {x["label"] for x in s["sections"]}
        word = up[-1]
        c.call("browserJump", {"page": "albums", "text": word})
        c.wait_prop(lambda p: p["browserJump"]["text"] == word)
        assert up[c.props["browserJump"]["index"]] == word
        c.call("chooseSort", {"page": "albums", "key": "random"})
        c.call("browserJump", {"page": "albums", "text": "x"})
        c.wait_prop(lambda p: p["browserJump"]["status"] == "cannotJump")
        c.call("chooseSort", {"page": "albums", "key": "title"})

        view(filter=word)
        assert 0 < c.models["albums"]["total"] < total and word in titles()
        # Hearts, banned rows and the filter follow the markers at once.
        key = fetch(c, "albums", 0, 1)[0]["key"]
        view(favorites=True)
        hearts = c.models["albums"]["total"]
        profile = c.props["profileId"]
        e.c.call("addMutation", {"mutationType": "addMarker", "objectType": "album", "objectId": key, "profileId": profile, "marker": "favorite"})
        c.drain(0.5)
        assert key in [r["key"] for r in fetch(c, "albums", 0, 200) if r["favorite"]] and c.models["albums"]["total"] in (hearts, hearts + 1)
        view()
        assert c.models["albums"]["total"] == total
        assert pages() == before, "sorting and filtering asked the Core again"

        # Everything in the view.
        view(filter=word)
        c.call("playAlbumsView", {"how": "now"}, timeout=20)
        c.wait_prop(lambda p: p["nowPlayingInfo"].get("albumKey") == key, 30)
        assert "one artist at a time" in refused(c, "playBrowserView", {"page": "artists", "how": "now"})


def test_focus():
    """The Focus panel of every library page: its columns, what the values keep, View more, tags and the genre tree."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        models = {"albums": "albums", "artists": "artists", "composers": "library:composers", "tracks": "library:tracks", "works": "library:works"}
        for m in models.values():
            wait_model(c, m, lambda m: m["total"] > 0 and not m["loading"])
        total = c.models["albums"]["total"]

        def view(page, focus=(), **more):
            v = {"focus": list(focus), **more}
            c.call(*(("albumsView", v) if page == "albums" else ("browserView", {"page": page, "view": v})))

        def pick(column, value, exclude=False, **more):
            return {"column": column, "id": value["id"], "text": value["text"], "exclude": exclude, **more}

        def cols(page):
            c.wait_prop(lambda p: p.get("focusPage") == page and p.get("focusColumns"))
            return {x["id"]: x for x in c.props["focusColumns"]}

        def keeps(page, focus, count, **more):
            """The page shows `count` rows, and the panel's counts are of those."""
            view(page, focus, **more)
            wait_model(c, models[page], lambda m: m["total"] == count and not m["loading"])

        c.call("watchFocus", {"page": "albums", "on": True})
        a = cols("albums")
        assert list(a) == ["genres", "decade", "performers", "composers", "production", "mostplayed", "played", "added", "rating", "types", "other", "labels",
                           "storage", "inspector", "inspector2", "format", "samplerate", "bitdepth", "channels", "tags"], list(a)
        assert a["genres"]["multi"] and a["genres"]["more"] == "remote" and sum(g["count"] for g in a["genres"]["all"]) == total
        assert [v["text"] for v in a["samplerate"]["values"]] == ["44.1kHz", "48kHz", "96kHz"] and a["bitdepth"]["values"][0]["text"] == "16bit"
        assert {v["text"] for v in a["format"]["values"]} == {"FLAC", "ALAC"} and len(a["played"]["values"]) == 7
        stars = [v["count"] for v in a["rating"]["values"][:5]]
        assert stars == sorted(stars, reverse=True) and stars[0] > stars[4]

        # One value of each kind: the Core drops what it can't read, and then the page would show everything.
        for column in ("genres", "performers", "types", "storage", "format", "samplerate"):
            v = a[column]["values"][0]
            keeps("albums", [pick(column, v)], v["count"])
            keeps("albums", [pick(column, v, exclude=True)], total - v["count"])
        genre = a["genres"]["values"][0]
        keeps("albums", [pick("genres", genre)], genre["count"])
        c.wait_prop(lambda p: [g["id"] for g in p["focusColumns"][0]["all"]] == [genre["id"]] and p["focusColumns"][0]["values"][0]["selected"])
        two = [pick("genres", x) for x in a["genres"]["values"][:2]]
        keeps("albums", two, 0)   # no album has both
        keeps("albums", two, sum(x["count"] for x in a["genres"]["values"][:2]), modes={"genres": "any"})
        years = a["decade"]["years"]
        first, last = years[len(years) // 2]["year"], years[-1]["year"]
        span = sum(y["count"] for y in years if first <= y["year"] <= last)
        years_pick = {"column": "decade", "id": str(first), "text": "", "exclude": False, "min": first, "max": last}
        keeps("albums", [years_pick], span)
        keeps("albums", [{**years_pick, "exclude": True}], total - span)
        view("albums", [pick("mostplayed", a["mostplayed"]["values"][3])])
        wait_model(c, "albums", lambda m: 0 < m["total"] < total and not m["loading"])
        keeps("albums", [], total)

        # View more: the Core's whole list for people, the panel's own for genres with the tree below each.
        c.call("focusMore", {"column": "performers", "filter": ""})
        c.wait_prop(lambda p: p.get("focusMore", {}).get("column") == "performers" and not p["focusMore"]["loading"])
        everyone = c.props["focusMore"]["rows"]
        assert everyone == [{k: v[k] for k in ("id", "text", "count")} for v in a["performers"]["all"]]
        c.call("focusMore", {"column": "performers", "filter": everyone[0]["text"].upper()})
        c.wait_prop(lambda p: not p["focusMore"]["loading"] and 0 < len(p["focusMore"]["rows"]) < len(everyone))
        c.call("focusMore", {"column": "genres", "filter": ""})
        c.wait_prop(lambda p: p["focusMore"]["column"] == "genres")
        assert [g["id"] for g in c.props["focusMore"]["rows"]] == [g["id"] for g in a["genres"]["all"]]
        c.call("genreTree", {"name": "Jazz"})
        c.wait_prop(lambda p: p.get("genreTree", {}).get("name") == "Jazz")
        tree = c.props["genreTree"]
        assert {s["name"] for s in tree["subgenres"]} == {"Modern Jazz", "Early Jazz"} and not any(s["expandable"] for s in tree["subgenres"])
        assert sum(s["albums"] for s in tree["subgenres"]) == next(g["count"] for g in a["genres"]["all"] if g["id"] == "Jazz")

        # Tags are the synced ones; leaving one out is done here, the Core only requires.
        keys = [r["key"] for r in fetch(c, "albums", 0, 2)]
        e.c.call("addToTag", {"objectType": "album", "objectId": keys[0], "newName": "Focus me"})
        c.wait_prop(lambda p: any(v["text"] == "Focus me" for x in p["focusColumns"] if x["id"] == "tags" for v in x["all"]))
        tag = next(v for v in cols("albums")["tags"]["all"] if v["text"] == "Focus me")
        assert tag["count"] == 1
        keeps("albums", [pick("tags", tag)], 1)
        assert fetch(c, "albums", 0, 1)[0]["key"] == keys[0]
        keeps("albums", [pick("tags", tag, exclude=True)], total - 1)
        keeps("albums", [], total)

        # The other pages.
        for page, order, column in (("tracks", ["genres", "decade", "performers"], "samplerate"), ("artists", ["countries", "genres", "types"], "countries"),
                                    ("composers", ["periods", "countries", "birthplaces"], "countries"), ("works", ["periods", "instrumentations", "forms"], "forms")):
            before = c.models[models[page]]["total"]
            c.call("watchFocus", {"page": page, "on": True})
            x = cols(page)
            assert list(x)[:3] == order and list(x)[-1] == "tags", (page, list(x))
            view(page, [pick(column, x[column]["values"][0])])
            wait_model(c, models[page], lambda m: 0 < m["total"] < before and not m["loading"])
            view(page)
            wait_model(c, models[page], lambda m: m["total"] == before and not m["loading"])
        c.call("watchFocus", {"page": "composers", "on": True})
        cols("composers")
        c.call("focusMore", {"column": "birthplaces", "filter": "osl"})
        c.wait_prop(lambda p: p["focusMore"]["column"] == "birthplaces" and [r["id"] for r in p["focusMore"]["rows"]] == ["Oslo"])
        assert "no Focus panel" in refused(c, "watchFocus", {"page": "history", "on": True})

        # The genre page's own lists are the browsers with that genre.
        c.call("genreAlbums", {"name": genre["id"]})
        wait_model(c, "library:genreAlbums", lambda m: m["total"] == genre["count"] and not m["loading"])


def test_album():
    """The album page's prop: the header, the tracks with their people, credits, versions, hearts and ratings."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        fixture = json.load(open(os.path.join(ROOT, "tests/arc/fixtures/page-album.json")))
        frag = {f["type"]: f["value"] for f in fixture if not f["type"].startswith("object.")}
        key = frag["page.album.info"]["albumId"]
        # The page's own format and dynamic range always show; the short line under a cover is a display setting, off at first.
        c.call("openAlbum", {"key": key})
        c.wait_prop(lambda p: p["album"].get("key") == key and p["album"].get("status") == "Loaded", 20)
        a = c.props["album"]
        assert a["formatLong"] == "FLAC 44.1kHz 16bit" and a["dynamicRange"] == "\u222b 5" and a["format"] == "", (a["dynamicRange"], a["format"])
        for name in ("albumFormat", "albumLoudness"):
            c.call("setPref", {"key": name, "value": True})
        c.call("openAlbum", {"key": key})
        c.wait_prop(lambda p: p["album"].get("format") and p["album"].get("status") == "Loaded", 20)
        a = c.props["album"]
        obj = next(f["value"] for f in fixture if f["type"] == "object.album" and f["value"]["albumId"] == key)
        assert a["title"] == obj["title"] and a["artist"] == "Various Artists" and a["artists"] == [{"name": "Various Artists"}], a["artists"]
        assert a["date"] == "9 September 2026" and a["year"] == "2026" and a["added"] == "23 September 2026", a["added"]
        assert a["formatName"] == "FLAC 44.1kHz 16bit" and a["format"].startswith("FLAC 44/16 | "), a["format"]
        assert a["labels"] and a["catalogNumber"] and a["typeName"] == "Album" and not a["multiDisc"] and a["reviews"] == []
        wire = frag["page.album.tracks"]["tracks"]
        assert [t["key"] for t in a["tracks"]] == [t["trackId"] for t in wire] and a["lengthSeconds"] == sum(t["length"] for t in a["tracks"])
        t = a["tracks"][0]
        assert t["performedBy"] and t["mainPerformers"] and t["disc"] is None and t["albumKey"] == key and t["available"], t
        # Another client's prop is the same page; what a frontend's Loom reads is all there.
        golden = json.load(open(os.path.join(ROOT, "tests/qtfree/data/live-golden.json")))
        want = max((x["state"]["props"]["album"] for x in golden if (x["state"].get("props") or {}).get("album")), key=len)
        assert set(want) <= set(a), sorted(set(want) - set(a))
        assert set(want["tracks"][0]) - {"arrangedBy", "plays"} <= set(t), sorted(set(want["tracks"][0]) - set(t))
        assert set(want["versions"][0]) <= set(a["versions"][0]), sorted(set(want["versions"][0]) - set(a["versions"][0]))
        assert set(want["credited"][0]) <= set(a["credited"][0]) and a["credited"][0]["rank"] == 0
        assert a["versions"][0]["current"] and a["versions"][0]["primary"] and a["recommended"], a["versions"]

        profile = c.props["profileId"]
        e.c.call("addMutation", {"mutationType": "addMarker", "objectType": "track", "objectId": t["key"], "profileId": profile, "marker": "favorite"})
        e.c.call("addMutation", {"mutationType": "albumRating", "albumId": key, "profileId": profile, "rating": 7})
        c.wait_prop(lambda p: p["album"]["tracks"][0]["favorite"] and p["album"]["profileRating"] == 7)
        assert c.props["album"]["rating"] == -1

        # "Other versions" of a disc: the versions of the album the disc is, best first, next to the open page.
        other = next(r["key"] for r in fetch(c, "albums", 0, 10) if r["key"] != key)
        c.call("openAlbum", {"key": other})
        c.wait_prop(lambda p: p["album"].get("key") == other and p["album"].get("status") == "Loaded", 20)
        c.call("discVersions", {"disc": 2, "key": key})
        c.wait_prop(lambda p: (p["album"].get("discVersions") or {}).get("status"), 20)
        d = c.props["album"]["discVersions"]
        assert d["disc"] == 2 and d["memberAlbumKey"] == key and d["title"] == "Other versions" and d["status"] == "loaded" and not d["loading"], d
        assert {r["key"] for r in d["rows"]} == {r["key"] for r in a["versions"]} and [r["library"] for r in d["rows"]] == sorted((r["library"] for r in d["rows"]), reverse=True)
        assert not any(r["current"] for r in d["rows"]) and c.props["album"]["key"] == other
        c.call("discVersions", {"disc": 1})   # an ordinary disc
        c.wait_prop(lambda p: p["album"]["discVersions"].get("status") == "notfound")
        c.call("discVersionsClear")
        c.wait_prop(lambda p: "discVersions" not in p["album"])

        assert "no album" in refused(c, "openAlbum", {"key": ""})


def test_artist():
    """The artist page's prop: the overview's sections, and the Discography, Recordings and Compositions tabs."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        rows = fetch(c, "artists", 0, 5) if wait_model(c, "artists", lambda m: m["count"] > 3) else []
        key = rows[0]["key"]
        c.call("openArtist", {"key": key})
        ready = lambda p: (p["artist"].get("key") == key and p["artist"].get("status") == "Loaded" and p["artist"].get("discographyStatus") == "Loaded"
                           and not p["artist"]["discographyLoading"] and not p["artist"]["worksLoading"])
        c.wait_prop(ready, 20)
        a = c.props["artist"]
        assert a["name"] and [g["title"] for g in a["libraryGroups"]] == ["Main albums", "Singles & EPs", "Appearances"], a["libraryGroups"]
        assert [(g["type"], g["title"], g["viewAllTitle"], len(g["albums"])) for g in a["discography"]] == [
            ("MainAlbums", "Main albums", "All Main albums", 6), ("OtherAlbums", "Singles and EPs", "All singles and EPs", 4),
            ("AppearanceAlbums", "Appearances", "All appearances", 2), ("Compilations", "Compilations", "All appearances", 2)], a["discography"]
        assert a["discographyCount"] == 14 and a["discographyViews"] == ["albums", "recordings"]
        assert a["popularTracks"] and a["recommended"] and a["latest"] and a["newReleases"] and a["similar"][0]["subtitle"].startswith("If you like ")
        assert a["links"][-1] == "https://example.com/mock" and [r["heading"] for r in a["relatives"]] == ["Member of"] and a["isGroup"]
        golden = json.load(open(os.path.join(ROOT, "tests/qtfree/data/live-golden.json")))
        want = max((x["state"]["props"]["artist"] for x in golden if (x["state"].get("props") or {}).get("artist")), key=len)
        assert set(want) <= set(a), sorted(set(want) - set(a))
        for shelf in ("discography", "libraryGroups"):
            assert set(want[shelf][0]) <= set(a[shelf][0]) and set(want[shelf][0]["albums"][0]) <= set(a[shelf][0]["albums"][0])
        for shelf in ("popularTracks", "similar"):
            assert set(want[shelf][0]) <= set(a[shelf][0]), sorted(set(want[shelf][0]) - set(a[shelf][0]))

        # "Albums in my library": by the page's sort keys; the choice stays for every artist and the next start.
        assert c.props["artistLibrarySort"] == {"sort": "Popularity", "ascending": False}
        own = lambda p: [x["title"] for x in p["artist"]["libraryGroups"][0]["albums"]]
        popular = own(c.props)
        page = {f["type"]: f["value"] for f in uidata.UI(set()).page("artist", {"artistId": key})}
        sent = [x["albumId"] for x in page["page.artist.library_albums"]["groups"][0]["items"]]
        assert [x["key"] for x in c.props["artist"]["libraryGroups"][0]["albums"]] == sent, "not in the order the Core sent"
        c.call("artistLibrarySort", {"sort": "Title"})
        c.wait_prop(lambda p: p["artistLibrarySort"] == {"sort": "Title", "ascending": True} and own(p) != popular)
        assert own(c.props) == sorted(popular, key=str.lower), own(c.props)
        c.call("artistLibrarySort", {"sort": "Title", "ascending": False})
        c.wait_prop(lambda p: own(p) == sorted(popular, key=str.lower, reverse=True))
        c.call("artistLibrarySort", {"sort": "Popularity"})
        c.wait_prop(lambda p: own(p) == popular)
        assert "unknown sort" in refused(c, "artistLibrarySort", {"sort": "Mood"})
        assert "shows" not in a and "nugsRecent" not in a

        # A sort asks the Core; a filter is arcd's own and asks nothing.
        def asked(kind):
            return e.mock.requests().count(f"POST /mobile/1/api/browse/artist/{kind} HTTP")
        c.call("artistDiscographyView", {"view": {"sort": "Title"}})
        c.wait_prop(lambda p: p["artist"].get("discographyView") == {"sort": "Title"} and not p["artist"]["discographyLoading"])
        main = [x["title"] for x in c.props["artist"]["discography"][0]["albums"]]
        assert main == sorted(main) and asked("albums") == 2, (main, asked("albums"))
        c.call("artistDiscographyView", {"view": {"sort": "Title", "text": main[2].upper()}})
        c.wait_prop(lambda p: 0 < p["artist"]["discographyCount"] < 14)
        assert main[2] in [x["title"] for g in c.props["artist"]["discography"] for x in g["albums"]] and asked("albums") == 2
        c.call("artistDiscographyView", {"view": {"sort": "Title", "favorites": True}})
        c.wait_prop(lambda p: p["artist"]["discographyCount"] == 0)
        album = a["discography"][0]["albums"][0]["key"]
        e.c.call("addMutation", {"mutationType": "addMarker", "objectType": "album", "objectId": album, "profileId": c.props["profileId"], "marker": "favorite"})
        c.wait_prop(lambda p: p["artist"]["discographyCount"] == 1)

        assert "recordings" not in c.props["artist"] and asked("recordings") == 0
        c.call("artistRecordingsView", {"view": {"sort": "Popularity"}})
        c.wait_prop(lambda p: p["artist"].get("recordingsStatus") == "Loaded" and not p["artist"]["recordingsLoading"])
        r = c.props["artist"]["recordings"]
        assert c.props["artist"]["recordingsTotal"] == len(r) == 1 and r[0]["tracks"] == 6 == len(r[0]["oids"]) and r[0]["title"] and r[0]["appearsOn"], r

        # Another artist: nothing of the first one stays.
        other = rows[1]["key"]
        c.call("openArtist", {"key": other})
        c.wait_prop(lambda p: p["artist"].get("key") == other and p["artist"].get("discographyCount"), 20)
        assert "recordings" not in c.props["artist"] and "discographyView" not in c.props["artist"]

        # nugs: the strip on the Overview, and the Shows tab by year, thirty at a time.
        live = sorted(r["key"] for r in fetch(c, "artists", 0, 500))[-1]
        c.call("openArtist", {"key": live})
        c.wait_prop(lambda p: p["artist"].get("key") == live and (p["artist"].get("shows") or {}).get("status") == "Loaded" and not p["artist"]["shows"]["loading"], 20)
        s, strip = c.props["artist"]["shows"], c.props["artist"]["nugsRecent"]
        assert strip["title"] == "Shows" and strip["tabs"] == ["Latest", "Popular"] and strip["latest"] and strip["popular"], strip
        assert len(s["rows"]) == 30 < s["total"] and s["more"] and sum(x["count"] for x in s["sections"]) == 30, (len(s["rows"]), s["total"], s["sections"])
        assert s["sections"][0] == {"label": "2026", "count": 12} and s["rows"][0]["year"] == "2026" and s["rows"][0]["isShow"]
        c.call("artistShowsMore")
        c.wait_prop(lambda p: len(p["artist"]["shows"]["rows"]) == s["total"] and not p["artist"]["shows"]["more"], 20)
        assert "no artist" in refused(c, "openArtist", {"key": ""})


def test_composer():
    """A composer's page: works in the library, by form, and the Compositions tab."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        key = next(f["value"] for f in json.load(open(os.path.join(ROOT, "tests/arc/fixtures/page-composition.json")))
                   if f["type"] == "object.composition")["composers"][0]["artistId"]
        c.call("openArtist", {"key": key})
        c.wait_prop(lambda p: p["artist"].get("key") == key and p["artist"].get("status") == "Loaded" and not p["artist"].get("worksLoading", True), 20)
        a = c.props["artist"]
        assert a["isComposer"] and a["classicalComposerOnly"] and a["discographyViews"] == ["albums"], {k: a[k] for k in ("name", "isComposer")}
        assert a["born"] == "25 September 1906" and a["died"] == "9 August 1975 (aged 68)" and a["agedText"] == " (aged 68)" and a["from"] == "Saint Petersburg"
        assert a["hasWorks"] and a["worksTotal"] == len(a["works"]) and a["worksByForm"] and a["libraryWorks"]
        assert a["similarComposers"] and a["topConductors"]
        golden = json.load(open(os.path.join(ROOT, "tests/qtfree/data/live-golden.json")))
        want = max((x["state"]["props"]["artist"] for x in golden if (x["state"].get("props") or {}).get("artist")), key=len)
        assert set(want["works"][0]) <= set(a["works"][0]), sorted(set(want["works"][0]) - set(a["works"][0]))
        c.call("artistWorksView", {"text": a["works"][0]["title"], "ordering": "Popularity"})
        c.wait_prop(lambda p: p["artist"]["worksView"].get("text") and 0 < p["artist"]["worksTotal"] <= a["worksTotal"])
        assert c.props["artist"]["works"][0]["title"] == a["works"][0]["title"]


def test_work():
    """The composition page's prop: header, texts, parts, people, "All recordings" and Albums."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        frag = {f["type"]: f["value"] for f in json.load(open(os.path.join(ROOT, "tests/arc/fixtures/page-composition.json")))}
        key = frag["page.composition.info"]["compositionId"]
        c.call("openWork", {"key": key})
        c.wait_prop(lambda p: p["work"].get("key") == key and p["work"].get("status") == "Loaded" and p["work"].get("rows") and not p["work"]["loading"], 20)
        w = c.props["work"]
        assert w["title"] == "Amber Lighthouse" and w["composers"] and w["period"] == "Modern" and w["form"] == "Symphony" and w["compositionDates"] == "1941"
        assert w["minutes"] == 78 and [p["title"] for p in w["parts"]] == [p["title"] for p in frag["page.composition.parts"]["parts"]]
        assert w["topConductors"] and w["topEnsembles"] and w["topPerformers"] == [] and w["moreForm"]["form"] == "Symphony" and w["moreForm"]["works"]
        assert {t["sourceId"] for t in w["texts"]} == {"wikipedia:en", "rovi-compositions:en"}, [t["sourceId"] for t in w["texts"]]
        rovi = next(t for t in w["texts"] if t["sourceId"] == "rovi-compositions:en")
        assert "[[" not in rovi["text"] and "](122:9:121115)" in rovi["text"] and rovi["mentions"][0] == {"kind": "artist", "key": "122:9:121115", "name": "Clara Rowan"}
        assert w["view"] == {"view": "recordings", "ordering": "Popularity", "complete": True} and w["total"] == w["recordings"] == len(w["rows"]) == 3
        row = w["rows"][0]
        assert row["tracks"] == 4 == len(row["oids"]) and row["performers"] and row["performerLinks"] and row["released"].startswith("Released ") and not w["more"], row

        c.call("workView", {"view": "albums", "ordering": "Popularity"})
        c.wait_prop(lambda p: p["work"]["view"]["view"] == "albums" and p["work"]["albums"] and not p["work"]["loading"])
        w = c.props["work"]
        assert w["rows"] == [] and w["total"] == len(w["albums"]) == 4 and w["recordings"] == 3 and all(a["title"] for a in w["albums"])
        c.call("workView", {"view": "recordings", "ordering": "Date", "ascending": False, "complete": False})
        c.wait_prop(lambda p: p["work"]["view"]["ordering"] == "Date" and p["work"]["rows"] and not p["work"]["loading"])
        assert "no composition" in refused(c, "openWork", {})


def test_playlists():
    """My Playlists, its folders and sorting, and a playlist's own page."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        titles = lambda m: [r["title"] for r in m["rows"]]
        m = wait_model(c, "playlists", lambda m: len(m["rows"]) == 2)   # the third is in a folder
        c.wait_prop(lambda p: len(p["playlistFolders"]) == 2)
        folders = {f["name"]: f for f in c.props["playlistFolders"]}
        road, tidal = folders["Road trips"], folders["TIDAL"]
        assert road["custom"] and road["parentId"] == "" and road["count"] == road["subPlaylists"] == 1 and road["subFolders"] == 0
        assert tidal["tidal"] and tidal["folderType"] == 5 and not tidal["isRoonFolder"]
        rows = {r["title"]: r for r in c.props["playlistRows"]}
        assert rows["Late night"]["folderId"] == road["id"] and rows["Songs for walking"]["folderId"] == ""
        drive = rows["Songs for walking"]
        assert drive["subtitle"] == "14 tracks, 53 minutes" and drive["editable"] and drive["collage"] and len(drive["images"]) == 4 and drive["playlistType"] == 5
        assert len(wait_model(c, "railPlaylists", lambda m: len(m["rows"]) == 3)["rows"]) == 3
        c.call("setSetting", {"key": "playlistsSort", "value": {"key": "tracks", "ascending": True}})
        wait_model(c, "playlists", lambda m: titles(m) == ["夜の作業用", "Songs for walking"])

        c.call("openPlaylist", {"oid": drive["oid"]})
        c.wait_prop(lambda p: p["playlistInfo"].get("status") == "Loaded")
        info = c.props["playlistInfo"]
        assert info["title"] == "Songs for walking" and info["editable"] and not info["smart"] and info["tracks"] == 14 and info["statusText"] == ""
        rows = wait_model(c, "list:playlist", lambda m: len(m["rows"]) > 1)["rows"]
        assert rows[0]["subtitle"] == "1. " + rows[0]["albumArtist"] and rows[0]["key"] == "0" and rows[1]["key"] == "1" and rows[0]["oid"] and rows[0]["album"], rows[0]
        c.call("itemMenu", {"kind": "track", "oid": rows[1]["oid"], "hint": {"context": "playlistItem", "playlistItem": "1"}})
        c.call("itemAction", {"kind": "track", "oid": rows[1]["oid"], "action": "nowFromHere"})   # "Play from here" in the row's menu
        c.wait_prop(lambda p: p["nowPlayingInfo"].get("oid") == rows[1]["oid"])
        wait_model(e.c, "queue", lambda m: [r.get("trackId") for r in m["rows"]] == [r["oid"] for r in rows])   # the playlist as it is
        c.call("openPlaylist", {"oid": drive["oid"], "onlyDuplicates": True})
        c.wait_prop(lambda p: p["playlistInfo"].get("onlyDuplicates") and p["playlistInfo"]["status"] == "Loaded")
        wait_model(c, "list:playlist", lambda m: m["rows"] == [])

        c.call("playlistExtras", {"oid": drive["oid"]})
        c.wait_prop(lambda p: p.get("playlistExtras", {}).get("oid") == drive["oid"])
        x = c.props["playlistExtras"]
        assert not x["readOnly"] and x["readOnlyNote"] == "" and x["folder"] is None and not x["editorial"]
        c.call("openPlaylist", {"oid": "130:0:gone"})
        c.wait_prop(lambda p: p["playlistInfo"].get("status") == "Deleted")
        assert c.props["playlistInfo"]["statusText"] == "This playlist has been deleted. Please select another."


def test_tags():
    """The tag list with its sorting and filter, the picker's `tags`, and a tag's page."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"] and p["tagsView"].get("ready"))
        home = json.load(open(os.path.join(ROOT, "tests/arc/fixtures/page-home.json")))
        album, artist = (next(f["id"] for f in home if f["type"] == "object." + t) for t in ("album", "artist"))
        first = e.c.call("addToTag", {"objectType": "album", "objectId": album, "newName": "Road trip"})["tagId"]
        wait_model(c, "list:tags", lambda m: len(m["rows"]) == 1)
        e.c.call("addToTag", {"objectType": "artist", "objectId": artist, "tagId": first})
        e.c.call("addToTag", {"objectType": "album", "objectId": album, "newName": "Autumn"})
        rows = wait_model(c, "list:tags", lambda m: [r["trailing"] for r in m["rows"]] == ["1 item", "2 items"])["rows"]
        assert [r["title"] for r in rows] == ["Autumn", "Road trip"] and all(r["kind"] == "tag" and r["oid"] == r["key"] for r in rows), rows
        c.wait_prop(lambda p: [t["name"] for t in p["tags"]] == ["Autumn", "Road trip"])
        c.call("loadList", {"name": "tags", "filter": "road"})
        wait_model(c, "list:tags", lambda m: [r["title"] for r in m["rows"]] == ["Road trip"])

        c.call("openTag", {"id": first})
        c.wait_prop(lambda p: p["tagInfo"].get("count") == 2)
        rows = wait_model(c, "list:tagItems", lambda m: len(m["rows"]) == 2 and all(r.get("title") for r in m["rows"]))["rows"]
        t = c.props["tagInfo"]
        assert {r["kind"]: r["oid"] for r in rows} == {"album": album, "artist": artist}, rows
        assert t["name"] == "Road trip" and t["countsText"] == "1 album, 1 artist" and t["state"] == "ready" and not t["smart"]
        c.call("openTag", {"id": "53:1:gone"})
        c.wait_prop(lambda p: p["tagInfo"].get("state") == "notfound")


def test_mix():
    """A Daily Mix: its header and rows; a work in parts is one row."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        home = {f["type"]: f["value"] for f in json.load(open(os.path.join(ROOT, "tests/arc/fixtures/page-home.json")))}
        mix = home["page.home.your_daily_mixes"]["mixes"][0]
        c.call("openMix", {"oid": mix["mixId"]})
        c.wait_prop(lambda p: p["mix"].get("status") == "Loaded" and not p["mix"]["loading"])
        rows = wait_model(c, "list:mixItems", lambda m: len(m["rows"]) > 2)["rows"]
        m, name = c.props["mix"], mix["artistMixDescription"]["artistName"]
        assert m["title"] == name + " Mix" and m["saveName"] == "Daily Mix: " + name and m["kind"] == "performer" and m["touchstones"] and m["image"]
        assert m["trackCount"] == len(rows) and m["counts"] == "%d tracks" % len(rows) and m["lengthSeconds"] == sum(r["length"] for r in rows)
        assert rows[0]["parts"] == 2 and rows[0]["trailing"] == "2 parts" and rows[1]["parts"] == 1 and ":" in rows[1]["trailing"]
        assert [r["index"] for r in rows] == list(range(len(rows)))
        c.call("mixClear")
        c.wait_prop(lambda p: p["mix"] == {})
        c.call("openMix", {"oid": "4:0:gone"})
        c.wait_prop(lambda p: p["mix"].get("status") == "NotFound")
        assert c.props["mix"]["error"] == "There was an error loading your mix."


def test_genre():
    """The Genres list with its sorting and filter, and a genre's page."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        c.call("loadList", {"name": "genres"})
        rows = wait_model(c, "list:genres", lambda m: len(m["rows"]) == 6)["rows"]
        jazz = next(r for r in rows if r["title"] == "Jazz")
        assert jazz["oid"] == "Jazz" and jazz["trailing"] == "%d album%s" % (jazz["albums"], "" if jazz["albums"] == 1 else "s")
        c.call("chooseSort", {"page": "genres", "key": "name"})
        wait_model(c, "list:genres", lambda m: [r["title"] for r in m["rows"]] == sorted(r["title"] for r in m["rows"]))

        c.call("openGenre", {"name": "Jazz"})
        c.wait_prop(lambda p: p["genre"].get("name") == "Jazz" and p["genre"].get("recommended") and not p["genre"]["loading"])
        g = c.props["genre"]
        assert g["albumCount"] == jazz["albums"] and g["description"] == "Jazz (mock genre)." and [s["name"] for s in g["subgenres"]] == ["Modern Jazz", "Early Jazz"]
        assert g["newReleases"] and g["recommended"][0]["review"] == "A quiet record." and g["worksByForm"] == []
        assert all(a["subtitle"] == "If you like Ada, Ben, and Cy" for a in g["recommendedArtists"]) and len(g["recommendedArtists"]) > 0, (g["recommendedArtists"], g["artistCount"], g["albumCount"])
        c.call("openGenre", {"name": "Nope"})
        c.wait_prop(lambda p: p["genre"].get("missing"))
        assert "notInArc" in refused(c, "loadList", {"name": "nope"})


def test_listen_later():
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        rows = wait_model(c, "list:listenlater", lambda m: len(m["rows"]) == 3)["rows"]
        r = rows[0]
        assert r["kind"] == "album" and r["detail"] == "Album" and r["trailing"] == "Added Today" and r["listenLaterOid"] == r["oid"] and r["section"] == "" and not r["played"], r


def test_folders():
    """The storage roots, a folder with its table orders, the heart, and Go to folder."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        c.call("loadList", {"name": "folders"})
        root = wait_model(c, "list:folderRoots", lambda m: len(m["rows"]) == 1)["rows"][0]
        assert root["title"] == "Music" and root["path"] == "" and root["subtitle"].endswith(" › Music")
        c.wait_prop(lambda p: p["foldersStatus"] == "ready")
        c.call("openFolder", {"location": root["location"], "path": ""})
        c.wait_prop(lambda p: p["folderInfo"].get("folderCount"))
        info = c.props["folderInfo"]
        assert info["title"] == "Music" and info["subtitle"] == "6748 tracks · 240.5 GB" and info["crumbs"] == [{"name": "Music", "path": ""}]
        rows = fetch(c, "library:folderItems")
        assert len(rows) == min(100, info["folderCount"]) and all(r["kind"] == "folder" and r["location"] == root["location"] for r in rows)
        assert info["countText"] == "%d folders" % info["folderCount"] and rows[0]["subtitle"] == "1 track"

        path = "Some Artist/Some Album"
        c.call("openFolder", {"location": root["location"], "path": path})
        c.wait_prop(lambda p: p["folderInfo"].get("path") == path and p["folderInfo"].get("fileCount"))
        assert [x["name"] for x in c.props["folderInfo"]["crumbs"]] == ["Music", "Some Artist", "Some Album"] and c.props["folderInfo"]["countText"] == "6 files"
        rows = fetch(c, "library:folderItems")
        t = rows[0]
        assert t["kind"] == "track" and t["name"].endswith(".m4a") and t["path"] == path + "/" + t["name"] and t["format"].startswith("ALAC 44.1kHz") and t["size"].endswith(" MB") and ":" in t["length"], t
        before = [r["key"] for r in rows]
        c.send({"cmd": "setProp", "name": "folderView", "value": {"sort": 2, "direction": 1}})
        c.wait_prop(lambda p: p["folderView"]["sort"] == 2)
        wait_model(c, "library:folderItems", lambda m: [r["key"] for r in m.get("rows", []) if r] != before)
        assert [r["key"] for r in fetch(c, "library:folderItems")] == before[::-1]   # the mock's "length" order

        c.call("folderHeart", {"state": "favorite"})
        c.wait_prop(lambda p: p["folderInfo"]["favorite"])
        e.mock.wait_log(lambda log: '"favoriteFolder"' in log)
        track = next(f["id"] for f in json.load(open(os.path.join(ROOT, "tests/arc/fixtures/page-album.json"))) if f["type"] == "object.track" and f["value"].get("source") == "Local")
        c.call("goToFolder", {"kind": "track", "oid": track})
        ev = c.wait_event(lambda ev: ev.get("event") == "folderResolved")
        assert ev["location"] == root["location"] and "/" in ev["path"]


def test_live_radio():
    """Live Radio's lists, a category, a station, and playing it: its title, pause, and no seeking or play history."""
    with Env(ARCD, mock_args=("--ui",), speed=1) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        names = lambda m: [r["title"] for r in m["rows"]]
        for name in ("liveradio", "localradio", "recentradio", "radiocategories"):
            c.call("loadList", {"name": name})
        assert names(wait_model(c, "list:liveradio", lambda m: m["rows"])) == ["Harbor FM 1", "Harbor FM 2", "Harbor FM 3"]
        assert names(wait_model(c, "list:recentradio", lambda m: m["rows"])) == ["Harbor FM 3"]
        category = wait_model(c, "list:radiocategories", lambda m: m["rows"])["rows"][0]
        assert category["title"] == "News" and category["kind"] == "category"
        c.wait_prop(lambda p: p["liveRadio"].get("languages") == ["English", "日本語"])
        c.call("loadList", {"name": "liveradio", "languages": ["日本語"]})
        station = wait_model(c, "list:liveradio", lambda m: len(m["rows"]) == 1)["rows"][0]
        assert station["subtitle"] == "Seoul" and station["detail"] == "93.1"
        c.call("radioCategoryOpen", {"key": category["key"]})
        c.wait_prop(lambda p: p.get("radioCategory", {}).get("name") == "News")
        assert c.props["radioCategory"]["stationsTitle"] == "News stations"
        assert len(wait_model(c, "list:radiocategorystations", lambda m: m["rows"])["rows"]) == 3 and len(c.models["list:liveradio"]["rows"]) == 1

        c.call("radioStationOpen", {"key": station["key"]})
        c.wait_prop(lambda p: p.get("radioStation", {}).get("name"))
        s = c.props["radioStation"]
        assert s["frequencyBand"] == "93.1 FM" and not s["adFree"] and s["keywords"] == ["harbor", "talk"] and [x["title"] for x in s["categories"]] == ["News", "Jazz"]
        gone, live, other = s["streams"]
        assert gone["unavailableText"] and live["default"] and other["label"] == "Make default"
        c.call("radioStreamDefault", {"oid": other["oid"]})
        c.wait_prop(lambda p: [x["default"] for x in p["radioStation"]["streams"]] == [False, False, True])
        c.call("radioStreamPlay", {"oid": live["oid"]})
        zone = lambda p: p["zones"][0] if p["zones"] else {}
        c.wait_prop(lambda p: zone(p).get("state") == "playing" and zone(p)["nowPlaying"].get("artist") == "Vera Penrose - Tide Table", 20)
        z = zone(c.props)
        assert z["nowPlaying"]["title"] == "Harbor FM 3" and z["nowPlaying"]["length"] == 0 and not z["canSeek"] and z["canPause"], z
        c.call("playpause")
        c.wait_prop(lambda p: zone(p)["state"] == "paused")
        before = e.mock.requests().count('"GET /radio/live HTTP')
        c.call("playpause")
        c.wait_prop(lambda p: zone(p)["state"] == "playing", 20)
        e.mock.wait_log(lambda log: log.count('"GET /radio/live HTTP') == before + 1)   # live: joined anew
        assert '"playHistory"' not in e.mock.requests()
        c.call("radioStationOpen", {"key": "34:0:gone"})
        c.wait_prop(lambda p: p.get("radioStation", {}).get("failed"))
        assert c.props["radioStation"]["error"] == {"title": "Station no longer exists"}


def test_languages():
    """Artist languages and editorial sources, picked in Settings: what is on screen changes with them, without a restart."""
    with Env(ARCD, mock_args=("--ui",), speed=1) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        wait_model(c, "artists", lambda m: m["count"] > 3)
        # An artist with a biography, open; an album of theirs playing.
        for row in fetch(c, "artists", 0, 20):
            c.call("openArtist", {"key": row["key"]})
            c.wait_prop(lambda p: p["artist"].get("key") == row["key"] and p["artist"].get("status") == "Loaded", 20)
            if c.props["artist"]["bioSources"]:
                break
        name = c.props["artist"]["name"]
        album = next(r for r in fetch(c, "albums", 0, 40) if r["key"].startswith("47:"))
        c.call("nowPlayingDetails", {"on": True})
        c.call("playAlbum", {"key": album["key"], "how": "now"})
        c.wait_prop(lambda p: p["nowPlayingInfo"].get("albumKey") == album["key"] and p.get("nowPlayingArtist", {}).get("bioSources"), 30)
        assert "[ja]" not in json.dumps([c.props["artist"], c.props["nowPlayingArtist"]])

        asked = lambda: e.mock.requests().count("POST /mobile/1/api/pages/home HTTP")
        homes = asked()
        langs = [dict(l, enabled=l["tag"] in ("ja", "en")) for l in c.props["nameLanguages"]]
        langs.sort(key=lambda l: l["tag"] != "ja")
        assert langs[0]["tag"] == "ja", langs
        c.call("setSetting", {"key": "nameLanguages", "value": langs})
        c.wait_prop(lambda p: p["artist"].get("name") == name + " [ja]" and p["artist"].get("status") == "Loaded", 20)
        c.wait_prop(lambda p: p["nowPlayingArtist"].get("name", "").endswith(" [ja]"), 20)
        c.wait_prop(lambda p: "[ja]" in json.dumps(p["nowPlayingInfo"]), 20)   # the queue's own names
        # The library's lists come one after the other, so this one resets a moment later.
        import time
        until = time.monotonic() + 15
        while not all(r["name"].endswith(" [ja]") for r in fetch(c, "artists", 0, 5)):
            assert time.monotonic() < until, fetch(c, "artists", 0, 5)[0]
            c._read(until - time.monotonic())
        assert asked() == homes + 1

        # The text sources alone.
        have = [dict(s, enabled=s["source"].lower() in ("wikipedia:ja", "rovi-artists:en")) for s in c.props["editorialList"]]
        if not any(s["source"].lower() == "wikipedia:ja" for s in have):
            have.append({"name": "Wikipedia (Japanese)", "source": "Wikipedia:ja", "enabled": True})
        have.sort(key=lambda s: s["source"].lower() != "wikipedia:ja")
        c.call("setSetting", {"key": "editorialList", "value": have})
        first = lambda a: (a.get("bioSources") or [{}])[0].get("text")
        c.wait_prop(lambda p: first(p["artist"]) == "From wikipedia:ja", 20)
        c.wait_prop(lambda p: first(p["nowPlayingArtist"]) == "From wikipedia:ja", 20)
        # The same choice again asks for nothing.
        homes = asked()
        c.call("setSetting", {"key": "editorialList", "value": have})
        c.call("clearTrackSheet")
        assert asked() == homes


def test_album_artist_names():
    """An album's artist line has the names its artists have everywhere else: the Core writes it in the first language, but
    an artist's native name wins wherever that language is in the list."""
    with Env(ARCD, mock_args=("--ui",), speed=1) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        wait_model(c, "albums", lambda m: m["count"] > 3)
        lookups = lambda: e.mock.requests().count("POST /mobile/1/api/metadata HTTP")
        before = {r["key"]: r["artist"] for r in fetch(c, "albums", 0, 40)}
        assert before and "[ja]" not in json.dumps(before)
        langs = [dict(l, enabled=l["tag"] in ("en", "ja")) for l in c.props["nameLanguages"]]
        langs.sort(key=lambda l: ["en", "ja"].index(l["tag"]) if l["enabled"] else 9)
        c.call("setSetting", {"key": "nameLanguages", "value": langs})
        import time
        until = time.monotonic() + 15
        while True:
            after = {r["key"]: r["artist"] for r in fetch(c, "albums", 0, 40)}
            changed = [k for k in after if after[k] != before.get(k)]
            if changed:
                break
            assert time.monotonic() < until, after
            c._read(until - time.monotonic())
        assert all(after[k].replace(" [ja]", "") == before[k] for k in changed), [(before[k], after[k]) for k in changed]
        # The album's own page, its line with links.
        key = next(k for k in changed)
        c.call("openAlbum", {"key": key})
        c.wait_prop(lambda p: p["album"].get("key") == key and p["album"].get("status", "Loaded") == "Loaded" and p["album"].get("artists"), 20)
        assert c.props["album"]["artist"] == after[key], (c.props["album"]["artist"], after[key])
        # The names are known now: the page again asks for no artist.
        n = lookups()
        c.call("openAlbum", {"key": key})
        c.call("clearTrackSheet")
        assert lookups() <= n + 1, (n, lookups())


def test_home():
    """Home: every part of the Core's page under loomd's names, recents from /sync, and the stats with another period."""
    with Env(ARCD, mock_args=("--ui",), speed=1) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        # nobody asked: it comes by itself once the Core answers, as loomd's does
        c.wait_prop(lambda p: p["home"].get("newAlbums") and p["home"].get("recentAdded") and len(p["home"].get("stats", {})) == 4)
        h = c.props["home"]
        page = {f["type"][len("page.home."):]: f["value"] for f in json.load(open(os.path.join(FIX, "page-home.json"))) if f["type"].startswith("page.home.")}
        assert h["greeting"].startswith("Hi, ") and all(h["stats"][k] >= 0 for k in ("albums", "artists", "tracks", "composers")) and h["stats"]["albums"] > 0, h["stats"]
        boxes = page["daily_picks"]["boxes"]
        assert len(h["dailyPicksBoxes"]) == len(boxes) and [len(b["albums"]) for b in h["dailyPicksBoxes"]] == [len(b["albums"]) for b in boxes]
        assert all(b["seed"]["title"] and b["displayAlbums"][0]["title"] for b in h["dailyPicksBoxes"])
        assert len(h["newAlbums"]) == 30 and h["newAlbums"][0]["review"] and h["newSingles"] and all(a["type"] in (1, 5) for a in h["newSingles"])
        assert h["mixes"][0]["title"] == page["your_daily_mixes"]["mixes"][0]["artistMixDescription"]["artistName"] + " Mix"
        assert h["mixes"][0]["subtitle"].startswith("Featuring ") and h["mixes"][0]["image"]
        assert len(h["roonPlaylists"]) == 20 and h["roonPlaylists"][0]["subtitle"] == "by Roon"
        assert h["listening"]["total"] == page["recent_listening"]["totalMinutesPlayed"] and sum(len(w["days"]) for w in h["listening"]["weeks"]) == 26
        s = h["stats7"]
        assert s["period"] == "week" and len(s["artists"]) == 4 and s["artists"][0]["minutes"] == s["maxArtist"] and s["genresDonut"], s
        assert len(h["recentArtists"]) == 20 and h["radio"]["tab"] == "Local" and h["stations"][0]["kind"] == "station"
        covered, together = h["featured"]
        assert covered["label"] == "Performing the music of" and len(covered["tracks"]) == len(page["performing_the_music_of"]["tracks"]) == len(covered["trackRows"])
        assert covered["people"][0]["subtitle"] and " and " in together["title"] and len(together["people"]) == 2
        played, added = h["recents"]["played"], h["recents"]["added"]
        assert played and played == sorted(played, key=lambda r: r["time"], reverse=True) and all(r["title"] and r["when"].startswith("Played ") for r in played)
        assert added and all(r["kind"] == "album" and r["recentType"] == "add_to_library" for r in added) and added[0]["when"] == "Added yesterday"

        homes = lambda: e.mock.requests().count('"POST /mobile/1/api/pages/home HTTP')
        asked = homes()
        c.call("homeStatsMore", {"kind": "albums"})   # the card's own period: already here
        c.wait_prop(lambda p: p["homeStatsMore"].get("rows"))
        assert homes() == asked and len(c.props["homeStatsMore"]["rows"]) == len(page["what_youve_been_listening_to"]["topAlbums"])
        c.call("homeStatsMore", {"kind": "genres", "period": "year"})
        c.wait_prop(lambda p: p["homeStatsMore"].get("rows") and p["homeStatsMore"]["kind"] == "genres")
        assert homes() == asked + 1 and c.props["home"]["stats7"]["period"] == "week"
        c.call("homeStatsMoreClear")
        c.wait_prop(lambda p: p["homeStatsMore"] == {})


def test_shelves():
    """TIDAL, Qobuz and nugs shelves by loomd's method names, the services signed in, and a shelf ARC has no list for."""
    with Env(ARCD, mock_args=("--ui",), speed=1) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["services"] == [{"id": "tidal", "name": "TIDAL"}])

        def shelf(service, method, **args):
            key = args.pop("key", f"{service}/{method}")
            c.call("shelf", {"service": service, "method": method, "key": key, **args})
            return wait_model(c, "shelf:" + key, lambda m: m["rows"] and not m["loading"])["rows"]

        albums = shelf("tidal", "GetTopAlbums")
        assert len(albums) == 18 and albums[0]["kind"] == "album" and albums[0]["tidal"] and albums[0]["title"] and c.models["shelf:tidal/GetTopAlbums"]["total"] == 18
        track = shelf("tidal", "GetTopTracks")[0]
        assert track["title"] and track["album"] and re.fullmatch(r"\d+:\d\d", track["length"]) and track["artistKey"]
        playlist = shelf("tidal", "GetPopularPlaylists")[0]
        assert playlist["artist"].endswith(" tracks") and playlist["image"].startswith("https://") and playlist["tidal"]
        mix = shelf("tidal", "GetDailyMixes")[0]
        assert mix["title"] == "My Mix 1" and mix["subtitle"].endswith(", and more") and mix["kind"] == "mix"
        genre = shelf("tidal", "GetGenres")[0]
        assert genre["kind"] == "genre" and genre["path"] == "Blues" and genre["image"]
        assert shelf("tidal", "GetGenreAlbums", kind="genre", name=genre["name"], path=genre["path"], key="tidal/genre/Blues/albums")[0]["kind"] == "album"
        mood = shelf("tidal", "GetMoods")[0]
        assert mood["kind"] == "mood" and shelf("tidal", "GetMoodPlaylists", kind="mood", name=mood["name"], path=mood["path"], key="mood")[0]["kind"] == "playlist"

        assert len(shelf("qobuz", "GetTopAlbums")) == 5 and len(shelf("qobuz", "GetTopAlbums", path="80,112", key="filtered")) == 2
        assert [g["key"] for g in shelf("qobuz", "GetGenres")] == ["80", "112"]
        landings = lambda: e.mock.requests().count('"POST /mobile/1/api/pages/landing-page/nugs HTTP')
        for method in ("GetAllArtists", "GetRecentReleases", "GetAllPerformanceYears"):   # a page's shelves: one request
            c.call("shelf", {"service": "nugs", "method": method, "key": "nugs/" + method})
        artists = wait_model(c, "shelf:nugs/GetAllArtists", lambda m: m["rows"])["rows"]
        assert landings() == 1 and [a["showsText"] for a in artists] == ["1 show", "2 shows", "3 shows"] and artists[2]["name"] == "Tour Act 2"
        assert len(wait_model(c, "shelf:nugs/GetRecentReleases", lambda m: m["rows"])["rows"]) == 4
        assert wait_model(c, "shelf:nugs/GetAllPerformanceYears", lambda m: m["rows"])["rows"][0]["years"] == [1994, 1997]
        c.call("shelf", {"service": "nugs", "method": "GetNothing", "key": "song"})
        c.wait_prop(lambda p: p.get("modelStatus", {}).get("shelf:song"))
        assert list(c.props["modelStatus"]) == ["shelf:song"], c.props["modelStatus"]   # a list nobody opened hasn't failed
        assert c.props["modelStatus"]["shelf:song"]["status"] == "NotSupported"


def test_play():
    """The play buttons: an album, its tracks and discs, playlists, compositions, tags, folders, selections and radio seeds."""
    with Env(ARCD, mock_args=("--ui",), speed=1) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"] and p["tagsView"].get("ready"))
        frag = lambda page, kind: next(f for f in json.load(open(os.path.join(ROOT, f"tests/arc/fixtures/page-{page}.json"))) if f["type"] == kind)

        def queue(check):
            """The queue's track ids once `check` holds for them."""
            got = lambda: [r.get("trackId") for r in e.c.models.get("queue", {}).get("rows", [])]
            try:
                e.c.wait_prop(lambda p: check(got()), 10)
            except TimeoutError:
                raise AssertionError(f"queue: {got()}")
            return got()
        radio = lambda: re.findall(r'RADIO /radio/session/new .*?"type": "(\w+)"', e.mock.requests())

        key = frag("album", "object.album")["value"]["albumId"]
        c.call("openAlbum", {"key": key})
        c.wait_prop(lambda p: p["album"].get("tracks") and not p["album"].get("loading"))
        tracks = [t["oid"] for t in c.props["album"]["tracks"]]
        assert len(tracks) > 3
        c.call("playAlbumTrack", {"index": 2, "how": "now"})
        queue(lambda q: q == [tracks[2]])
        c.call("playAlbumTrack", {"index": 1, "how": "queueFromHere"})
        queue(lambda q: q == [tracks[2]] + tracks[1:])
        c.call("playAlbumTrack", {"index": 1, "how": "nowFromHere"})
        queue(lambda q: q == tracks)
        c.wait_prop(lambda p: p["nowPlayingInfo"].get("oid") == tracks[1])
        c.call("playAlbumTrack", {"index": 2, "how": "now"})
        queue(lambda q: q == [tracks[2]])
        c.call("itemMenu", {"kind": "track", "oid": tracks[1], "hint": {"context": "albumTrack"}})
        c.call("itemAction", {"kind": "track", "oid": tracks[1], "action": "nowFromHere"})   # the menu's own "Play from here"
        queue(lambda q: q == tracks)
        c.wait_prop(lambda p: p["nowPlayingInfo"].get("oid") == tracks[1])
        c.call("playAlbumDisc", {"disc": 1, "how": "now"})
        queue(lambda q: q and set(q) <= set(tracks))
        c.call("playAlbum", {"key": key, "how": "shuffle"})
        c.wait_prop(lambda p: p["zones"][0]["shuffle"])
        c.call("shuffle", {"on": False})

        work = frag("composition", "page.composition.info")["value"]["compositionId"]
        c.call("openWork", {"key": work})
        c.wait_prop(lambda p: p["work"].get("rows") and not p["work"]["loading"])
        row = c.props["work"]["rows"][1]
        c.call("playRecording", {"index": row["index"], "how": "now"})
        queue(lambda q: q == row["oids"])
        c.call("playWork", {"how": "now"})
        queue(lambda q: q == c.props["work"]["rows"][0]["oids"])

        tag = e.c.call("addToTag", {"objectType": "album", "objectId": key, "newName": "Road trip"})["tagId"]
        wait_model(c, "list:tags", lambda m: m["rows"])
        e.c.call("addToTag", {"objectType": "track", "objectId": row["oids"][0], "tagId": tag})
        wait_model(c, "list:tags", lambda m: m["rows"] and m["rows"][0]["trailing"] == "2 items")
        c.call("openTag", {"id": tag})
        c.call("playTag", {"how": "shuffle"})
        queue(lambda q: len(q) == len(set(q)) and row["oids"][0] in q and len(q) > 3)
        c.call("shuffle", {"on": False})
        c.call("playSelection", {"kind": "track", "oids": [tracks[0], tracks[2]], "how": "now"})
        queue(lambda q: q == [tracks[0], tracks[2]])
        c.call("playSelection", {"kind": "album", "oids": [key, key], "how": "next"})
        queue(lambda q: len(q) > 4 and q[0] == tracks[0] and q[-1] == tracks[2])

        c.call("loadList", {"name": "folders"})
        root = wait_model(c, "list:folderRoots", lambda m: m["rows"])["rows"][0]
        assert "Open a folder first" in refused(c, "playFolder", {"how": "now"})
        c.call("openFolder", {"location": root["location"], "path": "Some Artist/Some Album"})
        c.call("playFolder", {"how": "now"})
        folder = queue(lambda q: q and q[0] != tracks[0])
        c.call("playFolder", {"how": "queue"})
        queue(lambda q: q == folder * 2)

        c.call("playAlbumTrack", {"index": 0, "how": "radio"})
        c.call("playSelection", {"kind": "artist", "oids": ["47:9:1"], "how": "now"})
        c.call("playSelection", {"kind": "artist", "oids": ["47:9:1"], "how": "radio"})
        c.call("playGenre", {"name": "Jazz", "how": "shuffle"})
        assert radio()[-4:] == ["trackRadio", "playArtist", "artistRadio", "genreRadio"], radio()
        assert "one item only" in refused(c, "playSelection", {"kind": "artist", "oids": ["47:9:1", "47:9:2"], "how": "now"})
        assert any("one item only" in ev.get("text", "") for ev in c.events), "a refused play is told to the user"


def menu(c, kind, oid=None, hint=None, **more):
    """The menu of one object, and its entries' ids."""
    if oid:
        more["oid"] = oid
    before = c.props.get("trackMenu", {})
    c.props["trackMenu"] = {}   # the daemon sends it again even when it is the same
    c.call("itemMenu", {"kind": kind, "hint": hint or {}, **more})
    c.wait_prop(lambda p: p["trackMenu"].get("menu"))
    m = c.props["trackMenu"]
    return m, [x["id"] for x in m["menu"]["entries"]]


def test_play_shows_loading():
    """From the tap to the first sound the zone says it is loading, also while the Core is still asked for the tracks."""
    with Env(ARCD, mock_args=("--ui",), speed=1) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        album = next(f["value"]["albumId"] for f in json.load(open(os.path.join(ROOT, "tests/arc/fixtures/page-album.json"))) if f["type"] == "object.album")
        state = lambda p: p["zones"][0]["state"]
        assert state(c.props) == "stopped", c.props["zones"]
        e.mock.hook("hold-tracks")
        c.start("activateRow", {"kind": "album", "oid": album})
        c.wait_prop(lambda p: state(p) == "loading", 5)
        assert not c.props["zones"][0]["nowPlaying"], c.props["zones"]   # still waiting for the Core
        e.mock.hook("release-tracks")
        c.wait_prop(lambda p: state(p) == "playing" and p["zones"][0]["nowPlaying"], 20)
        # One that can't be played stops saying so.
        c.start("playpause")
        c.wait_prop(lambda p: state(p) == "paused", 5)
        c.start("activateRow", {"kind": "album", "oid": "2:9:404404"})
        c.wait_event(lambda x: x.get("event") == "message", 10)
        c.wait_prop(lambda p: state(p) == "paused", 5)


def test_menus():
    """The item menus and the selection bar: Roon's entries, without what ARC can't do."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        frags = json.load(open(os.path.join(FIX, "page-album.json")))
        obj = lambda t: next(f["value"] for f in frags if f["type"] == "object." + t)
        album, track = obj("album"), obj("track")
        tiles = lambda m: {q["id"]: q["enabled"] for q in m["menu"]["quick"]}

        m, ids_ = menu(c, "album", album["albumId"], {"context": "grid"})
        assert ids_ == ["addTag", "share", "goFolder", "ban", "arcDownload"], ids_
        assert c.props["album"].get("downloadable") is None   # not open yet
        assert m["menu"]["entries"][-1]["call"] == {"method": "arc:download", "args": {"objectType": "album", "objectId": album["albumId"]}}
        assert m["title"] == m["menu"]["header"]["title"] == album["title"] and m["menu"]["header"]["heart"] == "favorite" and m["local"]
        assert tiles(m) == {"library": False, "playlist": True, "listenLater": True}
        assert [p["how"] for p in m["menu"]["play"]][0] == "now" and "radio" in [p["how"] for p in m["menu"]["play"]]
        again, _ = menu(c, "album", album["albumId"], {"context": "grid"})
        assert again == m

        m, ids_ = menu(c, "track", track["trackId"], {"context": "history"})
        assert ids_[:3] == ["addTag", "lyrics", "goAlbum"] and "goArtist" in ids_ and ids_[-1] == "ban" and not {"export", "edit", "fileInfo"} & set(ids_), ids_
        assert m["albumKey"] == track["album"]["albumId"] and m["workKey"] == track["composition"]["compositionId"] and m["hasLyrics"]
        go = next(x for x in m["menu"]["entries"] if x["id"] == "goArtist")
        assert go["open"]["page"] == "artist" and go["open"]["key"] == go["open"]["oid"]
        m, ids_ = menu(c, "track", track["trackId"], {"context": "albumTrack"})
        assert "credits" in ids_ and "goWork" in ids_ and "goAlbum" not in ids_ and m["menu"]["header"]["heart"] == ""
        assert any(p["how"].endswith("FromHere") for p in m["menu"]["play"]), m["menu"]["play"]

        artist = track["credits"][0]["artist"]["artistId"]
        m, ids_ = menu(c, "artist", artist, {"context": "artistPage"})
        assert ids_ == ["addTag", "ban"] and m["round"] and tiles(m) == {"library": False, "playlist": False, "listenLater": True}
        assert {p["how"] for p in m["menu"]["play"]} <= {"now", "radio"}
        m, ids_ = menu(c, "work", track["composition"]["compositionId"], {"context": "grid"})
        assert m["title"] and ids_[0] == "addTag" and ids_[-1] == "ban"

        c.call("openAlbum", {"key": album["albumId"]})
        c.wait_prop(lambda p: p["album"].get("tracks") and not p["album"].get("loading"))
        assert menu(c, "album", hint={"context": "albumPage"})[0]["oid"] == album["albumId"]   # no oid: the open page's
        assert c.props["album"]["downloadable"] is True

        c.wait_prop(lambda p: len(p["playlistRows"]) == 3)
        rows = {r["title"]: r for r in c.props["playlistRows"]}
        m, ids_ = menu(c, "playlist", rows["Songs for walking"]["oid"])
        assert ids_ == ["addTag", "edit", "move", "copy", "deletePlaylist", "arcDownload"] and m["editable"] and m["subtitle"] == "14 tracks", ids_
        c.call("loadHome")
        c.wait_prop(lambda p: p.get("home", {}).get("roonPlaylists"))
        streamed = c.props["home"]["roonPlaylists"][0]   # Roon's own: not synced
        m, ids_ = menu(c, "playlist", streamed["oid"])
        assert ids_ == ["copy"] and m["readOnly"], ids_

        c.call("playAlbum", {"key": album["albumId"], "how": "now"})
        queue = wait_model(c, "queue", lambda m: len(m["rows"]) > 3)["rows"]
        m, ids_ = menu(c, "queue", queue[1]["id"], {"context": "queue"})
        assert "removeQueue" in ids_ and m["trackOid"] == queue[1]["trackOid"] and m["oid"] == queue[1]["id"] and m["menu"]["play"] == []
        m, ids_ = menu(c, "queueAll")
        assert ids_ == ["queuePlaylist", "queueTag"] and m["previous"] == 0 and m["upcoming"] == len(queue) - 1

        assert "loaded any more" in refused(c, "itemMenu", {"kind": "track", "oid": "50:9:1"})
        two = [t["oid"] for t in c.props["album"]["tracks"][:2]]
        c.call("itemMenu", {"kind": "track", "oids": two, "hint": {"context": "tracks"}})
        c.wait_prop(lambda p: p["trackMenu"].get("count") == 2)
        m = c.props["trackMenu"]["menu"]
        assert m["header"]["title"] == "2 tracks" and [x["id"] for x in m["entries"]] == ["addTag", "ban"] and "radio" not in [p["how"] for p in m["play"]]

        c.call("selectionBar", {"surface": "tracks", "kind": "track", "oids": two})
        c.wait_prop(lambda p: p.get("selectionBar", {}).get("count") == 2)
        b = c.props["selectionBar"]
        assert b["countText"] == "2 selected" and b["selectAll"] and b["more"] and b["play"] and "merge" not in b and "edit" not in b
        total = wait_model(c, "albums", lambda m: m["total"] > 0 and not m["loading"])["total"]
        c.call("selectionBar", {"surface": "albums", "kind": "album", "page": "albums", "all": True, "except": [album["albumId"]]})
        c.wait_prop(lambda p: p.get("selectionBar", {}).get("count") == total - 1)
        c.call("selectionBar", {"surface": "playlists", "kind": "playlist", "oids": [rows["Songs for walking"]["oid"]]})
        c.wait_prop(lambda p: "delete" in p.get("selectionBar", {}))
        assert c.props["selectionBar"]["delete"]["confirmText"].startswith('Are you sure you want to delete the playlist "Songs for walking"?')
        c.call("selectionBar", {"surface": "playlists", "kind": "playlist", "oids": [streamed["oid"]]})
        c.wait_prop(lambda p: p.get("selectionBar", {}).get("oids") == [streamed["oid"]])
        assert "delete" not in c.props["selectionBar"]
        c.call("selectionBarClear")
        c.wait_prop(lambda p: p.get("selectionBar", {}) == {})


def test_edits():
    """Hearts, bans, Listen Later, tags, playlists, folders, ratings, links and leaving the library, as /sync mutations."""
    with Env(ARCD, mock_args=("--ui",)) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"] and len(p["playlistRows"]) == 3)
        sent = lambda: [m for line in re.findall(r"^SYNC (\[.*\])$", e.mock.requests(), re.M) for m in json.loads(line)]
        def sync(want):
            """The mutations the mock has got, once the newest of them are the wanted ones."""
            for _ in range(40):
                got = sent()
                if [m["mutationType"] for m in got[-len(want):]] == want:
                    return got
                c.drain(0.1)
            raise AssertionError((want, got[-5:]))
        said = lambda text: any(text in ev.get("text", "") for ev in c.events)

        def told(text):
            import time
            until = time.monotonic() + 10
            while not said(text):
                assert time.monotonic() < until, (text, c.events[-5:])
                c._read(until - time.monotonic())

        frags = json.load(open(os.path.join(FIX, "page-album.json")))
        album = next(f["value"] for f in frags if f["type"] == "object.album")
        key, name = album["albumId"], album["title"]
        c.call("openAlbum", {"key": key})
        c.wait_prop(lambda p: p["album"].get("tracks") and not p["album"].get("loading"))
        tracks = [t["oid"] for t in c.props["album"]["tracks"]]

        # A heart, then a ban: one takes the other away.
        c.call("albumAction", {"action": "favorite"})
        told(f"Added {name} to favourites.")
        c.wait_prop(lambda p: p["album"]["favorite"])
        assert menu(c, "album", key, {"context": "grid"})[0]["menu"]["header"]["heart"] == "unfavorite"
        c.call("itemAction", {"kind": "album", "oid": key, "action": "ban"})
        told(f"Banned {name}.")
        c.wait_prop(lambda p: p["album"]["banned"] and not p["album"]["favorite"])
        sync(["addMarker", "removeMarker", "addMarker"])
        c.call("itemAction", {"kind": "album", "oid": key, "action": "unban"})
        c.call("itemAction", {"kind": "track", "oids": tracks[:3], "action": "favorite"})
        told("Added 3 tracks to favourites.")
        c.call("albumRating", {"oid": key, "stars": 7})
        assert sync(["albumRating"])[-1]["rating"] == 7

        c.call("trackAction", {"oid": tracks[0], "action": "listenLater"})
        wait_model(c, "list:listenlater", lambda m: tracks[0] in [r["oid"] for r in m["rows"]])
        c.call("removeListenLater", {"itemOid": tracks[0], "title": "It"})
        told("Removed It from Listen Later.")
        assert "as played" in refused(c, "listenLaterSetState", {"items": [tracks[0]], "state": "played"})

        c.call("trackAction", {"oid": tracks[0], "action": "credits"})
        c.wait_prop(lambda p: p.get("trackSheet", {}).get("kind") == "credits")
        s = c.props["trackSheet"]
        assert s["albumKey"] == key and s["credits"] and all(x["role"] and x["section"] for x in s["credits"])

        # Tags: the picker ticks what the item has.
        ticks = lambda p: {t["name"]: (t["checked"], t["partial"]) for t in p["tags"]}
        c.call("loadTagsFor", {"kind": "track", "oids": tracks[:2]})
        c.call("createTag", {"name": "Rain", "forAlbum": True})
        c.wait_prop(lambda p: ticks(p) == {"Rain": (True, False)})
        rain = c.props["tags"][0]["oid"]
        assert "already a tag" in refused(c, "createTag", {"name": "rain"})
        c.call("loadTagsFor", {"kind": "track", "oid": tracks[1]})
        c.call("tagTarget", {"tag": rain, "on": False})
        c.call("tagTarget", {"tag": rain, "on": True})    # both before the Core has answered: neither undoes the other
        c.call("tagTarget", {"tag": rain, "on": False})
        c.wait_prop(lambda p: ticks(p) == {"Rain": (False, False)})
        c.call("loadTagsFor", {"kind": "track", "oids": tracks[:2]})
        c.wait_prop(lambda p: ticks(p) == {"Rain": (False, True)})
        assert "can't tag" in refused(c, "loadTagsFor", {"kind": "mix", "oid": "4:0:x"})
        c.call("renameTag", {"oid": rain, "name": "Rainy"})
        c.wait_prop(lambda p: [t["name"] for t in p["tags"]] == ["Rainy"])
        assert "open the tags again" in refused(c, "deleteTag", {"oid": "53:1:gone"})
        c.call("deleteTags", {"oids": [rain]})
        c.wait_prop(lambda p: p["tags"] == [])

        # Playlists. Two adds before the Core answers: both are in the last one's list.
        row = lambda title: next((r for r in c.props["playlistRows"] if r["title"] == title), None)
        c.call("itemAction", {"kind": "album", "oid": key, "action": "newPlaylist", "args": {"name": "New one"}})
        c.wait_prop(lambda p: row("New one"))
        new = row("New one")["oid"]
        c.call("openPlaylist", {"oid": new})
        items = lambda n: wait_model(c, "list:playlist", lambda m: len(m["rows"]) == n)["rows"]
        assert [r["oid"] for r in items(len(tracks))] == tracks
        for t in tracks[:2]:
            c.send({"cmd": "call", "id": 900 + tracks.index(t), "method": "itemAction", "args": {"kind": "track", "oid": t, "action": "playlist", "args": {"playlist": new}}})
        rows = items(len(tracks) + 2)
        assert {r["oid"] for r in rows[-2:]} == set(tracks[:2])
        c.call("checkPlaylistDuplicates", {"playlist": new, "oids": [tracks[0]]})
        c.wait_prop(lambda p: p.get("playlistDuplicates", {}).get("status") == "ok")
        d = c.props["playlistDuplicates"]
        assert d["duplicates"] == d["total"] == d["source"] == 1 and d["title"] == "Duplicate track found" and [b["action"] for b in d["buttons"]] == ["cancel", "add"]
        c.call("playlistRemoveItems", {"items": [r["key"] for r in rows[-2:]]})
        told("Removed 2 items from the playlist.")
        rows = items(len(tracks))
        c.call("movePlaylistItem", {"item": rows[0]["key"], "on": rows[2]["key"]})
        wait_model(c, "list:playlist", lambda m: [r["oid"] for r in m["rows"]][:3] == [tracks[1], tracks[2], tracks[0]])
        c.call("renamePlaylist", {"oid": new, "name": "Newer"})
        c.wait_prop(lambda p: row("Newer") and p["playlistInfo"]["title"] == "Newer")

        c.call("createPlaylistFolder", {"name": "Box"})
        c.wait_prop(lambda p: any(f["name"] == "Box" for f in p["playlistFolders"]))
        folder = lambda n: next((f for f in c.props["playlistFolders"] if f["name"] == n), None)
        box, road = folder("Box")["id"], folder("Road trips")["id"]
        c.call("playlistFolderMove", {"folder": box, "destination": road})
        c.wait_prop(lambda p: folder("Box")["parentId"] == road)
        assert "into itself" in refused(c, "playlistFolderMove", {"folder": road, "destination": box})
        c.call("renamePlaylistFolder", {"folderId": box, "name": "Boxes"})
        c.wait_prop(lambda p: folder("Boxes") and p.get("callResult", {}).get("ok"))
        c.call("movePlaylist", {"oid": new, "folderId": box})
        c.wait_prop(lambda p: row("Newer")["folderId"] == box)
        c.call("copyPlaylistToFolder", {"oid": new, "name": "Twin", "folder": ""})
        c.wait_prop(lambda p: row("Twin") and row("Twin")["folderId"] == "")
        c.call("deletePlaylists", {"oids": [new, row("Twin")["oid"]]})
        c.wait_prop(lambda p: len(p["playlistRows"]) == 3)

        mix = next(f for f in json.load(open(os.path.join(FIX, "page-home.json"))) if f["type"] == "page.home.your_daily_mixes")["value"]["mixes"][0]
        c.call("loadHome")
        c.wait_prop(lambda p: p.get("home", {}).get("mixes"))
        c.call("saveDailyMix", {"oid": mix["mixId"]})
        c.wait_prop(lambda p: row("Daily Mix: " + mix["artistMixDescription"]["artistName"]))

        c.call("shareLink", {"kind": "track", "oid": tracks[0]})
        c.wait_prop(lambda p: p.get("shareLink", {}).get("url"))
        assert c.props["shareLink"]["url"].startswith("https://roon.app/track/" + tracks[0]) and not c.props["shareLink"]["failed"]
        assert "albums and tracks" in refused(c, "shareLink", {"kind": "artist", "oid": "94:9:1"})
        c.wait_prop(lambda p: p["shareLink"]["failed"])

        # The library: a file is never removed, and nothing is sent for one.
        c.call("previewDelete", {"kind": "album", "oid": key})
        c.wait_prop(lambda p: p.get("deletePreview", {}).get("open"))
        d = c.props["deletePreview"]
        assert d["count"] == 0 and d["counts"]["blocked"] == 1 and not d["items"][0]["selectable"] and d["summary"].startswith("No items selected")
        c.call("setDeleteSelection", {"indexes": [0]})
        c.call("confirmDelete")
        c.wait_prop(lambda p: p.get("deletePreview", {}) == {})
        c.drain(0.5)
        assert not [m for m in sent() if m.get("marker") == "library"]
        c.call("shelf", {"service": "tidal", "method": "GetTopAlbums", "key": "tidal/GetTopAlbums"})
        shelf = wait_model(c, "shelf:tidal/GetTopAlbums", lambda m: m["rows"])["rows"]
        far = next(r for r in shelf if not r.get("inLibrary"))
        c.call("itemAction", {"kind": "album", "oid": far["oid"], "action": "addLibrary"})
        told("Adding " + far["title"] + " to your library.")
        assert sync(["addMarker"])[-1]["marker"] == "library"
        m, _ = menu(c, "album", far["oid"], {"context": "grid"})
        assert m["inLibrary"] and m["menu"]["quick"][0]["label"] == "Remove from library", m["menu"]["quick"]
        c.call("previewDelete", {"kind": "album", "oid": far["oid"]})
        c.wait_prop(lambda p: p.get("deletePreview", {}).get("count") == 1)
        assert c.props["deletePreview"]["summary"] == "1 album will be removed from your library" and c.props["deletePreview"]["items"][0]["source"] == "TIDAL"
        c.call("clearDeletePreview")
        c.call("confirmDelete")
        c.drain(0.5)
        assert sent()[-1]["mutationType"] == "addMarker", "a closed dialog removes nothing"
        c.call("previewDelete", {"kind": "album", "oid": far["oid"]})
        c.call("confirmDelete")
        told("Removed 1 item from your library.")
        assert sync(["removeMarker"])[-1]["objectId"] == far["oid"]

        c.call("playAlbum", {"key": key, "how": "now"})
        queue = wait_model(c, "queue", lambda m: len(m["rows"]) == len(tracks))["rows"]
        c.call("itemAction", {"kind": "queue", "oid": queue[3]["id"], "action": "playNow"})
        wait_model(c, "queue", lambda m: [r["trackOid"] for r in m["rows"]][:3] == [tracks[0], tracks[3], tracks[1]] and m["rows"][1]["current"])


def test_search():
    """Search: results with the library half marked, instant results, recents, nugs' lists, and a search offline."""
    with Env(ARCD, mock_args=("--ui",), speed=1) as e:
        c = loom(e)
        e.login()
        c.wait_prop(lambda p: p["profileId"])
        frags = json.load(open(os.path.join(FIX, "page-album.json")))
        album = next(f["value"] for f in frags if f["type"] == "object.album")
        name = album["title"]
        c.call("search", {"terms": "  " + name.lower() + " "})
        c.wait_prop(lambda p: p.get("searchView", {}).get("state") == "done")
        v = c.props["searchView"]
        assert v["terms"] == name.lower() and v["isClassical"] is False
        hit = next(r for r in v["albums"] if r["key"] == album["albumId"])
        assert hit["kind"] == "album" and hit["title"] == name and hit["subtitle"] == hit["artist"] and hit["sources"] == ["library"] and hit["lib"], hit
        assert v["top"]["label"] == {"artist": "Artist", "album": "Album", "track": "Track"}[v["top"]["kind"]] and v["libTop"] == {}
        assert v["tracks"] and all(r["kind"] == "track" and isinstance(r["lib"], bool) for r in v["tracks"])
        assert sum(r["lib"] for r in v["tracks"]) == min(3, len(v["tracks"])), "the Core says which are in the library"

        artist = album["mainArtists"][0]["name"] if album.get("mainArtists") else "Mina"
        c.call("search", {"terms": artist[:4]})
        c.call("search", {"terms": "a"})      # only the newest is shown
        c.wait_prop(lambda p: p["searchView"].get("state") == "done")
        v = c.props["searchView"]
        assert v["terms"] == "a" and v["artists"] and v["composers"] and all(r["kind"] == "composer" and r["title"] for r in v["composers"])
        assert all(r["kind"] == "work" for r in v["works"]) and all(g["kind"] == "genre" and g["key"] for g in v["genres"])
        c.call("search", {"terms": ""})
        c.wait_prop(lambda p: p["searchView"] == {})
        c.send({"cmd": "search", "id": "q", "query": "a"})
        r = c.wait_event(lambda ev: ev.get("event") == "searchResult", 10)
        assert r["id"] == "q" and r["results"]["artists"]

        c.call("searchSuggest", {"terms": "a"})
        c.wait_prop(lambda p: p.get("searchSuggest", {}).get("state") == "Complete")
        s = c.props["searchSuggest"]
        assert s["terms"] == "a" and not s["loading"] and 0 < len(s["rows"]) <= 10 and {r["suggestKind"] for r in s["rows"]} <= {"artist", "album", "track", "work"}
        c.call("searchSuggestClear")
        c.wait_prop(lambda p: p["searchSuggest"] == {})

        c.call("clearRecentSearches")
        c.wait_prop(lambda p: p["recentSearches"] == [])
        c.call("addRecentSearch", {"kind": "query", "title": " rain "})
        c.call("addRecentSearch", dict(hit))
        c.wait_prop(lambda p: len(p["recentSearches"]) == 2)
        top, text = c.props["recentSearches"]
        assert text["kind"] == "query" and text["title"] == "rain"
        assert top["kind"] == "album" and top["oid"] == album["albumId"] and top["label"] == "Album" and top["title"] == name
        c.wait_prop(lambda p: all(not r["id"].startswith("pending:") for r in p["recentSearches"]))
        c.call("removeRecentSearch", {"id": c.props["recentSearches"][0]["id"]})
        c.wait_prop(lambda p: [r["kind"] for r in p["recentSearches"]] == ["query"])

        def nugs(key, method, **args):
            c.call("shelf", {"service": "nugs", "method": method, "key": key, **args})
            return wait_model(c, "shelf:" + key, lambda m: m["rows"] and not m["loading"])["rows"]
        assert nugs("venue", "GetReleasesByVenues", venues=[7])[0]["kind"] == "album"
        assert nugs("song", "GetSongReleases", song="Rain / Snow")[0]["kind"] == "album"
        assert nugs("year", "GetArtistsByYear", year=1994)[0]["showsText"] == "2 shows"
        assert "/shows/song/Rain%20%2F%20Snow" in e.mock.requests()

        e.c.call("setOfflineMode", {"on": True})
        c.call("search", {"terms": "a"})      # seen before: from the page cache
        c.wait_prop(lambda p: p["searchView"].get("terms") == "a" and p["searchView"]["state"] == "done")
        assert c.props["searchView"]["artists"]
        c.call("search", {"terms": "never searched"})
        c.wait_prop(lambda p: p["searchView"].get("terms") == "never searched" and p["searchView"]["state"] == "done")
        assert c.props["searchView"]["albums"] == [] and c.props["searchView"]["playlists"] == []


def test_open_from_a_bar():
    """The DMS plugin's "Open": `open` with what the plugin knows; a frontend lands on that album, artist or search."""
    with Env(ARCD, mock_args=("--ui",), speed=1) as e:
        ui = Client(e.arcd.socket, loom=True, role="ui")
        bar = Client(e.arcd.socket, loom=True, role="bridge")
        e.login()
        bar.wait_prop(lambda p: p["profileId"])
        wait_model(bar, "artists", lambda m: m["count"] > 3)

        def opened(**what):
            """Sent as the plugin's bridge sends it; back comes what the frontend is told."""
            bar.send({"cmd": "open", "raise": True, **what})
            req = ui.wait_event(lambda ev: ev.get("event") == "open")["req"]
            assert {k: v for k, v in req.items() if k not in ("cmd", "raise")} == what, req
            return req

        # The cover in the bar: the album that plays.
        album = next(r for r in fetch(bar, "albums", 0, 40) if r["key"].startswith("47:"))
        bar.call("playAlbum", {"key": album["key"], "how": "now"})
        bar.wait_prop(lambda p: p["nowPlayingInfo"].get("albumKey"), 30)
        req = opened(album=bar.props["nowPlayingInfo"]["albumKey"])
        ui.call("openAlbum", {"key": req["album"]})
        ui.wait_prop(lambda p: p["album"].get("tracks") and not p["album"].get("loading"))
        assert ui.props["album"]["title"] == album["title"], (ui.props["album"]["title"], album["title"])

        # The launcher: its search results, and the search itself.
        word = "a"
        bar.call("search", {"terms": word})
        bar.wait_prop(lambda p: p["searchView"].get("terms") == word and p["searchView"]["state"] == "done")
        view = bar.props["searchView"]
        assert view["albums"] and view["artists"], {k: len(v) for k, v in view.items() if isinstance(v, list)}
        for kind, name in (("albums", "title"), ("artists", "name")):
            for row in view[kind][:3]:
                one = kind[:-1]
                req = opened(**{one: row["key"]})
                ui.call("openAlbum" if one == "album" else "openArtist", {"key": req[one]})
                ui.wait_prop(lambda p: p[one].get("key") == row["key"] and not p[one].get("loading") and p[one].get(name))
                assert ui.props[one][name] == (row.get("title") or row.get("name")), (ui.props[one][name], row)
        ui.call("search", {"terms": opened(search=word)["search"]})
        ui.wait_prop(lambda p: p["searchView"].get("terms") == word and p["searchView"]["state"] == "done")
        assert opened(page="nowplaying")["page"] == "nowplaying"


if __name__ == "__main__":
    globals()["test_" + sys.argv[2]]()
    print("ok")
