# Loom

A native Linux remote for [Roon](https://roon.app). No Wine, no Bottles, no .NET: a small Qt backend
that talks to your Core, plus a frontend that fits your desktop.

Loom is unofficial and not made by Roon Labs. Besides Roon's public extension API it speaks the
Core's internal protocol (the one Roon's own apps use), so a Roon update can break things until Loom
catches up.

## What you get

| Part | Binary | Package | What |
|---|---|---|---|
| Backend | `loomd` | `loomd` | Headless daemon. Finds the Core, keeps the session, serves frontends over a Unix socket, exposes MPRIS, and can be a Roon audio output itself (built-in RAAT endpoint via [raat-endpoint](https://github.com/noas-slopware/raat-endpoint), ALSA or PipeWire, RAATflector for Tailscale and other L3 VPNs). |
| Dux Modular Shell | `loom` | `loom-dms` | Material 3 Expressive frontend in Qt Quick, themed from DMS, with DMS's lyrics engine. |
| KDE Plasma / Plasma Mobile | `loom-kirigami` | `loom-qt` | Kirigami frontend. Follows Breeze and your color scheme, adapts to phones. |
| GNOME | `loom-gtk` | `loom-gtk` | GTK4 + libadwaita frontend, no Qt at all. |

Install one frontend, the one for your desktop. They all show up as "Loom" in your launcher and
share the same backend, settings and state, so you can switch whenever you like.

It follows how the official Roon app works: library, artists, albums, works, genres, tags, playlists,
the streaming services your Core is signed in to, search, queue, zones and grouping, volume, DSP,
synced lyrics, Listen Later, favorites and Roon's settings.

## Install (Arch Linux, x86_64 and aarch64)

PKGBUILDs live in `packaging/arch/`. Build the backend first, then your frontend:

```sh
git clone https://github.com/noas-slopware/loom
cd loom/packaging/arch/loomd && makepkg -si
cd ../loom-dms && makepkg -si     # or ../loom-qt, or ../loom-gtk
```

The `loomd` package builds and ships `libraat-endpoint.so`, so the built-in audio output works out of
the box.

## Running

Just start your frontend. It starts `loomd` if it isn't running yet. To keep the backend up without
a window (for MPRIS or the built-in audio output), use the user unit:

```sh
systemctl --user enable --now loomd
```

Loom finds your Core on the local network. If it can't (Tailscale, another subnet), set the Core's
address in Settings, or set `LOOM_CORE_HOST`. If Roon asks, enable "Loom (your hostname)" under
Settings → Extensions.

The [DMS Roon plugin](https://github.com/NoaHimesaka1873/dms-plugin-roon) knows about Loom too: its
"Open" button and search results open in whichever Loom frontend you have.

## Building from source

Needs CMake 3.28+, Ninja and Qt 6.8+ (`qt6-base`, `qt6-websockets`; `qt6-declarative` and
`qt6-shadertools` for the DMS frontend; KF6 Kirigami, Kirigami Addons, KConfig, KColorScheme and
KIconThemes for Plasma; GTK4, libadwaita, json-glib and libsoup 3 for GNOME).

```sh
cmake -B build -G Ninja -DRAAT_ENDPOINT_DIR=/path/to/raat-endpoint/src
cmake --build build
```

Everything builds by default; turn parts off with `-DLOOM_BUILD_DAEMON=OFF`,
`-DLOOM_BUILD_DMS_FRONTEND=OFF`, `-DLOOM_BUILD_KIRIGAMI_FRONTEND=OFF`, `-DLOOM_BUILD_GTK_FRONTEND=OFF`,
`-DLOOM_BUILD_TOOLS=OFF`, `-DLOOM_BUILD_TESTS=OFF`. Without `libraat-endpoint.so` the backend still
builds, just without the built-in audio output (`make lib PIPEWIRE=1 RAATFLECTOR=1` in
raat-endpoint's `src/` builds it).

Want to write your own frontend? The backend's socket protocol is in
[`docs/ipc-protocol.md`](docs/ipc-protocol.md).

## License

GPL-3.0-or-later. The app icon is Lucide's Spool (ISC, `assets/icons/LICENSE.lucide`). Bundled fonts:
Material Symbols (Apache 2.0) and DM Serif Display (OFL), licenses next to them in `assets/fonts/`.
