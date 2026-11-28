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

include(GoogleTest)

# Adds a GoogleTest executable linked against the core library and registers
# each of its test cases with CTest. Extra arguments go to gtest_discover_tests.
# Discovery runs each new executable once at build time; the default 5 s limit
# was exceeded under parallel builds on macOS, so it is raised to 30 s. This
# does not change the execution timeout of any test.
function(rv_add_test test_name source_file)
    add_executable(${test_name} ${source_file})
    target_link_libraries(${test_name} PRIVATE rv_core rv_warnings gtest_main)
    gtest_discover_tests(${test_name} DISCOVERY_TIMEOUT 30 ${ARGN})
endfunction()

rv_add_test(test_decoder unit/isa/test_decoder.cpp)
rv_add_test(test_register_file unit/arch/test_register_file.cpp)
rv_add_test(test_extend_load unit/arch/test_extend_load.cpp)
rv_add_test(test_execute unit/arch/test_execute.cpp)
rv_add_test(test_memory unit/mem/test_memory.cpp)
rv_add_test(test_functional_sim unit/sim/test_functional_sim.cpp)
rv_add_test(test_memory_access unit/sim/test_memory_access.cpp)
# Timeout as a backstop: a deadlocked pipeline must not hang the test run.
rv_add_test(test_pipeline_sim unit/sim/test_pipeline_sim.cpp PROPERTIES TIMEOUT 60)
rv_add_test(test_hazard_unit unit/timing/test_hazard_unit.cpp)
rv_add_test(test_not_taken_predictor unit/predict/test_not_taken_predictor.cpp)
rv_add_test(test_bht_predictor unit/predict/test_bht_predictor.cpp)
rv_add_test(test_loader unit/io/test_loader.cpp)
rv_add_test(test_cli unit/sim/test_cli.cpp)

set(RV_BENCHMARK_DIR "${PROJECT_SOURCE_DIR}/benchmarks/binaries")
rv_add_test(test_benchmarks integration/test_benchmarks.cpp)
target_compile_definitions(test_benchmarks PRIVATE RV_BENCHMARK_DIR="${RV_BENCHMARK_DIR}")
rv_add_test(test_differential integration/test_differential.cpp PROPERTIES TIMEOUT 60)
target_compile_definitions(test_differential PRIVATE RV_BENCHMARK_DIR="${RV_BENCHMARK_DIR}")

# Smoke tests of the real executable (run_cli itself is covered by test_cli).
add_test(NAME cli_prints_version COMMAND rv32i_simulator --version)
set_tests_properties(cli_prints_version PROPERTIES PASS_REGULAR_EXPRESSION "^rv32i_simulator ")
add_test(NAME cli_runs_sum_loop COMMAND rv32i_simulator "${RV_BENCHMARK_DIR}/sum_loop.bin")
add_test(NAME cli_runs_sum_loop_in_pipeline_mode
         COMMAND rv32i_simulator --mode pipeline "${RV_BENCHMARK_DIR}/sum_loop.bin")
set_tests_properties(cli_runs_sum_loop_in_pipeline_mode PROPERTIES TIMEOUT 60)
add_test(NAME cli_runs_sum_loop_without_forwarding
         COMMAND rv32i_simulator --mode pipeline --no-forwarding "${RV_BENCHMARK_DIR}/sum_loop.bin")
set_tests_properties(cli_runs_sum_loop_without_forwarding PROPERTIES TIMEOUT 60)
add_test(NAME cli_runs_sum_loop_with_not_taken_predictor
         COMMAND rv32i_simulator --mode pipeline --predictor not-taken
                 "${RV_BENCHMARK_DIR}/sum_loop.bin")
set_tests_properties(cli_runs_sum_loop_with_not_taken_predictor PROPERTIES TIMEOUT 60)
