# Loom Legacy

Loom for Mac OS 9.2.

One app for the G3 and the G4, cross-compiled on Linux. Tested on Mac OS 9.2.2.

## What isn't in this repository

Everything else lives in `$LOOM_OS9` (`~/.local/share/loom-macos9` when that isn't set). Apple's interfaces and Mac OS 9 itself can't be passed on, so CI can't build this.

| Where | What |
|---|---|
| `Retro68/` | [Retro68](https://github.com/autc04/Retro68) at `195f85470` with its submodules, and `retro68.patch` applied |
| `Retro68/InterfacesAndLibraries/` | Apple's Universal Interfaces from the MPW image that Retro68's README links to |
| `Retro68-build/` | the toolchain: `bash ../Retro68/build-toolchain.bash --no-68k --universal --ninja`, run in there |
| `medialibs/src-*` | zlib 1.3.1, libjpeg-turbo 3.2.1, libpng 1.6.59, libwebp 1.6.0, TagLib 2.3.2, libtiff 4.7.2 and giflib 5.2.2, as `src-zlib`, `src-jpeg`, `src-png`, `src-webp`, `src-taglib`, `src-tiff` and `src-gif` |
| `mbedtls/src` | Mbed TLS 3.6.8 |
| `raat-endpoint/` | [raat-endpoint](https://github.com/noas-slopware/raat-endpoint) 1.0.0. `src/daemon2/raat-os9/` stands in for its loop, sockets and outputs |

nlohmann/json comes from the build machine (`NLOHMANN` when it isn't `/usr/include/nlohmann`).

## Building

```sh
bash packaging/macos9/libs.sh                          # once; libs.sh jpeg png for some of them
bash packaging/macos9/build.sh NAME main.cpp [...]     # $LOOM_OS9/build/NAME.bin, a MacBinary file
```

The app itself:

```sh
LIBS="-lQuickTimeLib -lTextension" CREATOR=Loom TITLE="Loom Legacy" bash packaging/macos9/build.sh LoomLegacy $(cat packaging/macos9/interface.txt)
```

A release has the tag `legacy-v…`, with the version of the Loom it was made from. `bash packaging/macos9/licenses.sh` writes
`$LOOM_OS9/build/LoomLegacy-licenses.txt`, the notices of everything that is linked into the app. It goes next to it.

`sources.txt` lists the parts of Loom that go in, `interface.txt` the windows and views. `build.sh` takes `VERSION`, `FLAGS` (compiler flags), `LIBS` (`-lQuickTimeLib`) and `JOBS`.

The icon is Loom's own, drawn down to what the Finder takes. After a change to it (needs rsvg-convert and Pillow):

```sh
python3 tools/gen-macos9-icon.py assets/icons/codes.noa.Loom.svg packaging/macos9/icon.r
```

Flags for looking at problems:

- `-DLOOM_STEP_TRACE=50` logs everything that keeps the Mac from doing anything else for longer than 50 ms.

## Rules

- `-mcpu=750` for everything. Code that uses AltiVec has files of its own, and is called only when Gestalt says there is an AltiVec unit.
- `-mminimal-toc`: a table of contents holds 64 KB, and this program is bigger than that.
- The certificates come from the build machine's `/etc/ssl/certs/ca-certificates.crt`, by way of `tools/os9-roots.py`.
