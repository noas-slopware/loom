#!/usr/bin/env python3
"""Checks that docs/arc-ipc.md classifies every loomd prop, model, list, call and command, and every name of arcd's own.

The inventory is read from the sources, so a call added to loomd or arcd without a line in the map fails here.
Usage: check-ipc-map.py [--list]   (--list prints the inventory)
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DOC = ROOT / "docs/arc-ipc.md"
STATES = {"same", "translated", "absent"}
ARC_STATES = {"public", "raw"}

# Strings the patterns below catch that are not calls: option names, connection states, props set with setProp.
NOT_CALLS = set("""active artBase autoApproveExtensions composersClassicalOnly completed currentZoneId essentialsHidden failed help
manualCoreHost nowPlayingInfo socket tags tagsView version albumsList""".split())


# Read by the shared Qt client for the old Qt daemon (loomd-qt) only: loomd doesn't have them.
OLD_DAEMON_PROPS = {"publicLink", "selfExtensionId"}


def read(pattern):
    return {p: p.read_text(errors="replace") for p in sorted(ROOT.glob(pattern))}


def inventory():
    daemon = read("src/daemon2/**/*.cpp") | read("src/daemon2/**/*.h")
    code = "\n".join(daemon.values())
    commands = set(re.findall(r'\bcmd == "([a-zA-Z]+)"', (ROOT / "src/daemon2/DaemonServer2.cpp").read_text()))
    calls = set(re.findall(r'\b(?:command|method|c) [!=]= "([a-z][A-Za-z]+)"', code))
    calls |= set(re.findall(r'\bcmd == "(set[A-Za-z]+)"', "\n".join(t for p, t in daemon.items() if p.name != "DaemonServer2.cpp")))
    for name, body in re.findall(r'std::(?:unordered_)?set<std::string(?:_view)?(?:, std::less<>)?> (\w+)\s*(?:=\s*)?\{([^;]*?)\};', code, re.S):
        if re.search(r"mine|calls|commands|own|handled", name, re.I):
            calls |= set(re.findall(r'"([a-z][A-Za-z]+)"', body))
    calls -= NOT_CALLS
    lists = set()
    for path, text in daemon.items():
        if path.name in ("LiveSource2Lists.cpp", "LiveDiscover2.cpp"):
            lists |= set(re.findall(r'\bname [!=]= "([a-z]+)"', text))
    props = set(re.findall(r'(?:\.set|->set|setProp|publish|m_props\.set|props\(\)\.set)\("([a-z][A-Za-z]+)"', code))
    applied = (ROOT / "src/core/RoonControllerIpc.cpp").read_text()
    props |= set(re.findall(r'name == QLatin1String\("([a-z][A-Za-z]+)"\)', applied))
    props -= OLD_DAEMON_PROPS
    controller = (ROOT / "src/daemon2/Controller.cpp").read_text()
    snapshot = re.findall(r'\bo\["([a-z][A-Za-z]+)"\] = ', controller)
    props |= set(snapshot)
    models = {f"library:{n}" for n in re.findall(r'setLibraryModel\("([A-Za-z]+)"', code)}
    models |= {f"list:{n}" for n in re.findall(r'(?:listModel|m_roon\.list|fillList)\("([A-Za-z]+)"', code)} - {f"list:{n}" for n in lists}
    models |= {"albums", "artists", "dailyPicks", "playlists", "railPlaylists", "queue", "recent", "list:<name>", "shelf:<key>"}
    # arcd's own half; src/arcd/loom is the translation, which uses loomd's names.
    arcd = "\n".join((read("src/arcd/arc/*.cpp") | read("src/arcd/player/*.cpp") | read("src/arcd/main.cpp")).values())
    prefixes = set(re.findall(r'"((?:page|browser):)" \+', arcd))
    return {"command": commands, "call": calls, "list": lists, "prop": props, "model": models,
            "arc call": set(re.findall(r'\baddCall\("([A-Za-z]+)"', arcd)),
            "arc prop": set(re.findall(r'\bm?_?props\.set\("([A-Za-z]+)"', arcd)) | prefixes,
            "arc model": set(re.findall(r'\bm?_?models\.rows\("([A-Za-z]+)"', arcd)) | (prefixes - {"page:"})}


def features():
    """The names in the first column of the two feature tables."""
    section = DOC.read_text().split("## Hello and features", 1)[1].split("\n## ", 1)[0]
    return set(re.findall(r"^\| `(\w+)` \|", section, re.M))


def classified():
    """{section kind: {name: state}} from tables whose heading ends in `(command)`, `(call)`, `(list)`, `(prop)`, `(model)`."""
    out, problems, kind = {}, [], None
    known = features()
    for number, line in enumerate(DOC.read_text().splitlines(), 1):
        if line.startswith("#"):
            m = re.search(r"\(((?:arc )?(?:command|call|list|prop|model))\)$", line)
            kind = m[1] if m else None
            continue
        if not kind or not line.startswith("|"):
            continue
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        names = re.findall(r"`([^`]+)`", cells[0])
        if not names:
            continue
        state = cells[1] if len(cells) > 1 else ""
        states = ARC_STATES if kind.startswith("arc ") else STATES
        if state not in states:
            problems.append(f"line {number}: state {state!r} is not one of {sorted(states)}")
        if state in ("absent", "public"):
            m = re.match(r"`(\w+)`", cells[2] if len(cells) > 2 else "")
            if not m or m[1] not in known:
                problems.append(f"line {number}: {state} needs a feature of the feature tables first in its note")
        for name in names:
            if name in out.setdefault(kind, {}):
                problems.append(f"line {number}: {kind} {name} is classified twice")
            out[kind][name] = state
    return out, problems


def main():
    wanted = inventory()
    if "--list" in sys.argv:
        for kind, names in wanted.items():
            print(f"{kind} ({len(names)}): {' '.join(sorted(names))}\n")
        return 0
    have, problems = classified()
    for kind, names in wanted.items():
        for name in sorted(names - set(have.get(kind, {}))):
            problems.append(f"{kind} {name}: not in the map")
        for name in sorted(set(have.get(kind, {})) - names):
            problems.append(f"{kind} {name}: in the map, not in the sources")
    print("\n".join(problems) or "docs/arc-ipc.md covers " + ", ".join(f"{len(n)} {k}s" for k, n in wanted.items()))
    return bool(problems)


if __name__ == "__main__":
    sys.exit(main())
