# The Quickshell types dux-qml-common needs, then the library itself, as QML modules of loom-dms (README.md).
find_package(Qt6 REQUIRED COMPONENTS Gui Qml Quick QuickControls2 ShaderTools)
set(CMAKE_AUTOMOC ON)

function(loom_qs_module target)
    target_link_libraries(${target} PUBLIC Qt6::Gui Qt6::Qml Qt6::Quick)
    target_include_directories(${target} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/io
                                                ${CMAKE_CURRENT_SOURCE_DIR}/widgets ${CMAKE_CURRENT_SOURCE_DIR}/wayland)
endfunction()

qt_add_library(loom_qs STATIC)
qt_add_qml_module(loom_qs URI Quickshell VERSION 1.0 NO_CACHEGEN
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/qml/Quickshell
    SOURCES compat.h compat.cpp scriptmodel.hpp scriptmodel.cpp
    QML_FILES Singleton.qml PopupWindow.qml)
loom_qs_module(loom_qs)

qt_add_library(loom_qs_io STATIC)
qt_add_qml_module(loom_qs_io URI Quickshell.Io VERSION 1.0 NO_CACHEGEN
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/qml/Quickshell/Io 
    SOURCES io/fileview.h io/fileview.cpp io/process.h io/process.cpp)
loom_qs_module(loom_qs_io)

qt_add_library(loom_qs_wayland STATIC)
qt_add_qml_module(loom_qs_wayland URI Quickshell.Wayland VERSION 1.0 NO_CACHEGEN
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/qml/Quickshell/Wayland SOURCES wayland/backgroundeffect.h)
loom_qs_module(loom_qs_wayland)

qt_add_library(loom_qs_widgets STATIC)
set_source_files_properties(widgets/ClippingRectangle.qml PROPERTIES QT_RESOURCE_ALIAS ClippingRectangle.qml)
set_source_files_properties(widgets/IconImage.qml PROPERTIES QT_RESOURCE_ALIAS IconImage.qml)
qt_add_qml_module(loom_qs_widgets URI Quickshell.Widgets VERSION 1.0 NO_CACHEGEN
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/qml/Quickshell/Widgets
    SOURCES widgets/cliprect.hpp widgets/cliprect.cpp
    QML_FILES widgets/ClippingRectangle.qml widgets/IconImage.qml)
loom_qs_module(loom_qs_widgets)
qt_add_shaders(loom_qs_widgets "loom_cliprect" BATCHABLE OPTIMIZED QUIET PREFIX "/Quickshell/Widgets"
    FILES widgets/shaders/cliprect.frag OUTPUTS shaders/cliprect.frag.qsb)
qt_add_shaders(loom_qs_widgets "loom_cliprect_ub" BATCHABLE OPTIMIZED QUIET PREFIX "/Quickshell/Widgets"
    FILES widgets/shaders/cliprect.frag OUTPUTS shaders/cliprect-ub.frag.qsb DEFINES CONTENT_UNDER_BORDER)

# dux-qml-common, unmodified. Left out: what needs the shell (sockets, settings files, the lock screen, the file browser) and the clocks.
set(DUX ${PROJECT_SOURCE_DIR}/third_party/dux-qml-common/DCommon)
if(NOT EXISTS ${DUX}/Common/Style.qml)
    message(FATAL_ERROR "third_party/dux-qml-common is empty: run git submodule update --init")
endif()
set(DUX_LEFT_OUT
    DAnalogClock DClockWidget DClockFace DOverlapClockFace DTimePicker DMonthGrid DOrganicBlob DLocationSearch
    DMaterialWallpaper DIconPicker SystemLogo DNFIcon WindowBlur WindowCaptureGuard
    DSocket JsonStore FontSource)

function(loom_dux_module target name)
    file(GLOB files CONFIGURE_DEPENDS ${DUX}/${name}/*.qml ${DUX}/${name}/*.js ${DUX}/${name}/settings/*.js)
    set(qml "")
    foreach(f IN LISTS files)
        get_filename_component(base ${f} NAME_WE)
        if(base IN_LIST DUX_LEFT_OUT)
            continue()
        endif()
        file(RELATIVE_PATH alias ${DUX}/${name} ${f})
        set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${alias})
        file(STRINGS ${f} singleton REGEX "^pragma Singleton" LIMIT_COUNT 1)
        if(singleton)
            set_source_files_properties(${f} PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
        endif()
        list(APPEND qml ${f})
    endforeach()
    qt_add_library(${target} STATIC)
    qt_add_qml_module(${target} URI qs.DCommon.${name} VERSION 1.0 NO_CACHEGEN NO_LINT
        OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/qml/qs/DCommon/${name} QML_FILES ${qml})
    loom_qs_module(${target})
endfunction()

loom_dux_module(loom_dux_common Common)
loom_dux_module(loom_dux_widgets Widgets)
loom_dux_module(loom_dux_settings Settings)

file(GLOB dux_shaders CONFIGURE_DEPENDS ${DUX}/Shaders/qsb/*.qsb)
list(FILTER dux_shaders EXCLUDE REGEX "clock_knockout")
qt_add_resources(loom_dux_widgets "loom_dux_shaders" PREFIX "/qt/qml/qs/DCommon/Shaders" BASE ${DUX}/Shaders FILES ${dux_shaders})

add_library(loom_dux INTERFACE)
target_link_libraries(loom_dux INTERFACE
    loom_qs loom_qsplugin loom_qs_io loom_qs_ioplugin loom_qs_wayland loom_qs_waylandplugin loom_qs_widgets loom_qs_widgetsplugin
    loom_dux_common loom_dux_commonplugin loom_dux_widgets loom_dux_widgetsplugin loom_dux_settings loom_dux_settingsplugin)
target_compile_definitions(loom_dux INTERFACE LOOM_DUX_FONTS="${DUX}/assets/fonts")
