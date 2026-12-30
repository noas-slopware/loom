# Qt-free tests (built with loomd, LOOM_BUILD_DAEMON). Nothing here may link Qt: `readelf -d` on each binary must
# show no libQt6*.

add_executable(tst_intern2 tst_intern2.cpp Harness.h)
target_link_libraries(tst_intern2 PRIVATE loom_roon2)
target_compile_definitions(tst_intern2 PRIVATE LOOM_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/../data")
set_target_properties(tst_intern2 PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME tst_intern2 COMMAND tst_intern2)

add_executable(tst_editcalls2 tst_editcalls2.cpp Harness.h)
target_link_libraries(tst_editcalls2 PRIVATE loom_roon2)
set_target_properties(tst_editcalls2 PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME tst_editcalls2 COMMAND tst_editcalls2)

add_executable(tst_base tst_base.cpp Harness.h)
target_link_libraries(tst_base PRIVATE loom_base)
target_compile_definitions(tst_base PRIVATE LOOM_QTFREE_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
set_target_properties(tst_base PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME tst_base COMMAND tst_base)

add_executable(tst_focus2 tst_focus2.cpp Harness.h)
target_link_libraries(tst_focus2 PRIVATE loom_roon2)
set_target_properties(tst_focus2 PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME tst_focus2 COMMAND tst_focus2)

add_executable(tst_tags2 tst_tags2.cpp Harness.h)
target_link_libraries(tst_tags2 PRIVATE loom_roon2)
set_target_properties(tst_tags2 PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME tst_tags2 COMMAND tst_tags2)

# Parity round 2, agent H: FSE messages, MediaFile, signatures, tags read / written as Roon does (offline).
add_executable(tst_import2 tst_import2.cpp Harness.h)
target_link_libraries(tst_import2 PRIVATE loom_daemon2)
target_compile_definitions(tst_import2 PRIVATE LOOM_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
set_target_properties(tst_import2 PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME tst_import2 COMMAND tst_import2)

# Parity round 3, agent I: export naming and cover, DSF / DSDIFF / Wave64 against libroonmedia, internet discovery (offline).
add_executable(tst_yearonrecord tst_yearonrecord.cpp Harness.h)
target_link_libraries(tst_yearonrecord PRIVATE loom_daemon2)
target_compile_definitions(tst_yearonrecord PRIVATE LOOM_QTFREE_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
set_target_properties(tst_yearonrecord PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME tst_yearonrecord COMMAND tst_yearonrecord)
add_executable(tst_backdrop tst_backdrop.cpp Harness.h)
target_include_directories(tst_backdrop PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(tst_backdrop PRIVATE LOOM_GTK_STYLE="${PROJECT_SOURCE_DIR}/src/frontends/gtk/style.cpp")
target_link_libraries(tst_backdrop PRIVATE loom_daemon2)
set_target_properties(tst_backdrop PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME tst_backdrop COMMAND tst_backdrop)
# GTK's picture loader, where the build machine has GTK. No display needed.
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(LOOM_TST_GTK IMPORTED_TARGET gtk4 libsoup-3.0)
endif()
if(LOOM_TST_GTK_FOUND)
    add_executable(tst_artloader tst_artloader.cpp Harness.h ${PROJECT_SOURCE_DIR}/src/frontends/gtk/ArtLoader.cpp)
    target_include_directories(tst_artloader PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_link_libraries(tst_artloader PRIVATE PkgConfig::LOOM_TST_GTK)
    set_target_properties(tst_artloader PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME tst_artloader COMMAND tst_artloader)
endif()
add_executable(tst_soundtrack tst_soundtrack.cpp Harness.h)
target_link_libraries(tst_soundtrack PRIVATE loom_daemon2)
set_target_properties(tst_soundtrack PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME tst_soundtrack COMMAND tst_soundtrack)
# Private PipeWire + WirePlumber, never the user's session.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME gtk_icons COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/gtk_icons.py ${PROJECT_SOURCE_DIR})
add_test(NAME soundtrack_pipewire COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/soundtrack_pipewire.py $<TARGET_FILE:tst_soundtrack>)
set_tests_properties(soundtrack_pipewire PROPERTIES TIMEOUT 90)

add_executable(tst_media2 tst_media2.cpp Harness.h)
target_link_libraries(tst_media2 PRIVATE loom_daemon2)
target_compile_definitions(tst_media2 PRIVATE LOOM_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
set_target_properties(tst_media2 PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME tst_media2 COMMAND tst_media2)

add_executable(tst_daemon2 tst_daemon2.cpp Harness.h)
target_link_libraries(tst_daemon2 PRIVATE loom_daemon2)
target_compile_definitions(tst_daemon2 PRIVATE LOOM_QTFREE_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data"
                                               LOOMD2_PATH="$<TARGET_FILE:loomd2>")
add_dependencies(tst_daemon2 loomd2)
set_target_properties(tst_daemon2 PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
# loomd2 starts Roon discovery (SOOD multicast + broadcast): every test that runs it does so inside a
# private network namespace (netns-run.sh; exit 77 = skipped when user namespaces are unavailable).
set(LOOM_NETNS_RUN ${CMAKE_CURRENT_SOURCE_DIR}/netns-run.sh)
add_test(NAME tst_daemon2 COMMAND ${LOOM_NETNS_RUN} $<TARGET_FILE:tst_daemon2>)
set_tests_properties(tst_daemon2 PROPERTIES SKIP_RETURN_CODE 77)

# MPRIS on a private bus only: dbus-run-session starts one for the test (it refuses the session bus).
add_executable(tst_mpris2 tst_mpris2.cpp Harness.h)
target_link_libraries(tst_mpris2 PRIVATE loom_daemon2)
set_target_properties(tst_mpris2 PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
find_program(LOOM_DBUS_RUN_SESSION dbus-run-session)
if(LOOM_DBUS_RUN_SESSION)
    add_test(NAME tst_mpris2 COMMAND ${LOOM_DBUS_RUN_SESSION} -- $<TARGET_FILE:tst_mpris2>)
endif()

# The golden transcript's oracle: the Qt DaemonServer, recorded (golden/ipc_golden_qt.cpp). The one
# Qt binary under tests/qtfree, built only when the Qt daemon library is. ipc_golden re-records and
# compares DaemonServer2 with that fresh recording; data/ipc-golden.jsonl is the checked-in copy
# tst_daemon2 uses on its own. Regenerate it with
#   ipc_golden_qt data/ipc-golden-script.jsonl data/ipc-golden.jsonl /tmp
if(TARGET loom_daemon_lib)
    add_executable(ipc_golden_qt golden/ipc_golden_qt.cpp)
    target_link_libraries(ipc_golden_qt PRIVATE loom_daemon_lib)
    add_test(NAME ipc_golden_record
             COMMAND ipc_golden_qt ${CMAKE_CURRENT_SOURCE_DIR}/data/ipc-golden-script.jsonl
                     ${CMAKE_CURRENT_BINARY_DIR}/ipc-golden-fresh.jsonl /tmp)
    set_tests_properties(ipc_golden_record PROPERTIES FIXTURES_SETUP ipc_golden)
    add_test(NAME ipc_golden COMMAND ${LOOM_NETNS_RUN} $<TARGET_FILE:tst_daemon2> goldenTranscript)
    set_tests_properties(ipc_golden PROPERTIES FIXTURES_REQUIRED ipc_golden SKIP_RETURN_CODE 77
                         ENVIRONMENT LOOM_GOLDEN=${CMAKE_CURRENT_BINARY_DIR}/ipc-golden-fresh.jsonl)
endif()

# A fake Roon Core (SOOD, broker, extension API) on 127.0.0.1 for process tests.
add_library(loom_fakecore STATIC fakecore/FakeCore.h fakecore/FakeCore.cpp fakecore/Scenario.h fakecore/Scenario.cpp)
target_include_directories(loom_fakecore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(loom_fakecore PUBLIC loom_roon2)
set_target_properties(loom_fakecore PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# loomd2 against the fake Core, compared step by step with data/live-golden.json (the Qt loomd's recording). Inside a private network namespace only.
add_executable(tst_live2 tst_live2.cpp Harness.h)
target_link_libraries(tst_live2 PRIVATE loom_fakecore loom_daemon2)   # loom_daemon2: RoonMedia2 for the export test
target_compile_definitions(tst_live2 PRIVATE LOOM_QTFREE_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data"
                                             LOOMD2_PATH="$<TARGET_FILE:loomd2>")
add_dependencies(tst_live2 loomd2)
set_target_properties(tst_live2 PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
# One ctest entry per case (each starts its own fake Core and daemons, 11 s to 2 min): each keeps its own hang guard and
# `ctest -j` runs them side by side. The names come from the sources, so a new TEST_CASE is picked up on reconfigure.
file(GLOB LOOM_LIVE2_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tst_live2.cpp ${CMAKE_CURRENT_SOURCE_DIR}/tst_live2_*.inc)
set(LOOM_LIVE2_CASES "")
foreach(src IN LISTS LOOM_LIVE2_SOURCES)
    file(STRINGS ${src} lines REGEX "^TEST_CASE\\([A-Za-z0-9_]+\\)")
    foreach(line IN LISTS lines)
        string(REGEX REPLACE "^TEST_CASE\\(([A-Za-z0-9_]+)\\).*" "\\1" name "${line}")
        list(APPEND LOOM_LIVE2_CASES ${name})
    endforeach()
endforeach()
foreach(name IN LISTS LOOM_LIVE2_CASES)
    add_test(NAME tst_live2.${name} COMMAND ${LOOM_NETNS_RUN} $<TARGET_FILE:tst_live2> ${name})
    set_tests_properties(tst_live2.${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
endforeach()
