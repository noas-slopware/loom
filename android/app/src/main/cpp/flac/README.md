libFLAC 1.5.0 (Xiph.Org, BSD-3-Clause), decoder sources only, unchanged.

- Upstream: https://downloads.xiph.org/releases/flac/flac-1.5.0.tar.xz, sha256
  f2c1c76592a82ffff8413ba3c4a1299b6c7ab06c734dee03fd88630485c2b920 (checked against Xiph's SHA256SUMS.txt in the same
  directory and the checksum in the GitHub release notes of tag 1.5.0).
- License: COPYING.Xiph (each file keeps its header).
- Files: `src/libFLAC/` bitmath, bitreader, cpu, crc, fixed, format, lpc, md5, memory, stream_decoder (.c) and the
  private/protected headers and `deduplication/` fragments they include; `include/FLAC/` assert, export, format, ordinals, stream_decoder (.h);
  `include/share/` alloc, compat, endswap (.h). No encoder, metadata editing, Ogg or SIMD sources.
- `config.h` is written by hand (not from the tarball) in place of CMake's configure step: little-endian 64-bit
  targets, 64-bit bit reader words, no Ogg, no intrinsics.
- Used by `../flac_jni.cpp` (libarcflac.so) through the Media3 renderer `codes.noa.arc.player.flac.FlacAudioRenderer`
  (docs/arc-protocol.md section 15a): FLAC never reaches the platform's MediaCodec decoder while the library loads.
