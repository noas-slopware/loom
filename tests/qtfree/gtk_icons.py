#!/usr/bin/env python3
"""Every symbolic icon loom-gtk names is in its own resources: Breeze and other themes lack some of Adwaita's, and GTK
shows a broken image for those (it does not fall back to Adwaita)."""
import pathlib
import re
import sys

gtk = pathlib.Path(sys.argv[1]) / "src/frontends/gtk"
FROM_LIBADWAITA = {"adw-external-link-symbolic"}   # in libadwaita's own resources

xml = (gtk / "loom-gtk.gresource.xml").read_text()
entries = dict(re.findall(r'<file alias="([^"]+)\.svg">([^<]+)</file>', xml))
errors = [f"{name}: {path} is missing" for name, path in entries.items() if not (gtk / path).is_file()]
used = {}
for f in sorted([*gtk.rglob("*.cpp"), *gtk.rglob("*.h")]):
    for name in re.findall(r'"([a-z0-9-]+-symbolic)"', f.read_text()):
        used.setdefault(name, f.name)
errors += [f"{name} ({where}) is not in loom-gtk.gresource.xml" for name, where in used.items()
           if name not in entries and name not in FROM_LIBADWAITA]
errors += [f"{name} is in icons/adwaita but nothing uses it" for name, path in entries.items()
           if path.startswith("icons/adwaita/") and name not in used]
assert len(used) > 100, len(used)
print("\n".join(errors) or f"ok, {len(used)} icons")
sys.exit(bool(errors))
