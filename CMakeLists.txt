cmake_minimum_required(VERSION 3.16)
project(rv32i_simulator LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Default to an optimized build when none is specified (matters for benchmarks).
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Export compile commands for CLion / clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# --- Warnings ---------------------------------------------------------------
# Turn this ON in CI (-DRV_WARNINGS_AS_ERRORS=ON) so warnings can't be merged.
option(RV_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# The flags live on an interface target (not add_compile_options) so they apply
# only to OUR targets, not to third-party code such as GoogleTest.
add_library(rv_warnings INTERFACE)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(rv_warnings INTERFACE -Wall -Wextra -Wpedantic)
    if(RV_WARNINGS_AS_ERRORS)
        target_compile_options(rv_warnings INTERFACE -Werror)
    endif()
endif()

# --- Core library (grabs all .cpp files in src/) ------------------------------
file(GLOB_RECURSE RV_CORE_SOURCES CONFIGURE_DEPENDS "src/*.cpp")
add_library(rv_core STATIC ${RV_CORE_SOURCES})
target_include_directories(rv_core PUBLIC "${CMAKE_SOURCE_DIR}/include")
target_link_libraries(rv_core PRIVATE rv_warnings)

# --- CLI driver -----------------------------------------------------------
add_executable(rv32i_simulator apps/rvsim/main.cpp)
target_link_libraries(rv32i_simulator PRIVATE rv_core rv_warnings)

# --- Tests -----------------------------------------------------------------
enable_testing()
add_subdirectory(tests)
