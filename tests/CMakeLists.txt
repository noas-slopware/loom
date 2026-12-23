find_package(Qt6 REQUIRED COMPONENTS Test)

qt_add_executable(tst_lyrics tst_lyrics.cpp)
target_link_libraries(tst_lyrics PRIVATE loom_core Qt6::Test)
add_test(NAME tst_lyrics COMMAND tst_lyrics)

# The Qt client's rules for loomd and arcd (built with a Qt frontend).
if(TARGET loom_client)
    qt_add_executable(tst_backend tst_backend.cpp)
    target_link_libraries(tst_backend PRIVATE loom_client Qt6::Test)
    add_test(NAME tst_backend COMMAND tst_backend)
endif()

# The old Qt Roon library and daemon (LOOM_BUILD_QT_DAEMON).
if(NOT TARGET loom_roon)
    return()
endif()

qt_add_executable(tst_intern tst_intern.cpp)
target_link_libraries(tst_intern PRIVATE loom_roon Qt6::Test)
target_compile_definitions(tst_intern PRIVATE LOOM_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_test(NAME tst_intern COMMAND tst_intern)

qt_add_executable(tst_focus tst_focus.cpp)
target_link_libraries(tst_focus PRIVATE loom_roon Qt6::Test)
add_test(NAME tst_focus COMMAND tst_focus)

qt_add_executable(tst_tags tst_tags.cpp)
target_link_libraries(tst_tags PRIVATE loom_roon Qt6::Test)
add_test(NAME tst_tags COMMAND tst_tags)

qt_add_executable(tst_ipc tst_ipc.cpp)
target_link_libraries(tst_ipc PRIVATE loom_daemon_lib loom_client Qt6::Test)
add_test(NAME tst_ipc COMMAND tst_ipc)
