#include "core/Describe.h"

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <sstream>

namespace
{
std::string read (const char* path)
{
    std::ifstream file (std::string (GS_SOURCE_DIR "/ui/") + path, std::ios::binary);
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}
} // namespace

TEST_CASE ("The page's copies of the parameter table and maths are up to date")
{
    INFO ("Run build/tools/gs_describe to refresh them");
    CHECK (read ("src/dev/params.json") == gs::describeParams());
    CHECK (read ("test/engine.json") == gs::describeMaths());
}
