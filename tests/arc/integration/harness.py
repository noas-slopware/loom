"""Test harness: a private mock (tests/arc/mock/mockarc.py) and a private arcd per test.

Everything lives in a temporary directory under <repo>/.tmp: XDG dirs, the IPC socket, the mock's
state, the audio sink file. arcd runs loopback-only (it refuses any other address), without MPRIS
(no session bus) and never opens a browser. Waiting is done with blocking reads and deadlines.
"""
import json, os, select, shutil, signal, socket, subprocess, sys, tempfile, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)   # tests/arc
TMP = os.path.join(ROOT, ".tmp")


def wait_file(path, pred, timeout=20):
    """Waits until pred() holds, woken by inotify on the file's directory (writes, new files), never by polling."""
    import ctypes, ctypes.util
    libc = ctypes.CDLL(ctypes.util.find_library("c"), use_errno=True)
    fd = libc.inotify_init1(os.O_NONBLOCK | os.O_CLOEXEC)
    try:
        # IN_MODIFY | IN_CLOSE_WRITE | IN_CREATE | IN_MOVED_TO on the directory: covers the file appearing too.
        libc.inotify_add_watch(fd, os.path.dirname(path).encode(), 0x2 | 0x8 | 0x100 | 0x80)
        deadline = time.monotonic() + timeout
        while not pred():
            left = deadline - time.monotonic()
            if left <= 0:
                raise TimeoutError("condition on " + path + " not met")
            if select.select([fd], [], [], left)[0]:
                os.read(fd, 65536)
        return True
    finally:
        os.close(fd)


class Mock:
    def __init__(self, workdir, args=()):
        self.state = os.path.join(workdir, "mock")
        os.makedirs(self.state, exist_ok=True)
        self.err = open(os.path.join(workdir, "mock.err"), "w")
        self.proc = subprocess.Popen([sys.executable, "-I", os.path.join(ROOT, "mock", "mockarc.py"), "--state", self.state, *args],
                                     stdout=subprocess.PIPE, stderr=self.err, cwd=ROOT)
        line = self.proc.stdout.readline()
        if not line:
            raise RuntimeError("mock did not start: " + open(os.path.join(workdir, "mock.err")).read())
        self.info = json.loads(line)

    def hook(self, name):
        """One of the mock's /_test/ hooks."""
        import ssl
        import urllib.request
        ctx = ssl._create_unverified_context()
        urllib.request.urlopen(urllib.request.Request(f"https://127.0.0.1:{self.info['port']}/_test/{name}", data=b"", method="POST"), context=ctx).read()

    def requests(self):
        p = os.path.join(self.state, "requests.log")
        return open(p, encoding="utf-8").read() if os.path.exists(p) else ""

    def wait_log(self, pred, timeout=20):
        """Waits until pred(requests log text) holds: woken by inotify on the log (no polling)."""
        return wait_file(os.path.join(self.state, "requests.log"), lambda: pred(self.requests()), timeout) and self.requests()

    def stop(self):
        if self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(5)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()
        self.err.close()


class Arcd:
    def __init__(self, binary, workdir, mock, sink="file", speed=0, extra_env=None, extra_conf="", open_browser=False, apk=None):
        self.binary, self.dir, self.mock = binary, workdir, mock
        self.cfg = os.path.join(workdir, "config")
        self.statehome = os.path.join(workdir, "state")
        self.cache = os.path.join(workdir, "cache")
        self.data = os.path.join(workdir, "data")
        self.runtime = os.path.join(workdir, "run")
        for d in (self.cfg + "/arc", self.statehome, self.cache, self.data, self.runtime):
            os.makedirs(d, exist_ok=True)
        os.chmod(self.runtime, 0o700)
        self.socket = os.path.join(workdir, "arcd.sock")
        self.pcm = os.path.join(workdir, "out.f32")
        base = mock.info["bases"]
        pin = mock.info["coreCertSha256"]
        if sink == "file":
            sinkspec = f"file:{self.pcm}" + (f",speed={speed}" if speed else "")
        else:
            sinkspec = sink
        # apk: no constants file; arcd takes the constants from the mock's stand-in APK (True) or this URL.
        source = f"constants={mock.info['constants']}" if not apk else f"apkUrl={mock.info['apkUrl'] if apk is True else apk}"
        conf = (f"[General]\n{source}\ncorePin={pin}\ncloudPin={pin}\nopenBrowser={'true' if open_browser else 'false'}\nmpris=false\n"
                f"loopbackOnly=true\naudioSink={sinkspec}\n{extra_conf}\n"
                f"[bases]\nsso=https://127.0.0.1:{mock.info['port']}/Roon/account-login\naccount={base['account']}\n"
                f"accounts={base['accounts']}\nauth={base['auth']}\nroonservice={base['roonservice']}\n"
                + (f"opra={base['opra']}\n" if base.get("opra") else ""))
        open(os.path.join(self.cfg, "arc", "arcd.conf"), "w").write(conf)
        env = {k: v for k, v in os.environ.items() if not k.startswith(("XDG_", "DBUS_", "PIPEWIRE_", "ARC_", "WAYLAND", "DISPLAY"))}
        # HOME too: the display settings start from an installed Roon's own files, so a test must not find this machine's
        env.update({"HOME": workdir, "XDG_CONFIG_HOME": self.cfg, "XDG_STATE_HOME": self.statehome, "XDG_CACHE_HOME": self.cache,
                    "XDG_DATA_HOME": self.data, "XDG_RUNTIME_DIR": self.runtime,
                    # never the machine's system bus: no NetworkManager / UPower unless a test brings its own
                    "DBUS_SYSTEM_BUS_ADDRESS": "unix:path=" + os.path.join(workdir, "run", "no-system-bus"), "ARC_DAEMON_SOCKET": self.socket, "ARC_LOOPBACK_ONLY": "1",
                    "ARC_NO_MPRIS": "1", "ARC_ALSA_DEVICES": "", "DBUS_SESSION_BUS_ADDRESS": "unix:path=" + os.path.join(self.runtime, "no-bus"),
                    "PIPEWIRE_RUNTIME_DIR": os.path.join(self.runtime, "no-pipewire"), "LOOM_LOG_LEVEL": "info"})
        if open_browser:
            # arcd runs `xdg-open <url>`: a stub first in PATH records the call (a test never opens a real browser).
            stub = os.path.join(workdir, "stub-bin")
            os.makedirs(stub, exist_ok=True)
            self.opened = os.path.join(workdir, "xdg-open.log")
            script = os.path.join(stub, "xdg-open")
            open(script, "w").write(f"#!/bin/sh\nprintf '%s\\n' \"$*\" >> '{self.opened}'\n")
            os.chmod(script, 0o755)
            env["PATH"] = stub + os.pathsep + env.get("PATH", "")
        if extra_env:
            env.update(extra_env)
        self.env = env
        self.log = open(os.path.join(workdir, "arcd.log"), "w")
        self.proc = subprocess.Popen([binary, "--socket", self.socket], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        self.listening = threading.Event()
        self.lines = []

        def pump():   # copy arcd's log to the file; flag the "listening" line
            for raw in self.proc.stdout:
                line = raw.decode(errors="replace")
                self.lines.append(line)
                self.log.write(line)
                self.log.flush()
                if "listening on" in line:
                    self.listening.set()
            self.listening.set()

        self.pump = threading.Thread(target=pump, daemon=True)
        self.pump.start()
        if not self.listening.wait(10) or self.proc.poll() is not None:
            raise RuntimeError("arcd did not start:\n" + "".join(self.lines))
        self.client = Client(self.socket)

    def logtext(self):
        return "".join(self.lines)

    def callback(self, url):
        return subprocess.run([self.binary, "--callback", url], env=self.env, capture_output=True, text=True, timeout=60)

    def stop(self):
        try:
            self.client.close()
        except Exception:
            pass
        if self.proc.poll() is None:
            self.proc.send_signal(signal.SIGTERM)
            try:
                self.proc.wait(10)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()
        self.pump.join(5)
        self.log.close()
        # A stopped arcd shuts down (saves its queue, says goodbye); it isn't killed by the signal, nor by a crash on the way.
        assert self.proc.returncode == 0, f"arcd ended with {self.proc.returncode}"


class Client:
    """IPC v1 client: hello + snapshot, props kept current, results by id, events queued.

    By default it sees arcd's own API, whose names are "arc:<name>" on the socket: call("login") sends "arc:login", and
    props["session"] is "arc:session". loom=True is a Loom frontend's view: loomd's names as they are, no raw data.
    """

    PREFIX = "arc:"

    def __init__(self, path, loom=False, subscribe="full", role="cli"):
        self.loom = loom
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.connect(path)
        self.buf = b""
        self.props, self.models, self.events = {}, {}, []
        self.next_id = 0
        self.send({"v": 1, "cmd": "hello", "client": "arc-tests", "role": role, "subscribe": subscribe, "raw": not loom})
        self.hello = self.wait_event(lambda e: e.get("event") == "hello", 10)
        if subscribe == "full":
            self.wait_event(lambda e: e.get("event") == "snapshot", 10)

    def close(self):
        self.sock.close()

    def send(self, obj):
        self.sock.sendall((json.dumps(obj) + "\n").encode())

    def _own(self, e):
        """The event with arcd's own names without their prefix, and loomd's left out."""
        def strip(d):
            return {k[len(self.PREFIX):]: v for k, v in d.items() if k.startswith(self.PREFIX)}
        e = dict(e)
        for k in ("props", "models", "changes"):
            if k in e:
                e[k] = strip(e[k])
        if e.get("event") in ("modelReset", "modelMeta", "modelRows"):
            e["id"] = e["id"][len(self.PREFIX):] if e["id"].startswith(self.PREFIX) else None
        return e

    def _apply(self, e):
        ev = e.get("event")
        if ev == "snapshot":
            self.props = dict(e["props"])
            self.models = {k: m if "rows" in m else {**m, "rows": [{}] * m.get("count", 0)} for k, m in dict(e["models"]).items()}
        elif ev == "props":
            self.props.update(e["changes"])
        elif ev == "modelRows" and "rows" in self.models.get(e["id"], {}):   # rows that changed in place
            rows = self.models[e["id"]]["rows"]
            rows[e["start"]:e["start"] + len(e["rows"])] = e["rows"]
        elif ev in ("modelReset", "modelMeta") and e["id"]:
            old = self.models.get(e["id"], {})
            self.models[e["id"]] = e if "rows" in e or e.get("reset") else {**old, **e}
            if "rows" not in e and e.get("reset"):   # a paged model: its rows come with fetchRows
                self.models[e["id"]] = {**e, "rows": [{}] * e.get("count", 0)}

    def _read(self, timeout):
        r, _, _ = select.select([self.sock], [], [], max(0.0, timeout))
        if not r:
            return False
        data = self.sock.recv(1 << 20)
        if not data:
            raise RuntimeError("arcd closed the connection")
        self.buf += data
        while b"\n" in self.buf:
            line, self.buf = self.buf.split(b"\n", 1)
            e = json.loads(line)
            if not self.loom:
                e = self._own(e)
            self._apply(e)
            self.events.append(e)
        return True

    def wait_event(self, pred, timeout=20, consume=True):
        deadline = time.monotonic() + timeout
        while True:
            for i, e in enumerate(self.events):
                if pred(e):
                    if consume:
                        del self.events[: i + 1]
                    return e
            left = deadline - time.monotonic()
            if left <= 0:
                raise TimeoutError("event not seen")
            self._read(left)

    def wait_prop(self, pred, timeout=20):
        deadline = time.monotonic() + timeout
        while not pred(self.props):
            left = deadline - time.monotonic()
            if left <= 0:
                raise TimeoutError("prop condition not met; props: " + json.dumps({k: v for k, v in self.props.items() if k in ("player", "outputs", "nowPlaying", "muse")})[:4000])
            self._read(left)
        return self.props

    def call(self, method, args=None, timeout=30):
        self.next_id += 1
        rid = self.next_id
        self.start(method, args, rid)
        e = self.wait_event(lambda e: e.get("event") == "result" and e.get("id") == rid, timeout, consume=False)
        self.events.remove(e)
        if not e["ok"]:
            raise RuntimeError(f"{method} failed: {e.get('error')}")
        return e.get("result")

    def start(self, method, args=None, rid=None):
        """Sends a call without waiting for its result."""
        self.start_all((method, args, rid))

    def start_all(self, *calls):
        """Several calls in one write: the daemon reads them together."""
        self.sock.sendall("".join(json.dumps({"cmd": "call", "method": method if self.loom else self.PREFIX + method, "args": args or {}, "id": rid}) + "\n"
                                  for method, args, rid in calls).encode())

    def rows(self, model):
        """Every row of a model, also one too big to come inline (fetchRows, 250 at a time as the frontends do)."""
        m = self.models[model]
        if all(m.get("rows", [{}])):   # an empty row was not asked for yet
            return m["rows"]
        out = []
        while len(out) < m["count"]:
            wire = model if self.loom else self.PREFIX + model
            self.send({"cmd": "fetchRows", "id": wire, "start": len(out), "count": 250})
            ev = self.wait_event(lambda e, at=len(out): e.get("event") == "modelRows" and e.get("id") == model and e["start"] == at, 20)
            if self.models[model].get("rows") is not m.get("rows"):   # its order changed between two pages: start over
                return self.rows(model)
            out += ev["rows"]
        return out

    def drain(self, seconds):
        """Read whatever arrives for `seconds` (a bounded wait on the socket, not a sleep loop)."""
        deadline = time.monotonic() + seconds
        while (left := deadline - time.monotonic()) > 0:
            self._read(left)


class Env:
    """A temp dir with a mock and an arcd; use as a context manager."""

    def __init__(self, binary, mock_args=(), **arcd_kw):
        os.makedirs(TMP, exist_ok=True)
        self.tmp = tempfile.mkdtemp(prefix="arcd-test-", dir=TMP)
        self.mock = Mock(self.tmp, args=mock_args)
        try:
            self.arcd = Arcd(binary, self.tmp, self.mock, **arcd_kw)
        except Exception:
            self.mock.stop()
            raise

    def __enter__(self):
        return self

    def __exit__(self, et, ev, tb):
        try:
            self.arcd.stop()
        finally:
            self.mock.stop()
        if et is None and not os.environ.get("ARC_KEEP_TMP"):
            shutil.rmtree(self.tmp, ignore_errors=True)
        else:
            print("kept", self.tmp, file=sys.stderr)
        return False

    @property
    def c(self):
        return self.arcd.client

    def login(self):
        c = self.c
        r = c.call("login")
        assert "challenge=" in r["url"], r
        cb = self.arcd.callback("roonarc://login?code=mock")
        assert cb.returncode == 0, (cb.stdout, cb.stderr)
        c.wait_prop(lambda p: p.get("session", {}).get("state") == "loggedIn")
        c.wait_prop(lambda p: len(p.get("cores") or []) > 0, 30)
        if len(c.props["cores"]) > 1 and not c.props.get("coreId"):
            c.call("selectCore", {"coreId": self.mock.info["coreId"]})   # the UI mock has two Cores
        c.wait_prop(lambda p: p.get("connection", {}).get("state") == "connected" and p.get("profileId"), 30)
        return r


def reference_pcm(path, extra=()):
    """f32le decode of a fixture with ffmpeg (the oracle)."""
    return subprocess.run(["ffmpeg", "-v", "error", "-i", path, *extra, "-f", "f32le", "-"], capture_output=True, check=True).stdout


def fixture(name):
    return os.path.join(ROOT, "fixtures", name)
