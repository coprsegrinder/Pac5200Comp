# Tests of the core. The tests that need local, ROM-derived inputs (the recorded RAM images, the ROM) skip when those are absent.
set(PM_ROM_FILE ${CMAKE_SOURCE_DIR}/Pac-Man.a52)
set(PM_EXPECT_FILE ${CMAKE_SOURCE_DIR}/analysis/step38/ram_expect.csv)
set(PM_IMAGE_DIR ${CMAKE_SOURCE_DIR}/analysis)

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

set_tests_properties(core rom ram_layout PROPERTIES SKIP_RETURN_CODE 77)
