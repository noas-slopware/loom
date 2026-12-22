#!/usr/bin/env python3
"""Unit vectors computed with the mock's own code and constants (tests/arc/mock/mockarc.py):

  1. ROONv1 signing: arc-unit's Authorization header must equal what the mock's check_sig accepts.
  2. Multipart: bytes made by the mock's frag_stream (sealed + gzipped parts, closing boundary,
     no terminator) must parse into every fragment, each opening to JSON.

  check_mock_vectors.py <arc-unit binary>
"""
import base64, hashlib, importlib.util, json, os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)   # tests/arc
UNIT = sys.argv[1]
TMP = os.path.join(ROOT, ".tmp")
os.makedirs(TMP, exist_ok=True)


def load_mock(state_dir):
    spec = importlib.util.spec_from_file_location("mockarc", os.path.join(ROOT, "mock", "mockarc.py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    m.S = m.State(state_dir)
    return m


def main():
    failures = 0
    with tempfile.TemporaryDirectory(dir=TMP) as d:
        m = load_mock(os.path.join(d, "mock"))
        consts = os.path.join(d, "mock", "test-constants.json")
        sign_key = bytes.fromhex(m.S.constants["signKey"])
        vectors = [
            ("GET", "", "Fri, 11 Dec 2026 08:31:47 GMT", "/2/arc/discover?refresh=true", b""),
            ("POST", "application/json", "Fri, 11 Dec 2026 08:31:48 GMT", "/2/arc/5f1d2c3b-4a59-4e6f-8a7b-9c0d1e2f3a4b/playbackuri",
             json.dumps({"mobileId": "0123456789abcdef", "trackId": "50:9:1", "quality": "original", "deviceTakeover": "allow"}).encode()),
            ("POST", "application/json", "Fri, 11 Dec 2026 08:31:49 GMT", "/1/auth/arcv2?format=json", "{\"ü\":1}".encode()),
        ]
        for method, ctype, date, path, body in vectors:
            # Exactly the mock's check_sig: five fields joined by \n, sha1 hex of the raw body.
            msg = "\n".join([method, hashlib.sha1(body).hexdigest(), ctype, date, path]).encode()
            want = f"ROONv1 {m.S.key_id}::" + base64.b64encode(m.mac(msg, sign_key)).decode()
            bf = os.path.join(d, "body")
            open(bf, "wb").write(body)
            got = subprocess.run([UNIT, "sign", consts, method, ctype, date, path, bf], capture_output=True, text=True).stdout.strip()
            ok = got == want
            failures += 0 if ok else 1
            print(("ok  " if ok else "FAIL") + f" sign {method} {path}")

        frags = json.load(open(os.path.join(ROOT, "fixtures", "page-album.json")))
        gen = list(m.frag_stream(frags, m.S.cli_rx_pk))
        boundary = gen[-1][1]
        raw = b"".join(gen[:-1])
        mf = os.path.join(d, "multipart.bin")
        open(mf, "wb").write(boundary.encode() + b"\n" + raw)
        r = subprocess.run([UNIT, "multipart", mf, m.S.cli_rx_pk.hex(), m.S.cli_rx_sk.hex()], capture_output=True, text=True)
        want = f"{len(frags)} {sum(1 for f in frags if f.get('value') is not None)}"
        ok = r.returncode == 0 and r.stdout.strip() == want and raw.endswith(b"--") and not raw.endswith(b"0\r\n\r\n")
        failures += 0 if ok else 1
        print(("ok  " if ok else "FAIL") + f" multipart: {r.stdout.strip()} (want {want}) {r.stderr.strip()}")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
