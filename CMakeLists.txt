cmake_minimum_required(VERSION 3.21)
project(PacManPort LANGUAGES CXX)

option(PM_WERROR "Treat warnings as errors (ADR-0007)" ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Undefined behaviour traps (no sanitizer runtime is needed: the program stops at the first one) and checked standard containers:
# the preset gcc-ubsan, used for the long random runs of Step 55.
option(PM_TRAP_UB "Compile with -fsanitize=undefined (trapping) and _GLIBCXX_ASSERTIONS" OFF)
if(PM_TRAP_UB)
    add_compile_options(-fsanitize=undefined -fsanitize-undefined-trap-on-error -D_GLIBCXX_ASSERTIONS)
endif()

include(cmake/PmWarnings.cmake)
enable_testing()
add_subdirectory(src/port)
add_subdirectory(tests)
