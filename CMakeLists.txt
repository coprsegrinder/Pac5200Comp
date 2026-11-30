cmake_minimum_required(VERSION 3.21)
project(PacManPort LANGUAGES CXX)

option(PM_WERROR "Treat warnings as errors (ADR-0007)" ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/PmWarnings.cmake)
enable_testing()
add_subdirectory(src/port)
add_subdirectory(tests)
