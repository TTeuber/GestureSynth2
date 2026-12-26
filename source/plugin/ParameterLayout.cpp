#include "ParameterLayout.h"

namespace gs2
{
    namespace
    {
        juce::NormalisableRange<float> makeRange (const ParamSpec& s)
        {
            const ParamSpec* sp = &s;
            return juce::NormalisableRange<float> (
                s.min,
                s.max,
                [sp] (float, float, float norm) { return sp->toPlain (norm); },
                [sp] (float, float, float plain) { return sp->toNorm (plain); },
                [sp] (float, float, float plain) { return sp->snap (plain); });
        }
    } // namespace

    float parseParameterText (const ParamSpec& s, const juce::String& rawText)
    {
        const auto text = rawText.trim().toLowerCase();

        if (s.kind == Kind::Bool)
            return (text == "on" || text == "1" || text == "true" || text == "yes") ? 1.0f : 0.0f;

        if (s.kind == Kind::Choice)
        {
            for (int i = 0; i < s.numChoices; ++i)
                if (text == juce::String (s.choiceName (i)).toLowerCase())
                    return static_cast<float> (i);
            return s.snap (text.getFloatValue());
        }

        float v = text.getFloatValue();
        switch (s.unit)
        {
            case Unit::Hz:
                if (text.containsChar ('k'))
                    v *= 1000.0f;
                break;
            case Unit::Sec:
                if (text.contains ("ms"))
                    v /= 1000.0f;
                break;
            case Unit::Ms:
                if (text.endsWith ("s") && ! text.contains ("ms"))
                    v *= 1000.0f;
                break;
            case Unit::Percent:
                v /= 100.0f;
                break;
            case Unit::None:
            case Unit::Db:
            case Unit::Semitones:
            case Unit::Cents:
            case Unit::Bpm:
            case Unit::Voices:
            case Unit::Octaves:
                break;
        }
        return s.snap (v);
    }

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        for (const auto& s : paramSpecs())
        {
            const ParamSpec* sp = &s;
            const juce::ParameterID pid { s.key, 1 };

            switch (s.kind)
            {
                case Kind::Float:
                {
                    auto attributes = juce::AudioParameterFloatAttributes()
                                          .withStringFromValueFunction ([sp] (float v, int) { return juce::String (sp->format (v)); })
                                          .withValueFromStringFunction ([sp] (const juce::String& t) { return parseParameterText (*sp, t); });
                    layout.add (std::make_unique<juce::AudioParameterFloat> (pid, s.name, makeRange (s), s.def, attributes));
                    break;
                }
                case Kind::Int:
                {
                    auto attributes = juce::AudioParameterIntAttributes()
                                          .withStringFromValueFunction ([sp] (int v, int) { return juce::String (sp->format (static_cast<float> (v))); });
                    layout.add (std::make_unique<juce::AudioParameterInt> (pid, s.name, static_cast<int> (s.min), static_cast<int> (s.max), static_cast<int> (s.def), attributes));
                    break;
                }
                case Kind::Bool:
                    layout.add (std::make_unique<juce::AudioParameterBool> (pid, s.name, s.def >= 0.5f));
                    break;
                case Kind::Choice:
                {
                    juce::StringArray choices;
                    for (int i = 0; i < s.numChoices; ++i)
                        choices.add (s.choiceName (i));
                    layout.add (std::make_unique<juce::AudioParameterChoice> (pid, s.name, choices, static_cast<int> (s.def)));
                    break;
                }
            }
        }
        return layout;
    }
} // namespace gs2
