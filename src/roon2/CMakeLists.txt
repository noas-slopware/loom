# loom_roon2: Qt-free port of src/roon (the Core's internal protocol, SOOD, MOO) on loom_base.
# Namespaces loom::intern2 / loom::moo2 / loom::roon2 and the include prefix "roon2/" keep it
# apart from the Qt tree, so both can link into one test binary.

set(_schema_dir ${CMAKE_CURRENT_SOURCE_DIR}/../roon/intern/data)
set(_schema_cpp ${CMAKE_CURRENT_BINARY_DIR}/SchemaData.cpp)
add_custom_command(
    OUTPUT ${_schema_cpp}
    COMMAND ${CMAKE_COMMAND}
        -DOUTPUT=${_schema_cpp}
        -DNAMESPACE=loom::intern2::schemadata
        "-DENTRIES=structSchemas=${_schema_dir}/struct-schemas.json$<SEMICOLON>structSchemasExtra=${_schema_dir}/struct-schemas-extra.json"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/EmbedFiles.cmake
    DEPENDS ${_schema_dir}/struct-schemas.json ${_schema_dir}/struct-schemas-extra.json
            ${CMAKE_CURRENT_SOURCE_DIR}/EmbedFiles.cmake
    COMMENT "Embedding struct schemas"
    VERBATIM
)

add_library(loom_roon2 STATIC
    Sood.h Sood.cpp
    SoodQuery.h SoodQuery.cpp
    RnetJsonClient.h RnetJsonClient.cpp
    intern/Value.h intern/Value.cpp
    intern/Wire.h intern/Wire.cpp
    intern/Frame.h intern/Frame.cpp
    intern/Connection.h intern/Connection.cpp
    intern/Remoting.h intern/Remoting.cpp
    intern/FseMessage.h intern/FseMessage.cpp
    intern/Fields.h intern/Fields.cpp
    intern/ObjectGraph.h intern/ObjectGraph.cpp
    intern/Args.h intern/Args.cpp
    intern/SchemaData.h ${_schema_cpp}
    intern/AlbumFocus.h intern/AlbumFocus.cpp
    intern/BrowserFocus.h intern/BrowserFocus.cpp
    intern/MoreCalls.h intern/MoreCalls.cpp
    intern/Calls.h intern/Calls.cpp
    intern/GapCalls.h intern/GapCalls.cpp
    intern/DeviceCalls.h intern/DeviceCalls.cpp
    intern/SettingsCalls.h intern/SettingsCalls.cpp
    intern/AccountCalls.h intern/AccountCalls.cpp
    intern/EditCalls.h intern/EditCalls.cpp
    intern/CatalogCalls.h intern/CatalogCalls.cpp
    intern/SelectionCalls.h intern/SelectionCalls.cpp
    intern/FolderCalls.h
    intern/Session.h intern/Session.cpp
    intern/TestZone.h intern/TestZone.cpp
    intern/Localization.h intern/Localization.cpp
    intern/ProfileData.h intern/ProfileData.cpp
    intern/LibraryPrefs.h intern/LibraryPrefs.cpp
    intern/PlaylistCalls.h intern/PlaylistCalls.cpp
    intern/TagCalls.h intern/TagCalls.cpp
    intern/TransportCalls.h intern/TransportCalls.cpp
    intern/EssentialsCalls.h intern/EssentialsCalls.cpp
    intern/PageCalls.h intern/PageCalls.cpp
    intern/DetailBrowse.h intern/DetailBrowse.cpp
)

# Included as "roon2/intern/Wire.h": the include root is src/.
target_include_directories(loom_roon2 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(loom_roon2 PUBLIC loom_base)
target_compile_options(loom_roon2 PRIVATE -Wall -Wextra)
set_target_properties(loom_roon2 PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF POSITION_INDEPENDENT_CODE ON)
target_precompile_headers(loom_roon2 PRIVATE
    <nlohmann/json.hpp>
    <string>
    <vector>
    <map>
    <unordered_map>
    <functional>
    <memory>
)
