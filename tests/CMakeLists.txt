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

if (GS_BUILD_PLUGIN)
    add_executable (gs_plugin_tests
        plugin/Main.cpp
        plugin/ProcessorTests.cpp
        $<$<PLATFORM_ID:Darwin>:plugin/EditorTests.mm>)
    # The plugin's own objects, built once and shared, with everything they were built with.
    target_link_libraries (gs_plugin_tests PRIVATE GestureSynth2 gs_warnings Catch2::Catch2)
    target_include_directories (gs_plugin_tests PRIVATE $<TARGET_PROPERTY:GestureSynth2,INCLUDE_DIRECTORIES>)
    target_compile_definitions (gs_plugin_tests PRIVATE $<TARGET_PROPERTY:GestureSynth2,COMPILE_DEFINITIONS> GS_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    catch_discover_tests (gs_plugin_tests TEST_PREFIX "plugin: " DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 300)
endif ()
