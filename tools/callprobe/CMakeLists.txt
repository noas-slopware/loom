# Read-only: runs Home's Library/Radio Get* calls once and dumps what comes back, to
# check decompiled signatures against the live Core before the UI relies on them.
qt_add_executable(loom-callprobe main.cpp)
target_link_libraries(loom-callprobe PRIVATE loom_roon Qt6::Core)
