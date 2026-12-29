add_executable(arc-unit unit/unit.cpp)
target_link_libraries(arc-unit PRIVATE arc_core)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_executable(arc-fake-system-bus unit/fake_system_bus.cpp)
target_link_libraries(arc-fake-system-bus PRIVATE loom_base)

add_executable(arc-decode-test unit/decode_test.cpp)
target_link_libraries(arc-decode-test PRIVATE arc_core)

# The sound card reservation, on a bus of its own.
add_executable(arc-reserve-test unit/reserve_test.cpp)
target_link_libraries(arc-reserve-test PRIVATE arc_core)
add_test(NAME arc_reserve COMMAND dbus-run-session -- $<TARGET_FILE:arc-reserve-test>)

add_test(NAME arc_unit COMMAND arc-unit all)
add_test(NAME arc_alac_decode COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/unit/decode_test.py $<TARGET_FILE:arc-decode-test>)
set_tests_properties(arc_alac_decode PROPERTIES TIMEOUT 300)
add_test(NAME arc_unit_mock_vectors COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/unit/check_mock_vectors.py $<TARGET_FILE:arc-unit>)

set(ARC_INTEGRATION_TESTS login login_challenge home_page album_page play_flac integers play_hls play_tidal gapless seek seek_hls
    sync_history stale_keypair radio listen_later search_recents cl_dismiss cancelled_page login_opens_browser
    now_playing_meta browse_settings library_extras apk_constants apk_constants_rejected apk_constants_fallback
    downloads downloads_wait_for_page downloads_network smart_downloads offline_mode muse_dsp muse_presets opra focus_genre browsers_r3 composition_r3 playlists_r3 offline_cache settings_r3 browser_rows tidal_landing search_recents_dedupe sync_state_version recent_activity artist_r4 queue_rows_from_bare_ids queue_restored hls_transcode_renewed
    stream_url_expired_while_paused stream_broken_off stream_goes_silent transcoded_signal_path play_recovers_after_error)
foreach(t ${ARC_INTEGRATION_TESTS})
    add_test(NAME arc_${t} COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_arcd.py $<TARGET_FILE:arcd> ${t})
    set_tests_properties(arc_${t} PROPERTIES TIMEOUT 180 ENVIRONMENT "ARC_FAKE_SYSTEM_BUS=$<TARGET_FILE:arc-fake-system-bus>")
endforeach()

# loomd's IPC as arcd serves it (docs/arc-ipc.md), seen by a Loom frontend.
set(ARC_LOOM_TESTS contract settings one_daemon playback lyrics no_lyrics images browsers album artist composer work playlists tags mix genre listen_later folders live_radio languages open_from_a_bar home shelves play play_shows_loading menus edits search focus now_playing)
foreach(t ${ARC_LOOM_TESTS})
    add_test(NAME arc_loom_${t} COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_loom.py $<TARGET_FILE:arcd> ${t})
    set_tests_properties(arc_loom_${t} PROPERTIES TIMEOUT 120)
endforeach()

add_test(NAME arc_no_qt COMMAND ${CMAKE_COMMAND} -DBIN=$<TARGET_FILE:arcd> -P ${CMAKE_CURRENT_SOURCE_DIR}/no_qt.cmake)

# Private PipeWire + WirePlumber (never the user's session) and a private D-Bus.
add_test(NAME arc_audio_pipewire COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_desktop.py $<TARGET_FILE:arcd> audio)
add_test(NAME arc_outputs COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_desktop.py $<TARGET_FILE:arcd> outputs)
add_test(NAME arc_exclusive COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_desktop.py $<TARGET_FILE:arcd> exclusive)
# A sound card that isn't there: an ALSA plugin.
find_package(PkgConfig REQUIRED)
pkg_check_modules(ARC_ALSA_TEST REQUIRED IMPORTED_TARGET alsa)
add_library(arc_fake_dac MODULE unit/fake_dac.c)
target_compile_definitions(arc_fake_dac PRIVATE PIC _GNU_SOURCE)
target_link_libraries(arc_fake_dac PRIVATE PkgConfig::ARC_ALSA_TEST)
set_target_properties(arc_fake_dac PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME arc_alsa COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_desktop.py $<TARGET_FILE:arcd> alsa $<TARGET_FILE:arc_fake_dac>)
add_test(NAME arc_dsd COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_desktop.py $<TARGET_FILE:arcd> dsd $<TARGET_FILE:arc_fake_dac>)
add_test(NAME arc_reserved COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_desktop.py $<TARGET_FILE:arcd> reserved $<TARGET_FILE:arc_fake_dac> $<TARGET_FILE:arc-reserve-test>)
add_test(NAME arc_mpris COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_desktop.py $<TARGET_FILE:arcd> mpris)
set_tests_properties(arc_audio_pipewire arc_outputs arc_exclusive arc_alsa arc_dsd arc_reserved arc_mpris PROPERTIES TIMEOUT 120)
set_tests_properties(arc_audio_pipewire PROPERTIES RUN_SERIAL TRUE)   # it measures idle CPU time
set_tests_properties(arc_dsd PROPERTIES RUN_SERIAL TRUE)   # every byte in real time: on a busy machine PipeWire skips a turn

set_target_properties(arc-unit arc-fake-system-bus arc-decode-test PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
