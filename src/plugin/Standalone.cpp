// The standalone app: one native window around the same editor the plugins use.
// JUCE's stock window would draw its own title bar and options button over it, and
// would leave its settings file loose in the user's library.

#include "Processor.h"
#include "Settings.h"

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace
{
class MainWindow final : public juce::DocumentWindow
{
public:
    MainWindow (const juce::String& title, juce::PropertySet* settings)
        : DocumentWindow (title, juce::Colour (0xff080c0b), minimiseButton | closeButton),
          holder (settings, false, {}, nullptr, {}, true)
    {
        setUsingNativeTitleBar (true);
        editor.reset (holder.processor->createEditorAndMakeActive());
        setContentNonOwned (editor.get(), true);
        setResizable (false, false); // resized from the corner of the page, which keeps its shape
        centreWithSize (getWidth(), getHeight());
        gs::showAudioSettings = [this] { holder.showAudioSettingsDialog(); };
        setVisible (true);
    }

    ~MainWindow() override
    {
        gs::showAudioSettings = nullptr;
        clearContentComponent();
        holder.processor->editorBeingDeleted (editor.get());
        editor = nullptr;
    }

    void closeButtonPressed() override { juce::JUCEApplicationBase::quit(); }

    juce::StandalonePluginHolder holder;

private:
    std::unique_ptr<juce::AudioProcessorEditor> editor;
};

class App final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JucePlugin_Name; }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise (const juce::String&) override
    {
        juce::PropertiesFile::Options options;
        gs::dataFolder().createDirectory();
        settings = std::make_unique<juce::PropertiesFile> (gs::dataFolder().getChildFile ("standalone.settings"), options);
        window = std::make_unique<MainWindow> (getApplicationName(), settings.get());
    }

    void shutdown() override
    {
        if (window != nullptr)
            window->holder.savePluginState();
        window = nullptr;
        if (settings != nullptr)
            settings->saveIfNeeded();
    }

    void systemRequestedQuit() override { quit(); }

private:
    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<MainWindow> window;
};
} // namespace

START_JUCE_APPLICATION (App)
