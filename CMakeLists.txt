cmake_minimum_required(VERSION 3.28)
project(Loom VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM)
    set(CMAKE_C_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
endif()

option(LOOM_BUILD_DAEMON "Build the loomd backend daemon (Qt-free: sd-event, sd-bus, nlohmann-json)" ON)
option(LOOM_BUILD_ARC "Build arcd, the Roon ARC client daemon (Qt-free)" ON)
option(LOOM_BUILD_QT_DAEMON "Build the old Qt loomd as loomd-qt (not installed)" OFF)
option(LOOM_BUILD_DMS_FRONTEND "Build DMS M3E Qt Quick frontend (loom-dms)" ON)
option(LOOM_BUILD_KIRIGAMI_FRONTEND "Build unified Kirigami (KDE Plasma + Plasma Mobile) frontend (loom-kirigami)" ON)
option(LOOM_BUILD_GTK_FRONTEND "Build pure GTK4 / libadwaita GNOME frontend (loom-gtk)" ON)
option(LOOM_BUILD_CLI_FRONTEND "Build the Qt-free command-line client (loom, target loom-cli)" ON)
option(LOOM_BUILD_TUI_FRONTEND "Build the Qt-free terminal UI (loom-tui)" ON)
option(LOOM_BUILD_TOOLS "Build diagnostic probe tools (need the Qt daemon library)" OFF)
option(LOOM_BUILD_TESTS "Build unit tests" ON)
option(LOOM_ENABLE_RAAT_ENDPOINT "Embed libraat-endpoint.so for native RAAT audio playback" ON)
set(RAAT_ENDPOINT_DIR "" CACHE PATH "Optional prefix or build directory for libraat-endpoint.so and raat_endpoint.h")

# The old Qt daemon and what is built on its library (tools, its Qt tests).
set(_LOOM_QT_DAEMON OFF)
if(LOOM_BUILD_QT_DAEMON OR LOOM_BUILD_TOOLS)
    set(_LOOM_QT_DAEMON ON)
endif()

if((LOOM_BUILD_DAEMON OR _LOOM_QT_DAEMON) AND LOOM_ENABLE_RAAT_ENDPOINT)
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

# Qt: the Qt frontends (DMS, Kirigami) and the old Qt daemon only. loomd, loom-gtk, loom and
# loom-tui never link it.
set(_LOOM_NEED_QT OFF)
if(LOOM_BUILD_DMS_FRONTEND OR LOOM_BUILD_KIRIGAMI_FRONTEND OR _LOOM_QT_DAEMON)
    set(_LOOM_NEED_QT ON)
endif()

if(_LOOM_NEED_QT)
    set(_LOOM_QT_COMPS Core Network)
    if(_LOOM_QT_DAEMON)
        list(APPEND _LOOM_QT_COMPS WebSockets DBus)
    endif()
    find_package(Qt6 6.8 REQUIRED COMPONENTS ${_LOOM_QT_COMPS})
    qt_standard_project_setup(REQUIRES 6.8)
endif()

if(_LOOM_QT_DAEMON)
    add_subdirectory(src/roon)
endif()

if(_LOOM_NEED_QT)
    add_subdirectory(src/core)
endif()

if(_LOOM_QT_DAEMON)
    add_subdirectory(src/daemon)
endif()

if(LOOM_BUILD_DAEMON OR LOOM_BUILD_ARC OR LOOM_BUILD_CLI_FRONTEND OR LOOM_BUILD_TUI_FRONTEND)
    add_subdirectory(src/base)
endif()

if(LOOM_BUILD_DAEMON)
    add_subdirectory(src/roon2)
endif()
if(LOOM_BUILD_DAEMON OR LOOM_BUILD_ARC)
    add_subdirectory(src/daemon2)   # loomd, and the server library arcd shares with it
endif()

if(LOOM_BUILD_ARC)
    add_subdirectory(src/arcd)
endif()

if(LOOM_BUILD_CLI_FRONTEND OR LOOM_BUILD_TUI_FRONTEND)
    add_subdirectory(src/client2)
endif()

if(LOOM_BUILD_DMS_FRONTEND OR LOOM_BUILD_KIRIGAMI_FRONTEND OR (LOOM_BUILD_TESTS AND _LOOM_QT_DAEMON))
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

if(LOOM_BUILD_TESTS AND _LOOM_NEED_QT)
    enable_testing()
    add_subdirectory(tests)
endif()

if(LOOM_BUILD_TESTS AND LOOM_BUILD_DMS_FRONTEND)
    enable_testing()
    add_subdirectory(tests/dms)
endif()

if(LOOM_BUILD_TESTS AND LOOM_BUILD_DAEMON)
    enable_testing()
    add_subdirectory(tests/qtfree)
endif()

# docs/arc-ipc.md has a line for every call, prop, list and model of loomd and arcd. Only reads sources, so it runs
# whichever daemon is built: a new loomd call fails here too.
if(LOOM_BUILD_TESTS AND (LOOM_BUILD_DAEMON OR LOOM_BUILD_ARC))
    enable_testing()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME arc_ipc_map COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/tools/arc/check-ipc-map.py)
endif()

if(LOOM_BUILD_TESTS AND LOOM_BUILD_ARC)
    enable_testing()
    add_subdirectory(tests/arc)
endif()
