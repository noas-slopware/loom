# Read-only repro harness for the album grid: pages through My Albums with
# PagedQuery, scrolling back and forth like the grid does, and reports rows
# whose cover changes between passes. Internal protocol only (no extension).
qt_add_executable(loom-gridcheck main.cpp)
target_link_libraries(loom-gridcheck PRIVATE loom_daemon_lib Qt6::Core)
