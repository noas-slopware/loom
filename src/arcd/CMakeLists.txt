# arcd: the Roon ARC client daemon (docs/arc-ipc.md, docs/arcd-ipc.md). Qt-free, on loomd's server library.
find_package(PkgConfig REQUIRED)
pkg_check_modules(ARC_SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)
pkg_check_modules(ARC_SODIUM REQUIRED IMPORTED_TARGET libsodium)
pkg_check_modules(ARC_CURL REQUIRED IMPORTED_TARGET libcurl)
pkg_check_modules(ARC_FFMPEG REQUIRED IMPORTED_TARGET libavformat libavcodec libswresample libavutil)
pkg_check_modules(ARC_PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
pkg_check_modules(ARC_ALSA REQUIRED IMPORTED_TARGET alsa)      # exclusive output
pkg_check_modules(ARC_SOXR REQUIRED IMPORTED_TARGET soxr)      # MUSE sample rate conversion
pkg_check_modules(ARC_BS2B REQUIRED IMPORTED_TARGET libbs2b)   # MUSE crossfeed
find_package(OpenSSL REQUIRED)
find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

# Apple's reference ALAC decoder (Apache 2.0, unchanged sources): arcd decodes ALAC with it, never with FFmpeg's,
# which rejects real files.
set(ALAC_DIR ${PROJECT_SOURCE_DIR}/third_party/alac)
add_library(applealac STATIC
    ${ALAC_DIR}/ALACDecoder.cpp ${ALAC_DIR}/ALACBitUtilities.c ${ALAC_DIR}/EndianPortable.c ${ALAC_DIR}/ag_dec.c
    ${ALAC_DIR}/dp_dec.c ${ALAC_DIR}/matrix_dec.c)
target_include_directories(applealac SYSTEM PUBLIC ${ALAC_DIR})
if(CMAKE_C_BYTE_ORDER STREQUAL "LITTLE_ENDIAN")
    # EndianPortable.c only knows x86 as little-endian; aarch64 needs telling.
    target_compile_definitions(applealac PRIVATE TARGET_RT_LITTLE_ENDIAN=1)
endif()
target_compile_options(applealac PRIVATE -w)

add_library(arc_core STATIC
    arc/AppConstants.cpp arc/ArtistNames.cpp arc/Cloud.cpp arc/Config.cpp arc/Core.cpp arc/Crypto.cpp arc/Downloads.cpp arc/Environment.cpp
    arc/History.cpp arc/Hls.cpp arc/Http.cpp arc/Images.cpp arc/Library.cpp arc/Multipart.cpp arc/Muse.cpp
    arc/Session.cpp arc/Store.cpp arc/Sync.cpp
    ipc/Server.cpp
    loom/Account.cpp loom/Browsers.cpp loom/Focus.cpp loom/IdModel.cpp loom/ImageServer.cpp loom/LoomApi.cpp loom/AlbumPage.cpp loom/ArtistPage.cpp loom/BrowseTab.cpp loom/WorkPage.cpp loom/Lists.cpp loom/Folders.cpp loom/Radio.cpp loom/Home.cpp loom/Shelves.cpp loom/Play.cpp loom/Items.cpp loom/Menus.cpp loom/Edits.cpp loom/Search.cpp loom/Markers.cpp loom/NowPlaying.cpp loom/Playback.cpp loom/Rows.cpp
    player/Alsa.cpp player/AppleAlac.cpp player/AudioQueue.cpp player/Decoder.cpp player/Dsp.cpp player/HttpSource.cpp player/Mpris.cpp player/Outputs.cpp
    player/Player.cpp player/Reservation.cpp player/Sink.cpp player/StreamLease.cpp)
target_include_directories(arc_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(arc_core PUBLIC loom_daemon_server applealac PkgConfig::ARC_SYSTEMD PkgConfig::ARC_SODIUM
    PkgConfig::ARC_CURL PkgConfig::ARC_FFMPEG PkgConfig::ARC_PIPEWIRE PkgConfig::ARC_ALSA PkgConfig::ARC_SOXR PkgConfig::ARC_BS2B
    OpenSSL::SSL OpenSSL::Crypto ZLIB::ZLIB Threads::Threads)
target_compile_definitions(arc_core PUBLIC ARCD_VERSION="${PROJECT_VERSION}")
target_compile_options(arc_core PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)

add_executable(arcd main.cpp)
target_link_libraries(arcd PRIVATE arc_core)
set_target_properties(applealac arc_core arcd PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF POSITION_INDEPENDENT_CODE ON)

install(TARGETS arcd RUNTIME DESTINATION bin)
install(FILES ${PROJECT_SOURCE_DIR}/packaging/arcd.desktop DESTINATION share/applications)   # roonarc: links, the sign-in
install(FILES ${PROJECT_SOURCE_DIR}/packaging/systemd/arcd.service DESTINATION lib/systemd/user)
