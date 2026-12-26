include (Catch)

add_executable (gs_core_tests
    core/BlockTests.cpp
    core/EngineTests.cpp)
target_link_libraries (gs_core_tests PRIVATE gs_core gs_warnings Catch2::Catch2WithMain)
catch_discover_tests (gs_core_tests TEST_PREFIX "core: ")

add_executable (gs_benchmark core/Benchmark.cpp)
target_link_libraries (gs_benchmark PRIVATE gs_core)
