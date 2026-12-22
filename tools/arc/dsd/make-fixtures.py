#!/usr/bin/env python3
"""Writes the DSD test fixtures (tests/fixtures/dsd64-tones.dsf and .dff) straight from the file format specs, independently
of the app's extractors: Sony "DSF File Format Specification" 1.01 (little-endian chunks, 4096-byte blocks per channel,
bits per sample 1 = LSB first) and Philips "DSDIFF" 1.5 (big-endian FRM8/DSD, PROP/SND with FS, CHNL, CMPR, then the DSD
chunk with channel-interleaved bytes, MSB first).

Content: DSD64 (2822400 Hz), 0.25 s, a 1 kHz tone on the left and 1.5 kHz on the right at 25 % modulation (-12 dB DSD,
-6 dBFS after the +6 dB DSD to PCM gain), from a 2nd-order sigma-delta modulator. The app's test decodes both files to PCM
and checks each channel's frequency and level, so a wrong bit order or channel layout shows up as noise or swapped tones.
"""
import math, os, struct, sys

RATE, SECS, FREQS, AMP = 2822400, 0.25, (1000.0, 1500.0), 0.25
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tests", "fixtures")

def bits(freq):
    n = int(RATE * SECS); i1 = i2 = 0.0; y = 1.0; out = bytearray(n)
    for k in range(n):
        x = AMP * math.sin(2 * math.pi * freq * k / RATE)
        i1 += x - y; i2 += i1 - y; y = 1.0 if i2 >= 0 else -1.0
        out[k] = 1 if y > 0 else 0
    return out

chan = [bits(f) for f in FREQS]
n = len(chan[0])

def pack(b, lsb_first):
    o = bytearray((len(b) + 7) // 8)
    for k, v in enumerate(b):
        if v: o[k // 8] |= (1 << (k % 8)) if lsb_first else (0x80 >> (k % 8))
    return o

# DSF
blk = 4096
per = [pack(c, True) for c in chan]
nblocks = (len(per[0]) + blk - 1) // blk
data = bytearray()
for i in range(nblocks):
    for p in per:
        part = p[i * blk:(i + 1) * blk]
        data += part + bytes(blk - len(part))            # the last block is zero-padded
fmt = b"fmt " + struct.pack("<QIIIIIIQII", 52, 1, 0, 2, 2, RATE, 1, n, blk, 0)
datack = b"data" + struct.pack("<Q", 12 + len(data)) + data
total = 28 + len(fmt) + len(datack)
dsf = b"DSD " + struct.pack("<QQQ", 28, total, 0) + fmt + datack
open(os.path.join(OUT, "dsd64-tones.dsf"), "wb").write(dsf)

# DFF
msb = [pack(c, False) for c in chan]
inter = bytearray(len(msb[0]) * 2)
inter[0::2] = msb[0]; inter[1::2] = msb[1]
def ck(tag, body): return tag + struct.pack(">Q", len(body)) + body + (b"\0" if len(body) % 2 else b"")
fver = ck(b"FVER", struct.pack(">I", 0x01050000))
name = b"not compressed"
prop = ck(b"PROP", b"SND " + ck(b"FS  ", struct.pack(">I", RATE)) + ck(b"CHNL", struct.pack(">H", 2) + b"SLFTSRGT")
          + ck(b"CMPR", b"DSD " + bytes([len(name)]) + name))
dsdck = ck(b"DSD ", bytes(inter))
form = b"DSD " + fver + prop + dsdck
dff = b"FRM8" + struct.pack(">Q", len(form)) + form
open(os.path.join(OUT, "dsd64-tones.dff"), "wb").write(dff)
print("wrote", len(dsf), "and", len(dff), "bytes")
