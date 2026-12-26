find_program(KADRIO_FFMPEG NAMES ffmpeg HINTS "$ENV{FFMPEG_ROOT}/bin" REQUIRED)

qt_add_library(kadrio_convert STATIC WebmConverter.cpp WebmConverter.h)
target_include_directories(kadrio_convert PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(kadrio_convert PUBLIC Qt6::Core PRIVATE Qt6::Gui Qt6::Concurrent kadrio_ffmpeg)

function(bundle_converter target)
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${KADRIO_FFMPEG}")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${KADRIO_FFMPEG}"
                "$<TARGET_FILE_DIR:${target}>/kadrio-ffmpeg${CMAKE_EXECUTABLE_SUFFIX}"
        VERBATIM)
endfunction()
