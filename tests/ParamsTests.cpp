#include "engine/Modulation.h"
#include "engine/Params.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <set>
#include <sstream>

using namespace gs2;

TEST_CASE ("every parameter has a unique key and a valid default", "[params]")
{
    std::set<std::string> keys;
    for (const auto& s : paramSpecs())
    {
        INFO (s.key);
        CHECK (keys.insert (s.key).second);
        CHECK (s.min < s.max);
        CHECK (s.def >= s.min);
        CHECK (s.def <= s.max);
        if (s.mapping == Mapping::Log)
            CHECK (s.min > 0.0f);
        CHECK (paramFromKey (s.key) == s.id);
    }
}

TEST_CASE ("normalisation round-trips", "[params]")
{
    for (const auto& s : paramSpecs())
    {
        INFO (s.key);
        for (float n : { 0.0f, 0.13f, 0.5f, 0.77f, 1.0f })
        {
            const float plain = s.toPlain (n);
            CHECK (plain >= s.min - 1.0e-4f);
            CHECK (plain <= s.max + 1.0e-4f);
            if (s.kind == Kind::Float)
                CHECK (s.toNorm (plain) == Catch::Approx (n).margin (1.0e-4));
        }
    }
}

TEST_CASE ("indexed parameter helpers point at the right parameters", "[params]")
{
    CHECK (std::string (spec (envParam (2, EnvField::Release)).key) == "env3Release");
    CHECK (std::string (spec (lfoParam (3, LfoField::Phase)).key) == "lfo4Phase");
    CHECK (std::string (spec (macroParam (1)).key) == "macro2");
}

TEST_CASE ("source keys resolve", "[params]")
{
    for (const auto& s : kSources)
        CHECK (sourceFromKey (s.key) == s.id);
    CHECK (sourceFromKey ("nope") == Src::Count);
}

// The web UI keeps a copy of the parameter table for its browser preview.
// Run the tests with GS2_UPDATE_SPEC=1 to refresh it after changing parameters.
TEST_CASE ("ui spec snapshot is up to date", "[params]")
{
    const std::string path = std::string (GS2_SOURCE_DIR) + "/ui/src/mock/spec.json";
    const auto json = paramSpecsJson();
    if (std::getenv ("GS2_UPDATE_SPEC") != nullptr)
    {
        std::ofstream (path) << json;
        SUCCEED ("spec updated");
        return;
    }
    std::ifstream in (path);
    std::stringstream ss;
    ss << in.rdbuf();
    INFO ("ui/src/mock/spec.json is stale: run the Tests with GS2_UPDATE_SPEC=1");
    CHECK (ss.str() == json);
}
