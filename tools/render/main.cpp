#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include "dsp/SynthEngine.h"

namespace
{

struct RenderOptions
{
    juce::String midiPath;
    juce::String outPath { "renders/out.wav" };
    int testNote { 69 };
    double durationSeconds { 1.0 };
    double tailSeconds { 0.5 };
    double sampleRate { 48000.0 };
    nominalgain::dsp::SynthParameters params { nominalgain::dsp::SynthParameters::referencePluck() };
};

void printUsage()
{
    std::cout << "Usage: NominalGainRender [options]\n"
              << "  --midi <file.mid>                Input MIDI file (if omitted, renders --note)\n"
              << "  --note <0..127>                  Single MIDI note to render (default: 69 = A4)\n"
              << "  --duration <sec>                 Single-note duration in seconds (default: 1.0)\n"
              << "  --tail <sec>                     Extra render tail after last event (default: 0.5)\n"
              << "  --out <file.wav>                 Output WAV path (default: renders/out.wav)\n"
              << "  --samplerate <hz>                Sample rate (default: 48000)\n"
              << "  --preset <reference-pluck|open-saw>\n"
              << "                                   Base preset (default: reference-pluck)\n"
              << "  --waveform <saw|square>          Oscillator waveform\n"
              << "  --filter <ladder|svf>            Filter type\n"
              << "  --cutoff <hz>                    Filter cutoff Hz\n"
              << "  --res <0..0.95>                  Filter resonance\n"
              << "  --filter-env-oct <oct>           Filter envelope amount in octaves [-4..6]\n"
              << "  --filter-attack <ms>             Filter attack ms\n"
              << "  --filter-decay <ms>              Filter decay ms\n"
              << "  --filter-sustain <0..1>          Filter sustain level\n"
              << "  --filter-release <ms>            Filter release ms\n"
              << "  --vel-to-filter <0..1>           Velocity to filter envelope amount\n"
              << "  --gain <db>                      Output gain dB\n";
}

bool parseArgs (int argc, char* argv[], RenderOptions& opts)
{
    // Apply --preset first if present so explicit parameter overrides win regardless of order.
    for (int i = 1; i + 1 < argc; ++i)
    {
        if (juce::String (argv[i]) == "--preset")
        {
            const auto presetName = juce::String (argv[i + 1]).toLowerCase();
            if (presetName == "open-saw")
                opts.params = nominalgain::dsp::SynthParameters::openSaw();
            else
                opts.params = nominalgain::dsp::SynthParameters::referencePluck();
        }
    }

    for (int i = 1; i < argc; ++i)
    {
        const juce::String arg (argv[i]);
        auto nextValue = [&] () -> juce::String
        {
            if (i + 1 >= argc)
                return {};
            return juce::String (argv[++i]);
        };

        if (arg == "--help" || arg == "-h")
        {
            printUsage();
            return false;
        }
        else if (arg == "--preset")
            (void) nextValue();
        else if (arg == "--midi")
            opts.midiPath = nextValue();
        else if (arg == "--out")
            opts.outPath = nextValue();
        else if (arg == "--note")
            opts.testNote = juce::jlimit (0, 127, nextValue().getIntValue());
        else if (arg == "--duration")
            opts.durationSeconds = std::max (0.05, nextValue().getDoubleValue());
        else if (arg == "--tail")
            opts.tailSeconds = std::max (0.0, nextValue().getDoubleValue());
        else if (arg == "--samplerate")
            opts.sampleRate = std::max (8000.0, nextValue().getDoubleValue());
        else if (arg == "--cutoff")
            opts.params.cutoffHz = juce::jlimit (20.0f, 20000.0f, nextValue().getFloatValue());
        else if (arg == "--res")
            opts.params.resonance = juce::jlimit (0.0f, 0.95f, nextValue().getFloatValue());
        else if (arg == "--filter-env-oct")
            opts.params.filterEnvOctaves = juce::jlimit (-4.0f, 6.0f, nextValue().getFloatValue());
        else if (arg == "--filter-attack")
            opts.params.filterAttackMs = juce::jlimit (1.0f, 2000.0f, nextValue().getFloatValue());
        else if (arg == "--filter-decay")
            opts.params.filterDecayMs = juce::jlimit (5.0f, 3000.0f, nextValue().getFloatValue());
        else if (arg == "--filter-sustain")
            opts.params.filterSustain = juce::jlimit (0.0f, 1.0f, nextValue().getFloatValue());
        else if (arg == "--filter-release")
            opts.params.filterReleaseMs = juce::jlimit (2.0f, 3000.0f, nextValue().getFloatValue());
        else if (arg == "--vel-to-filter")
            opts.params.velocityToFilter = juce::jlimit (0.0f, 1.0f, nextValue().getFloatValue());
        else if (arg == "--gain")
            opts.params.outputGainDb = juce::jlimit (-60.0f, 6.0f, nextValue().getFloatValue());
        else if (arg == "--waveform")
            opts.params.waveform = (nextValue().toLowerCase() == "square")
                                       ? nominalgain::dsp::Waveform::square
                                       : nominalgain::dsp::Waveform::saw;
        else if (arg == "--filter")
            opts.params.filterType = (nextValue().toLowerCase() == "svf")
                                         ? nominalgain::dsp::FilterType::svf
                                         : nominalgain::dsp::FilterType::ladder;
        else
        {
            std::cerr << "Unknown option: " << arg << "\n";
            printUsage();
            return false;
        }
    }
    return true;
}

} // namespace

int main (int argc, char* argv[])
{
    RenderOptions opts;
    if (! parseArgs (argc, argv, opts))
        return 1;

    juce::MidiMessageSequence sequence;

    if (opts.midiPath.isNotEmpty())
    {
        const juce::File midiFileObj = juce::File::getCurrentWorkingDirectory().getChildFile (opts.midiPath);
        juce::FileInputStream stream (midiFileObj);
        if (! stream.openedOk())
        {
            std::cerr << "Failed to open MIDI file: " << midiFileObj.getFullPathName() << "\n";
            return 1;
        }

        juce::MidiFile midiFile;
        if (! midiFile.readFrom (stream))
        {
            std::cerr << "Invalid MIDI file: " << midiFileObj.getFullPathName() << "\n";
            return 1;
        }

        midiFile.convertTimestampTicksToSeconds();
        for (int t = 0; t < midiFile.getNumTracks(); ++t)
        {
            if (const auto* track = midiFile.getTrack (t))
                sequence.addSequence (*track, 0.0);
        }
        sequence.updateMatchedPairs();
        sequence.sort();
    }
    else
    {
        sequence.addEvent (juce::MidiMessage::noteOn (1, opts.testNote, 0.85f), 0.0);
        sequence.addEvent (juce::MidiMessage::noteOff (1, opts.testNote), opts.durationSeconds);
    }

    const double totalSeconds = sequence.getEndTime() + opts.tailSeconds;
    const int totalSamples = std::max (1, static_cast<int> (std::ceil (totalSeconds * opts.sampleRate)));
    constexpr int blockSize = 512;

    nominalgain::dsp::SynthEngine engine;
    engine.setParameters (opts.params);
    engine.prepare (opts.sampleRate, blockSize);

    juce::AudioBuffer<float> output (2, totalSamples);
    output.clear();

    juce::AudioBuffer<float> blockBuffer (2, blockSize);
    juce::MidiBuffer blockMidi;

    int eventIndex = 0;
    const int numEvents = sequence.getNumEvents();

    for (int sampleOffset = 0; sampleOffset < totalSamples; sampleOffset += blockSize)
    {
        const int numSamples = std::min (blockSize, totalSamples - sampleOffset);
        blockBuffer.setSize (2, numSamples, false, false, true);
        blockMidi.clear();

        while (eventIndex < numEvents)
        {
            const auto* holder = sequence.getEventPointer (eventIndex);
            const int eventSample = static_cast<int> (std::llround (holder->message.getTimeStamp() * opts.sampleRate));
            if (eventSample >= sampleOffset + numSamples)
                break;

            const int localSample = juce::jlimit (0, numSamples - 1, eventSample - sampleOffset);
            blockMidi.addEvent (holder->message, localSample);
            ++eventIndex;
        }

        engine.process (blockBuffer, blockMidi);

        for (int ch = 0; ch < 2; ++ch)
            output.copyFrom (ch, sampleOffset, blockBuffer, ch, 0, numSamples);
    }

    const juce::File outFile = juce::File::getCurrentWorkingDirectory().getChildFile (opts.outPath);
    outFile.getParentDirectory().createDirectory();
    if (outFile.existsAsFile())
        outFile.deleteFile();

    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::OutputStream> outStream (outFile.createOutputStream());
    auto* fileStreamPtr = dynamic_cast<juce::FileOutputStream*> (outStream.get());
    if (fileStreamPtr == nullptr || ! fileStreamPtr->openedOk())
    {
        std::cerr << "Failed to open output WAV for writing: " << outFile.getFullPathName() << "\n";
        return 1;
    }

    auto writer = wavFormat.createWriterFor (
        outStream,
        juce::AudioFormatWriterOptions()
            .withSampleRate (opts.sampleRate)
            .withNumChannels (2)
            .withBitsPerSample (24));
    if (writer == nullptr)
    {
        std::cerr << "Failed to create WAV writer.\n";
        return 1;
    }

    writer->writeFromAudioSampleBuffer (output, 0, totalSamples);
    writer.reset();

    std::cout << "Rendered " << totalSamples << " samples ("
              << totalSeconds << " s @ " << opts.sampleRate << " Hz) to "
              << outFile.getFullPathName() << "\n";
    return 0;
}
