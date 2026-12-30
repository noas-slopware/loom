# Loom Legacy

A remote for [Roon](https://roon.app) on Mac OS 9. A real one: it talks to your Roon Server by itself, over the network,
with nothing running in between.

It's [Loom](https://github.com/noas-slopware/loom) for Linux, squeezed into a Carbon app for the G3 and G4. Why? For fun.

Loom Legacy is unofficial and not made by Roon Labs. It speaks the Server's internal protocol (the one Roon's own apps use),
so there is no extension to enable, and a Roon update can break things until Loom catches up.

![Preferences: Audio, with "Let Roon play on this Mac" switched on](docs/images/loom-legacy-audio.png)

## What it does

- **Your whole library**: albums, artists, tracks, composers, compositions, genres, tags, playlists, folders, Focus and
  search, the streaming services your Server is signed in to, live radio, Listen Later and history.
- **Playing**: queue, zones and grouping, volume, MUSE, the signal path and lyrics that follow the music.
- **This Mac as a zone**: Roon can play through the Mac, to its own output or a USB DAC.
- **Editing and settings**: albums, tracks and artists, import and export, and most of Roon's own settings.
- **Your Year On Record**, Loom's own look back at your year.

It looks and works like a Mac OS 9 application, because it is one. System controls, your fonts and your Appearance settings,
every command in the menu bar, Balloon Help, and windows that remember where they were. Korean, Japanese and Chinese are drawn
in the system's own fonts. Emoji are pixel art.

Not in it: Loom ARC, and sharing to Mastodon and Bluesky.
[`docs/roon-parity-macos9.md`](docs/roon-parity-macos9.md) goes through it feature by feature.

## What you need

- A Power Mac, iMac, PowerBook or iBook with a G3 or G4. One app for both; it uses AltiVec where there is some.
- Mac OS 9.2.2 with CarbonLib 1.6 and QuickTime. Earlier versions of 9 may work, nobody has tried.
- Memory: it asks for 160 MB and doesn't start with less than 96 MB.
- A screen of 640 × 480 or more.
- A Roon Server on the same network, signed in to your Roon account.
- For titles in Korean, Japanese or Chinese, that language's kit from the Mac OS 9 CD. Without it you get question marks.

## Installing

1. Get `Loom-Legacy-….bin` from the [Releases](https://github.com/noas-slopware/loom/releases) page. Loom Legacy's have
   "Loom Legacy" in their title and a tag that starts with `legacy-`.
2. Bring it to the Mac as it is. It's a MacBinary file, so don't unpack it on another system.
3. Drop it on StuffIt Expander. Out comes **Loom Legacy**; put it where you like.

It finds your Server on the network. If it doesn't, click Choose a Roon Server and enter the address.

To remove it, throw away the app and the `Loom Legacy` folder in the Preferences folder.

## Playing on the Mac

1. Pick the output in the Sound control panel first. After changing it, switch the zone off and on again.
2. Edit > Preferences > Audio: tick **Let Roon play on this Mac**.
3. Enable the new device in the list below it, once.

It plays 16 bits in stereo, at the rates your output has. Roon converts everything else.

- Holding down a menu for more than about 5 seconds leaves a gap in the music. After 10 the Server gives up on the zone and
  has to find it again. Mac OS 9 does one thing at a time.
- It can't be grouped with other zones yet.

How it works, and what was measured: [`docs/macos9-output.md`](docs/macos9-output.md).

## How well it's tested

- Everything was built and tried in an emulated G3 and G4 with Mac OS 9.2.2.
- On real hardware: one Power Mac G4 (Mirrored Drive Doors, 2003), with a USB DAC. No real G3 yet. If you have one, tell us
  how it goes.
- Browsing, playback, queue, volume and MUSE were used against a real Roon Server. **Most of what changes the library or the
  Server was not** (saving edits, deleting, tags, playlists, backups, settings): the test builds refuse it, to spare a real
  library. The code that sends it is the same as in Loom for Linux. Have a Roon backup before you do big things.

Found a bug? [Open an issue](https://github.com/noas-slopware/loom/issues) and say that it's Loom Legacy, which Mac, and what
you did.

## Building

It's cross-compiled on Linux with [Retro68](https://github.com/autc04/Retro68) and Apple's Universal Interfaces, which can't be
passed on. [`packaging/macos9/README.md`](packaging/macos9/README.md) says what goes where.

This branch is Loom's whole source plus the parts for Mac OS 9: `src/base/os9/` (event loop, Open Transport, files),
`src/daemon2/raat-os9/` (sound) and `src/frontends/macos9/` (the interface, described in
[`docs/macos9-ui.md`](docs/macos9-ui.md)). Loom for Linux lives on the
[`senpai`](https://github.com/noas-slopware/loom/tree/senpai) branch, with a README of its own.

## License

GPL-3.0-or-later. The app contains [raat-endpoint](https://github.com/noas-slopware/raat-endpoint), Mbed TLS, TagLib,
libjpeg-turbo, libpng, libwebp, libtiff, giflib, zlib, Lua, cJSON, JSON for Modern C++ and SerenityOS's emoji. The icon is
Lucide's Spool. Their licenses are in `Loom-Legacy-licenses.txt`, next to the app on the Releases page.
