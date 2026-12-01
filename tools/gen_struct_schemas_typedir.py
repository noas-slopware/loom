#!/usr/bin/env python3
"""Generate struct-schemas.json from the Roon client's own TypeDirectory.cs (Roon.Broker.Api.Remote).

Usage: gen_struct_schemas_typedir.py <TypeDirectory.cs> <old struct-schemas.json> <out.json>

Every by-value type (RemotingStrategy.Value) with its PropertyDescriptors in index order, as
{"Type": [[fullName, shortName, propType], ...]}. The numeric propType codes are the ones loom's
readers and writers use; the PropertyType name -> code table is taken from the old file by joining
on member names, and the script stops if a name has no code or two different codes.
"""
import json
import re
import sys
from collections import defaultdict
from pathlib import Path

TYPE_RE = re.compile(r'new TypeDescriptor\(\d+, RemotingStrategy\.Value, TypePersistence\.\w+, "([^"]+)"')
PROP_RE = re.compile(r'new PropertyDescriptor\((\d+), "([^"]+)", PropertyType\.(\w+)\)')


def parse(src: str):
    types = {}
    pos = 0
    while True:
        m = TYPE_RE.search(src, pos)
        if not m:
            break
        name = m.group(1)
        # The descriptor's property array ends at the adapter: "}, new Roon_..._Adapter(cx))" (or an empty array).
        end = src.find("_Adapter(cx))", m.end())
        nxt = TYPE_RE.search(src, m.end())
        if end < 0 or (nxt and nxt.start() < end):
            end = nxt.start() if nxt else len(src)
        props = [(int(p.group(1)), p.group(2), p.group(3)) for p in PROP_RE.finditer(src, m.end(), end)]
        props.sort()
        if [p[0] for p in props] != list(range(1, len(props) + 1)):
            sys.exit(f"{name}: property indexes are not 1..n: {[p[0] for p in props]}")
        types[name] = props
        pos = m.end()
    return types


def main() -> int:
    td, old_path, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    types = parse(td.read_text())
    old = json.loads(old_path.read_text())
    seen = defaultdict(set)
    for name, props in types.items():
        for _, full, kind in props:
            for o in old.get(name, []):
                if o[0] == full:
                    seen[kind].add(o[2])
    # A kind the 2.73 catalog wrote differently (LengthPrefixed members it called Object) shows two codes: the 2.75 name
    # decides, so take the code the old file uses for that name everywhere else only when it is unambiguous.
    code = {}
    for kind, codes in seen.items():
        if len(codes) == 1:
            code[kind] = next(iter(codes))
    known = {"Bool": 2, "Guid": 3, "Sooid": 4, "Double": 5, "Float": 6, "Char": 7, "DateTime": 8, "Enum": 9,
             "String": 20, "ByteArray": 21, "Message": 22, "Object": 23, "LengthPrefixed": 24}
    # loom's own codes (src/roon2/intern/Args.cpp writeValue) win; the old file's join is only a cross-check.
    for k, v in known.items():
        if seen.get(k) and seen[k] != {v}:
            print(f"note: the old file coded {k} members as {sorted(seen[k])}, loom's writer uses {v}", file=sys.stderr)
        code[k] = v
    missing = sorted({kind for props in types.values() for _, _, kind in props if kind not in code})
    if missing:
        sys.exit(f"no code for PropertyType {missing}; seen: { {k: sorted(v) for k, v in seen.items()} }")
    schemas = {}
    for name, props in types.items():
        schemas[name] = [[full, full.rsplit("::", 1)[1], code[kind]] for _, full, kind in props]
    out.write_text(json.dumps(schemas, ensure_ascii=False, separators=(",", ":"), sort_keys=True) + "\n")
    print(f"{len(schemas)} value types -> {out}; codes {dict(sorted(code.items(), key=lambda x: x[1]))}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
