#!/usr/bin/env python3
"""Generate src/base/UnicodeData.inc, the tables behind src/base/Unicode.cpp.

    tools/gen-unicode-tables.py > src/base/UnicodeData.inc

The tables are checked in, so building never needs Python or Perl. Rerun this only to move to a newer
Unicode version.

Where the data comes from: Perl's Unicode::UCD / Unicode::Normalize (perl 5.44 = Unicode 17.0.0),
not Python's unicodedata. The Qt 6.12 these tables have to agree with (QChar::currentUnicodeVersion()
== Unicode_17_0) is on Unicode 17, and Python 3.14's unicodedata is still on 16.0: it lacks the 34
new combining marks, the three Latin Extended-D case pairs and the Beria Erfe case pairs of 17, which
changes NFC/NFD, toLower and toUpper of those code points. Perl's own lc/uc/fc give the full
(SpecialCasing, unconditional) mappings; Unicode::UCD::casefold gives the simple folding.

What goes in:
  kCharClasses   the general categories Unicode.h asks about, as inclusive ranges of one class each:
                 Letter (Lu Ll Lt Lm Lo), Digit (Nd), Number (Nl No). Everything else is left out, which
                 merges the Lu/Ll alternations of Latin, Greek, Cyrillic... into long runs.
  kCombining     canonical combining class, ranges of the code points where it is not 0
  kDecompositions one-step canonical decompositions (UnicodeData.txt field 5 without a <tag>),
                 second == 0 for a singleton. Hangul syllables are not listed: Unicode.cpp does them
                 algorithmically.
  kCompositions  the primary composites: a code point c with a two-code-point canonical decomposition
                 d such that NFC(d) == c. That one test drops the Full_Composition_Exclusion code
                 points the rules name (script-specific and post-composition-version exclusions) and
                 the non-starter decompositions (U+0344, U+0F73, U+0F75, U+0F81), because NFC of
                 their decomposition is not the original. Singletons never compose back.
  kLowerSimple / kUpperSimple / kFoldSimple
                 the one-code-point mappings (QChar::toLower / toUpper / toCaseFolded, and what
                 QString does for every code point without a special mapping), as {first, last, delta,
                 step} runs: cp -> cp + delta for first, first+step, ... <= last. Runs never overlap
                 (a stride-2 run is only used where the skipped code points have no mapping), so
                 Unicode.cpp binary-searches on `first`. A code point whose full lower / upper mapping is
                 longer than one code point (U+0130, U+00DF, U+1F80...) has no simple entry: Qt's
                 QChar::toUpper() returns such a character unchanged. Simple folding is CaseFolding.txt
                 status C and S.
  kLowerSpecial / kUpperSpecial
                 the full mappings of more than one code point (SpecialCasing.txt, unconditional only:
                 no Final_Sigma, no Turkic): U+0130 lowers to "i" + U+0307, U+00DF uppers to "SS".
                 Qt's QString::toLower / toUpper do exactly this, with no locale and no context.
"""
import subprocess
import sys

CLASS_OF = {"L": "Letter", "D": "Digit", "N": "Number"}
MAX = 0x110000


# Dumps everything as tab-separated records on stdout; the Python side only builds the tables.
PERL = r"""
use strict; use warnings; use utf8; use feature qw(fc unicode_strings);
use Unicode::UCD qw(charinfo casefold);
use Unicode::Normalize qw(NFC getCombinClass);
binmode(STDOUT, ':raw');
print "V\t", Unicode::UCD::UnicodeVersion(), "\n";
for my $cp (0 .. 0x10FFFF) {
    next if $cp >= 0xD800 && $cp <= 0xDFFF;
    my $c = chr($cp);
    my $cls = $c =~ /\p{L}/ ? "L" : $c =~ /\p{Nd}/ ? "D" : $c =~ /\p{N}/ ? "N" : "";   # L = Lu Ll Lt Lm Lo
    print "G\t$cp\t$cls\n" if $cls ne "";
    my $ccc = getCombinClass($cp);
    print "K\t$cp\t$ccc\n" if $ccc;
    my $lo = lc($c); my $up = uc($c);
    print "L\t$cp\t", join(" ", map { sprintf "%X", ord } split //, $lo), "\n" if $lo ne $c;
    print "U\t$cp\t", join(" ", map { sprintf "%X", ord } split //, $up), "\n" if $up ne $c;
    if (fc($c) ne $c) {
        my $f = casefold($cp);
        print "F\t$cp\t", ($f->{simple} ne "" ? hex($f->{simple}) : $cp), "\n";
    }
    if ($cp >= 0xC0 && !($cp >= 0xAC00 && $cp <= 0xD7A3)) {
        my $d = charinfo($cp);
        my $dec = $d ? $d->{decomposition} : "";
        if (defined $dec && $dec ne "" && $dec !~ /^</) {
            my @p = map { hex } split ' ', $dec;
            print "D\t$cp\t", join("\t", @p), "\n";
            print "P\t$p[0]\t$p[1]\t$cp\n" if @p == 2 && NFC(chr($p[0]) . chr($p[1])) eq $c;
        }
    }
}
"""


def runs(pairs):
    """Inclusive (first, last, value) runs of consecutive code points with equal values."""
    out = []
    for cp, v in pairs:
        if out and out[-1][1] == cp - 1 and out[-1][2] == v:
            out[-1][1] = cp
        else:
            out.append([cp, cp, v])
    return out


def delta_runs(mapping):
    """{cp: target} (single code point targets) -> [(first, last, delta, step)], non-overlapping."""
    out = []
    cps = sorted(mapping)
    i = 0
    n = len(cps)
    while i < n:
        first = cps[i]
        d = mapping[first] - first
        # stride 1: consecutive code points with the same delta
        j1 = i
        while j1 + 1 < n and cps[j1 + 1] == cps[j1] + 1 and mapping[cps[j1 + 1]] - cps[j1 + 1] == d:
            j1 += 1
        # stride 2: every other code point, the ones in between unmapped
        j2 = i
        while (j2 + 1 < n and cps[j2 + 1] == cps[j2] + 2 and mapping[cps[j2 + 1]] - cps[j2 + 1] == d
               and (cps[j2] + 1) not in mapping):
            j2 += 1
        if j2 > j1:
            out.append((first, cps[j2], d, 2))
            i = j2 + 1
        else:
            out.append((first, cps[j1], d, 1))
            i = j1 + 1
    # no two runs may interleave (a stride-2 run's span must hold no other run's start)
    for a, b in zip(out, out[1:]):
        assert a[1] < b[0], (hex(a[1]), hex(b[0]))
    return out


def hexseq(s):
    return [int(x, 16) for x in s.split()]


def main():
    res = subprocess.run(["perl", "-"], input=PERL, capture_output=True, text=True)
    if res.returncode:
        sys.exit("perl failed:\n" + res.stderr)
    version = None
    cls = []
    ccc = []
    decomp = []
    comp = []
    lower_full = {}
    upper_full = {}
    fold = {}
    for line in res.stdout.splitlines():
        f = line.split("\t")
        t = f[0]
        if t == "V":
            version = f[1].lstrip("v")
        elif t == "G":
            cls.append((int(f[1]), CLASS_OF[f[2]]))
        elif t == "K":
            ccc.append((int(f[1]), int(f[2])))
        elif t == "L":
            lower_full[int(f[1])] = hexseq(f[2])
        elif t == "U":
            upper_full[int(f[1])] = hexseq(f[2])
        elif t == "F":
            fold[int(f[1])] = int(f[2])
        elif t == "D":
            p = [int(x) for x in f[2:]]
            assert len(p) in (1, 2), f
            decomp.append((int(f[1]), p[0], p[1] if len(p) == 2 else 0))
        elif t == "P":
            comp.append((int(f[1]), int(f[2]), int(f[3])))
    comp.sort()
    cat = runs(cls)
    comb = runs(ccc)

    lower_simple = {cp: m[0] for cp, m in lower_full.items() if len(m) == 1}
    upper_simple = {cp: m[0] for cp, m in upper_full.items() if len(m) == 1}
    lower_special = {cp: m for cp, m in lower_full.items() if len(m) > 1}
    upper_special = {cp: m for cp, m in upper_full.items() if len(m) > 1}
    # simple folding only maps code points that fold at all
    fold_simple = {cp: m for cp, m in fold.items() if m != cp}

    w = sys.stdout.write
    w("// Generated by tools/gen-unicode-tables.py (Perl Unicode::UCD data). Do not edit.\n")
    w("// Unicode %s. Included by Unicode.cpp inside loom::base::(anonymous), after `using enum CharClass`.\n\n" % version)
    w('constexpr const char *kUnicodeDataVersion = "%s";\n\n' % version)

    w("constexpr CharClassRange kCharClasses[] = {\n")
    for first, last, c in cat:
        w("    {0x%X, 0x%X, %s},\n" % (first, last, c))
    w("};\n\n")

    w("constexpr CombiningRange kCombining[] = {\n")
    for first, last, c in comb:
        w("    {0x%X, 0x%X, %d},\n" % (first, last, c))
    w("};\n\n")

    w("constexpr Decomposition kDecompositions[] = {\n")
    for cp, a, b in decomp:
        w("    {0x%X, 0x%X, 0x%X},\n" % (cp, a, b))
    w("};\n\n")

    w("constexpr Composition kCompositions[] = {\n")
    for a, b, c in comp:
        w("    {0x%X, 0x%X, 0x%X},\n" % (a, b, c))
    w("};\n\n")

    counts = {}
    for name, mapping in (("kLowerSimple", lower_simple), ("kUpperSimple", upper_simple), ("kFoldSimple", fold_simple)):
        rs = delta_runs(mapping)
        counts[name] = (len(rs), len(mapping))
        w("constexpr CaseRange %s[] = {\n" % name)
        for first, last, d, step in rs:
            w("    {0x%X, 0x%X, %d, %d},\n" % (first, last, d, step))
        w("};\n\n")

    for name, mapping in (("kLowerSpecial", lower_special), ("kUpperSpecial", upper_special)):
        w("constexpr SpecialCase %s[] = {\n" % name)
        for cp in sorted(mapping):
            m = mapping[cp]
            assert 2 <= len(m) <= 3
            w("    {0x%X, {%s}},\n" % (cp, ", ".join("0x%X" % x for x in m + [0] * (3 - len(m)))))
        w("};\n")

    sys.stderr.write("Unicode %s: char classes %d ranges, combining %d, decompositions %d, compositions %d\n"
                     % (version, len(cat), len(comb), len(decomp), len(comp)))
    sys.stderr.write("case runs (runs, mapped cps): %s; special lower %d, upper %d\n"
                     % (counts, len(lower_special), len(upper_special)))


if __name__ == "__main__":
    main()
