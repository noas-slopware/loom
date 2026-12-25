# loom-tui: the Qt-free full-screen terminal client of loomd. Images: libchafa (sixel, iTerm2,
# symbols) and libjpeg-turbo (decoding: libchafa takes raw pixels only).
find_package(PkgConfig REQUIRED)
pkg_check_modules(LOOM_TUI_DEPS REQUIRED IMPORTED_TARGET chafa libturbojpeg)

add_executable(loom-tui
    main.cpp
    Term.h Term.cpp
    Screen.h Screen.cpp
    Images.h Images.cpp
    App.h App.cpp
    Views.cpp
    Browse.cpp
    Panels.cpp
    Menus.cpp
    Select.cpp
    Queue.cpp
    Playback.cpp
    Zones.cpp
    Settings.cpp
    Muse.cpp
    Streaming.cpp
    Search.cpp
    Shell.cpp
    Focus.cpp
    Home.cpp
    NowPlaying.cpp
    Pages.cpp
    Editors.cpp
    Albumizer.cpp
    Identify.cpp
    EditorsMore.cpp
    Detail.cpp
    SettingsMore.cpp
    Arc.cpp
    SignIn.cpp
    YearOnRecord.cpp
    ArcMuse.cpp
)
set_target_properties(loom-tui PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_definitions(loom-tui PRIVATE LOOM_VERSION="${PROJECT_VERSION}")
target_link_libraries(loom-tui PRIVATE loom_client2 PkgConfig::LOOM_TUI_DEPS)
target_compile_options(loom-tui PRIVATE -Wall -Wextra)
target_precompile_headers(loom-tui PRIVATE
    <nlohmann/json.hpp>
    <string>
    <vector>
    <functional>
    <base/Json.h>
)

include(GNUInstallDirs)
install(TARGETS loom-tui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES loom-tui.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
install(FILES ${PROJECT_SOURCE_DIR}/codes.noa.LoomTui.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
if(LOOM_BUILD_ARC)
    install(FILES ${PROJECT_SOURCE_DIR}/codes.noa.LoomTui.Arc.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
endif()
