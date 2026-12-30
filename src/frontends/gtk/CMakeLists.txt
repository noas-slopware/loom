enable_language(C)

find_package(PkgConfig REQUIRED)
pkg_check_modules(LOOM_GTK REQUIRED IMPORTED_TARGET
    gtk4
    libadwaita-1
    json-glib-1.0
    libsoup-3.0
    gio-unix-2.0
)
pkg_get_variable(GLIB_COMPILE_RESOURCES gio-2.0 glib_compile_resources)

set(LOOM_GTK_GRESOURCE_XML ${CMAKE_CURRENT_SOURCE_DIR}/loom-gtk.gresource.xml)
set(LOOM_GTK_GRESOURCE_C ${CMAKE_CURRENT_BINARY_DIR}/loom-gtk-resources.c)
file(GLOB LOOM_GTK_ICONS ${CMAKE_CURRENT_SOURCE_DIR}/icons/*.svg ${CMAKE_CURRENT_SOURCE_DIR}/icons/adwaita/*.svg ${PROJECT_SOURCE_DIR}/assets/icons/*-symbolic.svg)
add_custom_command(
    OUTPUT ${LOOM_GTK_GRESOURCE_C}
    COMMAND ${GLIB_COMPILE_RESOURCES} --target=${LOOM_GTK_GRESOURCE_C} --sourcedir=${CMAKE_CURRENT_SOURCE_DIR} --generate-source ${LOOM_GTK_GRESOURCE_XML}
    DEPENDS ${LOOM_GTK_GRESOURCE_XML} ${LOOM_GTK_ICONS}
    VERBATIM
)

add_executable(loom-gtk
    main.cpp
    app.h app.cpp
    arc.h arc.cpp
    json.h json.cpp
    store.h store.cpp
    style.h style.cpp style_compat.cpp
    widgets.h widgets.cpp
    menus.h menus.cpp
    albumimages.cpp
    edit.cpp edit_multi.cpp editparts.h editparts.cpp wizards.h identify.cpp exportshare.cpp sharecard.cpp socialshare.h socialshare.cpp yearonrecord.h yearonrecord_story.h yearonrecord.cpp yearonrecord_pages.cpp yearonrecord_card.cpp yearonrecord_sound.cpp albumizer.cpp pickers2.cpp
    selection.h selection.cpp selectionbars.cpp
    deleteflow.cpp
    copyedits.cpp playcount.cpp
    lyrics.h lyrics.cpp
    player.h player.cpp
    zonesetup.cpp
    zones.h zones.cpp volume.cpp devicesetup.cpp
    nowplaying.h nowplaying.cpp
    queueextras.h queueextras.cpp
    signalpath.h signalpath.cpp
    muse.h muse.cpp muse_eq.cpp
    sandbox.h weblinks.h weblinks.cpp
    queue.h queue.cpp
    queuetools.cpp
    queueparts.cpp
    alerts.cpp
    addedtoasts.cpp
    shell.h shell.cpp
    shell_more.cpp
    shell_connect.cpp
    search_popup.cpp
    bookmarks.cpp
    jump.cpp
    importdrop.cpp
    LoomIpcClient.h LoomIpcClient.cpp
    ArtLoader.h ArtLoader.cpp
    pages/pages.h
    pages/common.cpp
    pages/home.cpp
    pages/home_more.h pages/home_more.cpp pages/continuetile.cpp
    pages/discover.cpp
    pages/albums.cpp
    pages/focus.cpp pages/focus.h
    pages/album.cpp
    pages/browse.h pages/browse.cpp
    pages/artists.cpp
    pages/artist.cpp
    pages/artist_extras.cpp
    pages/work.cpp
    pages/lists.cpp
    pages/tables.cpp
    pages/radio.cpp
    pages/radio_edit.cpp
    pages/radio_pages.cpp
    pages/nugs_pages.cpp
    pages/tags.cpp
    pages/genres.cpp
    pages/playlists.cpp
    pages/playlist_folders.cpp
    pages/playlist.cpp
    pages/folders.cpp
    pages/search.cpp
    pages/service.cpp
    pages/service-common.h pages/service-common.cpp
    pages/service-more.cpp
    pages/service-genre.cpp
    pages/table.h pages/table.cpp
    pages/settings.cpp
    pages/settings.h
    pages/settings_sub.cpp
    pages/settings_server.cpp
    pages/settings_tabs.cpp pages/settings_backups.cpp pages/settings_library.cpp pages/settings_play.cpp pages/settings_about.cpp pages/settings_ext.cpp pages/importdrop.cpp pages/folderselect.cpp
    pages/storage.cpp
    pages/arc_downloads.cpp pages/arc_muse.cpp
    setupwizard.cpp
    signin.cpp
    pages/settings_audio.cpp
    pages/viewall.cpp
    pages/detail_more.h pages/artist_more.cpp pages/album_more.cpp pages/detail_more.cpp pages/focuspanel.cpp
    ${LOOM_GTK_GRESOURCE_C}
)

set_source_files_properties(${LOOM_GTK_GRESOURCE_C} PROPERTIES COMPILE_OPTIONS "-w" SKIP_PRECOMPILE_HEADERS ON)
target_compile_definitions(loom-gtk PRIVATE LOOM_VERSION="${PROJECT_VERSION}")
target_link_libraries(loom-gtk PRIVATE PkgConfig::LOOM_GTK)
target_compile_options(loom-gtk PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>)
target_precompile_headers(loom-gtk PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:<adwaita.h>>
    $<$<COMPILE_LANGUAGE:CXX>:<gtk/gtk.h>>
    $<$<COMPILE_LANGUAGE:CXX>:<json-glib/json-glib.h>>
    $<$<COMPILE_LANGUAGE:CXX>:<libsoup/soup.h>>
    $<$<COMPILE_LANGUAGE:CXX>:<string>>
    $<$<COMPILE_LANGUAGE:CXX>:<vector>>
    $<$<COMPILE_LANGUAGE:CXX>:<map>>
    $<$<COMPILE_LANGUAGE:CXX>:<functional>>
    $<$<COMPILE_LANGUAGE:CXX>:<memory>>
)

install(TARGETS loom-gtk RUNTIME DESTINATION bin)
install(FILES ${PROJECT_SOURCE_DIR}/codes.noa.LoomGtk.desktop DESTINATION share/applications)
# "Loom ARC", the same program with --arc. It needs arcd.
if(LOOM_BUILD_ARC)
    install(FILES ${PROJECT_SOURCE_DIR}/codes.noa.LoomGtk.Arc.desktop DESTINATION share/applications)
endif()
# base/ApiLevel.h (header-only, shared with loomd and every frontend)
target_include_directories(loom-gtk PRIVATE ${PROJECT_SOURCE_DIR}/src)
