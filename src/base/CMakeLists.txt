# loom_base: the Qt-free foundation of loomd (sd-event loop, sockets, WebSocket client,
# QSettings-compatible INI, JSON accessors, paths, utilities). Links libsystemd only.
find_package(PkgConfig REQUIRED)
pkg_check_modules(LOOM_SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)
find_package(nlohmann_json 3.11 REQUIRED)

add_library(loom_base STATIC
    Bytes.h Bytes.cpp
    Strings.h Strings.cpp
    Json.h Json.cpp
    JsonWriter.h JsonWriter.cpp
    Log.h Log.cpp
    Signal.h
    Loop.h Loop.cpp
    Socket.h Socket.cpp
    Job.h Job.cpp
    JobSocket.h JobSocket.cpp
    WebSocket.h WebSocket.cpp
    IniSettings.h IniSettings.cpp
    Paths.h Paths.cpp
    System.h System.cpp
    Unicode.h Unicode.cpp UnicodeData.inc
    Locale.h Locale.cpp
)

# Included as "base/Loop.h": the include root is src/.
target_include_directories(loom_base PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(loom_base PUBLIC PkgConfig::LOOM_SYSTEMD nlohmann_json::nlohmann_json)
target_compile_options(loom_base PRIVATE -Wall -Wextra)
# qt_standard_project_setup() turns AUTOMOC on for every target; nothing here is Qt.
set_target_properties(loom_base PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF POSITION_INDEPENDENT_CODE ON)
