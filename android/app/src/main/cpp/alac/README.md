Apple's ALAC reference decoder, decoder sources only, unchanged.

- Upstream: https://github.com/macosforge/alac, commit c38887c5c5e64a4b31108733bd79ca9b2496d987 (2016-05-11), directory `codec/`.
- License: Apache License 2.0 (LICENSE here; each file keeps its Apple header).
- Used by `../alac_jni.cpp` (libarcalac.so) through the Media3 renderer `codes.noa.arc.player.alac.AlacAudioRenderer`
  (docs/arc-protocol.md section 15: ARC ships the same decoder as libapplealac.so; FFmpeg's ALAC decoder fails on real files).
