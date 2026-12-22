/* libFLAC build configuration for Loom ARC's decoder-only build (libarcflac). Written by hand, not part of the
 * libFLAC 1.5.0 tarball: it stands in for CMake's config.h. Little-endian 64-bit targets only (arm64-v8a, x86_64
 * and the host build for tests), no Ogg (Media3's extractors unwrap Ogg FLAC), no SIMD intrinsics (plain C). */
#define CPU_IS_BIG_ENDIAN 0
#define CPU_IS_LITTLE_ENDIAN 1
#define WORDS_BIGENDIAN 0
#define ENABLE_64_BIT_WORDS 1
#define FLAC__HAS_OGG 0
#define FLAC__HAS_X86INTRIN 0
#define FLAC__HAS_NEONINTRIN 0
#define FLAC__HAS_A64NEONINTRIN 0
#define FLAC__NO_ASM 1
#define FLAC__NO_DLL 1
#define HAVE_LROUND 1
#define HAVE_STDINT_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UNISTD_H 1
#define HAVE_FSEEKO 1
#define HAVE_BSWAP16 1
#define HAVE_BSWAP32 1
#define PACKAGE_VERSION "1.5.0"
