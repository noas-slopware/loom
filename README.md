# Loom

A native Linux remote for [Roon](https://roon.app). No Wine, no Bottles, no .NET: a small backend
that talks to your Core, plus a frontend that fits your desktop or your terminal.

Loom is unofficial and not made by Roon Labs. It speaks the Core's internal protocol (the one Roon's
own apps use), so there is no extension to enable, and a Roon update can break things until Loom
catches up.

## What you get

| Part | Binary | Package | What |
|---|---|---|---|
| Backend | `loomd` | `loomd` | Headless daemon, no Qt (systemd's sd-event and sd-bus). Finds the Core, keeps the session, serves frontends over a Unix socket, exposes MPRIS, and can be a Roon audio output itself (built-in RAAT endpoint via [raat-endpoint](https://github.com/noas-slopware/raat-endpoint), ALSA or PipeWire, RAATflector for Tailscale and other L3 VPNs). |
| Dux Modular Shell | `loom-dms` | `loom-dms` | Material 3 Expressive frontend in Qt Quick, themed from DMS, with DMS's lyrics engine. |
| KDE Plasma / Plasma Mobile | `loom-kirigami` | `loom-qt` | Kirigami frontend. Follows Breeze and your color scheme, adapts to phones. |
| GNOME | `loom-gtk` | `loom-gtk` | GTK4 + libadwaita frontend, no Qt at all. |
| Command line | `loom` | `loom-cli` | `loom status`, `loom play album …`, `loom volume +5`, `loom watch`, `--json` for scripts. Completions for fish, bash and zsh, man page `loom(1)`. |
| Terminal | `loom-tui` | `loom-tui` | Full-screen terminal app with cover art over the Kitty graphics protocol (Kitty, Ghostty, WezTerm, Konsole), iTerm2 inline images or sixel, and Unicode blocks everywhere else. |

Install one frontend, the one for your desktop. They all show up as "Loom" in your launcher and
share the same backend, settings and state, so you can switch whenever you like. The command line
and terminal ones go with any of them.

It follows how the official Roon app works: library, artists, albums, works, genres, tags, playlists,
the streaming services your Core is signed in to, search, queue, zones and grouping, volume, DSP,
synced lyrics, Listen Later, favorites and Roon's settings.

## Loom ARC

Loom is a remote: your Core plays to its zones. **Loom ARC** is the other half, a client for Roon ARC. Your library plays
on the device in your hands, at home or away, with downloads for when there's no network.

| Part | Binary | Package | What |
|---|---|---|---|
| Backend | `arcd` | `arcd` | Headless daemon, no Qt. Signs in, syncs, streams, downloads, decodes and plays, over PipeWire or straight to ALSA. Speaks the same socket protocol as `loomd`. |
| Linux app | any Loom frontend with `--arc` | `loom-arc` | "Loom ARC" in your launcher, for whichever frontend you have. `loom --arc` and `loom-tui --arc` work too. |
| Android app | | `Loom-ARC-android.apk` on [Releases](https://github.com/noas-slopware/loom/releases) | Android 9 and newer, phones, tablets and foldables. |

- **Bit-perfect output.** On Linux, exclusive mode gives Loom ARC the sound card alone, at the file's own rate, DSD
  included, through PipeWire or ALSA. On Android it can play past the system mixer: to a USB DAC with its own driver, or
  through the player's own bit-perfect path where Android offers one. The signal path shows what really happens. Nobody has
  confirmed the Android side on a real DAP yet, only on simulated hardware. If you have one, tell us how it goes.
- **MUSE** with presets per output, parametric EQ, headphone EQ from OPRA, crossfeed, volume leveling and sample rate
  conversion.
- **ALAC and FLAC** decode with Apple's and Xiph's own decoders on Android, because the ones built into Android have bugs.

You need a Core that ARC can reach (Roon Settings → Roon ARC) and your Roon account. You sign in on Roon's own page in
your browser; Loom ARC never sees your password. It needs a few values from the official ARC app, and gets them itself or
from an APK you give it. None are in this repository.

`arcd` runs without `loomd`. On Arch the frontend packages bring `loomd` along, but Loom ARC never starts it.

## Install (Arch Linux, x86_64 and aarch64)

### From the package repository

Every release goes into a signed pacman repository for x86_64 and aarch64 (Arch Linux Ports). Add its
key once:

```sh
curl -LO https://noas-slopware.github.io/loom/loom-repo.asc
sudo pacman-key --add loom-repo.asc
sudo pacman-key --lsign-key 3004F03D4CE518FAE9B05594B1B774756D27AB1D
```

Then add the repository to `/etc/pacman.conf`:

```ini
[loom]
Server = https://noas-slopware.github.io/loom/arch/$arch
```

And install the backend plus your frontend:

```sh
sudo pacman -Sy loomd loom-dms     # or loom-qt, loom-gtk, loom-cli, loom-tui
sudo pacman -S loom-arc            # optional: Loom ARC, with arcd
```

From then on Loom updates with the rest of your system (`sudo pacman -Syu`).

### Building the packages yourself

PKGBUILDs live in `packaging/arch/`. Build the backend first, then your frontend:

```sh
git clone https://github.com/noas-slopware/loom
cd loom/packaging/arch/loomd && makepkg -si
cd ../loom-dms && makepkg -si     # or ../loom-qt, ../loom-gtk, ../loom-cli, ../loom-tui
cd ../arcd && makepkg -si         # optional: arcd and loom-arc
```

The `loomd` package builds and ships `libraat-endpoint.so`, so the built-in audio output works out of
the box. CI builds x86_64 and aarch64 (Arch Linux Ports ARMv8.2) packages alongside Flatpak and
AppImage bundles (`.github/workflows/ci.yml`).

## Flatpak and AppImage

`loom-dms` stays native (Arch) because it reads DMS's host theme files and connects to DMS's runtime socket for Dux
Lyrical Engine. The GNOME (`loom-gtk`) and KDE (`loom-kirigami`) frontends come as Flatpak and AppImage too.

### Flatpak

Every release also goes into a signed Flatpak repository with both apps, for x86_64 and aarch64. Install the one for
your desktop:

```sh
flatpak install --user https://noas-slopware.github.io/loom/flatpak/codes.noa.Loom.flatpakref          # GNOME
flatpak install --user https://noas-slopware.github.io/loom/flatpak/codes.noa.LoomKirigami.flatpakref  # KDE
```

This adds a `loom` remote, so `flatpak update` keeps Loom up to date. The runtime (`org.gnome.Platform//51` for
GNOME, `org.kde.Platform//6.11` for KDE) comes from Flathub.

The [Releases](https://github.com/noas-slopware/loom/releases) page also has single-file bundles (`gtk` or
`kirigami`, `x86_64` or `aarch64`). Those don't update by themselves:

```sh
flatpak remote-add --user --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
flatpak install --user Loom-gtk-x86_64.flatpak        # or Loom-kirigami-x86_64.flatpak
flatpak run codes.noa.Loom                            # or codes.noa.LoomKirigami
```

Each Flatpak ships `loomd`, `libraat-endpoint.so`, its frontend and `loom` (CLI) together; launching it starts
`loomd` inside the sandbox automatically. Loom ARC is in there too, with its own launcher entry (or `flatpak run
codes.noa.Loom --arc`).

To build from source instead (manifests live in `packaging/flatpak/`: `codes.noa.Loom.yml`, `codes.noa.LoomKirigami.yml`):

```sh
flatpak-builder --user --install --force-clean build-flatpak packaging/flatpak/codes.noa.Loom.yml
```

### AppImage

Download `Loom-{gtk,kirigami}-{x86_64,aarch64}.AppImage` from Releases, make it executable and run it:

```sh
chmod +x Loom-gtk-x86_64.AppImage
./Loom-gtk-x86_64.AppImage
```

The AppImages are built on Debian 13, so they run on any 64-bit system with glibc 2.41 or newer: Debian 13, Raspberry
Pi OS (64-bit), Ubuntu 25.04 and newer, and rolling distros like Arch. They use your system's OpenGL (libglvnd) and
X11 / Wayland client libraries; everything else is inside. They don't update by themselves.

`./Loom-gtk-x86_64.AppImage --arc` runs Loom ARC. The first time, it adds a small launcher file to
`~/.local/share/applications` so that your browser can hand the sign-in back to it.

To build one locally, do it on Debian 13 like CI does (`FRONTEND=gtk|kirigami`). GTK needs `build-stack.sh`, which
builds the newer GTK and libadwaita it bundles into `/opt/loom-stack`. Kirigami needs `build-style.sh` instead, which
replaces the installed KDE control style with one that has KDE's speed fix from 6.17:

```sh
sudo FRONTEND=gtk ./packaging/appimage/debian-deps.sh
sudo ./packaging/appimage/build-stack.sh
FRONTEND=gtk ./packaging/appimage/build-appimage.sh

sudo FRONTEND=kirigami ./packaging/appimage/debian-deps.sh
sudo ./packaging/appimage/build-style.sh
FRONTEND=kirigami ./packaging/appimage/build-appimage.sh
```

## Running

Just start your frontend. It starts `loomd` if it isn't running yet. To keep the backend up without
a window (for MPRIS or the built-in audio output), use the user unit:

```sh
systemctl --user enable --now loomd     # or arcd, for Loom ARC
```

Loom finds your Core on the local network. If it can't (Tailscale, another subnet), set the Core's
address in Settings, or set `LOOM_CORE_HOST`.

A new server is set up from Loom too: log it in to your Roon account, then add folders, streaming services and audio devices.
Later, services are under Settings → Services. Last.fm is the one that still has to be connected in Roon itself.

The [DMS Roon plugin](https://github.com/NoaHimesaka1873/dms-plugin-roon) knows about Loom too: its
"Open" button and search results open in whichever Loom frontend you have.

## Building from source

Needs CMake 3.28+, Ninja, libsystemd and nlohmann-json for the backend, the command line and the
terminal frontend (plus chafa and libjpeg-turbo for the terminal one). The backend (loomd) also needs TagLib (import and
export tags), libjpeg-turbo, libpng, giflib, libtiff and libwebp (the export's cover, as Roon's Imagoo decodes and
encodes it) and OpenSSL (HTTPS: web cover URLs and Roon's internet discovery of Roon OS devices and Roon Bridges). The Qt frontends need Qt 6.8+
(`qt6-base`, `qt6-declarative`; `qt6-shadertools` for DMS; KF6 Kirigami, Kirigami Addons, KConfig,
KColorScheme and KIconThemes for Plasma); GNOME needs GTK4, libadwaita, json-glib and libsoup 3.

`arcd` needs libsystemd, nlohmann-json, libsodium, libcurl, FFmpeg, PipeWire, alsa-lib, libsoxr, libbs2b, OpenSSL and zlib.

```sh
git submodule update --init     # the DMS frontend's widget library
cmake -B build -G Ninja -DRAAT_ENDPOINT_DIR=/path/to/raat-endpoint/src
cmake --build build
```

Everything builds by default; turn parts off with `-DLOOM_BUILD_DAEMON=OFF`, `-DLOOM_BUILD_ARC=OFF`,
`-DLOOM_BUILD_DMS_FRONTEND=OFF`, `-DLOOM_BUILD_KIRIGAMI_FRONTEND=OFF`, `-DLOOM_BUILD_GTK_FRONTEND=OFF`,
`-DLOOM_BUILD_CLI_FRONTEND=OFF`, `-DLOOM_BUILD_TUI_FRONTEND=OFF`, `-DLOOM_BUILD_TESTS=OFF`.
`-DLOOM_BUILD_QT_DAEMON=ON` also builds the old Qt backend as `loomd-qt`.
Without `libraat-endpoint.so` the backend still builds, just without the built-in audio output (`make lib PIPEWIRE=1 RAATFLECTOR=1` in
raat-endpoint's `src/` builds it).

The Android app is in `android/`. It needs JDK 21 and the Android SDK (platform 37.2, NDK 30.0.16248370, CMake 4.1.2):

```sh
cd android && ANDROID_HOME=~/Android/Sdk ./gradlew :app:assembleRelease
```

An APK you build is signed with your own debug key, so uninstall it before you switch to one from Releases, and the other
way round. Android won't update across keys.

Want to write your own frontend? The backend's socket protocol is in
[`docs/ipc-protocol.md`](docs/ipc-protocol.md), and what `arcd` does differently in [`docs/arc-ipc.md`](docs/arc-ipc.md).

## License

GPL-3.0-or-later. The app icon is Lucide's Spool (ISC, `assets/icons/LICENSE.lucide`). The Mastodon and Bluesky glyphs are from Simple Icons (CC0).
`loom-gtk` carries symbolic icons from GNOME's Adwaita icon theme (LGPL 3 or CC BY-SA 3.0, `src/frontends/gtk/icons/adwaita/`). 
`loom-dms` is built on Dux Modular Shell's widget library, dux-qml-common (MIT, `third_party/dux-qml-common`, a git submodule),
with the Quickshell types it needs from dux-qt-runtime (LGPL 3, `src/frontends/dms/quickshell`). The library's fonts come with
it: Material Symbols (Apache 2.0), Google Sans Flex, DM Serif Display, Notable and Gochi Hand (OFL) and FiraCode Nerd Font, licenses
next to them in `third_party/dux-qml-common/DCommon/assets/fonts/`. The player, Now Playing, the karaoke view, the mini player
and the pages' look come from [dux-music](https://github.com/Conava/dux-music) (MIT, `src/frontends/dms/LICENSE.dux-music`).

Loom ARC includes Apple's ALAC decoder (Apache 2.0, `third_party/alac/`). The Android app also includes libFLAC (BSD),
libusb (LGPL 2.1) and libsoxr (LGPL 2.1), with sources and licenses in `android/app/src/main/cpp/`, and libsodium (ISC)
through lazysodium (MPL 2.0). It lists them under Settings > Open source licenses.
