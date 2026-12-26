#pragma once

#include "core/Lfo.h"
#include "core/Modulation.h"
#include "core/Params.h"

#include <juce_core/juce_core.h>

namespace gs
{
// Everything that makes up a sound. This is what presets, DAW projects and undo
// steps all store.
struct Patch
{
    juce::String name = "init", category = "templates";
    std::array<float, size_t (kNumParams)> params {}; // 0..1
    Routes routes {};
    std::array<LfoShape, kNumLfos> shapes {};
    std::array<juce::String, kNumMacros> macroNames;

    Patch(); // the init sound

    float get (P p) const { return def (p).fromNorm (params[size_t (idx (p))]); }
    void set (P p, float value) { params[size_t (idx (p))] = def (p).toNorm (value); }

    // Same sound, whatever it is called.
    bool soundsLike (const Patch&) const;

    // The file format is plain JSON with real units ("lp_cut": 1200) and choices by
    // name ("lfo1_div": "1/8"), so files stay readable and survive reordered lists.
    // sparse leaves out everything that is at its default, for factory presets.
    juce::var toJson (bool sparse = false) const;
    juce::String toString (bool sparse = false) const;

    // Unknown entries are ignored and missing ones keep their defaults, so files from
    // older and newer versions both load. Only fails if the text is not a patch at all.
    static bool fromString (const juce::String& text, Patch& result, juce::String* error = nullptr);
    static bool fromJson (const juce::var& json, Patch& result, juce::String* error = nullptr);

    static juce::var routesToJson (const Routes&);
    static Routes routesFromJson (const juce::var&);
    static juce::var shapeToJson (const LfoShape&);
    static LfoShape shapeFromJson (const juce::var&);
};

juce::String toJuce (std::string_view);

// Value to text and back, shared by the host's parameter display and the tests.
juce::String formatValue (const ParamDef&, float realValue);
float parseValue (const ParamDef&, const juce::String&);
} // namespace gs
