# The portable core (ADR-0006). One directory per module of docs/architecture.md section 3.
set(PM_MODULES interrupts main_loop boot frontend intermission session death player ghosts sound common)

set(PM_CORE_SOURCES src/core.cpp src/rom.cpp src/sha256.cpp src/common/lowlevel.cpp src/common/decode.cpp)
foreach(m ${PM_MODULES})
    list(APPEND PM_CORE_SOURCES src/${m}/${m}.cpp)
endforeach()

add_library(pm_core STATIC ${PM_CORE_SOURCES})
target_include_directories(pm_core PUBLIC include)
pm_apply_warnings(pm_core)
pm_core_restrictions(pm_core)
