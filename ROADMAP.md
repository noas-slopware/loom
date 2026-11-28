# Pre-release Roadmap (Loom)

## 1. Rebrand to Loom (Done)
- Renamed project, binary (`loom`), desktop ID (`codes.noa.Loom`), extension ID (`codes.noa.loom.<host>`), QML module (`Loom`), and UI strings from DuxRoon to **Loom**.
- Added Lucide Spool icon (ISC License) as `assets/icons/codes.noa.Loom.svg` with attribution in `assets/icons/LICENSE.lucide` and Settings -> About.

## 2. Full Backend / Frontend Separation (Done)
- Split into `src/core` (`loom_core`, Qt6::Core only), `src/daemon` (`loomd`, headless Qt6::Core/Network/WebSockets only, zero GUI/QML/Wayland deps), `src/client` (`loom_client`, shared `RemoteSource` + `RemotePagedModel`), and `src/frontends/dms` (`loom`, pure client of `loomd` with DMS-only `DmsLyrics`).
- Versioned JSON-over-Unix-socket IPC v1 on `/tmp/codes.noa.Loomd-<uid>` documented in `docs/ipc-protocol.md` and covered by `tst_ipc`.
- Updated `dms-plugin-roon` bridge to connect to and auto-spawn `loomd`.

## 3. Multi-Frontend Targets (Done)
- [x] **DMS (M3E / Qt Quick)** (`loom`): existing frontend, with DMS lyrics engine integration.
- [x] **GNOME (GTK4 / libadwaita)** (`loom-gtk`): pure GTK4 + libadwaita frontend in `src/frontends/gtk/` with zero Qt dependencies, connecting directly to `loomd` over IPC v1 (Roon lyrics only, no DMS lyrics engine).
- [x] **KDE Plasma + Plasma Mobile (unified Kirigami / Qt Quick)** (`loom-kirigami`): single adaptive Kirigami frontend in `src/frontends/kirigami/` covering both desktop Plasma and PlaMo (Roon lyrics only, no DMS lyrics engine). Breeze first, using standard `org.kde.desktop` / `Kirigami.Theme` semantic tokens so popular themes (Materia, WhiteSur, Kvantum, etc.) do not break.

## 4. Output Management & Native RAAT Endpoint (Done)
- [x] Embed `libraat-endpoint.so` (with PipeWire, ALSA, and RAATflector support) in `loomd` via CMake (`LOOM_ENABLE_RAAT_ENDPOINT`, toggleable in Settings -> Built-in Audio Output (RAAT) and in the Zone Picker popup).
- [x] Roon Audio Outputs management UI in Settings (grouped by RAAT server + networked devices, with Enable, Disable, Reset stuck device, Use zone, and Rename zone).
