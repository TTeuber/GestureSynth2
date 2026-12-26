// Works on factory presets from the command line.
//
//   gs_presets render <folder> [id...]     plays each preset into a .wav and prints how loud and bright it is
//   gs_presets tidy <file.gs2preset> <presets/name.json>
//                                          turns a preset saved from the synth into a factory one
#include "plugin/Processor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <complex>
#include <iostream>
#include <numeric>

namespace
{
constexpr double kRate = 48000.0;
constexpr int kBlock = 480;

struct Note
{
    double start, length;
    int pitch;
    float velocity;
};

// Something idiomatic to play in each category.
std::vector<Note> phraseFor (const juce::String& category)
{
    if (category == "bass")
        return { { 0, .22, 36, .9f }, { .25, .22, 36, .6f }, { .5, .22, 48, .8f }, { .75, .45, 39, .9f }, { 1.25, .22, 36, .7f }, { 1.5, 1.4, 31, 1.0f } };
    if (category == "leads")
        return { { 0, .5, 60, .8f }, { .45, .5, 63, .8f }, { .9, .5, 67, .9f }, { 1.35, 1.6, 70, 1.0f } };
    if (category == "plucks" || category == "keys")
        return { { 0, .4, 60, .7f }, { .25, .4, 64, .6f }, { .5, .4, 67, .8f }, { .75, .4, 71, .7f }, { 1.0, 1.8, 48, .8f }, { 1.0, 1.8, 64, .8f }, { 1.0, 1.8, 67, .8f }, { 1.0, 1.8, 72, .9f } };
    if (category == "arps")
        return { { 0, 3.8, 48, .8f }, { 0, 3.8, 55, .8f }, { 0, 3.8, 60, .8f }, { 0, 3.8, 63, .8f } };
    if (category == "fx")
        return { { 0, 5.0, 48, .9f } };
    return { { 0, 3.0, 48, .7f }, { 0, 3.0, 55, .7f }, { 0, 3.0, 60, .8f }, { 0, 3.0, 64, .8f } };
}

double decibels (double v) { return 20.0 * std::log10 (std::max (v, 1.0e-6)); }

void fft (std::vector<std::complex<double>>& x)
{
    const size_t n = x.size();
    if (n < 2)
        return;
    std::vector<std::complex<double>> even (n / 2), odd (n / 2);
    for (size_t i = 0; i < n / 2; ++i)
    {
        even[i] = x[2 * i];
        odd[i] = x[2 * i + 1];
    }
    fft (even);
    fft (odd);
    for (size_t i = 0; i < n / 2; ++i)
    {
        const auto t = std::polar (1.0, -juce::MathConstants<double>::twoPi * double (i) / double (n)) * odd[i];
        x[i] = even[i] + t;
        x[i + n / 2] = even[i] - t;
    }
}

// Average frequency, weighted by level, over a sixth of a second of the left channel.
double centroid (const juce::AudioBuffer<float>& audio, int from)
{
    constexpr int size = 8192;
    std::vector<std::complex<double>> data (size);
    for (int i = 0; i < size && from + i < audio.getNumSamples(); ++i)
        data[size_t (i)] = double (audio.getSample (0, from + i)) * (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / size));
    fft (data);
    double sum = 0.0, weighted = 0.0;
    for (int i = 1; i < size / 2; ++i)
    {
        const double level = std::abs (data[size_t (i)]);
        sum += level;
        weighted += level * i * kRate / size;
    }
    return sum > 1.0e-6 ? weighted / sum : 0.0;
}

// Integrated loudness in LUFS (ITU-R BS.1770, with its two gates).
double loudness (const juce::AudioBuffer<float>& audio, int length)
{
    struct Biquad
    {
        double b0, b1, b2, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        double run (double x)
        {
            const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }
    };
    const int hop = int (kRate / 10.0), window = 4 * hop;
    std::vector<double> power (size_t (length), 0.0);
    for (int c = 0; c < 2; ++c)
    {
        // The standard's own coefficients, which are for 48 kHz.
        Biquad shelf { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 };
        Biquad high { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
        for (int i = 0; i < length; ++i)
            power[size_t (i)] += std::pow (high.run (shelf.run (double (audio.getSample (c, i)))), 2.0);
    }
    std::vector<double> blocks;
    for (int at = 0; at + window <= length; at += hop)
        blocks.push_back (std::accumulate (power.begin() + at, power.begin() + at + window, 0.0) / window);
    const auto lufs = [] (double p) { return -0.691 + 10.0 * std::log10 (std::max (p, 1.0e-12)); };
    double threshold = -70.0;
    for (int pass = 0; pass < 2; ++pass)
    {
        double sum = 0.0;
        int count = 0;
        for (const double b : blocks)
            if (lufs (b) > threshold)
            {
                sum += b;
                ++count;
            }
        if (count == 0)
            return -70.0;
        if (pass == 1)
            return lufs (sum / count);
        threshold = lufs (sum / count) - 10.0;
    }
    return -70.0;
}

int render (const juce::File& folder, const juce::StringArray& ids)
{
    folder.createDirectory();
    gs::Processor synth;
    const auto row = [] (const juce::StringArray& cells)
    {
        std::cout << cells[0].paddedRight (' ', 18) << cells[1].paddedRight (' ', 11);
        for (int i = 2; i < cells.size(); ++i)
            std::cout << cells[i].paddedLeft (' ', 9);
        std::cout << std::endl;
    };
    // Peak in dBFS, loudness in LUFS, how much is stereo, average frequency at the start
    // and end of the last note, and what is left three seconds after the last note ends.
    row ({ "preset", "category", "peak", "loudness", "side %", "hz early", "hz late", "left" });
    for (const auto& entry : synth.presets.list())
    {
        if (! ids.isEmpty() && ! ids.contains (entry.id.fromFirstOccurrenceOf ("/", false, false)))
            continue;
        gs::Processor fresh;
        fresh.loadPreset (entry.id);
        fresh.setRateAndBufferSizeDetails (kRate, kBlock);
        fresh.prepareToPlay (kRate, kBlock);
        const auto phrase = phraseFor (entry.category);
        double end = 0.0;
        for (const auto& n : phrase)
            end = std::max (end, n.start + n.length);
        const int total = int ((end + 3.0) * kRate) / kBlock * kBlock;

        juce::AudioBuffer<float> audio (2, total), block (2, kBlock);
        for (int at = 0; at < total; at += kBlock)
        {
            juce::MidiBuffer midi;
            for (const auto& n : phrase)
            {
                const auto event = [&] (double time, const juce::MidiMessage& m)
                {
                    if (const int offset = int (time * kRate) - at; offset >= 0 && offset < kBlock)
                        midi.addEvent (m, offset);
                };
                event (n.start, juce::MidiMessage::noteOn (1, n.pitch, n.velocity));
                event (n.start + n.length, juce::MidiMessage::noteOff (1, n.pitch));
            }
            if (entry.category == "gestures") // lean into the notes
            {
                const auto press = juce::jlimit (0, 100, int (100.0 * double (at) / kRate));
                midi.addEvent (juce::MidiMessage::channelPressureChange (1, press), 0);
                midi.addEvent (juce::MidiMessage::controllerEvent (1, 74, press / 2), 0);
            }
            fresh.processBlock (block, midi);
            for (int c = 0; c < 2; ++c)
                audio.copyFrom (c, at, block, c, 0, kBlock);
        }

        const int body = int (end * kRate);
        double mid = 0.0, side = 0.0;
        for (int i = 0; i < body; ++i)
        {
            const double l = audio.getSample (0, i), r = audio.getSample (1, i);
            mid += (l + r) * (l + r);
            side += (l - r) * (l - r);
        }
        const int last = int (phrase.back().start * kRate);
        const auto whole = [] (double v) { return juce::String (juce::roundToInt (v)); };
        row ({ entry.name, entry.category, juce::String (decibels (audio.getMagnitude (0, total)), 1), juce::String (loudness (audio, body), 1),
               whole (100.0 * side / std::max (mid + side, 1.0e-9)), whole (centroid (audio, last + 480)), whole (centroid (audio, body - 9000)),
               whole (decibels (audio.getMagnitude (total - 4800, 4800))) });

        const auto file = folder.getChildFile (entry.id.fromFirstOccurrenceOf ("/", false, false) + ".wav");
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        if (auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (kRate).withNumChannels (2).withBitsPerSample (24)))
            writer->writeFromAudioSampleBuffer (audio, 0, total);
    }
    return 0;
}

int tidy (const juce::File& from, const juce::File& to)
{
    gs::Patch patch;
    juce::String error;
    if (! gs::Patch::fromString (from.loadFileAsString(), patch, &error))
    {
        std::cerr << "Could not read " << from.getFullPathName() << ": " << error << "\n";
        return 1;
    }
    return to.replaceWithText (patch.toString (true)) ? 0 : 1;
}
} // namespace

int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI juce;
    juce::StringArray arguments;
    for (int i = 1; i < argc; ++i)
        arguments.add (juce::String::fromUTF8 (argv[i]));
    const auto file = [&] (int i) { return juce::File::getCurrentWorkingDirectory().getChildFile (arguments[i]); };

    if (arguments[0] == "render" && arguments.size() >= 2)
    {
        auto ids = arguments;
        ids.removeRange (0, 2);
        return render (file (1), ids);
    }
    if (arguments[0] == "tidy" && arguments.size() == 3)
        return tidy (file (1), file (2));
    std::cerr << "Usage: gs_presets render <folder> [id...]\n       gs_presets tidy <file.gs2preset> <presets/name.json>\n";
    return 1;
}
