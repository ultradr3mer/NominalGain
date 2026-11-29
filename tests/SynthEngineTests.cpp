#include <cmath>
#include <complex>
#include <vector>

#include <juce_core/juce_core.h>

#include "dsp/SynthEngine.h"

namespace
{

juce::AudioBuffer<float> renderSingleNote (double sampleRate,
                                           int midiNote,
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
            midi.addEvent (juce::MidiMessage::noteOn (1, midiNote, 0.9f), 0);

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
        testClickFreeBoundariesAndVoiceStealing();
    }

private:
    void testSanityAcrossSampleRates()
    {
        beginTest ("No NaN/Inf, peak <= 0 dBFS, no DC offset at 44.1/48/96 kHz");

        for (const double sr : { 44100.0, 48000.0, 96000.0 })
        {
            nominalgain::dsp::SynthParameters params;
            params.cutoffHz = 8000.0f;
            params.ampAttackMs = 2.0f;
            params.ampDecayMs = 200.0f;
            params.ampSustain = 0.3f;
            params.ampReleaseMs = 80.0f;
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
                    // G minor triad: G4, Bb4, D5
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

        nominalgain::dsp::SynthParameters params;
        params.waveform = nominalgain::dsp::Waveform::saw;
        params.cutoffHz = 20000.0f;
        params.resonance = 0.0f;
        params.ampAttackMs = 2.0f;
        params.ampDecayMs = 50.0f;
        params.ampSustain = 1.0f;
        params.ampReleaseMs = 50.0f;

        constexpr double sr = 48000.0;
        const auto buf = renderSingleNote (sr, 69, 1.0, 1.2, params);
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
            nominalgain::dsp::SynthParameters params;
            params.waveform = nominalgain::dsp::Waveform::saw;
            params.filterType = filter;
            params.cutoffHz = 20000.0f;
            params.resonance = 0.0f;
            params.ampAttackMs = 2.0f;
            params.ampDecayMs = 50.0f;
            params.ampSustain = 1.0f;
            params.ampReleaseMs = 50.0f;

            constexpr double sr = 48000.0;
            const auto buf = renderSingleNote (sr, 69, 1.0, 1.1, params);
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

        nominalgain::dsp::SynthParameters params;
        params.waveform = nominalgain::dsp::Waveform::square;
        params.filterType = nominalgain::dsp::FilterType::svf;
        params.cutoffHz = 20000.0f;
        params.resonance = 0.0f;
        params.ampAttackMs = 2.0f;
        params.ampDecayMs = 50.0f;
        params.ampSustain = 1.0f;
        params.ampReleaseMs = 50.0f;

        constexpr double sr = 48000.0;
        const auto buf = renderSingleNote (sr, 69, 1.0, 1.1, params);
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
            nominalgain::dsp::SynthParameters openParams;
            openParams.filterType = filter;
            openParams.cutoffHz = 20000.0f;
            openParams.resonance = 0.0f;
            openParams.ampSustain = 1.0f;

            nominalgain::dsp::SynthParameters closedParams = openParams;
            closedParams.cutoffHz = 400.0f;

            constexpr double sr = 48000.0;
            const auto openBuf = renderSingleNote (sr, 69, 1.0, 1.1, openParams);
            const auto closedBuf = renderSingleNote (sr, 69, 1.0, 1.1, closedParams);

            const double openH4 = measureToneMagnitude (openBuf.getReadPointer (0), 9600, 24000, 1760.0, sr);
            const double closedH4 = measureToneMagnitude (closedBuf.getReadPointer (0), 9600, 24000, 1760.0, sr);

            const double dropDb = 20.0 * std::log10 ((openH4 + 1.0e-12) / (closedH4 + 1.0e-12));
            expect (dropDb > 12.0, "Expected >12 dB attenuation at 1760 Hz, got " + juce::String (dropDb) + " dB");
        }
    }

    void testClickFreeBoundariesAndVoiceStealing()
    {
        beginTest ("Click-free note-on, note-off, and voice stealing");

        nominalgain::dsp::SynthParameters params;
        params.cutoffHz = 3500.0f;
        params.resonance = 0.1f;
        params.ampAttackMs = 3.0f;
        params.ampDecayMs = 150.0f;
        params.ampSustain = 0.5f;
        params.ampReleaseMs = 40.0f;
        params.outputGainDb = -6.0f;

        constexpr double sr = 48000.0;
        const auto single = renderSingleNote (sr, 69, 0.25, 0.40, params);
        const auto* sData = single.getReadPointer (0);

        // Check first sample is near zero and note-off boundary (sample 12000) has no jump.
        expect (std::abs (sData[0]) < 0.01f, "Note-on must start smoothly near zero");

        float maxSingleDelta = 0.0f;
        for (int i = 1; i < single.getNumSamples(); ++i)
            maxSingleDelta = std::max (maxSingleDelta, std::abs (sData[i] - sData[i - 1]));

        expect (maxSingleDelta < 0.15f, "Max sample delta too high: " + juce::String (maxSingleDelta));

        // Force voice stealing with 12 overlapping notes (engine has 8 voices).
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
        float maxStealDelta = 0.0f;
        for (int i = 1; i < totalSamples; ++i)
        {
            expect (std::isfinite (stData[i]));
            maxStealDelta = std::max (maxStealDelta, std::abs (stData[i] - stData[i - 1]));
        }

        expect (maxStealDelta < 0.25f,
                "Voice stealing caused discontinuity: " + juce::String (maxStealDelta));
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
