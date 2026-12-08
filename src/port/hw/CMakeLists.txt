# The hardware subsystems the platform layer gives the core (Stage 78): the GTIA collision registers and POKEY's random
# register. They read the core's RAM image and register log and know nothing else of it.
add_library(pm_hw STATIC src/antic.cpp src/interpolator.cpp src/cpu6502.cpp src/shadow.cpp src/machine.cpp src/video.cpp src/palette.cpp src/gtia.cpp src/pokey.cpp src/hardware.cpp src/audio.cpp)
target_include_directories(pm_hw PUBLIC include)
target_link_libraries(pm_hw PUBLIC pm_core)
pm_apply_warnings(pm_hw)
pm_core_restrictions(pm_hw)
