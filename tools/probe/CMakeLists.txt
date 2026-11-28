find_package(Qt6 REQUIRED COMPONENTS Gui)

qt_add_executable(loom-probe main.cpp)
target_link_libraries(loom-probe PRIVATE loom_roon Qt6::Gui)
