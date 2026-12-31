cmake_minimum_required(VERSION 3.24)
project(Kadrio VERSION 0.5.0 LANGUAGES C CXX)
# Keep local builds in sync with the project when a new milestone starts.
# CI passes the exact tag, including patch or development suffixes.
# Older build trees cached the default even when no override was supplied.
if(KADRIO_RELEASE_VERSION MATCHES "^v([0-9]+[.][0-9]+[.][0-9]+)$")
    if(CMAKE_MATCH_1 VERSION_LESS PROJECT_VERSION)
        unset(KADRIO_RELEASE_VERSION CACHE)
    endif()
endif()
if(NOT KADRIO_RELEASE_VERSION)
    set(KADRIO_RELEASE_VERSION "v${PROJECT_VERSION}")
endif()

option(KADRIO_PRO "Build Kadrio Pro" OFF)
option(KADRIO_DEPLOY "Prepare the application for distribution" OFF)
include(CTest)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)
add_library(kadrio STATIC engine/core/session.c engine/core/output.c)
target_link_libraries(kadrio PRIVATE Threads::Threads)
target_include_directories(kadrio PUBLIC include)
# Keep kadrio.lib separate from the Kadrio.exe import library on Windows.
set_target_properties(kadrio PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lib")

add_library(kadrio_ffmpeg STATIC engine/ffmpeg/reader.c engine/ffmpeg/decode.c engine/ffmpeg/pcm.c)
find_path(FFMPEG_INCLUDE_DIR libavformat/avformat.h HINTS "$ENV{FFMPEG_ROOT}/include" REQUIRED)
target_include_directories(kadrio_ffmpeg PUBLIC include PRIVATE "${FFMPEG_INCLUDE_DIR}")
foreach(component IN ITEMS avformat avcodec swscale swresample avutil)
    find_library(FFMPEG_${component}_LIBRARY NAMES ${component} HINTS "$ENV{FFMPEG_ROOT}/lib" REQUIRED)
    target_link_libraries(kadrio_ffmpeg PRIVATE "${FFMPEG_${component}_LIBRARY}")
endforeach()

if(UNIX)
    target_link_libraries(kadrio_ffmpeg PRIVATE m)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Concurrent Multimedia Quick QuickControls2)
find_path(ASS_INCLUDE_DIR ass/ass.h HINTS "$ENV{LIBASS_ROOT}/include" REQUIRED)
find_library(ASS_LIBRARY NAMES ass libass HINTS "$ENV{LIBASS_ROOT}/lib" REQUIRED)
qt_standard_project_setup(REQUIRES 6.8)

set(player_qml
    desktop/qml/Main.qml
    desktop/qml/PreferencesDialog.qml
    desktop/qml/ShortcutEditor.qml
    desktop/qml/DestinationPicker.qml
    desktop/qml/Theme.qml
    desktop/qml/PlayerSurface.qml
    desktop/qml/PlaylistPane.qml
    desktop/qml/FileDetails.qml
    desktop/qml/Landscape.qml
    desktop/qml/VectorIcon.qml
    desktop/qml/CommandItem.qml
    desktop/qml/IconButton.qml
    desktop/qml/TrackSlider.qml
)
set(product_name "Kadrio")
set(entry_point Main)
set(language_tables desktop/i18n/player.tsv)
if(KADRIO_PRO)
    list(APPEND language_tables features/convert/i18n/convert.tsv)
    set(product_name "Kadrio Pro")
    set(entry_point Pro)
    add_subdirectory(features/convert)
    list(APPEND player_qml features/convert/Pro.qml features/convert/ConvertDialog.qml features/convert/MemeDialog.qml features/convert/ClipDefaults.qml)
    set(edition_sources features/convert/ConvertTypes.h)
endif()

foreach(file IN LISTS player_qml)
    get_filename_component(name "${file}" NAME)
    set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()

foreach(table IN LISTS language_tables)
    get_filename_component(name "${table}" NAME)
    set_source_files_properties("${table}" PROPERTIES QT_RESOURCE_ALIAS "i18n/${name}")
endforeach()

set_source_files_properties(desktop/qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(desktop/qml/sharpen.frag.qsb PROPERTIES QT_RESOURCE_ALIAS sharpen.frag.qsb)
qt_add_qml_module(kadrio_ui STATIC
    URI Kadrio
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml/Kadrio"
    QML_FILES ${player_qml}
    RESOURCES desktop/qml/sharpen.frag.qsb ${language_tables}
    SOURCES desktop/qt/PlayerController.h desktop/qt/PlayerController.cpp
            desktop/qt/PlayerLibrary.h desktop/qt/PlayerLibrary.cpp
            desktop/qt/ShortcutKeys.h desktop/qt/ShortcutKeys.cpp
            desktop/qt/Subtitles.h desktop/qt/Subtitles.cpp
            desktop/qt/SubtitleRenderer.h desktop/qt/SubtitleRenderer.cpp desktop/qt/SubtitleLayer.h
            desktop/qt/AudioOutput.h desktop/qt/AudioOutput.cpp
            desktop/qt/MediaPlayback.h desktop/qt/MediaPlayback.cpp
            desktop/qt/TimelinePreview.h desktop/qt/TimelinePreview.cpp
            desktop/qt/PlayerViewport.h desktop/qt/SoftwareVideo.h ${edition_sources}
)
target_include_directories(kadrio_ui PUBLIC desktop/qt)
target_include_directories(kadrio_ui PRIVATE "${ASS_INCLUDE_DIR}")
target_link_libraries(kadrio_ui PUBLIC kadrio Qt6::Multimedia Qt6::Quick Qt6::QuickControls2
    PRIVATE kadrio_ffmpeg Qt6::Concurrent "${ASS_LIBRARY}")

qt_add_executable(kadrio_app WIN32 MACOSX_BUNDLE app/main.cpp)
if(KADRIO_PRO)
    target_link_libraries(kadrio_ui PUBLIC kadrio_convert)
    bundle_converter(kadrio_app)
    if(NOT APPLE)
        install(PROGRAMS "${KADRIO_FFMPEG}" DESTINATION bin RENAME "kadrio-ffmpeg${CMAKE_EXECUTABLE_SUFFIX}")
    endif()
endif()
qt_add_resources(kadrio_app icons PREFIX "/icons" BASE packaging/icons
    FILES packaging/icons/kadrio.png)
if(APPLE)
    target_sources(kadrio_app PRIVATE packaging/icons/Kadrio.icns)
    set_source_files_properties(packaging/icons/Kadrio.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(kadrio_app PROPERTIES MACOSX_BUNDLE_ICON_FILE Kadrio.icns)
elseif(WIN32)
    enable_language(RC)
    target_sources(kadrio_app PRIVATE packaging/icons/kadrio.rc)
    target_include_directories(kadrio_app PRIVATE packaging/icons)
else()
    install(FILES packaging/icons/kadrio.png DESTINATION share/icons/hicolor/512x512/apps
        RENAME "${product_name}.png")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/packaging")
    configure_file(packaging/kadrio.desktop.in
        "${CMAKE_CURRENT_BINARY_DIR}/packaging/kadrio.desktop" @ONLY)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/packaging/kadrio.desktop"
        DESTINATION share/applications)
endif()
target_link_libraries(kadrio_app PRIVATE kadrio_uiplugin kadrio_ui Qt6::Quick Qt6::QuickControls2)
target_compile_definitions(kadrio_app PRIVATE
    KADRIO_PRODUCT="${product_name}"
    KADRIO_ENTRY="${entry_point}"
    KADRIO_RELEASE_VERSION="${KADRIO_RELEASE_VERSION}"
)
set_target_properties(kadrio_app PROPERTIES
    OUTPUT_NAME "${product_name}"
    MACOSX_BUNDLE_BUNDLE_NAME "${product_name}"
    MACOSX_BUNDLE_GUI_IDENTIFIER "app.kadrio.${entry_point}"
)
install(TARGETS kadrio_app BUNDLE DESTINATION . RUNTIME DESTINATION bin)

if(KADRIO_DEPLOY AND APPLE)
    # Homebrew's plugins refer to these frameworks via @rpath. Give
    # macdeployqt direct dependencies to follow before it scans plugins.
    find_package(Qt6 REQUIRED COMPONENTS QuickTimeline QuickTimelineBlendTrees Svg)
    target_link_libraries(kadrio_app PRIVATE Qt6::QuickTimeline Qt6::QuickTimelineBlendTrees Qt6::Svg)
    foreach(framework IN ITEMS QtQuickTimeline QtQuickTimelineBlendTrees QtSvg)
        target_link_options(kadrio_app PRIVATE "LINKER:-needed_framework,${framework}")
    endforeach()
elseif(KADRIO_DEPLOY AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set_target_properties(kadrio_app PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
    # Quote the generated target path so Kadrio Pro remains one argument
    # in the Qt 6.8 install script.
    qt_generate_deploy_script(
        TARGET kadrio_app
        OUTPUT_SCRIPT deploy_script
        CONTENT [=[
            qt_deploy_qml_imports(TARGET kadrio_app PLUGINS_FOUND qml_plugins)
            qt_deploy_runtime_dependencies(
                EXECUTABLE "$<TARGET_FILE:kadrio_app>"
                ADDITIONAL_MODULES ${qml_plugins}
                GENERATE_QT_CONF
                POST_INCLUDE_REGEXES "/lib(avcodec|avformat|avutil|swresample|swscale|ass)[.]so"
            )
        ]=]
    )
    install(SCRIPT "${deploy_script}")
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
