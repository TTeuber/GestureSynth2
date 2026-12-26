#pragma once

#include "Patch.h"
#include "PresetLibrary.h"

#include "core/Engine.h"
#include "core/Mailbox.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace gs
{
// A host parameter backed by one row of the parameter table.
class Parameter final : public juce::AudioProcessorParameterWithID
{
public:
    explicit Parameter (const ParamDef&);

    float getValue() const override { return value.load (std::memory_order_relaxed); }
    void setValue (float v) override { value.store (clamp01 (v), std::memory_order_relaxed); }
    float getDefaultValue() const override { return info.toNorm (info.def); }
    int getNumSteps() const override;
    bool isDiscrete() const override { return info.isDiscrete(); }
    bool isBoolean() const override { return info.kind == Kind::toggle; }
    juce::String getText (float normalised, int maxLength) const override;
    float getValueForText (const juce::String& text) const override { return info.toNorm (parseValue (info, text)); }

    const ParamDef& info;

private:
    std::atomic<float> value;
};

class Processor final : public juce::AudioProcessor, private juce::Timer
{
public:
    Processor();
    ~Processor() override;

    //==========================================================================
    // Editing the sound. Message thread only, except where a host may call in.
    Parameter& parameter (int i) { return *parameters[size_t (i)]; }
    Patch getPatch() const;
    void applyPatch (const Patch&);
    void setRoutes (const Routes&);
    void setShape (int lfo, const LfoShape&);
    void setMacroName (int macro, const juce::String&);

    // Goes up whenever anything other than a parameter value changes.
    int revision() const { return revisionCount.load(); }

    // Undo works on whole patches: call commit after each finished edit.
    void commit();
    bool undo();
    bool redo();
    bool canUndo() const { return canStep (-1); }
    bool canRedo() const { return canStep (1); }

    PresetLibrary presets;
    bool loadPreset (const juce::String& id);
    juce::String savePreset (const juce::String& name, const juce::String& category);
    juce::String presetId() const;
    bool isEdited() const; // differs from the preset it was loaded from

    //==========================================================================
    // From the on-screen keys to the audio thread
    void playEvent (const Event&);
    const Meters& meters() const { return engine.meters; }
    float takePeak (int channel) { return engine.meters.peaks[size_t (channel)].exchange (0.0f); }
    bool hostHasTempo() const { return hostTempo.load() > 0.0; }

    //==========================================================================
    const juce::String getName() const override { return JucePlugin_Name; }
    void prepareToPlay (double sampleRate, int blockSize) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool supportsMPE() const override { return true; }
    double getTailLengthSeconds() const override { return double (tail.load()); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    void timerCallback() override;
    void postMod();
    bool canStep (int by) const;
    bool step (int by);
    void setOrigin (const juce::String& preset, const Patch&);
    void handleMidi (const juce::MidiMessage&, int offset);
    void handleRpn (int channel, int value);

    Engine engine;
    std::array<Parameter*, size_t (kNumParams)> parameters {};

    // Everything here is guarded by the lock, because hosts may save or restore state
    // from other threads. The audio thread never takes it: it only sees the mailbox.
    juce::CriticalSection patchLock;
    Patch extras; // the parts of the patch that are not parameters
    juce::String currentPreset { "factory/init" };
    Patch presetPatch;
    std::vector<Patch> history;
    int historyPosition = 0;

    Mailbox<ModSetup> modMailbox;
    std::atomic<int> revisionCount { 0 };

    juce::AbstractFifo eventFifo { 512 };
    std::array<Event, 512> eventBuffer {};

    std::atomic<float> tail { 0.0f };
    std::atomic<double> hostTempo { 0.0 };
    juce::AudioBuffer<float> scratch;

    // Registered parameter numbers let MPE controllers configure the synth. They
    // arrive on the audio thread and are applied to the parameters by the timer.
    struct Rpn { int msb = 127, lsb = 127; };
    std::array<Rpn, 16> rpn {};
    std::atomic<int> pendingMpe { -1 }, pendingNoteRange { -1 }, pendingBendRange { -1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};

// Set by the standalone app, so the shared editor can offer its audio settings.
extern std::function<void()> showAudioSettings;
} // namespace gs
