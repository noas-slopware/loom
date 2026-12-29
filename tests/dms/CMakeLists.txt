# dux-qml-common in Loom's own engine: every file of it loads, and a page of its widgets shows without a warning.
find_package(Qt6 REQUIRED COMPONENTS Test Quick)
qt_add_executable(tst_dux tst_dux.cpp ${PROJECT_SOURCE_DIR}/src/frontends/dms/DmsTheme.h ${PROJECT_SOURCE_DIR}/src/frontends/dms/DmsTheme.cpp)
target_include_directories(tst_dux PRIVATE ${PROJECT_SOURCE_DIR}/src/frontends/dms)
qt_add_resources(tst_dux "tst_dux_theme" PREFIX "/loom/theme" BASE ${PROJECT_SOURCE_DIR}/src/frontends/dms/data FILES ${PROJECT_SOURCE_DIR}/src/frontends/dms/data/fallback-colors.json)
qt_add_resources(tst_dux "tst_dux_qml" PREFIX "/tst" FILES Gallery.qml)
qt_add_resources(tst_dux "tst_dux_widgets" PREFIX "/tst" BASE ${PROJECT_SOURCE_DIR}/src/frontends/dms/qml/widgets
                 FILES ${PROJECT_SOURCE_DIR}/src/frontends/dms/qml/widgets/LoomTextField.qml ${PROJECT_SOURCE_DIR}/src/frontends/dms/qml/widgets/LoomSlider.qml)
target_link_libraries(tst_dux PRIVATE loom_dux Qt6::Test Qt6::Quick)
add_test(NAME tst_dux COMMAND tst_dux)
set_tests_properties(tst_dux PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1;QV4_GC_TIMELIMIT=0")

# Every QML file of loom-dms compiles: pages and dialogs otherwise load only when somebody opens them.
add_test(NAME loom_dms_qml COMMAND loom-dms --mock --check-qml --instance-name ${CMAKE_CURRENT_BINARY_DIR}/check-qml)
set_tests_properties(loom_dms_qml PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1")

# It starts and draws its first page. Compiling isn't enough: Qt 6.8 crashes when Main's object tree outgrows its JS stack.
add_test(NAME loom_dms_starts COMMAND loom-dms --mock --instance-name ${CMAKE_CURRENT_BINARY_DIR}/starts
                                      --screenshot home:${CMAKE_CURRENT_BINARY_DIR}/starts.png --size 1280x800)
set_tests_properties(loom_dms_starts PROPERTIES TIMEOUT 60 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1")
