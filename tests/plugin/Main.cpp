#include <catch2/catch_session.hpp>
#include <juce_gui_extra/juce_gui_extra.h>

int main (int argc, char* argv[])
{
    // Keep the tests out of the user's own presets and settings.
    const auto folder = juce::File::createTempFile ("gs2-tests");
    folder.createDirectory();
   #if JUCE_WINDOWS
    _putenv_s ("GS2_DATA_DIR", folder.getFullPathName().toRawUTF8());
   #else
    setenv ("GS2_DATA_DIR", folder.getFullPathName().toRawUTF8(), 1);
   #endif

    const juce::ScopedJuceInitialiser_GUI juce;
    const int result = Catch::Session().run (argc, argv);
    folder.deleteRecursively();
    return result;
}
