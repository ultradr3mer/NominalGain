#include <cmath>
#include <complex>
#include <vector>

#include <juce_core/juce_core.h>

#include "dsp/SynthEngine.h"

namespace
{

juce::AudioBuffer<float> renderSingleNote (double sampleRate,
                                           int midiNote,
                                           float velocity,
                                           double noteDurationSec,
                                           double totalDurationSec,
                                           const nominalgain::dsp::SynthParameters& params)
{
    constexpr int blockSize = 256;
    const int totalSamples = static_cast<int> (std::ceil (totalDurationSec * sampleRate));
    const int noteOffSample = static_cast<int> (std::llround (noteDurationSec * sampleRate));

    nominalgain::dsp::SynthEngine engine;
    engine.setParameters (params);
    engine.prepare (sampleRate, blockSize);

    juce::AudioBuffer<float> out (2, totalSamples);
    out.clear();

    juce::AudioBuffer<float> block (2, blockSize);
    juce::MidiBuffer midi;

    for (int pos = 0; pos < totalSamples; pos += blockSize)
    {
        const int n = std::min (blockSize, totalSamples - pos);
        block.setSize (2, n, false, false, true);
        midi.clear();

        if (pos == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, midiNote, velocity), 0);

        if (noteOffSample >= pos && noteOffSample < pos + n)
            midi.addEvent (juce::MidiMessage::noteOff (1, midiNote), noteOffSample - pos);

        engine.process (block, midi);

        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, pos, block, ch, 0, n);
    }

    return out;
}

double measureToneMagnitude (const float* samples, int startSample, int numSamples,
                             double freqHz, double sampleRate)
{
    const double twoPi = 2.0 * juce::MathConstants<double>::pi;
    std::complex<double> sum (0.0, 0.0);

    for (int i = 0; i < numSamples; ++i)
    {
        const double window = 0.5 * (1.0 - std::cos (twoPi * i / (numSamples - 1)));
        const double angle = twoPi * freqHz * i / sampleRate;
        const double v = static_cast<double> (samples[startSample + i]) * window;
        sum += std::complex<double> (v * std::cos (angle), -v * std::sin (angle));
    }

    return std::abs (sum);
}

double measureHarmonicCentroidHz (const float* samples, int startSample, int numSamples,
                                  double fundamentalHz, int maxHarmonic, double sampleRate)
{
    double weightedSum = 0.0;
    double magSum = 0.0;

    for (int k = 1; k <= maxHarmonic; ++k)
    {
        const double freq = fundamentalHz * k;
        if (freq >= sampleRate * 0.45)
            break;

        const double mag = measureToneMagnitude (samples, startSample, numSamples, freq, sampleRate);
        weightedSum += freq * mag;
        magSum += mag;
    }

    return magSum > 1.0e-12 ? (weightedSum / magSum) : 0.0;
}

/**
 * Renders one note (on at 0, off at noteOffSec) and switches to `paramsAfter` at changeAtSec
 * (rounded to a block boundary), the way a host automates a parameter between blocks.
 */
juce::AudioBuffer<float> renderWithParameterChange (double sampleRate,
                                                    int midiNote,
                                                    double noteOffSec,
                                                    double totalDurationSec,
                                                    const nominalgain::dsp::SynthParameters& paramsBefore,
                                                    double changeAtSec,
                                                    const nominalgain::dsp::SynthParameters& paramsAfter)
{
    constexpr int blockSize = 256;
    const int totalSamples = static_cast<int> (std::ceil (totalDurationSec * sampleRate));
    const int noteOffSample = static_cast<int> (std::llround (noteOffSec * sampleRate));
    const int changeSample = static_cast<int> (std::llround (changeAtSec * sampleRate));

    nominalgain::dsp::SynthEngine engine;
    engine.setParameters (paramsBefore);
    engine.prepare (sampleRate, blockSize);

    juce::AudioBuffer<float> out (2, totalSamples);
    juce::AudioBuffer<float> block (2, blockSize);
    juce::MidiBuffer midi;
    bool changed = false;

    for (int pos = 0; pos < totalSamples; pos += blockSize)
    {
        const int n = std::min (blockSize, totalSamples - pos);
        block.setSize (2, n, false, false, true);
        midi.clear();

        if (! changed && pos >= changeSample)
        {
            engine.setParameters (paramsAfter);
            changed = true;
        }
        if (pos == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, midiNote, 0.9f), 0);
        if (noteOffSample >= pos && noteOffSample < pos + n)
            midi.addEvent (juce::MidiMessage::noteOff (1, midiNote), noteOffSample - pos);

        engine.process (block, midi);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, pos, block, ch, 0, n);
    }
    return out;
}

double windowEnergy (const juce::AudioBuffer<float>& buffer, int channel, double startSec, double endSec, double sampleRate)
{
    const int start = juce::jlimit (0, buffer.getNumSamples(), static_cast<int> (startSec * sampleRate));
    const int end = juce::jlimit (0, buffer.getNumSamples(), static_cast<int> (endSec * sampleRate));
    double sum = 0.0;
    const auto* data = buffer.getReadPointer (channel);
    for (int i = start; i < end; ++i)
        sum += static_cast<double> (data[i]) * data[i];
    return end > start ? sum / (end - start) : 0.0;
}

double windowRms (const juce::AudioBuffer<float>& buffer, double startSec, double endSec, double sampleRate)
{
    return std::sqrt (0.5 * (windowEnergy (buffer, 0, startSec, endSec, sampleRate)
                             + windowEnergy (buffer, 1, startSec, endSec, sampleRate)));
}

float maxSampleDelta (const juce::AudioBuffer<float>& buffer, double startSec, double endSec, double sampleRate)
{
    const int start = std::max (1, static_cast<int> (startSec * sampleRate));
    const int end = std::min (buffer.getNumSamples(), static_cast<int> (endSec * sampleRate));
    float maxDelta = 0.0f;
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        const auto* data = buffer.getReadPointer (ch);
        for (int i = start; i < end; ++i)
            maxDelta = std::max (maxDelta, std::abs (data[i] - data[i - 1]));
    }
    return maxDelta;
}

/** Mean frequency from rising zero crossings (linearly interpolated) in [startSample, endSample). */
double measureZeroCrossingHz (const float* data, int startSample, int endSample, double sampleRate)
{
    double firstCrossing = -1.0, lastCrossing = -1.0;
    int crossings = 0;
    for (int i = std::max (1, startSample); i < endSample; ++i)
    {
        const float a = data[i - 1];
        const float b = data[i];
        if (a < 0.0f && b >= 0.0f)
        {
            const double t = static_cast<double> (i - 1) + static_cast<double> (a / (a - b));
            if (crossings == 0)
                firstCrossing = t;
            lastCrossing = t;
            ++crossings;
        }
    }
    return crossings >= 2 ? (crossings - 1) * sampleRate / (lastCrossing - firstCrossing) : 0.0;
}

bool allFinite (const juce::AudioBuffer<float>& buffer)
{
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            if (! std::isfinite (buffer.getSample (ch, i)))
                return false;
    return true;
}

class SynthEngineTests final : public juce::UnitTest
{
public:
    SynthEngineTests() : juce::UnitTest ("NominalGain SynthEngine DSP Tests") {}

    void runTest() override
    {
        testSanityAcrossSampleRates();
        testPitchAccuracyA4();
        testSawHarmonicsOpenFilter();
        testSquareHarmonics();
        testLowPassAttenuation();
        testFilterEnvelopeDecaySpectralCentroid();
        testVelocityModulatesFilter();
        testReferencePluckPhraseSanity();
        testReverbOffLeavesDrySignalUntouched();
        testClickFreeBoundariesAndVoiceStealing();
        testUnisonStereoWidthAndLevel();
        testStereoDelayEchoTiming();
        testDelayToggleOffLetsTailRingOut();
        testSidechainDucksOnTheBeat();
        testDriveAndHardPluckPreset();
        testDriveLeavesZeroContinuously();
        testWideDriveLeadPresetSanity();
        testPitchEnvelopeDropsOntoNote();
        testModulationOffIsBitIdentical();
        testLfoWobblesPitchSmoothly();
        testLfoWobblesFilterSmoothlyAndSafely();
    }

private:
    void testSanityAcrossSampleRates()
    {
        beginTest ("No NaN/Inf, peak <= 0 dBFS, no DC offset at 44.1/48/96 kHz");

        for (const double sr : { 44100.0, 48000.0, 96000.0 })
        {
            auto params = nominalgain::dsp::SynthParameters::referencePluck();
            params.outputGainDb = -6.0f;

            constexpr int blockSize = 256;
            const int totalSamples = static_cast<int> (sr * 1.2);
            nominalgain::dsp::SynthEngine engine;
            engine.setParameters (params);
            engine.prepare (sr, blockSize);

            juce::AudioBuffer<float> out (2, totalSamples);
            juce::AudioBuffer<float> block (2, blockSize);
            juce::MidiBuffer midi;

            for (int pos = 0; pos < totalSamples; pos += blockSize)
            {
                const int n = std::min (blockSize, totalSamples - pos);
                block.setSize (2, n, false, false, true);
                midi.clear();

                if (pos == 0)
                {
                    midi.addEvent (juce::MidiMessage::noteOn (1, 67, 0.85f), 0);
                    midi.addEvent (juce::MidiMessage::noteOn (1, 70, 0.85f), 0);
                    midi.addEvent (juce::MidiMessage::noteOn (1, 74, 0.85f), 0);
                }
                const int offPos = static_cast<int> (sr * 0.6);
                if (offPos >= pos && offPos < pos + n)
                {
                    midi.addEvent (juce::MidiMessage::noteOff (1, 67), offPos - pos);
                    midi.addEvent (juce::MidiMessage::noteOff (1, 70), offPos - pos);
                    midi.addEvent (juce::MidiMessage::noteOff (1, 74), offPos - pos);
                }

                engine.process (block, midi);
                for (int ch = 0; ch < 2; ++ch)
                    out.copyFrom (ch, pos, block, ch, 0, n);
            }

            float peak = 0.0f;
            double sum = 0.0;
            const auto* left = out.getReadPointer (0);
            for (int i = 0; i < totalSamples; ++i)
            {
                expect (std::isfinite (left[i]), "Sample must be finite");
                peak = std::max (peak, std::abs (left[i]));
                sum += left[i];
            }

            const double dcOffset = std::abs (sum / totalSamples);
            expect (peak > 0.02f, "Expected audible output");
            expect (peak <= 1.0f, "Peak exceeded 0 dBFS");
            expect (dcOffset < 0.01, "DC offset too high");
        }
    }

    void testPitchAccuracyA4()
    {
        beginTest ("A4 fundamental equals 440 Hz +- 1 Hz");

        const auto params = nominalgain::dsp::SynthParameters::openSaw();
        constexpr double sr = 48000.0;
        const auto buf = renderSingleNote (sr, 69, 0.9f, 1.0, 1.2, params);
        const auto* data = buf.getReadPointer (0);

        double bestFreq = 0.0;
        double bestMag = -1.0;
        for (double f = 430.0; f <= 450.0; f += 0.25)
        {
            const double mag = measureToneMagnitude (data, 9600, 24000, f, sr);
            if (mag > bestMag)
            {
                bestMag = mag;
                bestFreq = f;
            }
        }

        expect (std::abs (bestFreq - 440.0) <= 1.0,
                "Measured A4 fundamental: " + juce::String (bestFreq) + " Hz");
    }

    void testSawHarmonicsOpenFilter()
    {
        beginTest ("Saw harmonics 2..4 within +-2 dB of 1/k with open filter");

        for (const auto filter : { nominalgain::dsp::FilterType::ladder, nominalgain::dsp::FilterType::svf })
        {
            auto params = nominalgain::dsp::SynthParameters::openSaw();
            params.filterType = filter;

            constexpr double sr = 48000.0;
            const auto buf = renderSingleNote (sr, 69, 0.9f, 1.0, 1.1, params);
            const auto* data = buf.getReadPointer (0);

            const double h1 = measureToneMagnitude (data, 9600, 24000, 440.0, sr);
            expect (h1 > 1.0);

            for (int k = 2; k <= 4; ++k)
            {
                const double hk = measureToneMagnitude (data, 9600, 24000, 440.0 * k, sr);
                const double relDb = 20.0 * std::log10 (hk / h1);
                const double idealDb = -20.0 * std::log10 (static_cast<double> (k));
                expect (std::abs (relDb - idealDb) <= 2.0,
                        "Harmonic " + juce::String (k) + " measured " + juce::String (relDb, 2)
                        + " dB vs ideal " + juce::String (idealDb, 2) + " dB");
            }
        }
    }

    void testSquareHarmonics()
    {
        beginTest ("Square wave suppresses even harmonic h2 and keeps odd harmonic h3");

        auto params = nominalgain::dsp::SynthParameters::openSaw();
        params.waveform = nominalgain::dsp::Waveform::square;
        params.filterType = nominalgain::dsp::FilterType::svf;

        constexpr double sr = 48000.0;
        const auto buf = renderSingleNote (sr, 69, 0.9f, 1.0, 1.1, params);
        const auto* data = buf.getReadPointer (0);

        const double h1 = measureToneMagnitude (data, 9600, 24000, 440.0, sr);
        const double h2 = measureToneMagnitude (data, 9600, 24000, 880.0, sr);
        const double h3 = measureToneMagnitude (data, 9600, 24000, 1320.0, sr);

        const double h2Db = 20.0 * std::log10 ((h2 + 1.0e-12) / h1);
        const double h3Db = 20.0 * std::log10 ((h3 + 1.0e-12) / h1);

        expect (h2Db < -20.0, "Square h2 should be strongly suppressed, got " + juce::String (h2Db) + " dB");
        expect (std::abs (h3Db - (-9.5424)) <= 2.0, "Square h3 got " + juce::String (h3Db) + " dB");
    }

    void testLowPassAttenuation()
    {
        beginTest ("Low-pass filter attenuates upper harmonics when cutoff is lowered");

        for (const auto filter : { nominalgain::dsp::FilterType::ladder, nominalgain::dsp::FilterType::svf })
        {
            auto openParams = nominalgain::dsp::SynthParameters::openSaw();
            openParams.filterType = filter;

            auto closedParams = openParams;
            closedParams.cutoffHz = 400.0f;

            constexpr double sr = 48000.0;
            const auto openBuf = renderSingleNote (sr, 69, 0.9f, 1.0, 1.1, openParams);
            const auto closedBuf = renderSingleNote (sr, 69, 0.9f, 1.0, 1.1, closedParams);

            const double openH4 = measureToneMagnitude (openBuf.getReadPointer (0), 9600, 24000, 1760.0, sr);
            const double closedH4 = measureToneMagnitude (closedBuf.getReadPointer (0), 9600, 24000, 1760.0, sr);

            const double dropDb = 20.0 * std::log10 ((openH4 + 1.0e-12) / (closedH4 + 1.0e-12));
            expect (dropDb > 12.0, "Expected >12 dB attenuation at 1760 Hz, got " + juce::String (dropDb) + " dB");
        }
    }

    void testFilterEnvelopeDecaySpectralCentroid()
    {
        beginTest ("Filter envelope drops spectral centroid within first ~100 ms");

        for (const auto filter : { nominalgain::dsp::FilterType::ladder, nominalgain::dsp::FilterType::svf })
        {
            auto params = nominalgain::dsp::SynthParameters::referencePluck();
            params.filterType = filter;

            constexpr double sr = 48000.0;
            const auto buf = renderSingleNote (sr, 69, 0.9f, 0.35, 0.45, params);
            const auto* data = buf.getReadPointer (0);

            // Early window: 4 ms .. 28 ms (1152 samples)
            const double earlyCentroid = measureHarmonicCentroidHz (data, 192, 1152, 440.0, 20, sr);
            // Later window: 95 ms .. 135 ms (1920 samples)
            const double lateCentroid = measureHarmonicCentroidHz (data, 4560, 1920, 440.0, 20, sr);

            expect (earlyCentroid > lateCentroid + 500.0,
                    "Expected spectral centroid to fall sharply: early="
                    + juce::String (earlyCentroid, 1) + " Hz, late="
                    + juce::String (lateCentroid, 1) + " Hz");
        }
    }

    void testVelocityModulatesFilter()
    {
        beginTest ("Higher note velocity opens filter further");

        auto params = nominalgain::dsp::SynthParameters::referencePluck();
        params.velocityToFilter = 0.6f;

        constexpr double sr = 48000.0;
        const auto softBuf = renderSingleNote (sr, 69, 0.2f, 0.25, 0.35, params);
        const auto hardBuf = renderSingleNote (sr, 69, 1.0f, 0.25, 0.35, params);

        const double softCentroid = measureHarmonicCentroidHz (softBuf.getReadPointer (0), 192, 1152, 440.0, 20, sr);
        const double hardCentroid = measureHarmonicCentroidHz (hardBuf.getReadPointer (0), 192, 1152, 440.0, 20, sr);

        expect (hardCentroid > softCentroid + 250.0,
                "Expected hard note centroid > soft note centroid: hard="
                + juce::String (hardCentroid, 1) + " Hz, soft="
                + juce::String (softCentroid, 1) + " Hz");
    }

    void testReverbOffLeavesDrySignalUntouched()
    {
        beginTest ("Reverb off: mix setting does not change the dry signal");

        constexpr double sr = 48000.0;
        auto params = nominalgain::dsp::SynthParameters::referencePluck();
        params.reverbEnabled = false;
        params.reverbMix = 0.0f;
        const auto reference = renderSingleNote (sr, 69, 0.9f, 0.3, 0.5, params);

        params.reverbMix = 0.8f;
        const auto offWithMix = renderSingleNote (sr, 69, 0.9f, 0.3, 0.5, params);

        params.reverbEnabled = true;
        const auto on = renderSingleNote (sr, 69, 0.9f, 0.3, 0.5, params);

        double maxDiffOff = 0.0, maxDiffOn = 0.0;
        for (int ch = 0; ch < reference.getNumChannels(); ++ch)
            for (int i = 0; i < reference.getNumSamples(); ++i)
            {
                maxDiffOff = std::max (maxDiffOff, (double) std::abs (offWithMix.getSample (ch, i) - reference.getSample (ch, i)));
                maxDiffOn = std::max (maxDiffOn, (double) std::abs (on.getSample (ch, i) - reference.getSample (ch, i)));
            }

        expect (maxDiffOff < 1.0e-6, "Reverb off must not alter output, max diff=" + juce::String (maxDiffOff, 8));
        expect (maxDiffOn > 1.0e-3, "Reverb on must alter output, max diff=" + juce::String (maxDiffOn, 8));
    }

    void testReferencePluckPhraseSanity()
    {
        beginTest ("Reference Pluck plays G4-A4-Bb4-A4 hook cleanly");

        const auto params = nominalgain::dsp::SynthParameters::referencePluck();
        constexpr double sr = 48000.0;
        constexpr int blockSize = 256;
        const int totalSamples = static_cast<int> (sr * 1.6);

        nominalgain::dsp::SynthEngine engine;
        engine.setParameters (params);
        engine.prepare (sr, blockSize);

        juce::AudioBuffer<float> out (2, totalSamples);
        juce::AudioBuffer<float> block (2, blockSize);
        juce::MidiBuffer midi;

        const int notes[] = { 67, 69, 70, 69 }; // G4, A4, Bb4, A4
        const int stepSamples = static_cast<int> (sr * 0.36);

        for (int pos = 0; pos < totalSamples; pos += blockSize)
        {
            const int n = std::min (blockSize, totalSamples - pos);
            block.setSize (2, n, false, false, true);
            midi.clear();

            for (int step = 0; step < 4; ++step)
            {
                const int onPos = step * stepSamples;
                const int offPos = onPos + static_cast<int> (sr * 0.28);
                if (onPos >= pos && onPos < pos + n)
                    midi.addEvent (juce::MidiMessage::noteOn (1, notes[step], 0.88f), onPos - pos);
                if (offPos >= pos && offPos < pos + n)
                    midi.addEvent (juce::MidiMessage::noteOff (1, notes[step]), offPos - pos);
            }

            engine.process (block, midi);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom (ch, pos, block, ch, 0, n);
        }

        const auto* data = out.getReadPointer (0);
        float peak = 0.0f;
        float maxDelta = 0.0f;
        for (int i = 1; i < totalSamples; ++i)
        {
            expect (std::isfinite (data[i]));
            peak = std::max (peak, std::abs (data[i]));
            maxDelta = std::max (maxDelta, std::abs (data[i] - data[i - 1]));
        }

        expect (peak > 0.05f && peak <= 1.0f);
        expect (maxDelta < 0.25f, "Max sample delta: " + juce::String (maxDelta));
    }

    void testClickFreeBoundariesAndVoiceStealing()
    {
        beginTest ("Click-free note-on, note-off, and voice stealing");

        auto params = nominalgain::dsp::SynthParameters::referencePluck();
        params.ampSustain = 0.5f;
        params.outputGainDb = -6.0f;

        constexpr double sr = 48000.0;
        constexpr double noteOffSec = 0.25;
        const int noteOffSample = static_cast<int> (std::llround (noteOffSec * sr));
        const auto single = renderSingleNote (sr, 69, 0.9f, noteOffSec, 0.40, params);
        const auto* sData = single.getReadPointer (0);

        expect (std::abs (sData[0]) < 0.01f, "Note-on must start smoothly near zero");

        float maxNoteOffDelta = 0.0f;
        for (int i = noteOffSample - 2; i <= noteOffSample + 8; ++i)
            maxNoteOffDelta = std::max (maxNoteOffDelta, std::abs (sData[i] - sData[i - 1]));

        expect (maxNoteOffDelta < 0.08f,
                "Note-off boundary jumped by " + juce::String (maxNoteOffDelta));

        float maxSingleDelta = 0.0f;
        for (int i = 1; i < single.getNumSamples(); ++i)
            maxSingleDelta = std::max (maxSingleDelta, std::abs (sData[i] - sData[i - 1]));

        expect (maxSingleDelta < 0.25f, "Max sample delta too high: " + juce::String (maxSingleDelta));

        constexpr int blockSize = 256;
        const int totalSamples = static_cast<int> (sr * 0.6);
        nominalgain::dsp::SynthEngine engine;
        engine.setParameters (params);
        engine.prepare (sr, blockSize);

        juce::AudioBuffer<float> stealOut (2, totalSamples);
        juce::AudioBuffer<float> block (2, blockSize);
        juce::MidiBuffer midi;

        int nextNoteIndex = 0;
        for (int pos = 0; pos < totalSamples; pos += blockSize)
        {
            const int n = std::min (blockSize, totalSamples - pos);
            block.setSize (2, n, false, false, true);
            midi.clear();

            while (nextNoteIndex < 12)
            {
                const int triggerSample = nextNoteIndex * 1000;
                if (triggerSample >= pos + n)
                    break;
                midi.addEvent (juce::MidiMessage::noteOn (1, 55 + nextNoteIndex, 0.8f), triggerSample - pos);
                ++nextNoteIndex;
            }

            engine.process (block, midi);
            for (int ch = 0; ch < 2; ++ch)
                stealOut.copyFrom (ch, pos, block, ch, 0, n);
        }

        const auto* stData = stealOut.getReadPointer (0);
        float maxStealBoundaryDelta = 0.0f;
        for (int noteIdx = 8; noteIdx < 12; ++noteIdx)
        {
            const int s = noteIdx * 1000;
            for (int i = s; i <= s + 2; ++i)
                maxStealBoundaryDelta = std::max (maxStealBoundaryDelta, std::abs (stData[i] - stData[i - 1]));
        }

        expect (maxStealBoundaryDelta < 0.25f,
                "Voice-steal boundary jumped by " + juce::String (maxStealBoundaryDelta));

        float maxStealDelta = 0.0f;
        for (int i = 1; i < totalSamples; ++i)
        {
            expect (std::isfinite (stData[i]));
            maxStealDelta = std::max (maxStealDelta, std::abs (stData[i] - stData[i - 1]));
        }

        expect (maxStealDelta < 0.45f,
                "Polyphonic voice-stealing max delta too high: " + juce::String (maxStealDelta));
    }

    void testUnisonStereoWidthAndLevel()
    {
        beginTest ("Unison: 5 spread voices give a stereo image; 1..7 voices keep the level; peak <= 0 dBFS");

        constexpr double sr = 48000.0;
        auto params = nominalgain::dsp::SynthParameters::referencePluck();
        params.unisonVoices = 5;
        params.unisonDetune = 0.35f;
        params.stereoSpread = 0.8f;
        params.midLayerMix = 0.25f;

        const auto wide = renderSingleNote (sr, 57, 1.0f, 0.4, 0.6, params);
        double sideEnergy = 0.0, midEnergy = 0.0;
        float peak = 0.0f;
        bool finite = true;
        for (int i = 0; i < wide.getNumSamples(); ++i)
        {
            const float l = wide.getSample (0, i), r = wide.getSample (1, i);
            finite = finite && std::isfinite (l) && std::isfinite (r);
            peak = std::max (peak, std::max (std::abs (l), std::abs (r)));
            sideEnergy += 0.25 * (l - r) * (l - r);
            midEnergy += 0.25 * (l + r) * (l + r);
        }
        expect (finite, "Unison output must be finite");
        expect (peak > 0.02f && peak <= 1.0f, "Unison peak out of range: " + juce::String (peak));
        expect (sideEnergy > 0.02 * midEnergy,
                "Spread unison should have a clear side signal, side/mid = " + juce::String (sideEnergy / midEnergy));

        // One voice, no spread: L and R are identical (the plain saw of PROJECT.md 3.1).
        const auto mono = renderSingleNote (sr, 57, 1.0f, 0.4, 0.6, nominalgain::dsp::SynthParameters::referencePluck());
        float maxLrDiff = 0.0f;
        for (int i = 0; i < mono.getNumSamples(); ++i)
            maxLrDiff = std::max (maxLrDiff, std::abs (mono.getSample (0, i) - mono.getSample (1, i)));
        expect (maxLrDiff < 1.0e-7f, "Single voice must stay mono, max L-R = " + juce::String (maxLrDiff));

        // 1/sqrt(N) compensation: the sustained level of 1 vs 7 detuned voices stays within 3 dB.
        auto open = nominalgain::dsp::SynthParameters::openSaw();
        open.unisonDetune = 0.3f;
        open.stereoSpread = 0.5f;
        open.unisonVoices = 1;
        const auto one = renderSingleNote (sr, 57, 0.9f, 1.0, 1.0, open);
        const double rms1 = windowRms (one, 0.2, 0.9, sr);
        open.unisonVoices = 7;
        const auto seven = renderSingleNote (sr, 57, 0.9f, 1.0, 1.0, open);
        const double rms7 = windowRms (seven, 0.2, 0.9, sr);
        const double diffDb = 20.0 * std::log10 (rms7 / rms1);
        expect (std::abs (diffDb) < 3.0, "1 vs 7 voices level difference " + juce::String (diffDb, 2) + " dB");

        // Spread start phases: the 7 saws must not stack into one coherent spike.
        const float peak1 = one.getMagnitude (0, one.getNumSamples());
        const float peak7 = seven.getMagnitude (0, seven.getNumSamples());
        expect (peak7 < 2.5f * peak1, "7-voice peak " + juce::String (peak7) + " vs 1-voice " + juce::String (peak1));

        // The factory supersaw preset plays the reference hook below 0 dBFS.
        const auto supersaw = nominalgain::dsp::SynthParameters::tranceSupersaw();
        float presetPeak = 0.0f;
        for (const int note : { 67, 69, 70, 69 })
        {
            const auto b = renderSingleNote (sr, note, 1.0f, 0.36, 1.5, supersaw);
            presetPeak = std::max (presetPeak, b.getMagnitude (0, b.getNumSamples()));
        }
        expect (presetPeak > 0.02f && presetPeak <= 1.0f, "Trance Supersaw peak " + juce::String (presetPeak));
    }

    void testStereoDelayEchoTiming()
    {
        beginTest ("Delay: ping-pong echoes appear at the tempo-synced time (L first, then R)");

        constexpr double sr = 48000.0;
        auto params = nominalgain::dsp::SynthParameters::referencePluck();
        params.tempoBpm = 120.0f; // quarter = 0.5 s
        params.delayDivision = nominalgain::dsp::DelayDivision::quarter;
        params.delayFeedback = 0.4f;
        params.delayMix = 0.5f;

        params.delayEnabled = false;
        const auto dry = renderSingleNote (sr, 69, 0.9f, 0.05, 1.4, params);
        params.delayEnabled = true;
        const auto wet = renderSingleNote (sr, 69, 0.9f, 0.05, 1.4, params);

        // The delay only adds to the dry signal: subtract the dry render to get the echoes alone.
        juce::AudioBuffer<float> echoes (wet);
        for (int ch = 0; ch < 2; ++ch)
            echoes.addFrom (ch, 0, dry, ch, 0, dry.getNumSamples(), -1.0f);

        const double beforeEcho = windowEnergy (echoes, 0, 0.0, 0.45, sr) + windowEnergy (echoes, 1, 0.0, 0.45, sr);
        const double firstLeft = windowEnergy (echoes, 0, 0.5, 0.65, sr);
        const double firstRight = windowEnergy (echoes, 1, 0.5, 0.65, sr);
        const double secondRight = windowEnergy (echoes, 1, 1.0, 1.15, sr);
        const double dryTail = windowEnergy (dry, 0, 0.5, 1.4, sr);

        expect (beforeEcho < 1.0e-12, "No echo before the delay time, energy " + juce::String (beforeEcho));
        expect (firstLeft > 1.0e-5, "First echo expected on L at 0.5 s, energy " + juce::String (firstLeft));
        expect (firstRight < 0.01 * firstLeft, "First echo should be on L only");
        expect (secondRight > 1.0e-6 && secondRight < firstLeft,
                "Second (fed-back) echo expected on R at 1.0 s, energy " + juce::String (secondRight));
        expect (dryTail < 1.0e-9, "The dry note must have decayed before the echoes");

        float peak = wet.getMagnitude (0, wet.getNumSamples());
        expect (peak <= 1.0f, "Delay peak exceeded 0 dBFS");
    }

    void testDelayToggleOffLetsTailRingOut()
    {
        beginTest ("Delay: switching it off mid-note does not click and the echo tail rings out");

        constexpr double sr = 48000.0;
        auto on = nominalgain::dsp::SynthParameters::referencePluck();
        on.ampSustain = 0.5f;
        on.tempoBpm = 120.0f;
        on.delayDivision = nominalgain::dsp::DelayDivision::quarter;
        on.delayFeedback = 0.5f;
        on.delayMix = 0.5f;
        on.delayEnabled = true;
        auto off = on;
        off.delayEnabled = false;

        // Note held 0..0.7 s, delay switched off at 0.6 s while note and echoes sound.
        const auto toggled = renderWithParameterChange (sr, 57, 0.7, 2.0, on, 0.6, off);
        const auto neverOn = renderWithParameterChange (sr, 57, 0.7, 2.0, off, 0.0, off);

        bool finite = true;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < toggled.getNumSamples(); ++i)
                finite = finite && std::isfinite (toggled.getSample (ch, i));
        expect (finite);

        const float deltaBefore = maxSampleDelta (toggled, 0.45, 0.58, sr);
        const float deltaAtToggle = maxSampleDelta (toggled, 0.58, 0.68, sr);
        expect (deltaAtToggle < 0.25f && deltaAtToggle <= deltaBefore * 1.25f + 0.01f,
                "Toggle must not click: delta " + juce::String (deltaAtToggle) + " vs " + juce::String (deltaBefore));

        // After the note has fully released (~0.8 s) only the delay tail can sound.
        const double tail = windowEnergy (toggled, 0, 0.9, 1.4, sr) + windowEnergy (toggled, 1, 0.9, 1.4, sr);
        const double dryTail = windowEnergy (neverOn, 0, 0.9, 1.4, sr) + windowEnergy (neverOn, 1, 0.9, 1.4, sr);
        expect (dryTail < 1.0e-10, "Without delay the window must be silent");
        expect (tail > 1.0e-6, "Delay tail must keep ringing after switching off, energy " + juce::String (tail));
    }

    void testSidechainDucksOnTheBeat()
    {
        beginTest ("Sidechain: ducks near each beat onset vs mid-beat, smoothly, locked to BPM");

        constexpr double sr = 48000.0;
        auto params = nominalgain::dsp::SynthParameters::openSaw(); // sustained, steady level
        params.tempoBpm = 120.0f; // beats at 0, 0.5, 1.0, ...
        params.sidechainDepth = 0.6f;

        params.sidechainEnabled = false;
        const auto dry = renderSingleNote (sr, 57, 0.9f, 2.0, 2.0, params);
        params.sidechainEnabled = true;
        const auto ducked = renderSingleNote (sr, 57, 0.9f, 2.0, 2.0, params);

        for (int beat = 1; beat <= 3; ++beat)
        {
            const double t0 = 0.5 * beat;
            const double onset = windowRms (ducked, t0 + 0.008, t0 + 0.04, sr) / windowRms (dry, t0 + 0.008, t0 + 0.04, sr);
            const double mid = windowRms (ducked, t0 + 0.32, t0 + 0.45, sr) / windowRms (dry, t0 + 0.32, t0 + 0.45, sr);
            expect (onset < 0.6 * mid, "Beat " + juce::String (beat) + ": onset gain " + juce::String (onset, 3)
                                           + " should be well below mid-beat gain " + juce::String (mid, 3));
            expect (mid > 0.95, "Mid-beat should have recovered, gain " + juce::String (mid, 3));
        }

        // The sidechain is a pure gain: its per-sample change must stay tiny (no clicks).
        float maxGainStep = 0.0f;
        float previousGain = 1.0f;
        bool havePrevious = false;
        for (int i = 0; i < dry.getNumSamples(); ++i)
        {
            const float d = dry.getSample (0, i);
            if (std::abs (d) < 0.05f)
            {
                havePrevious = false;
                continue;
            }
            const float gain = ducked.getSample (0, i) / d;
            if (havePrevious)
                maxGainStep = std::max (maxGainStep, std::abs (gain - previousGain));
            previousGain = gain;
            havePrevious = true;
        }
        expect (maxGainStep < 0.02f, "Sidechain gain jumps by " + juce::String (maxGainStep) + " per sample");
    }

    void testDriveAndHardPluckPreset()
    {
        beginTest ("Drive adds upper-harmonic grit; Hard Pluck preset stays finite and <= 0 dBFS");

        constexpr double sr = 48000.0;
        auto clean = nominalgain::dsp::SynthParameters::openSaw();
        clean.cutoffHz = 2500.0f;
        clean.drive = 0.0f;

        auto driven = clean;
        driven.drive = 0.7f;

        const auto cleanBuf = renderSingleNote (sr, 69, 0.9f, 0.5, 0.6, clean);
        const auto drivenBuf = renderSingleNote (sr, 69, 0.9f, 0.5, 0.6, driven);

        const double cleanCentroid = measureHarmonicCentroidHz (cleanBuf.getReadPointer (0), 4800, 12000, 440.0, 16, sr);
        const double drivenCentroid = measureHarmonicCentroidHz (drivenBuf.getReadPointer (0), 4800, 12000, 440.0, 16, sr);
        expect (drivenCentroid > cleanCentroid + 150.0,
                "Drive should push harmonic centroid higher: clean=" + juce::String (cleanCentroid, 1)
                + " Hz, driven=" + juce::String (drivenCentroid, 1) + " Hz");

        const auto hard = nominalgain::dsp::SynthParameters::hardPluck();
        float peak = 0.0f;
        for (const int note : { 62, 67, 69, 70 })
        {
            const auto b = renderSingleNote (sr, note, 0.92f, 0.25, 0.5, hard);
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
            {
                for (int i = 0; i < b.getNumSamples(); ++i)
                {
                    const float s = b.getSample (ch, i);
                    expect (std::isfinite (s));
                    peak = std::max (peak, std::abs (s));
                }
            }
        }
        expect (peak > 0.02f && peak <= 1.0f, "Hard Pluck peak out of range: " + juce::String (peak));
    }

    void testWideDriveLeadPresetSanity()
    {
        beginTest ("Wide Drive Lead: full drive, 4 voices, reverb: finite, wide, <= 0 dBFS even for a loud chord");

        constexpr double sr = 48000.0;
        const auto params = nominalgain::dsp::SynthParameters::wideDriveLead();
        nominalgain::dsp::SynthEngine engine;
        engine.setParameters (params);
        engine.prepare (sr, 256);

        juce::AudioBuffer<float> block (2, 256);
        juce::MidiBuffer midi;
        float peak = 0.0f;
        double sideEnergy = 0.0;
        bool finite = true;
        for (int pos = 0; pos < static_cast<int> (2.0 * sr); pos += 256)
        {
            midi.clear();
            if (pos == 0)
                for (const int note : { 67, 70, 74 })
                    midi.addEvent (juce::MidiMessage::noteOn (1, note, 1.0f), 0);
            if (pos == static_cast<int> (0.75 * sr) / 256 * 256)
                for (const int note : { 67, 70, 74 })
                    midi.addEvent (juce::MidiMessage::noteOff (1, note), 0);
            engine.process (block, midi);
            for (int i = 0; i < 256; ++i)
            {
                const float l = block.getSample (0, i);
                const float r = block.getSample (1, i);
                finite = finite && std::isfinite (l) && std::isfinite (r);
                peak = std::max ({ peak, std::abs (l), std::abs (r) });
                sideEnergy += static_cast<double> (l - r) * (l - r);
            }
        }
        expect (finite);
        expect (peak > 0.05f && peak <= 1.0f, "Wide Drive Lead peak out of range: " + juce::String (peak));
        expect (sideEnergy > 1.0, "Spread 0.64 should give a wide (L != R) image");
    }

    void testDriveLeavesZeroContinuously()
    {
        beginTest ("Drive just above 0 keeps the level of Drive 0 (no jump when the smoother leaves 0)");

        constexpr double sr = 48000.0;
        auto clean = nominalgain::dsp::SynthParameters::openSaw();
        clean.cutoffHz = 2500.0f;
        auto tiny = clean;
        tiny.drive = 0.002f;

        const double rmsClean = windowRms (renderSingleNote (sr, 69, 0.9f, 0.5, 0.5, clean), 0.05, 0.45, sr);
        const double rmsTiny = windowRms (renderSingleNote (sr, 69, 0.9f, 0.5, 0.5, tiny), 0.05, 0.45, sr);
        expect (std::abs (rmsTiny / rmsClean - 1.0) < 0.02,
                "RMS ratio drive 0.002 / drive 0 = " + juce::String (rmsTiny / rmsClean, 4));
    }

    void testPitchEnvelopeDropsOntoNote()
    {
        beginTest ("Pitch envelope: 0-15 ms is higher than the steady state after 80 ms, which is on pitch");

        constexpr double sr = 48000.0;
        auto params = nominalgain::dsp::SynthParameters::openSaw();
        params.pitchEnvSemitones = 4.0f;
        params.pitchEnvDecayMs = 20.0f;

        const auto buf = renderSingleNote (sr, 69, 0.9f, 0.4, 0.4, params);
        expect (allFinite (buf));
        const auto* data = buf.getReadPointer (0);
        const double early = measureZeroCrossingHz (data, 0, static_cast<int> (0.015 * sr), sr);
        const double late = measureZeroCrossingHz (data, static_cast<int> (0.08 * sr), static_cast<int> (0.35 * sr), sr);

        expect (early > late * std::exp2 (1.0 / 12.0),
                "Early " + juce::String (early, 1) + " Hz should be > 1 semitone above late " + juce::String (late, 1) + " Hz");
        expect (std::abs (late - 440.0) < 1.5, "Steady state should be A4, got " + juce::String (late, 2) + " Hz");
        expect (maxSampleDelta (buf, 0.001, 0.35, sr) < 2.5f, "Pitch drop must not click");

        // Control: with no pitch envelope the early window is already on pitch.
        params.pitchEnvSemitones = 0.0f;
        const auto flat = renderSingleNote (sr, 69, 0.9f, 0.4, 0.4, params);
        const double flatEarly = measureZeroCrossingHz (flat.getReadPointer (0), 0, static_cast<int> (0.015 * sr), sr);
        expect (std::abs (flatEarly - 440.0) < 3.0, "Without pitch env early = " + juce::String (flatEarly, 2) + " Hz");
    }

    void testModulationOffIsBitIdentical()
    {
        beginTest ("Zero pitch-env / LFO depth renders bit-identically, whatever the rate and decay");

        constexpr double sr = 48000.0;
        for (const auto& base : { nominalgain::dsp::SynthParameters::referencePluck(),
                                  nominalgain::dsp::SynthParameters::tranceSupersaw() })
        {
            auto varied = base;
            varied.lfoRateHz = 12.0f;
            varied.pitchEnvDecayMs = 100.0f;
            const auto a = renderSingleNote (sr, 67, 0.85f, 0.3, 0.6, base);
            const auto b = renderSingleNote (sr, 67, 0.85f, 0.3, 0.6, varied);
            bool identical = true;
            for (int ch = 0; ch < 2 && identical; ++ch)
                for (int i = 0; i < a.getNumSamples() && identical; ++i)
                    identical = juce::exactlyEqual (a.getSample (ch, i), b.getSample (ch, i));
            expect (identical);
        }
    }

    void testLfoWobblesPitchSmoothly()
    {
        beginTest ("Sine LFO -> pitch: frequency wobbles around A4 smoothly, no clicks, no NaN/Inf");

        constexpr double sr = 48000.0;
        auto params = nominalgain::dsp::SynthParameters::openSaw();
        params.lfoRateHz = 5.0f;
        params.lfoToPitchCents = 50.0f;

        const auto staticBuf = renderSingleNote (sr, 69, 0.9f, 1.2, 1.2, nominalgain::dsp::SynthParameters::openSaw());
        const auto buf = renderSingleNote (sr, 69, 0.9f, 1.2, 1.2, params);
        expect (allFinite (buf));

        const auto* data = buf.getReadPointer (0);
        const int window = static_cast<int> (0.01 * sr);
        double minHz = 1.0e9, maxHz = 0.0, maxStep = 0.0, prevHz = 0.0, sumHz = 0.0;
        int count = 0;
        for (int start = static_cast<int> (0.1 * sr); start + window <= static_cast<int> (1.1 * sr); start += window)
        {
            const double hz = measureZeroCrossingHz (data, start, start + window, sr);
            minHz = std::min (minHz, hz);
            maxHz = std::max (maxHz, hz);
            if (count > 0)
                maxStep = std::max (maxStep, std::abs (hz - prevHz));
            prevHz = hz;
            sumHz += hz;
            ++count;
        }

        // +-50 cents around 440 Hz = 427.4 .. 452.9 Hz.
        expect (maxHz - minHz > 20.0 && maxHz - minHz < 30.0,
                "Pitch wobble range " + juce::String (minHz, 1) + " .. " + juce::String (maxHz, 1) + " Hz");
        expect (std::abs (sumHz / count - 440.0) < 2.0, "Wobble should centre on 440 Hz");
        expect (maxStep < 6.0, "LFO pitch should move smoothly; max 10 ms step " + juce::String (maxStep, 2) + " Hz");
        expect (maxSampleDelta (buf, 0.01, 1.1, sr) <= maxSampleDelta (staticBuf, 0.01, 1.1, sr) * 1.05f + 1.0e-3f,
                "LFO pitch must not add clicks");
    }

    void testLfoWobblesFilterSmoothlyAndSafely()
    {
        beginTest ("Sine LFO -> filter: cutoff wobble changes the level smoothly; extreme cutoff stays finite");

        constexpr double sr = 48000.0;
        auto base = nominalgain::dsp::SynthParameters::openSaw();
        base.cutoffHz = 800.0f;
        base.resonance = 0.3f;
        base.filterEnvOctaves = 0.0f;
        auto wobble = base;
        wobble.lfoRateHz = 4.0f;
        wobble.lfoToFilterOct = 1.5f;
        auto brightest = base;
        brightest.cutoffHz = 800.0f * std::exp2 (1.5f);

        const auto buf = renderSingleNote (sr, 57, 0.9f, 1.2, 1.2, wobble);
        const auto bright = renderSingleNote (sr, 57, 0.9f, 1.2, 1.2, brightest);
        expect (allFinite (buf));

        double minRms = 1.0e9, maxRms = 0.0;
        for (double t = 0.1; t + 0.025 <= 1.1; t += 0.025)
        {
            const double r = windowRms (buf, t, t + 0.025, sr);
            minRms = std::min (minRms, r);
            maxRms = std::max (maxRms, r);
        }
        expect (maxRms / minRms > 1.2, "Filter wobble should modulate the level: min "
                                           + juce::String (minRms, 4) + ", max " + juce::String (maxRms, 4));
        expect (maxSampleDelta (buf, 0.01, 1.1, sr) <= maxSampleDelta (bright, 0.01, 1.1, sr) * 1.1f + 1.0e-3f,
                "LFO filter must not add clicks");

        // Wide-open filter + full envelope + full LFO: cutoff must clamp below Nyquist at every rate.
        for (const double rate : { 44100.0, 96000.0 })
        {
            auto extreme = nominalgain::dsp::SynthParameters::openSaw();
            extreme.cutoffHz = 20000.0f;
            extreme.filterEnvOctaves = 6.0f;
            extreme.resonance = 0.95f;
            extreme.lfoRateHz = 15.0f;
            extreme.lfoToFilterOct = 1.5f;
            extreme.lfoToPitchCents = 50.0f;
            extreme.pitchEnvSemitones = 24.0f;
            extreme.pitchEnvDecayMs = 5.0f;
            for (const auto type : { nominalgain::dsp::FilterType::ladder, nominalgain::dsp::FilterType::svf })
            {
                extreme.filterType = type;
                const auto b = renderSingleNote (rate, 96, 1.0f, 0.3, 0.5, extreme);
                expect (allFinite (b), "Extreme modulation produced NaN/Inf at " + juce::String (rate) + " Hz");
            }
        }
    }
};

static SynthEngineTests synthEngineTests;

} // namespace

int main()
{
    juce::UnitTestRunner runner;
    runner.runAllTests();

    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    return failures == 0 ? 0 : 1;
}
