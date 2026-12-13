#include <algorithm>
#include <optional>
#include <iostream>
#include <vector>

#include <juce_core/juce_core.h>

#include "plugin/NogSequence.h"
#include "plugin/OfflineWavRenderer.h"

namespace
{

struct RenderOptions
{
    juce::String midiPath;
    juce::String nogPath;
    bool useNogPatch { true };
    bool nogPatchApplied { false };
    std::optional<nominalgain::plugin::NogSequence> nog;
    juce::String outPath { "renders/out.wav" };
    int testNote { 69 };
    double durationSeconds { 1.0 };
    double tailSeconds { -1.0 }; // < 0 means auto-estimate from amp release + reverb tail
    double sampleRate { 48000.0 };
    bool includeDrums { false };
    nominalgain::dsp::SynthParameters params { nominalgain::dsp::SynthParameters::referencePluck() };
};

void printUsage()
{
    std::cout << "Usage: NominalGainRender [options]\n"
              << "  --midi <file.mid>                Input MIDI file (if omitted, renders --note)\n"
              << "  --nog <file.nog>                 Input NominalGain pattern (uses its BPM and loop length;\n"
              << "                                   its embedded synthParameters are the base patch\n"
              << "                                   unless --preset/--no-nog-patch; other flags override)\n"
              << "  --no-nog-patch                   Ignore the .nog file's embedded synthParameters\n"
              << "  --include-drums                  Include GM channel 10 drum notes (default: skipped)\n"
              << "  --note <0..127>                  Single MIDI note to render (default: 69 = A4)\n"
              << "  --duration <sec>                 Single-note duration in seconds (default: 1.0)\n"
              << "  --tail <sec>                     Extra tail in seconds (default: auto from release/reverb)\n"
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
              << "  --amp-attack <ms>                Amp attack ms\n"
              << "  --amp-decay <ms>                 Amp decay ms\n"
              << "  --amp-sustain <0..1>             Amp sustain level\n"
              << "  --amp-release <ms>               Amp release ms\n"
              << "  --reverb <on|off>                Enable stereo reverb\n"
              << "  --reverb-mix <0..1>              Reverb wet mix\n"
              << "  --reverb-size <0..1>             Reverb room size\n"
              << "  --gain <db>                      Output gain dB\n";
}

bool parseArgs (int argc, char* argv[], RenderOptions& opts)
{
    // Pass 1: choose the base patch (preset, or the .nog's embedded patch), so that every
    // individual flag in pass 2 overrides it regardless of argument order.
    bool presetGiven = false;
    for (int i = 1; i < argc; ++i)
    {
        const juce::String arg (argv[i]);
        if (arg == "--no-nog-patch")
            opts.useNogPatch = false;
        else if (arg == "--preset")
            presetGiven = true;
        else if (arg == "--nog" && i + 1 < argc)
            opts.nogPath = argv[++i];
    }

    if (opts.nogPath.isNotEmpty())
    {
        const auto nogFile = juce::File::getCurrentWorkingDirectory().getChildFile (opts.nogPath);
        juce::String error;
        opts.nog = nominalgain::plugin::NogSequence::loadFromFile (nogFile, &error);
        if (! opts.nog.has_value())
        {
            std::cerr << error << "\n";
            return false;
        }

        if (opts.useNogPatch && ! presetGiven && opts.nog->synthParameters.has_value())
        {
            opts.params = *opts.nog->synthParameters;
            opts.nogPatchApplied = true;
        }
    }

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
        else if (arg == "--nog")
            (void) nextValue(); // loaded in pass 1
        else if (arg == "--no-nog-patch")
            continue;
        else if (arg == "--include-drums")
            opts.includeDrums = true;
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
        else if (arg == "--amp-attack")
            opts.params.ampAttackMs = juce::jlimit (1.0f, 2000.0f, nextValue().getFloatValue());
        else if (arg == "--amp-decay")
            opts.params.ampDecayMs = juce::jlimit (5.0f, 3000.0f, nextValue().getFloatValue());
        else if (arg == "--amp-sustain")
            opts.params.ampSustain = juce::jlimit (0.0f, 1.0f, nextValue().getFloatValue());
        else if (arg == "--amp-release")
            opts.params.ampReleaseMs = juce::jlimit (2.0f, 3000.0f, nextValue().getFloatValue());
        else if (arg == "--reverb")
        {
            const auto v = nextValue().toLowerCase();
            opts.params.reverbEnabled = (v == "on" || v == "1" || v == "true");
        }
        else if (arg == "--reverb-mix")
            opts.params.reverbMix = juce::jlimit (0.0f, 1.0f, nextValue().getFloatValue());
        else if (arg == "--reverb-size")
            opts.params.reverbSize = juce::jlimit (0.0f, 1.0f, nextValue().getFloatValue());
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

    std::vector<nominalgain::dsp::TimedMidiEvent> events;
    double sequenceEndSeconds = 0.0;

    if (opts.nog.has_value() && opts.midiPath.isNotEmpty())
    {
        std::cerr << "Use either --midi or --nog, not both.\n";
        return 1;
    }

    if (opts.nog.has_value())
    {
        events = opts.nog->toTimedMidiEvents (&sequenceEndSeconds);
        std::cout << "Pattern: " << opts.nog->notes.size() << " notes, " << opts.nog->bpm << " BPM, "
                  << opts.nog->lengthBeats << " beats"
                  << (opts.nog->synthParameters.has_value()
                          ? (opts.nogPatchApplied ? " (embedded patch)" : " (embedded patch ignored)")
                          : "")
                  << "\n";
    }
    else if (opts.midiPath.isNotEmpty())
    {
        const juce::File midiFileObj = juce::File::getCurrentWorkingDirectory().getChildFile (opts.midiPath);
        juce::String error;
        if (! nominalgain::plugin::OfflineWavRenderer::loadMidiEventsFromFile (
                midiFileObj, events, sequenceEndSeconds, ! opts.includeDrums, &error))
        {
            std::cerr << error << "\n";
            return 1;
        }
    }
    else
    {
        events.push_back ({ 0.0, juce::MidiMessage::noteOn (1, opts.testNote, 0.85f) });
        events.push_back ({ opts.durationSeconds, juce::MidiMessage::noteOff (1, opts.testNote) });
        sequenceEndSeconds = opts.durationSeconds;
    }

    const juce::File outFile = juce::File::getCurrentWorkingDirectory().getChildFile (opts.outPath);
    int totalSamples = 0;
    double totalSeconds = 0.0;
    juce::String error;

    if (! nominalgain::plugin::OfflineWavRenderer::renderEventsToWavFile (
            events,
            sequenceEndSeconds,
            opts.tailSeconds,
            opts.sampleRate,
            opts.params,
            outFile,
            &totalSamples,
            &totalSeconds,
            &error))
    {
        std::cerr << error << "\n";
        return 1;
    }

    std::cout << "Rendered " << totalSamples << " samples ("
              << totalSeconds << " s @ " << opts.sampleRate << " Hz) to "
              << outFile.getFullPathName() << "\n";
    return 0;
}
