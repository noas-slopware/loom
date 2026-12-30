# loom_daemon_server: the half of loomd that knows nothing about Roon's protocols, shared with arcd: the IPC v1 server,
# props and models, zones and the playback clock (DaemonState), settings, sorts and views (Controller). Links loom_base only.
add_library(loom_daemon_server STATIC
    Ipc.h Ipc.cpp
    PropStore.h PropStore.cpp LateFree.h LateFree.cpp
    Models.h Models.cpp
    DaemonState.h DaemonState.cpp
    Calls2.h Calls2.cpp
    DaemonServer2.h DaemonServer2.cpp
    Controller.h Controller.cpp
    Instance.h Instance.cpp
    live/PlayActions2.h live/PlayActions2.cpp
    live/ItemMenu2.h live/ItemMenu2.cpp
)
# Included as "daemon2/DaemonServer2.h": the include root is src/.
target_include_directories(loom_daemon_server PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(loom_daemon_server PUBLIC loom_base)
target_compile_options(loom_daemon_server PRIVATE -Wall -Wextra)
set_target_properties(loom_daemon_server PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF POSITION_INDEPENDENT_CODE ON)

if(NOT LOOM_BUILD_DAEMON)
    return()   # only arcd is built
endif()

# loom_daemon2: loomd's services without Qt (phase 2a): the IPC v1 server, props and models, the
# extension link over moo2, MPRIS on sd-bus, the embedded RAAT endpoint and main's startup logic.
# The Roon source (LiveSource and the RoonController logic) plugs in through DaemonState.h in
# phase 2b. Nothing here may link Qt: `readelf -d` on every binary must show no libQt6*.

# libraat-endpoint: found by the top level when the Qt daemon is built; look for it here otherwise.
if(LOOM_ENABLE_RAAT_ENDPOINT AND NOT LOOM_HAS_RAAT_ENDPOINT)
    find_library(RAAT_ENDPOINT_LIBRARY NAMES raat-endpoint
        HINTS "${RAAT_ENDPOINT_DIR}" "${RAAT_ENDPOINT_DIR}/lib" "${RAAT_ENDPOINT_DIR}/build/host" "$ENV{HOME}/.local/lib" /usr/local/lib /usr/lib)
    find_path(RAAT_ENDPOINT_INCLUDE_DIR NAMES raat_endpoint.h
        HINTS "${RAAT_ENDPOINT_DIR}" "${RAAT_ENDPOINT_DIR}/include" "$ENV{HOME}/.local/include" /usr/local/include /usr/include)
    if(RAAT_ENDPOINT_LIBRARY AND RAAT_ENDPOINT_INCLUDE_DIR)
        set(LOOM_HAS_RAAT_ENDPOINT ON)
    endif()
endif()

add_library(loom_daemon2 STATIC
    MprisService2.h MprisService2.cpp
    RaatEndpointManager2.h RaatEndpointManager2.cpp
    Daemon2.h Daemon2.cpp
    live/PagedQuery2.h live/PagedQuery2.cpp
    live/LiveRows2.h
    live/LiveSource2.h
    live/LiveSource2Core.cpp
    live/LiveSource2Connect.cpp
    live/LiveSource2Lists.cpp
    live/LiveSource2Home.cpp
    live/LiveSource2Commands.cpp
    live/LiveSource2Search.cpp
    live/LiveSource2Folders.cpp
    live/LiveMuse2.cpp
    live/LiveCoreSettings2.cpp
    live/LiveDeviceSetup2.cpp
    live/LiveSettingsMore2.cpp
    live/LiveAccount2.cpp
    live/LiveMore2.cpp
    live/LiveSelection2.cpp
    live/LiveUpdates2.cpp
    live/LiveEdit2.cpp
    live/LiveEditors2.h live/LiveEditors2.cpp live/LiveMappings2.cpp live/LiveIdentify2.cpp live/LiveAlbumizer2.cpp
    live/LiveRadio2.cpp
    live/LiveStorage2.cpp
    live/LiveDiscover2.cpp
    live/LiveViews2.cpp
    live/LiveFocus2.cpp
    live/AlertTexts2.cpp
    live/LiveCatalog2.cpp
    live/LiveShell2.cpp
    live/LiveShare2.cpp
    live/LiveLink2.cpp
    live/LiveImport2.cpp
    live/LiveExport2.cpp
    live/RoonMedia2.h live/RoonMedia2.cpp live/ExportNaming2.h live/ExportNaming2.cpp live/ExportCover2.h live/ExportCover2.cpp live/Http1.h live/Http1.cpp live/HttpFetch2.h live/HttpFetch2.cpp live/RoonDiscovery2.h live/RoonDiscovery2.cpp
    live/MusicTags2.h live/MusicTags2.cpp
    live/LiveBookmarks2.h live/LiveBookmarks2.cpp live/LiveBookmarkPages2.cpp
    live/LivePlay2.cpp
    live/LiveTransport2.cpp
    live/LiveDiscography2.cpp
    live/SignalPath2.h live/SignalPath2.cpp live/SignalPathTexts2.inc
    live/LiveDetail2.cpp
    live/LiveHomeMore2.cpp
    live/LiveBrowse2.cpp
    live/HomeTexts2.h
    live/FeatureTexts2.h live/FeatureTexts2.cpp live/DocumentPreview2.h live/DocumentPreview2.cpp live/LiveFeatures2.cpp
    live/YearOnRecord2.h live/YearOnRecord2.cpp live/LiveYearOnRecord2.cpp
    live/Soundtrack2.h live/Soundtrack2.cpp live/SoundPipeWire2.cpp
    live/LiveNpEssentials2.h live/LiveNpEssentials2.cpp
    live/RowExtras2.h live/RowExtras2.cpp live/Xlsx2.h live/Xlsx2.cpp
)

target_include_directories(loom_daemon2 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
# TagLib: reading and writing file tags for import / export (live/RoonMedia2.cpp).
find_package(PkgConfig REQUIRED)
pkg_check_modules(LOOM_TAGLIB REQUIRED IMPORTED_TARGET taglib)
# The export's cover (live/ExportCover2.cpp): Imagoo's decoders and JPEG encoder are libjpeg-turbo, libpng, giflib,
# libtiff and libwebp in Roon too.
pkg_check_modules(LOOM_IMAGES REQUIRED IMPORTED_TARGET libjpeg libpng libtiff-4 libwebp)
# HTTPS (live/HttpFetch2.cpp: covers on web URLs, Roon's internet discovery): OpenSSL with the system CA store.
pkg_check_modules(LOOM_OPENSSL REQUIRED IMPORTED_TARGET openssl)
# The music behind Year On Record (live/SoundPipeWire2.cpp).
pkg_check_modules(LOOM_PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
find_library(LOOM_GIF_LIBRARY gif REQUIRED)
find_path(LOOM_GIF_INCLUDE gif_lib.h REQUIRED)
target_include_directories(loom_daemon2 PRIVATE ${LOOM_GIF_INCLUDE})
target_link_libraries(loom_daemon2 PUBLIC loom_daemon_server loom_roon2 PkgConfig::LOOM_TAGLIB PkgConfig::LOOM_IMAGES PkgConfig::LOOM_OPENSSL PkgConfig::LOOM_PIPEWIRE ${LOOM_GIF_LIBRARY})
if(LOOM_HAS_RAAT_ENDPOINT)
    target_compile_definitions(loom_daemon2 PRIVATE LOOM_HAS_RAAT_ENDPOINT=1)
    target_include_directories(loom_daemon2 PRIVATE "${RAAT_ENDPOINT_INCLUDE_DIR}")
    target_link_libraries(loom_daemon2 PUBLIC "${RAAT_ENDPOINT_LIBRARY}")
endif()
target_compile_options(loom_daemon2 PRIVATE -Wall -Wextra)
set_target_properties(loom_daemon2 PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF POSITION_INDEPENDENT_CODE ON)
target_precompile_headers(loom_daemon2 PRIVATE
    <nlohmann/json.hpp>
    <string>
    <vector>
    <map>
    <unordered_map>
    <functional>
    <memory>
    <optional>
    <format>
    <base/Json.h>
    <base/Strings.h>
)

# loomd (target loomd2 so the old Qt daemon's loomd-qt can sit next to it in a test build).
add_executable(loomd2 main2.cpp)
target_compile_definitions(loomd2 PRIVATE LOOM_VERSION="${PROJECT_VERSION}")
target_link_libraries(loomd2 PRIVATE loom_daemon2)
target_compile_options(loomd2 PRIVATE -Wall -Wextra)
set_target_properties(loomd2 PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF OUTPUT_NAME loomd)

install(TARGETS loomd2 RUNTIME DESTINATION bin)
install(FILES ${PROJECT_SOURCE_DIR}/packaging/loomd-open.desktop DESTINATION share/applications)   # roon: links, the sign-in
install(FILES ${PROJECT_SOURCE_DIR}/assets/icons/codes.noa.Loom.svg DESTINATION share/icons/hicolor/scalable/apps)
install(FILES ${PROJECT_SOURCE_DIR}/assets/icons/LICENSE.lucide DESTINATION share/licenses/loomd)
install(FILES ${PROJECT_SOURCE_DIR}/packaging/systemd/loomd.service DESTINATION lib/systemd/user)
