cmake_minimum_required(VERSION 3.28)
project(Loom VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM)
    set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
endif()

option(LOOM_BUILD_DAEMON "Build headless loomd backend daemon" ON)
option(LOOM_BUILD_DMS_FRONTEND "Build DMS M3E Qt Quick frontend (loom)" ON)
option(LOOM_BUILD_KIRIGAMI_FRONTEND "Build unified Kirigami (KDE Plasma + Plasma Mobile) frontend (loom-kirigami)" ON)
option(LOOM_BUILD_GTK_FRONTEND "Build pure GTK4 / libadwaita GNOME frontend (loom-gtk)" ON)
option(LOOM_BUILD_CLI_FRONTEND "Build the Qt-free command-line client (loom, target loom-cli)" ON)
option(LOOM_BUILD_TUI_FRONTEND "Build the Qt-free terminal UI (loom-tui)" ON)
option(LOOM_BUILD_TOOLS "Build diagnostic probe tools" ON)
option(LOOM_BUILD_TESTS "Build unit tests" ON)
option(LOOM_QTFREE_DAEMON "Build the Qt-free loomd foundation (src/base, src/roon2) and its tests" OFF)
option(LOOM_ENABLE_RAAT_ENDPOINT "Embed libraat-endpoint.so for native RAAT audio playback" ON)
set(RAAT_ENDPOINT_DIR "" CACHE PATH "Optional prefix or build directory for libraat-endpoint.so and raat_endpoint.h")

if(LOOM_BUILD_DAEMON AND LOOM_ENABLE_RAAT_ENDPOINT)
    find_library(RAAT_ENDPOINT_LIBRARY
        NAMES raat-endpoint
        HINTS
            "${RAAT_ENDPOINT_DIR}"
            "${RAAT_ENDPOINT_DIR}/lib"
            "${RAAT_ENDPOINT_DIR}/build/host"
            "$ENV{HOME}/.local/lib"
            /usr/local/lib
            /usr/lib
    )
    find_path(RAAT_ENDPOINT_INCLUDE_DIR
        NAMES raat_endpoint.h
        HINTS
            "${RAAT_ENDPOINT_DIR}"
            "${RAAT_ENDPOINT_DIR}/include"
            "$ENV{HOME}/.local/include"
            /usr/local/include
            /usr/include
    )
    if(RAAT_ENDPOINT_LIBRARY AND RAAT_ENDPOINT_INCLUDE_DIR)
        set(LOOM_HAS_RAAT_ENDPOINT ON)
        message(STATUS "Loom RAAT endpoint: enabled (${RAAT_ENDPOINT_LIBRARY})")
    elseif(RAAT_ENDPOINT_DIR)
        message(FATAL_ERROR "Loom RAAT endpoint: RAAT_ENDPOINT_DIR=${RAAT_ENDPOINT_DIR} has no libraat-endpoint.so / raat_endpoint.h")
    else()
        set(LOOM_HAS_RAAT_ENDPOINT OFF)
        message(STATUS "Loom RAAT endpoint: libraat-endpoint.so or raat_endpoint.h not found (disabled)")
    endif()
else()
    set(LOOM_HAS_RAAT_ENDPOINT OFF)
endif()

set(_LOOM_NEED_QT OFF)
if(LOOM_BUILD_DAEMON OR LOOM_BUILD_DMS_FRONTEND OR LOOM_BUILD_KIRIGAMI_FRONTEND OR LOOM_BUILD_TOOLS OR LOOM_BUILD_TESTS)
    set(_LOOM_NEED_QT ON)
endif()

if(_LOOM_NEED_QT)
    set(_LOOM_QT_COMPS Core Network)
    if(LOOM_BUILD_DAEMON OR LOOM_BUILD_TOOLS OR LOOM_BUILD_TESTS)
        list(APPEND _LOOM_QT_COMPS WebSockets DBus)
    endif()
    find_package(Qt6 6.8 REQUIRED COMPONENTS ${_LOOM_QT_COMPS})
    qt_standard_project_setup(REQUIRES 6.8)
endif()

if(LOOM_BUILD_DAEMON OR LOOM_BUILD_TOOLS OR LOOM_BUILD_TESTS)
    add_subdirectory(src/roon)
endif()

if(_LOOM_NEED_QT)
    add_subdirectory(src/core)
endif()

if(LOOM_BUILD_DAEMON OR LOOM_BUILD_TOOLS OR LOOM_BUILD_TESTS)
    add_subdirectory(src/daemon)
endif()

if(LOOM_QTFREE_DAEMON OR LOOM_BUILD_CLI_FRONTEND OR LOOM_BUILD_TUI_FRONTEND)
    add_subdirectory(src/base)
endif()

if(LOOM_QTFREE_DAEMON)
    add_subdirectory(src/roon2)
    add_subdirectory(src/daemon2)
endif()

if(LOOM_BUILD_CLI_FRONTEND OR LOOM_BUILD_TUI_FRONTEND)
    add_subdirectory(src/client2)
endif()

if(LOOM_BUILD_DMS_FRONTEND OR LOOM_BUILD_KIRIGAMI_FRONTEND OR LOOM_BUILD_TESTS)
    add_subdirectory(src/client)
endif()

if(LOOM_BUILD_TOOLS)
    add_subdirectory(tools/probe)
    add_subdirectory(tools/gridcheck)
    add_subdirectory(tools/callprobe)
endif()

if(LOOM_BUILD_DMS_FRONTEND)
    add_subdirectory(src/frontends/dms)
endif()

if(LOOM_BUILD_KIRIGAMI_FRONTEND)
    add_subdirectory(src/frontends/kirigami)
endif()

if(LOOM_BUILD_GTK_FRONTEND)
    add_subdirectory(src/frontends/gtk)
endif()

if(LOOM_BUILD_CLI_FRONTEND)
    add_subdirectory(src/frontends/cli)
endif()

if(LOOM_BUILD_TUI_FRONTEND)
    add_subdirectory(src/frontends/tui)
endif()

if(LOOM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(LOOM_QTFREE_DAEMON)
    enable_testing()
    add_subdirectory(tests/qtfree)
endif()
