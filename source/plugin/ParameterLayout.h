#pragma once

#include "engine/Params.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace gs2
{
    // Builds the host-visible parameters from the parameter table (engine/Params.cpp)
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Parses text typed by a user (e.g. "2.5k", "300 ms", "-6 db") into a plain value
    float parseParameterText (const ParamSpec& spec, const juce::String& text);
} // namespace gs2
