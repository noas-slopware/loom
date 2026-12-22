"""A stand-in for Roon's public ARC APK (docs/arc-protocol.md section 14), served by mockarc.py at /builds/RoonARC.apk
and /builds/earlyaccess/RoonARC.apk with HTTP Range support (suffix ranges included) and an ETag.

Its lib/arm64-v8a/libapp.so carries the mock's own test constants as standalone lowercase hex literals among filler,
like the real snapshot: two distinct 32-char runs (keyId and one decoy) and exactly four 64-char runs. The order is
not the real APK's (signKey is not third), so a client that trusts position instead of trying by use fails here.
Hex runs that touch more hex (longer runs) are planted too: they must not be taken as candidates.
"""
import hashlib, io, os, random, re, zipfile


def build(constants, path):
    rnd = random.Random(1873)
    filler = lambda n: bytes(rnd.choice(b"ghijklmnopqrstuvwxyzGHIJKLMNOPQRSTUVWXYZ_.:/ \x00\x01\x81") for _ in range(n))
    decoy32 = hashlib.md5(b"arc mock decoy").hexdigest()
    # Distinct 64-char order here: signKey, serverKeypairA, entitlementKey, serverKeypairB (the real APK has signKey
    # third); distinct 32-char order: keyId, decoy (the real APK has keyId last). Position guesses fail on both.
    lits = [constants["signKey"], constants["keyId"], decoy32, constants["serverKeypairA"],
            constants["entitlementKey"], constants["serverKeypairB"], constants["keyId"]]   # keyId twice: duplicates collapse
    blob = io.BytesIO()
    blob.write(b"\x7fELF" + filler(4096))
    for i, lit in enumerate(lits):
        blob.write(filler(20000 + 997 * i) + lit.encode() + b"\x00")
    blob.write(filler(5000) + hashlib.sha512(b"too long").hexdigest()[:65].encode() + b"\x00")     # 65 hex: not a key
    blob.write(filler(5000) + b"ABCDEF" + hashlib.sha256(b"upper").hexdigest().encode() + b"\x00")  # touches uppercase hex
    blob.write(filler(300000))
    with zipfile.ZipFile(path, "w") as z:
        z.writestr("AndroidManifest.xml", filler(2048), compress_type=zipfile.ZIP_STORED)
        z.writestr("lib/arm64-v8a/libapp.so", blob.getvalue(), compress_type=zipfile.ZIP_DEFLATED)
        z.writestr("lib/arm64-v8a/libflutter.so", filler(80000), compress_type=zipfile.ZIP_DEFLATED)
        z.writestr("classes.dex", filler(120000), compress_type=zipfile.ZIP_STORED)
    return '"' + hashlib.md5(open(path, "rb").read()).hexdigest() + '"'


def serve(handler, path, etag):
    """GET/HEAD with Range: bytes=a-b, a- and -n."""
    size = os.path.getsize(path)
    rng = handler.headers.get("Range")
    start, end, code = 0, size - 1, 200
    if rng:
        m = re.fullmatch(r"bytes=(\d*)-(\d*)", rng.strip())
        if not m or (not m.group(1) and not m.group(2)):
            return handler.send(416, b"", None, {"Content-Range": f"bytes */{size}"})
        if not m.group(1):
            start = max(0, size - int(m.group(2)))
        else:
            start = int(m.group(1))
            end = min(size - 1, int(m.group(2))) if m.group(2) else size - 1
        if start > end:
            return handler.send(416, b"", None, {"Content-Range": f"bytes */{size}"})
        code = 206
    with open(path, "rb") as f:
        f.seek(start)
        data = f.read(end - start + 1)
    extra = {"Accept-Ranges": "bytes", "ETag": etag}
    if code == 206:
        extra["Content-Range"] = f"bytes {start}-{end}/{size}"
    handler.send(code, b"" if handler.command == "HEAD" else data, "application/vnd.android.package-archive", extra)
