qt_add_library(loom_daemon_lib STATIC
    PagedQuery.h PagedQuery.cpp
    PublicLink.h PublicLink.cpp
    LiveSource.h LiveSource.cpp LiveFocus.cpp LiveMuse.cpp LiveRadio.cpp LiveStorage.cpp LiveUpdates.cpp
    LiveEdit.cpp LiveCoreSettings.cpp LiveDiscover.cpp LiveRows.h LiveViews.cpp LiveMore.cpp
    DaemonServer.h DaemonServer.cpp
    RaatEndpointManager.h RaatEndpointManager.cpp
    MprisService.h MprisService.cpp
)

target_include_directories(loom_daemon_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(loom_daemon_lib PUBLIC loom_core loom_roon Qt6::Core Qt6::Network Qt6::WebSockets Qt6::DBus)
if(LOOM_HAS_RAAT_ENDPOINT)
    target_compile_definitions(loom_daemon_lib PUBLIC LOOM_HAS_RAAT_ENDPOINT=1)
    target_include_directories(loom_daemon_lib PRIVATE "${RAAT_ENDPOINT_INCLUDE_DIR}")
    target_link_libraries(loom_daemon_lib PUBLIC "${RAAT_ENDPOINT_LIBRARY}")
endif()
target_compile_options(loom_daemon_lib PRIVATE -Wall -Wextra)

# The old Qt loomd, kept as the Qt-free daemon's test oracle (tests/qtfree). Not installed.
if(LOOM_BUILD_QT_DAEMON)
    qt_add_executable(loomd-qt main.cpp)
    target_compile_definitions(loomd-qt PRIVATE LOOM_VERSION="${PROJECT_VERSION}")
    target_link_libraries(loomd-qt PRIVATE loom_daemon_lib)
    target_compile_options(loomd-qt PRIVATE -Wall -Wextra)
endif()
