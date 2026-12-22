#!/usr/bin/env python3
"""arcd as a Loom frontend sees it: loomd's IPC (docs/arc-ipc.md) against the mock.

  test_loom.py <arcd binary> <test name>
"""
import json, os, re, subprocess, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from harness import Client, Env  # noqa: E402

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
    """arcd's own names of docs/arc-ipc.md: {name: state}."""
    text = open(os.path.join(ROOT, "docs", "arc-ipc.md")).read()
    section = re.search(r"^### [^\n]*\(" + kind + r"\)\n(.*?)(?=^#|\Z)", text, re.M | re.S)[1]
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
        assert own <= public and {"session", "offline", "muse"} <= own, own ^ public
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


if __name__ == "__main__":
    globals()["test_" + sys.argv[2]]()
    print("ok")
