#!/usr/bin/env python3
"""The simplified characters, and the rarer forms in Japanese names (﨑, 髙), that Loom Legacy shows in another form where no font on the Mac has them.

  gen-macos9-variants.py Unihan_Variants.txt FILE.inc

The form is one that the Japanese or the Korean font has: those come with their language kits, a simplified Chinese one is
rarer. Unihan_Variants.txt is part of Unicode's Unihan.zip.
"""
import re, sys


def has(c, encoding):
    try:
        return bool(c.encode(encoding))
    except UnicodeEncodeError:
        return False


forms = {}
for kind in ("kTraditionalVariant", "kZVariant", "kSemanticVariant"):   # the best first
    for m in re.finditer(rf"^U\+([0-9A-F]{{4}})\t{kind}\t(.*)$", open(sys.argv[1], encoding="utf-8").read(), re.M):
        if kind == "kSemanticVariant" and not has(chr(int(m[1], 16)), "cp932"):
            continue   # among these are other words: "he" for "she"
        forms.setdefault(int(m[1], 16), []).extend(
            int(v, 16) for v in re.findall(r"U\+([0-9A-F]{4})(?![0-9A-F])", " ".join(sorted(m[2].split(), key=lambda v: ":Z" not in v))))   # Z: only drawn differently
out = []
for c, others in sorted(forms.items()):
    if has(chr(c), "shift_jis") or has(chr(c), "euc_kr") or not (has(chr(c), "gb2312") or has(chr(c), "cp932")):
        continue
    for encoding in ("shift_jis", "euc_kr"):
        if best := next((v for v in others if v != c and has(chr(v), encoding)), None):
            out.append((c, best))
            break
with open(sys.argv[2], "w") as f:
    f.write("// Made by tools/gen-macos9-variants.py from Unicode's Unihan_Variants.txt (https://www.unicode.org/license.txt).\n")
    for i in range(0, len(out), 8):
        f.write(" ".join(f"{{0x{a:04x}, 0x{b:04x}}}," for a, b in out[i:i + 8]) + "\n")
print(len(out), "characters")
