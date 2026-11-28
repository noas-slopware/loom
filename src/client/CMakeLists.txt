qt_add_library(loom_client STATIC
    RemoteSource.h RemoteSource.cpp
)

target_include_directories(loom_client PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(loom_client PUBLIC loom_core Qt6::Core Qt6::Network)
target_compile_options(loom_client PRIVATE -Wall -Wextra)
