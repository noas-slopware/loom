# loom_client2: the Qt-free loomd IPC v1 client shared by the CLI (loom) and the terminal UI
# (loom-tui): connection + auto-spawn, the mirrored store, an HTTP/1.1 art fetcher, text helpers.
add_library(loom_client2 STATIC
    Ipc.h Ipc.cpp
    Store.h Store.cpp
    Http.h Http.cpp
    Text.h Text.cpp
)
target_include_directories(loom_client2 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(loom_client2 PUBLIC loom_base)
target_compile_options(loom_client2 PRIVATE -Wall -Wextra)
set_target_properties(loom_client2 PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
