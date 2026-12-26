#include "PresetLibrary.h"

#include "Settings.h"

#include <GsPresets.h>

namespace gs
{
namespace
{
    constexpr auto kExtension = ".gs2preset";

    juce::String factoryText (const juce::String& id)
    {
        const auto wanted = id.fromFirstOccurrenceOf ("factory/", false, false) + ".json";
        for (int i = 0; i < GsPresets::namedResourceListSize; ++i)
            if (wanted == GsPresets::originalFilenames[i])
            {
                int size = 0;
                const auto* data = GsPresets::getNamedResource (GsPresets::namedResourceList[i], size);
                return juce::String::fromUTF8 (data, size);
            }
        return {};
    }

    int categoryRank (const juce::String& c)
    {
        static const juce::StringArray order { "bass", "leads", "keys", "plucks", "pads", "arps", "gestures", "fx", "templates" };
        const int i = order.indexOf (c);
        return i < 0 ? order.size() : i;
    }

    void sort (std::vector<PresetLibrary::Entry>& list)
    {
        std::stable_sort (list.begin(), list.end(), [] (const auto& a, const auto& b)
        {
            const int ra = categoryRank (a.category), rb = categoryRank (b.category);
            if (ra != rb)
                return ra < rb;
            if (a.category != b.category)
                return a.category < b.category;
            return a.name.compareNatural (b.name) < 0;
        });
    }
} // namespace

PresetLibrary::PresetLibrary()
{
    for (int i = 0; i < GsPresets::namedResourceListSize; ++i)
    {
        const juce::String file (GsPresets::originalFilenames[i]);
        const auto id = "factory/" + file.upToLastOccurrenceOf (".", false, false);
        Patch p;
        if (Patch::fromString (factoryText (id), p))
            factoryEntries.push_back ({ id, p.name, p.category, true });
        else
            jassertfalse; // a factory preset is broken
    }
    sort (factoryEntries);
    refresh();
}

juce::File PresetLibrary::userFolder() { return dataFolder().getChildFile ("Presets"); }

juce::File PresetLibrary::userFile (const juce::String& id)
{
    // Ids come from the UI, so make sure they cannot point outside the folder.
    const auto name = juce::File::createLegalFileName (id.fromFirstOccurrenceOf ("user/", false, false));
    return name.isEmpty() ? juce::File() : userFolder().getChildFile (name + kExtension);
}

void PresetLibrary::refresh()
{
    entries = factoryEntries;
    std::vector<Entry> mine;
    for (const auto& file : userFolder().findChildFiles (juce::File::findFiles, false, juce::String ("*") + kExtension))
    {
        Patch p;
        if (file.getSize() < 1024 * 1024 && Patch::fromString (file.loadFileAsString(), p))
            mine.push_back ({ "user/" + file.getFileNameWithoutExtension(), p.name, p.category, false });
    }
    sort (mine);
    entries.insert (entries.end(), mine.begin(), mine.end());
}

bool PresetLibrary::load (const juce::String& id, Patch& result) const
{
    if (id.startsWith ("factory/"))
        return Patch::fromString (factoryText (id), result);
    if (id.startsWith ("user/"))
        if (const auto file = userFile (id); file.existsAsFile())
            return Patch::fromString (file.loadFileAsString(), result);
    return false;
}

juce::String PresetLibrary::save (const Patch& patch)
{
    const auto name = juce::File::createLegalFileName (patch.name.trim());
    if (name.isEmpty())
        return {};
    const auto id = "user/" + name;
    const auto file = userFile (id);
    if (! file.getParentDirectory().createDirectory() || ! file.replaceWithText (patch.toString()))
        return {};
    refresh();
    return id;
}

bool PresetLibrary::remove (const juce::String& id)
{
    const auto file = userFile (id);
    if (! id.startsWith ("user/") || ! file.existsAsFile())
        return false;
    const bool done = file.moveToTrash() || file.deleteFile();
    refresh();
    return done;
}

juce::String PresetLibrary::neighbour (const juce::String& id, int step) const
{
    if (entries.empty())
        return {};
    const int n = int (entries.size());
    for (int i = 0; i < n; ++i)
        if (entries[size_t (i)].id == id)
            return entries[size_t (((i + step) % n + n) % n)].id;
    return entries[step > 0 ? 0 : size_t (n - 1)].id;
}
} // namespace gs
