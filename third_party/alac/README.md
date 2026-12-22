# Apple ALAC decoder

Apple's reference ALAC decoder, the decoder sources of https://github.com/macosforge/alac (`codec/`), commit
`c38887c`, unchanged, under the Apache License 2.0 (`LICENSE`, the repository's license file; each file carries the
Apache header). arcd decodes ALAC with it, as Roon ARC does with `libapplealac.so` (docs/arc-protocol.md section 15):
FFmpeg's ALAC decoder rejects real files that this decoder plays.

Only the decoder is here; the encoder (`ALACEncoder.*`, `ag_enc.c`, `dp_enc.c`, `matrix_enc.c`) is not built or shipped.
