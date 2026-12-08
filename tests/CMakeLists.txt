# Tests of the core. The tests that need local, ROM-derived inputs (the recorded RAM images, the ROM) skip when those are absent.
set(PM_ROM_FILE ${CMAKE_SOURCE_DIR}/Pac-Man.a52)
set(PM_FIRMWARE_FILE ${CMAKE_SOURCE_DIR}/5200.rom)
set(PM_EXPECT_FILE ${CMAKE_SOURCE_DIR}/analysis/step38/ram_expect.csv)
set(PM_IMAGE_DIR ${CMAKE_SOURCE_DIR}/analysis)
set(PM_VECTOR_FILE ${CMAKE_SOURCE_DIR}/analysis/step39/vectors.txt)
set(PM_TABLE_FILE ${CMAKE_SOURCE_DIR}/analysis/step39/tables.txt)
set(PM_CAPTURE_FILE ${CMAKE_SOURCE_DIR}/analysis/step49/captures.txt)
set(PM_SCENE_DIR ${CMAKE_SOURCE_DIR}/analysis/step51)
set(PM_ENTRY_FILE ${CMAKE_SOURCE_DIR}/analysis/step28/entry/ram.bin)
set(PM_FRAMES_DIR ${CMAKE_SOURCE_DIR}/analysis/step52)
set(PM_RECORDING_DIR ${CMAKE_SOURCE_DIR}/analysis/step56)
set(PM_TIMING_DIR ${CMAKE_SOURCE_DIR}/analysis/step56)

function(pm_add_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE pm_core)
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    pm_apply_warnings(${name})
endfunction()

pm_add_test(test_core)
add_test(NAME core COMMAND test_core)

pm_add_test(test_rom)
add_test(NAME rom COMMAND test_rom ${PM_ROM_FILE})

pm_add_test(test_ram_layout)
add_test(NAME ram_layout COMMAND test_ram_layout ${PM_EXPECT_FILE} ${PM_IMAGE_DIR})

pm_add_test(test_lowlevel)
add_test(NAME lowlevel COMMAND test_lowlevel ${PM_ROM_FILE} ${PM_VECTOR_FILE})

pm_add_test(test_ghosts)
add_test(NAME ghosts COMMAND test_ghosts ${PM_ROM_FILE} ${PM_VECTOR_FILE})

pm_add_test(test_player)
add_test(NAME player COMMAND test_player ${PM_ROM_FILE} ${PM_VECTOR_FILE})

pm_add_test(test_session)
add_test(NAME session COMMAND test_session ${PM_ROM_FILE} ${PM_VECTOR_FILE})

pm_add_test(test_game)
add_test(NAME game COMMAND test_game ${PM_ROM_FILE} ${PM_VECTOR_FILE})

pm_add_test(test_main)
add_test(NAME main COMMAND test_main ${PM_ROM_FILE} ${PM_VECTOR_FILE})

pm_add_test(test_intermission)
add_test(NAME intermission COMMAND test_intermission ${PM_ROM_FILE} ${PM_VECTOR_FILE})

pm_add_test(test_front)
add_test(NAME front COMMAND test_front ${PM_ROM_FILE} ${PM_VECTOR_FILE})

pm_add_test(test_hw)
target_link_libraries(test_hw PRIVATE pm_hw)
add_test(NAME hw COMMAND test_hw ${PM_ROM_FILE} ${PM_CAPTURE_FILE})

pm_add_test(test_video)
target_link_libraries(test_video PRIVATE pm_hw)
add_test(NAME video COMMAND test_video ${PM_ROM_FILE} ${PM_FIRMWARE_FILE} ${PM_SCENE_DIR})

# the long run with moves of the stick (15,000 frames) is too slow for the debug builds: the optimized ones run it
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(PM_SCRIPT_FILE "")
else()
    set(PM_SCRIPT_FILE ${CMAKE_CURRENT_SOURCE_DIR}/script_events.txt)
endif()
pm_add_test(test_machine)
target_link_libraries(test_machine PRIVATE pm_hw)
add_test(NAME machine COMMAND test_machine ${PM_ROM_FILE} ${PM_FIRMWARE_FILE} ${PM_ENTRY_FILE} ${PM_FRAMES_DIR} ${PM_SCENE_DIR} ${PM_CAPTURE_FILE} ${PM_SCRIPT_FILE})

pm_add_test(test_shadow)
target_link_libraries(test_shadow PRIVATE pm_hw)
add_test(NAME shadow COMMAND test_shadow ${PM_ROM_FILE} ${PM_FIRMWARE_FILE} ${PM_TIMING_DIR} ${PM_CAPTURE_FILE} ${PM_ENTRY_FILE})

pm_add_test(test_menu)
add_test(NAME menu COMMAND test_menu)

pm_add_test(test_pinned_pictures)
add_test(NAME pinned_pictures COMMAND test_pinned_pictures)
pm_add_test(test_settings)
add_test(NAME settings COMMAND test_settings)

pm_add_test(test_sound)
add_test(NAME sound COMMAND test_sound)

pm_add_test(test_filter)
target_link_libraries(test_filter PRIVATE pm_hw)
add_test(NAME filter COMMAND test_filter)

pm_add_test(test_controls)
add_test(NAME controls COMMAND test_controls)

pm_add_test(test_pads)
target_link_libraries(test_pads PRIVATE pm_hw)
add_test(NAME pads COMMAND test_pads)

pm_add_test(test_haptics)
add_test(NAME haptics COMMAND test_haptics)

pm_add_test(test_achievements)
add_test(NAME achievements COMMAND test_achievements)

pm_add_test(test_achievement_file)
add_test(NAME achievement_file COMMAND test_achievement_file)

pm_add_test(test_toast)
add_test(NAME toast COMMAND test_toast)

pm_add_test(test_picture_fit)
add_test(NAME picture_fit COMMAND test_picture_fit)

# the CRT shaders: the preset and PNG readers, against made-up data and the files in third-party/crt-shaders
pm_add_test(test_png)
add_test(NAME png COMMAND test_png ${CMAKE_SOURCE_DIR}/third-party/crt-shaders)

pm_add_test(test_slang)
add_test(NAME slang COMMAND test_slang ${CMAKE_SOURCE_DIR}/third-party/crt-shaders)

pm_add_test(test_achievements_game)
target_link_libraries(test_achievements_game PRIVATE pm_hw)
# whole games are played: too slow for the debug builds, so it is run by the optimized ones only
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    add_test(NAME achievements_game COMMAND test_achievements_game ${PM_ROM_FILE})
    set_tests_properties(achievements_game PROPERTIES SKIP_RETURN_CODE 77)
endif()

pm_add_test(test_interpolator)
target_link_libraries(test_interpolator PRIVATE pm_hw)
add_test(NAME interpolator COMMAND test_interpolator ${PM_ROM_FILE} ${PM_FIRMWARE_FILE})

pm_add_test(test_audio)
target_link_libraries(test_audio PRIVATE pm_hw)
add_test(NAME audio COMMAND test_audio ${PM_ROM_FILE} ${PM_CAPTURE_FILE} ${PM_RECORDING_DIR})

pm_add_test(test_tables)
add_test(NAME tables COMMAND test_tables ${PM_ROM_FILE} ${PM_TABLE_FILE})

pm_add_test(test_images)
add_test(NAME images COMMAND test_images ${PM_ROM_FILE} ${PM_IMAGE_DIR})

set_tests_properties(core rom ram_layout lowlevel ghosts player session game main intermission front hw video machine shadow interpolator audio tables images PROPERTIES SKIP_RETURN_CODE 77)
