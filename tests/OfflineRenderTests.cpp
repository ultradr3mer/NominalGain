#include <algorithm>
#include <cmath>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include "dsp/SequenceRenderer.h"
#include "dsp/SynthEngine.h"
#include "plugin/OfflineWavRenderer.h"

namespace
{

using nominalgain::dsp::SequenceRenderer;
using nominalgain::dsp::SynthEngine;
using nominalgain::dsp::SynthParameters;
using nominalgain::dsp::TimedMidiEvent;
using nominalgain::plugin::OfflineWavRenderer;

juce::File writeTempMidiFile (const juce::File& dir, const juce::String& name,
                              const std::vector<juce::MidiMessage>& messages)
{
    juce::MidiMessageSequence track;
    for (const auto& m : messages)
        track.addEvent (m);
    track.updateMatchedPairs();

    juce::MidiFile midiFile;
    midiFile.setTicksPerQuarterNote (960);
    midiFile.addTrack (track);

    auto file = dir.getChildFile (name);
    file.deleteFile();
    juce::FileOutputStream out (file);
    midiFile.writeTo (out);
    out.flush();
    return file;
}

juce::MidiMessage atTick (juce::MidiMessage m, double ticks)
{
    m.setTimeStamp (ticks);
    return m;
}

class OfflineRenderTests final : public juce::UnitTest
{
public:
    OfflineRenderTests() : juce::UnitTest ("NominalGain OfflineRender Tests") {}

    void runTest() override
    {
        tempDir = juce::File::createTempFile ("nominalgain-render-tests");
        tempDir.createDirectory();

        testRenderMidiFileDryAndWithReverb();
        testSkipDrumChannelConsistency();
        testOfflineRendererMatchesLiveEngine();

        tempDir.deleteRecursively();
    }

private:
    juce::File tempDir;

    void testRenderMidiFileDryAndWithReverb()
    {
        beginTest ("MIDI file renders valid 24-bit stereo WAV dry and with reverb tail");

        // 120 BPM, 960 PPQ -> 1 beat = 0.5 s = 960 ticks; 4 quarter notes = 2.0 s
        const auto midiFile = writeTempMidiFile (
            tempDir,
            "hook.mid",
            {
                atTick (juce::MidiMessage::noteOn (1, 67, 0.85f), 0),
                atTick (juce::MidiMessage::noteOff (1, 67), 360),
                atTick (juce::MidiMessage::noteOn (1, 69, 0.85f), 960),
                atTick (juce::MidiMessage::noteOff (1, 69), 1320),
                atTick (juce::MidiMessage::noteOn (1, 70, 0.90f), 1920),
                atTick (juce::MidiMessage::noteOff (1, 70), 2280),
                atTick (juce::MidiMessage::noteOn (1, 69, 0.85f), 2880),
                atTick (juce::MidiMessage::noteOff (1, 69), 3240)
            });

        std::vector<TimedMidiEvent> events;
        double endSeconds = 0.0;
        juce::String error;
        expect (OfflineWavRenderer::loadMidiEventsFromFile (midiFile, events, endSeconds, true, &error), error);
        expectEquals (static_cast<int> (events.size()), 8);

        auto dryParams = SynthParameters::referencePluck();
        dryParams.reverbEnabled = false;

        auto wetParams = SynthParameters::referencePluck();
        wetParams.reverbEnabled = true;
        wetParams.reverbMix = 0.45f;
        wetParams.reverbSize = 0.70f;

        const auto dryWav = tempDir.getChildFile ("dry.wav");
        const auto wetWav = tempDir.getChildFile ("wet.wav");

        expect (OfflineWavRenderer::renderEventsToWavFile (
            events, endSeconds, -1.0, 48000.0, dryParams, dryWav, nullptr, nullptr, &error), error);
        expect (OfflineWavRenderer::renderEventsToWavFile (
            events, endSeconds, -1.0, 48000.0, wetParams, wetWav, nullptr, nullptr, &error), error);

        juce::WavAudioFormat wavFormat;
        std::unique_ptr<juce::AudioFormatReader> dryReader (wavFormat.createReaderFor (dryWav.createInputStream().release(), true));
        std::unique_ptr<juce::AudioFormatReader> wetReader (wavFormat.createReaderFor (wetWav.createInputStream().release(), true));

        expect (dryReader != nullptr);
        expect (wetReader != nullptr);
        expectEquals (static_cast<int> (dryReader->sampleRate), 48000);
        expectEquals (static_cast<int> (dryReader->numChannels), 2);
        expectEquals (static_cast<int> (dryReader->bitsPerSample), 24);
        expect (wetReader->lengthInSamples > dryReader->lengthInSamples,
                "Auto tail with reverb should be longer than dry tail");

        juce::AudioBuffer<float> wetBuf (2, static_cast<int> (wetReader->lengthInSamples));
        wetReader->read (&wetBuf, 0, wetBuf.getNumSamples(), 0, true, true);

        float peak = 0.0f;
        double dcSum = 0.0;
        const auto* left = wetBuf.getReadPointer (0);
        for (int i = 0; i < wetBuf.getNumSamples(); ++i)
        {
            expect (std::isfinite (left[i]));
            peak = std::max (peak, std::abs (left[i]));
            dcSum += left[i];
        }
        expect (peak > 0.05f && peak <= 1.0f);
        expect (std::abs (dcSum / wetBuf.getNumSamples()) < 0.01);

        // Measure tail RMS well after last note release (e.g. 2.1 s .. 2.7 s).
        const int tailStart = static_cast<int> (2.1 * 48000.0);
        const int tailLen = static_cast<int> (0.6 * 48000.0);
        double wetTailSq = 0.0;
        for (int i = tailStart; i < std::min (wetBuf.getNumSamples(), tailStart + tailLen); ++i)
            wetTailSq += static_cast<double> (left[i]) * left[i];
        const double wetTailRms = std::sqrt (wetTailSq / tailLen);
        expect (wetTailRms > 1.0e-4, "Expected audible reverb tail in rendered WAV");
    }

    void testSkipDrumChannelConsistency()
    {
        beginTest ("MIDI loader skips GM drum channel 10 by default");

        const auto midiFile = writeTempMidiFile (
            tempDir,
            "mixed.mid",
            {
                atTick (juce::MidiMessage::noteOn (1, 60, 0.8f), 0),
                atTick (juce::MidiMessage::noteOff (1, 60), 480),
                atTick (juce::MidiMessage::noteOn (10, 36, 1.0f), 0),
                atTick (juce::MidiMessage::noteOff (10, 36), 480)
            });

        std::vector<TimedMidiEvent> skipped;
        double endSec = 0.0;
        expect (OfflineWavRenderer::loadMidiEventsFromFile (midiFile, skipped, endSec, true));
        expectEquals (static_cast<int> (skipped.size()), 2);

        std::vector<TimedMidiEvent> included;
        expect (OfflineWavRenderer::loadMidiEventsFromFile (midiFile, included, endSec, false));
        expectEquals (static_cast<int> (included.size()), 4);
    }

    void testOfflineRendererMatchesLiveEngine()
    {
        beginTest ("SequenceRenderer matches block-by-block SynthEngine output");

        const auto params = SynthParameters::referencePluck();
        constexpr double sr = 48000.0;
        const std::vector<TimedMidiEvent> events {
            { 0.0, juce::MidiMessage::noteOn (1, 67, 0.9f) },
            { 0.25, juce::MidiMessage::noteOff (1, 67) }
        };

        juce::AudioBuffer<float> offlineBuf;
        SequenceRenderer::render (events, 0.25, 0.35, sr, params, offlineBuf);

        constexpr int blockSize = 512;
        SynthEngine engine;
        engine.setParameters (params);
        engine.prepare (sr, blockSize);

        juce::AudioBuffer<float> liveBuf (2, offlineBuf.getNumSamples());
        liveBuf.clear();
        juce::AudioBuffer<float> block (2, blockSize);
        juce::MidiBuffer midi;

        const int offSample = static_cast<int> (std::llround (0.25 * sr));
        for (int pos = 0; pos < liveBuf.getNumSamples(); pos += blockSize)
        {
            const int n = std::min (blockSize, liveBuf.getNumSamples() - pos);
            block.setSize (2, n, false, false, true);
            midi.clear();

            if (pos == 0)
                midi.addEvent (events[0].message, 0);
            if (offSample >= pos && offSample < pos + n)
                midi.addEvent (events[1].message, offSample - pos);

            engine.process (block, midi);
            for (int ch = 0; ch < 2; ++ch)
                liveBuf.copyFrom (ch, pos, block, ch, 0, n);
        }

        float maxDiff = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* a = offlineBuf.getReadPointer (ch);
            const auto* b = liveBuf.getReadPointer (ch);
            for (int i = 0; i < liveBuf.getNumSamples(); ++i)
                maxDiff = std::max (maxDiff, std::abs (a[i] - b[i]));
        }
        expect (maxDiff < 1.0e-6f, "Offline render diverged from live engine: " + juce::String (maxDiff));
    }
};

static OfflineRenderTests offlineRenderTests;

} // namespace
