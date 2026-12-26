#include "Settings.h"

namespace gs
{
juce::File dataFolder()
{
    if (const auto custom = juce::SystemStats::getEnvironmentVariable ("GS2_DATA_DIR", {}); custom.isNotEmpty())
        return juce::File (custom);
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif
    return base.getChildFile (JucePlugin_Name);
}

static juce::File settingsFile() { return dataFolder().getChildFile ("settings.json"); }

// Read fresh each time: several instances, even in different apps, share the file.
juce::var Settings::get (const juce::String& key, const juce::var& fallback)
{
    const auto json = juce::JSON::parse (settingsFile());
    return json.hasProperty (key) ? json[juce::Identifier (key)] : fallback;
}

void Settings::set (const juce::String& key, const juce::var& value)
{
    auto json = juce::JSON::parse (settingsFile());
    if (! json.isObject())
        json = juce::var (new juce::DynamicObject());
    json.getDynamicObject()->setProperty (key, value);
    settingsFile().getParentDirectory().createDirectory();
    settingsFile().replaceWithText (juce::JSON::toString (json));
}
} // namespace gs
