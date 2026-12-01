# The hardware subsystems the platform layer gives the core (Stage 78): the GTIA collision registers and POKEY's random
# register. They read the core's RAM image and register log and know nothing else of it.
# The console font is generated at configure time from the user's 5200.rom into the build tree (ADR-0010).
set(PM_FIRMWARE_FILE ${CMAKE_SOURCE_DIR}/5200.rom CACHE FILEPATH "The console firmware (2,048 bytes) the status-line font is taken from")
set(PM_CONSOLE_FONT_SOURCE ${CMAKE_CURRENT_BINARY_DIR}/console_font.cpp)
execute_process(COMMAND ${CMAKE_COMMAND} -DFIRMWARE=${PM_FIRMWARE_FILE} -DOUT=${PM_CONSOLE_FONT_SOURCE} -P ${CMAKE_SOURCE_DIR}/cmake/GenConsoleFont.cmake)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PM_FIRMWARE_FILE} ${CMAKE_SOURCE_DIR}/cmake/GenConsoleFont.cmake)

add_library(pm_hw STATIC ${PM_CONSOLE_FONT_SOURCE} src/antic.cpp src/interpolator.cpp src/cpu6502.cpp src/shadow.cpp src/machine.cpp src/video.cpp src/palette.cpp src/gtia.cpp src/pokey.cpp src/hardware.cpp src/audio.cpp)
target_include_directories(pm_hw PUBLIC include)
target_link_libraries(pm_hw PUBLIC pm_core)
pm_apply_warnings(pm_hw)
pm_core_restrictions(pm_hw)
