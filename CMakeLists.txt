cmake_minimum_required(VERSION 3.16)
project(rv32i_simulator LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile commands for CLion / clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Strict warnings
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Core library (grabs all .cpp files in src/)
file(GLOB_RECURSE RV_CORE_SOURCES CONFIGURE_DEPENDS "src/*.cpp")
add_library(rv_core STATIC ${RV_CORE_SOURCES})
target_include_directories(rv_core PUBLIC "${CMAKE_SOURCE_DIR}/include")

# CLI driver
add_executable(rv32i_simulator apps/rvsim/main.cpp)
target_link_libraries(rv32i_simulator PRIVATE rv_core)

# Tests
enable_testing()
add_subdirectory(tests)
