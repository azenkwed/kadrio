find_package(Qt6 6.8 REQUIRED COMPONENTS Test QuickTest)

add_executable(test_session test_session.c)
set_target_properties(test_session PROPERTIES AUTOMOC OFF AUTOUIC OFF)
target_link_libraries(test_session PRIVATE kadrio)
add_test(NAME session COMMAND test_session)

add_executable(test_output test_output.cpp)
set_target_properties(test_output PROPERTIES AUTOMOC OFF AUTOUIC OFF)
target_link_libraries(test_output PRIVATE kadrio Threads::Threads)
add_test(NAME output COMMAND test_output)
set_tests_properties(output PROPERTIES TIMEOUT 15)

add_executable(test_reader test_reader.c)
set_target_properties(test_reader PROPERTIES AUTOMOC OFF AUTOUIC OFF)
target_link_libraries(test_reader PRIVATE kadrio_ffmpeg)
add_test(NAME reader COMMAND test_reader
    "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/av.mp4" "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/corrupt.mp4")

add_executable(test_stream test_stream.c)
set_target_properties(test_stream PROPERTIES AUTOMOC OFF AUTOUIC OFF)
target_link_libraries(test_stream PRIVATE kadrio_ffmpeg)
add_test(NAME stream COMMAND test_stream
    "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/av.mp4" "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tone.wav")

add_executable(test_playback_probe test_playback_probe.c)
set_target_properties(test_playback_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF)
target_include_directories(test_playback_probe PRIVATE "${FFMPEG_INCLUDE_DIR}")
target_link_libraries(test_playback_probe PRIVATE kadrio_ffmpeg)
add_test(NAME reader_cycles COMMAND test_playback_probe cycles "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/av.mp4")
set_tests_properties(reader_cycles PROPERTIES TIMEOUT 90)
find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME network_playback COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/network_playback.py" $<TARGET_FILE:test_playback_probe>)
    set_tests_properties(network_playback PROPERTIES TIMEOUT 90)
    add_test(NAME dash_playback COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/network_playback.py" $<TARGET_FILE:test_playback_probe> dash)
    set_tests_properties(dash_playback PROPERTIES TIMEOUT 50 SKIP_RETURN_CODE 77)
endif()

qt_add_executable(test_controller test_controller.cpp)
target_compile_definitions(test_controller PRIVATE FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/")
target_link_libraries(test_controller PRIVATE kadrio_ui Qt6::Test)
add_test(NAME controller COMMAND test_controller)

qt_add_executable(test_window test_window.cpp)
if(APPLE)
    enable_language(OBJCXX)
    qt_add_executable(test_mac_quit test_mac_quit.mm)
    set_target_properties(test_mac_quit PROPERTIES OBJCXX_STANDARD 20)
    target_link_libraries(test_mac_quit PRIVATE kadrio_uiplugin Qt6::Quick Qt6::QuickControls2 "-framework AppKit")
    target_compile_definitions(test_mac_quit PRIVATE KADRIO_ENTRY="${entry_point}")
    add_test(NAME mac_application_quit COMMAND test_mac_quit)
    set_tests_properties(mac_application_quit PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=cocoa" TIMEOUT 20)
endif()
target_link_libraries(test_window PRIVATE kadrio_uiplugin Qt6::Quick Qt6::QuickTest)
target_compile_definitions(test_window PRIVATE KADRIO_ENTRY="${entry_point}")
add_test(NAME window COMMAND test_window -input "${CMAKE_CURRENT_SOURCE_DIR}/qml")
set_tests_properties(window PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic"
    TIMEOUT 60
)

# The full Qt Quick suite can exceed two minutes with Windows debug libraries.
if(WIN32 AND CMAKE_BUILD_TYPE STREQUAL "Debug")
    set_tests_properties(window PROPERTIES TIMEOUT 240)
endif()

if(KADRIO_PRO)
    qt_add_executable(test_converter test_converter.cpp)
    target_compile_definitions(test_converter PRIVATE FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/")
    target_link_libraries(test_converter PRIVATE kadrio_convert kadrio_ffmpeg Qt6::Test)
    bundle_converter(test_converter)
    add_test(NAME converter COMMAND test_converter)
    set_tests_properties(converter PROPERTIES TIMEOUT 180)
    add_test(NAME conversion_window COMMAND test_window -input "${CMAKE_CURRENT_SOURCE_DIR}/pro")
    set_tests_properties(conversion_window PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic"
        TIMEOUT 30
    )
endif()
