if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

include(FetchContent)
FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(test_decoder unit/isa/test_decoder.cpp)

target_link_libraries(test_decoder PRIVATE rv_core rv_warnings gtest_main)

include(GoogleTest)
gtest_discover_tests(test_decoder)