#pragma once

#include <string>

namespace gs
{
// The parameter table as JSON, which is how the page learns about it.
std::string describeParams();

// Samples of the maths the page mirrors (value mappings, curves, routes), so its
// tests can check it against the real thing.
std::string describeMaths();
} // namespace gs
