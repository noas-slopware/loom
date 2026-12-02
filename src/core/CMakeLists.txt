qt_add_library(loom_core STATIC
    IpcProtocol.h
    ListModels.h ListModels.cpp
    Lyrics.h Lyrics.cpp
    RoonController.h RoonController.cpp RoonControllerIpc.cpp
    Sorting.cpp
)

target_include_directories(loom_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# base/ApiLevel.h (header-only, shared with loomd and every frontend)
target_include_directories(loom_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(loom_core PUBLIC Qt6::Core)
target_compile_options(loom_core PRIVATE -Wall -Wextra)
