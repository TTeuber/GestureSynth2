// Writes the files the page's development mode and tests read. Run it after changing
// Params.h or Modulation.h:   build/tools/gs_describe
#include "core/Describe.h"

#include <cstdio>
#include <fstream>

int main()
{
    const std::string ui = GS_SOURCE_DIR "/ui/";
    std::ofstream (ui + "src/dev/params.json", std::ios::binary) << gs::describeParams();
    std::ofstream (ui + "test/engine.json", std::ios::binary) << gs::describeMaths();
    std::puts ("Wrote ui/src/dev/params.json and ui/test/engine.json");
}
