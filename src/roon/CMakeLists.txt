qt_add_library(loom_roon STATIC
    Sood.h Sood.cpp
    intern/Wire.h intern/Wire.cpp
    intern/Frame.h intern/Frame.cpp
    intern/Connection.h intern/Connection.cpp
    intern/Remoting.h intern/Remoting.cpp
    intern/ObjectGraph.h intern/ObjectGraph.cpp
    intern/Args.h intern/Args.cpp
    intern/AlbumFocus.h intern/AlbumFocus.cpp
    intern/BrowserFocus.h intern/BrowserFocus.cpp
    intern/MoreCalls.h intern/MoreCalls.cpp
    intern/Calls.h intern/Calls.cpp
    intern/GapCalls.h intern/GapCalls.cpp
    intern/FolderCalls.h
    intern/Session.h intern/Session.cpp
    intern/Localization.h intern/Localization.cpp
    intern/ProfileData.h intern/ProfileData.cpp
    intern/LibraryPrefs.h intern/LibraryPrefs.cpp
    intern/PlaylistCalls.h intern/PlaylistCalls.cpp
    intern/TagCalls.h intern/TagCalls.cpp
    moo/MooClient.h moo/MooClient.cpp
)

qt_add_resources(loom_roon "intern_data"
    PREFIX "/loom/intern"
    BASE intern/data
    FILES intern/data/struct-schemas.json intern/data/struct-schemas-extra.json
)

target_include_directories(loom_roon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(loom_roon PUBLIC Qt6::Core Qt6::Network Qt6::WebSockets)
target_compile_options(loom_roon PRIVATE -Wall -Wextra)
