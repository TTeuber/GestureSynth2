add_executable (gs_describe describe.cpp)
target_link_libraries (gs_describe PRIVATE gs_core gs_warnings)
target_compile_definitions (gs_describe PRIVATE GS_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
