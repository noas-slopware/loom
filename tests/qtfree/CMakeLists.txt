# Qt-free tests (LOOM_QTFREE_DAEMON). Nothing here may link Qt: `readelf -d` on each binary must
# show no libQt6*.

add_executable(tst_intern2 tst_intern2.cpp Harness.h)
target_link_libraries(tst_intern2 PRIVATE loom_roon2)
target_compile_definitions(tst_intern2 PRIVATE LOOM_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/../data")
set_target_properties(tst_intern2 PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME tst_intern2 COMMAND tst_intern2)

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
