#!/usr/bin/env python3
"""Extract the by-value struct schemas from roon-api-reverse-engineering.

Usage: gen_struct_schemas.py <roon-api-reverse-engineering checkout> <out.json>

Reads roon-internal-api/src/generated/struct-schemas.ts (MIT, generated there
from Roon.Broker.Api.dll) and writes {"Type": [[fullName, shortName, propType], ...]}.
The Core matches struct members by name, so the full member names matter.
"""
import json
import re
import sys
from pathlib import Path


def main() -> int:
    repo, out = Path(sys.argv[1]), Path(sys.argv[2])
    src = (repo / "roon-internal-api/src/generated/struct-schemas.ts").read_text()
    line_re = re.compile(r'^  ("(?:[^"\\]|\\.)+"): (\[.*\]),?$')
    schemas = {}
    for line in src.splitlines():
        m = line_re.match(line)
        if not m:
            continue
        name = json.loads(m.group(1))
        members = json.loads(m.group(2))
        schemas[name] = [[x["name"], x["shortName"], x["propType"]] for x in members]
    if not schemas:
        print("no schemas found", file=sys.stderr)
        return 1
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(schemas, ensure_ascii=False, separators=(",", ":"), sort_keys=True) + "\n")
    print(f"{len(schemas)} struct schemas -> {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
