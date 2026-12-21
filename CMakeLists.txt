cmake_minimum_required(VERSION 3.24)
project(Kadrio VERSION 0.1.0 LANGUAGES C CXX)

option(KADRIO_PRO "Build Kadrio Pro" OFF)
include(CTest)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(kadrio STATIC engine/core/session.c)
target_include_directories(kadrio PUBLIC include)
# Keep kadrio.lib separate from the Kadrio.exe import library on Windows.
set_target_properties(kadrio PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lib")

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2)
qt_standard_project_setup(REQUIRES 6.8)

set(player_qml
    desktop/qml/Main.qml
    desktop/qml/PlayerSurface.qml
    desktop/qml/PlaylistPane.qml
    desktop/qml/Landscape.qml
    desktop/qml/IconButton.qml
    desktop/qml/TrackSlider.qml
)
set(product_name "Kadrio")
set(entry_point Main)
if(KADRIO_PRO)
    set(product_name "Kadrio Pro")
    set(entry_point Pro)
    list(APPEND player_qml features/convert/Pro.qml)
endif()

foreach(file IN LISTS player_qml)
    get_filename_component(name "${file}" NAME)
    set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()

qt_add_qml_module(kadrio_ui STATIC
    URI Kadrio
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml/Kadrio"
    QML_FILES ${player_qml}
    SOURCES desktop/qt/PlayerController.h desktop/qt/PlayerController.cpp
)
target_include_directories(kadrio_ui PUBLIC desktop/qt)
target_link_libraries(kadrio_ui PUBLIC kadrio Qt6::Quick Qt6::QuickControls2)

qt_add_executable(kadrio_app WIN32 MACOSX_BUNDLE app/main.cpp)
target_link_libraries(kadrio_app PRIVATE kadrio_uiplugin Qt6::Quick Qt6::QuickControls2)
target_compile_definitions(kadrio_app PRIVATE
    KADRIO_PRODUCT="${product_name}"
    KADRIO_ENTRY="${entry_point}"
)
set_target_properties(kadrio_app PROPERTIES
    OUTPUT_NAME "${product_name}"
    MACOSX_BUNDLE_BUNDLE_NAME "${product_name}"
    MACOSX_BUNDLE_GUI_IDENTIFIER "app.kadrio.${entry_point}"
)
install(TARGETS kadrio_app BUNDLE DESTINATION . RUNTIME DESTINATION bin)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
