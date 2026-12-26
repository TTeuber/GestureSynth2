include (Catch)

add_executable (gs_core_tests
    core/BlockTests.cpp
    core/EngineTests.cpp
    core/DescribeTests.cpp)
target_link_libraries (gs_core_tests PRIVATE gs_core gs_warnings Catch2::Catch2WithMain)
target_compile_definitions (gs_core_tests PRIVATE GS_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
catch_discover_tests (gs_core_tests TEST_PREFIX "core: ")

add_executable (gs_benchmark core/Benchmark.cpp)
target_link_libraries (gs_benchmark PRIVATE gs_core)
