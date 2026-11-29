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
