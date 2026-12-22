# libarcalac: Apple's ALAC reference decoder behind a small JNI layer (docs/arc-protocol.md section 15).
# libarcflac: Xiph's libFLAC decoder behind a small JNI layer (section 15a).
# libusb1.0 + libarcusb: the USB DAC driver (docs/arc-usb.md); libusb built from source, as ARC ships it.
cmake_minimum_required(VERSION 3.22)
project(arcalac C CXX)
add_library(arcalac SHARED
    alac_jni.cpp
    alac/ALACDecoder.cpp alac/ALACBitUtilities.c alac/ag_dec.c alac/dp_dec.c alac/matrix_dec.c alac/EndianPortable.c)
target_include_directories(arcalac PRIVATE alac)
target_compile_options(arcalac PRIVATE -O2 -fvisibility=hidden -Wno-unused-parameter -Wno-multichar)
target_link_options(arcalac PRIVATE -Wl,-z,max-page-size=16384)

# libarcflac: Xiph's libFLAC 1.5.0 (BSD, decoder sources only, unchanged, in flac/) behind a small JNI layer
# (docs/arc-protocol.md section 15a). FLAC never goes to the platform decoder while this library loads.
set(FLAC flac/src/libFLAC)
add_library(arcflac SHARED
    flac_jni.cpp
    ${FLAC}/bitmath.c ${FLAC}/bitreader.c ${FLAC}/cpu.c ${FLAC}/crc.c ${FLAC}/fixed.c ${FLAC}/format.c ${FLAC}/lpc.c
    ${FLAC}/md5.c ${FLAC}/memory.c ${FLAC}/stream_decoder.c)
target_include_directories(arcflac PRIVATE flac flac/include ${FLAC}/include)
target_compile_definitions(arcflac PRIVATE HAVE_CONFIG_H NDEBUG)
target_compile_options(arcflac PRIVATE -O2 -fvisibility=hidden)
set_source_files_properties(${FLAC}/bitmath.c ${FLAC}/bitreader.c ${FLAC}/cpu.c ${FLAC}/crc.c ${FLAC}/fixed.c ${FLAC}/format.c ${FLAC}/lpc.c
    ${FLAC}/md5.c ${FLAC}/memory.c ${FLAC}/stream_decoder.c PROPERTIES COMPILE_OPTIONS "-w")
target_link_libraries(arcflac PRIVATE m)
target_link_options(arcflac PRIVATE -Wl,-z,max-page-size=16384)

# libusb 1.0.30 (LGPL-2.1), unmodified sources in libusb/. The output name matches ARC's lib/<abi>/libusb1.0.so.
set(LIBUSB libusb/libusb)
add_library(usb1.0 SHARED
    ${LIBUSB}/core.c ${LIBUSB}/descriptor.c ${LIBUSB}/hotplug.c ${LIBUSB}/io.c ${LIBUSB}/strerror.c ${LIBUSB}/sync.c
    ${LIBUSB}/os/events_posix.c ${LIBUSB}/os/threads_posix.c ${LIBUSB}/os/linux_usbfs.c ${LIBUSB}/os/linux_netlink.c)
target_include_directories(usb1.0 PRIVATE libusb/android ${LIBUSB} ${LIBUSB}/os)
target_compile_options(usb1.0 PRIVATE -O2 -w)
target_link_libraries(usb1.0 PRIVATE log)
target_link_options(usb1.0 PRIVATE -Wl,-z,max-page-size=16384)

add_library(arcusb SHARED usbdac/uac_desc.cpp usbdac/usbdac.cpp usbdac/usbdac_jni.cpp)
target_include_directories(arcusb PRIVATE usbdac ${LIBUSB})
target_compile_options(arcusb PRIVATE -O2 -fvisibility=hidden -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(arcusb PRIVATE usb1.0 log)
target_link_options(arcusb PRIVATE -Wl,-z,max-page-size=16384)

# libarcmuse: MUSE DSP on the device (docs/arc-protocol.md 19), with libsoxr 0.1.3 (LGPL-2.1, soxr/) for the
# sample rate conversion. Used in front of both outputs (player/muse, player/usb).
set(SOXR soxr)
add_library(arcmuse SHARED
    muse/muse.cpp muse/muse_jni.cpp
    ${SOXR}/soxr.c ${SOXR}/data-io.c ${SOXR}/dbesi0.c ${SOXR}/filter.c ${SOXR}/fft4g64.c ${SOXR}/cr.c ${SOXR}/cr32.c ${SOXR}/cr64.c ${SOXR}/fft4g32.c)
target_include_directories(arcmuse PRIVATE muse ${SOXR})
set_source_files_properties(${SOXR}/soxr.c ${SOXR}/data-io.c ${SOXR}/dbesi0.c ${SOXR}/filter.c ${SOXR}/fft4g64.c ${SOXR}/cr.c ${SOXR}/cr32.c
    ${SOXR}/cr64.c ${SOXR}/fft4g32.c PROPERTIES COMPILE_OPTIONS "-DSOXR_LIB;-w")
target_compile_options(arcmuse PRIVATE -O2 -fvisibility=hidden)
target_link_libraries(arcmuse PRIVATE m)
target_link_options(arcmuse PRIVATE -Wl,-z,max-page-size=16384)
