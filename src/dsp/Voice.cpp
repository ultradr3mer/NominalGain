#include "dsp/Voice.h"

#include <algorithm>
#include <cmath>

namespace nominalgain::dsp
{

void Voice::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    maximumBlockSize = maxBlockSize > 0 ? maxBlockSize : 512;

    for (auto& osc : oscillators)
        osc.prepare (sampleRate);
    midLayerOscillator.prepare (sampleRate);
    midLayerOscillator.setWaveform (Waveform::square);

    filterEnv.setSampleRate (sampleRate);
    ampEnv.setSampleRate (sampleRate);

    ladderLeft.prepare (sampleRate);
    ladderRight.prepare (sampleRate);

    const juce::dsp::ProcessSpec stereoSpec {
        sampleRate,
        static_cast<juce::uint32> (maximumBlockSize),
        2u
    };
    svfFilter.prepare (stereoSpec);
    svfFilter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);

    stereoBuffer.setSize (2, maximumBlockSize, false, false, true);
    stealTailTotalSamples = std::max (16, static_cast<int> (std::round (0.002 * sampleRate)));

    reset();
}

void Voice::reset() noexcept
{
    for (auto& osc : oscillators)
        osc.reset (0.0);
    midLayerOscillator.reset (0.0);
    ladderLeft.reset();
    ladderRight.reset();
    svfFilter.reset();
    filterEnv.reset();
    ampEnv.reset();

    active = false;
    releasing = false;
    midiNote = -1;
    velocity = 0.0f;
    lastOutputLeft = 0.0f;
    lastOutputRight = 0.0f;
    stealTailLeft = 0.0f;
    stealTailRight = 0.0f;
    stealTailSamplesRemaining = 0;
    pitchEnvLevel = 0.0f;
    appliedPitchMultiplier = 1.0;
    frequenciesDirty = true;
}

void Voice::noteOn (int newMidiNote, float newVelocity, std::uint64_t newStartOrder,
                    const SynthParameters& params) noexcept
{
    if (active && (std::abs (lastOutputLeft) > 1.0e-6f || std::abs (lastOutputRight) > 1.0e-6f))
    {
        stealTailLeft = lastOutputLeft;
        stealTailRight = lastOutputRight;
        stealTailSamplesRemaining = stealTailTotalSamples;
    }

    midiNote = newMidiNote;
    velocity = juce::jlimit (0.0f, 1.0f, newVelocity);
    startOrder = newStartOrder;
    active = true;
    releasing = false;

    // A single oscillator starts at phase 0 (the plain saw of §3.1). A unison stack gets
    // spread, deterministic start phases so the voices don't sum coherently into a spike.
    const int numVoices = juce::jlimit (1, maxUnisonVoices, params.unisonVoices);
    for (int i = 0; i < maxUnisonVoices; ++i)
    {
        double phase = 0.0;
        if (numVoices > 1)
        {
            const double raw = 0.381966 * static_cast<double> (i) + 0.137 * static_cast<double> (newStartOrder % 16u);
            phase = raw - std::floor (raw);
        }
        oscillators[static_cast<size_t> (i)].reset (phase);
        oscillators[static_cast<size_t> (i)].setWaveform (params.waveform);
    }
    midLayerOscillator.reset (0.0);

    layoutDetune = -1.0f; // force recomputation for the new pitch
    pitchEnvLevel = 1.0f;
    updateUnisonLayout (numVoices, params.unisonDetune, params.stereoSpread, params.midLayerMix);
    applyOscillatorFrequencies (1.0);

    ladderLeft.reset();
    ladderRight.reset();
    svfFilter.reset();

    filterEnv.reset();
    ampEnv.reset();
    lastAmpAttackMs = -1.0f;
    lastFilterAttackMs = -1.0f;
    updateAdsrParameters (params);

    filterEnv.noteOn();
    ampEnv.noteOn();
}

void Voice::noteOff() noexcept
{
    if (! active || releasing)
        return;

    releasing = true;
    filterEnv.noteOff();
    ampEnv.noteOff();
}

void Voice::updateUnisonLayout (int numVoices, float detune, float spread, float midMix) noexcept
{
    numVoices = juce::jlimit (1, maxUnisonVoices, numVoices);
    detune = juce::jlimit (0.0f, 1.0f, detune);
    spread = juce::jlimit (0.0f, 1.0f, spread);
    midLayerGain = 0.5f * juce::jlimit (0.0f, 1.0f, midMix);

    if (numVoices == unisonCount
        && juce::approximatelyEqual (detune, layoutDetune)
        && juce::approximatelyEqual (spread, layoutSpread))
        return;

    unisonCount = numVoices;
    layoutDetune = detune;
    layoutSpread = spread;

    noteHz = static_cast<double> (midiNoteToHz (midiNote < 0 ? 69 : midiNote));
    frequenciesDirty = true;
    const float levelNorm = 1.0f / std::sqrt (static_cast<float> (numVoices));

    for (int i = 0; i < numVoices; ++i)
    {
        // Symmetric position in [-1, 1]; the centre voice (odd N) stays at 0.
        const float x = numVoices == 1 ? 0.0f
                                       : 2.0f * static_cast<float> (i) / static_cast<float> (numVoices - 1) - 1.0f;

        const double cents = static_cast<double> (x * detune * maxDetuneCents);
        unisonRatio[static_cast<size_t> (i)] = std::exp2 (cents / 1200.0);

        // Equal-power pan law normalised to unity at the centre (L == R == 1 when not spread).
        const float pan = x * spread;
        float gl = 1.0f, gr = 1.0f;
        if (std::abs (pan) > 1.0e-6f)
        {
            const float angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            gl = std::cos (angle) * juce::MathConstants<float>::sqrt2;
            gr = std::sin (angle) * juce::MathConstants<float>::sqrt2;
        }
        unisonGainLeft[static_cast<size_t> (i)] = gl * levelNorm;
        unisonGainRight[static_cast<size_t> (i)] = gr * levelNorm;
    }
}

void Voice::applyOscillatorFrequencies (double pitchMultiplier) noexcept
{
    for (int i = 0; i < unisonCount; ++i)
        oscillators[static_cast<size_t> (i)].setFrequency (noteHz * unisonRatio[static_cast<size_t> (i)] * pitchMultiplier);
    midLayerOscillator.setFrequency (noteHz * 2.0 * pitchMultiplier);

    appliedPitchMultiplier = pitchMultiplier;
    frequenciesDirty = false;
}

void Voice::applyFilterParameters (FilterType filterType, float cutoffHz, float resonanceNorm) noexcept
{
    const float clampedCutoff = juce::jlimit (20.0f, static_cast<float> (sampleRate * 0.45), cutoffHz);
    const float clampedRes = juce::jlimit (0.0f, 0.95f, resonanceNorm);

    if (filterType == FilterType::ladder)
    {
        ladderLeft.setCutoffFrequencyHz (clampedCutoff);
        ladderLeft.setResonance (clampedRes);
        ladderRight.setCutoffFrequencyHz (clampedCutoff);
        ladderRight.setResonance (clampedRes);
    }
    else
    {
        // Map normalized resonance [0, 0.95] to SVF Q [0.707, 6.0].
        const float svfQ = 0.70710678f + clampedRes * 5.5f;
        svfFilter.setCutoffFrequency (clampedCutoff);
        svfFilter.setResonance (svfQ);
    }
}

void Voice::renderAndAdd (juce::AudioBuffer<float>& outputBuffer,
                          int startSample,
                          int numSamples,
                          const SynthParameters& params,
                          float baseCutoffHz,
                          float resonanceNorm,
                          float filterEnvOctaves,
                          float unisonDetune,
                          float stereoSpread,
                          float drive,
                          const VoiceModulation& modulation) noexcept
{
    if ((! active && stealTailSamplesRemaining <= 0) || numSamples <= 0)
        return;

    for (auto& osc : oscillators)
        osc.setWaveform (params.waveform);

    if (active)
    {
        updateUnisonLayout (params.unisonVoices, unisonDetune, stereoSpread, params.midLayerMix);

        // Pitch envelope + LFO -> pitch, applied once per sub-block. Oscillator phases stay
        // continuous (only the increment changes), so the retuning is click-free.
        const float pitchSemitones = modulation.pitchEnvSemitones * pitchEnvLevel
                                   + modulation.lfoToPitchCents * modulation.lfoValue * 0.01f;
        const double pitchMultiplier = juce::exactlyEqual (pitchSemitones, 0.0f)
                                         ? 1.0
                                         : std::exp2 (static_cast<double> (pitchSemitones) / 12.0);
        if (frequenciesDirty || ! juce::exactlyEqual (pitchMultiplier, appliedPitchMultiplier))
            applyOscillatorFrequencies (pitchMultiplier);

        pitchEnvLevel *= juce::jlimit (0.0f, 1.0f, modulation.pitchEnvDecayFactor);
        if (pitchEnvLevel < 1.0e-6f)
            pitchEnvLevel = 0.0f;
    }
    else
    {
        updateAdsrParameters (params);
    }

    const float lfoFilterOctaves = modulation.lfoToFilterOct * modulation.lfoValue;

    const float velToFilter = juce::jlimit (0.0f, 1.0f, params.velocityToFilter);
    const float velScale = (1.0f - velToFilter) + velToFilter * velocity;
    const int numVoices = unisonCount;

    int processed = 0;
    while (processed < numSamples)
    {
        const int chunk = std::min (numSamples - processed, maximumBlockSize);
        auto* left = stereoBuffer.getWritePointer (0);
        auto* right = stereoBuffer.getWritePointer (1);

        if (active)
        {
            if (numVoices == 1)
            {
                const float gl = unisonGainLeft[0];
                const float gr = unisonGainRight[0];
                for (int i = 0; i < chunk; ++i)
                {
                    const float s = oscillators[0].nextSample();
                    left[i] = s * gl;
                    right[i] = s * gr;
                }
            }
            else
            {
                for (int i = 0; i < chunk; ++i)
                {
                    float l = 0.0f, r = 0.0f;
                    for (int u = 0; u < numVoices; ++u)
                    {
                        const auto idx = static_cast<size_t> (u);
                        const float s = oscillators[idx].nextSample();
                        l += s * unisonGainLeft[idx];
                        r += s * unisonGainRight[idx];
                    }
                    left[i] = l;
                    right[i] = r;
                }
            }

            if (midLayerGain > 0.0f)
            {
                for (int i = 0; i < chunk; ++i)
                {
                    const float s = midLayerOscillator.nextSample() * midLayerGain;
                    left[i] += s;
                    right[i] += s;
                }
            }

            // Advance filter envelope across the chunk and use midpoint value for smooth sweeps.
            float envVal = 0.0f;
            const int midIndex = chunk / 2;
            for (int i = 0; i < chunk; ++i)
            {
                const float s = filterEnv.getNextSample();
                if (i == midIndex)
                    envVal = s;
            }

            const float modOctaves = filterEnvOctaves * envVal * velScale + lfoFilterOctaves;
            const float modulatedCutoff = baseCutoffHz * std::exp2 (modOctaves);
            applyFilterParameters (params.filterType, modulatedCutoff, resonanceNorm);

            if (params.filterType == FilterType::ladder)
            {
                for (int i = 0; i < chunk; ++i)
                {
                    left[i] = ladderLeft.processSample (left[i]);
                    right[i] = ladderRight.processSample (right[i]);
                }
            }
            else
            {
                for (int i = 0; i < chunk; ++i)
                {
                    left[i] = svfFilter.processSample (0, left[i]);
                    right[i] = svfFilter.processSample (1, right[i]);
                }
                svfFilter.snapToZero();
            }

            if (drive > 1.0e-5f)
            {
                // tanh(g x) / tanh(g) keeps full-scale at full-scale but has a small-signal gain of
                // g / tanh(g) (~1.31 even at g = 1). Below kDriveFadeIn the shaper is crossfaded in
                // from the dry signal so Drive leaving 0 is continuous (no level jump / click).
                constexpr float kDriveFadeIn = 0.1f;
                const float clampedDrive = juce::jlimit (0.0f, 1.0f, drive);
                const float satGain = 1.0f + clampedDrive * 6.0f;
                const float satNorm = 1.0f / std::tanh (satGain);
                const float wet = std::min (1.0f, clampedDrive / kDriveFadeIn);
                const float dry = 1.0f - wet;
                for (int i = 0; i < chunk; ++i)
                {
                    left[i] = dry * left[i] + wet * std::tanh (left[i] * satGain) * satNorm;
                    right[i] = dry * right[i] + wet * std::tanh (right[i] * satGain) * satNorm;
                }
            }

            for (int i = 0; i < chunk; ++i)
            {
                const float gain = ampEnv.getNextSample() * velocity;
                left[i] *= gain;
                right[i] *= gain;
            }
        }
        else
        {
            stereoBuffer.clear (0, chunk);
        }

        if (stealTailSamplesRemaining > 0)
        {
            for (int i = 0; i < chunk && stealTailSamplesRemaining > 0; ++i)
            {
                const float fade = static_cast<float> (stealTailSamplesRemaining)
                                 / static_cast<float> (stealTailTotalSamples);
                left[i] += stealTailLeft * fade;
                right[i] += stealTailRight * fade;
                --stealTailSamplesRemaining;
            }
        }

        const int outChannels = outputBuffer.getNumChannels();
        const int outStart = startSample + processed;
        if (outChannels == 1)
        {
            outputBuffer.addFrom (0, outStart, left, chunk, 0.5f);
            outputBuffer.addFrom (0, outStart, right, chunk, 0.5f);
        }
        else if (outChannels >= 2)
        {
            outputBuffer.addFrom (0, outStart, left, chunk);
            outputBuffer.addFrom (1, outStart, right, chunk);
        }

        lastOutputLeft = left[chunk - 1];
        lastOutputRight = right[chunk - 1];

        if (active && ! ampEnv.isActive())
        {
            active = false;
            releasing = false;
            midiNote = -1;
            lastOutputLeft = 0.0f;
            lastOutputRight = 0.0f;
        }

        processed += chunk;
    }
}

void Voice::updateAdsrParameters (const SynthParameters& params) noexcept
{
    const float ampA = std::max (1.0f, params.ampAttackMs);
    const float ampD = std::max (1.0f, params.ampDecayMs);
    const float ampS = juce::jlimit (0.0f, 1.0f, params.ampSustain);
    const float ampR = std::max (2.0f, params.ampReleaseMs);

    if (! juce::approximatelyEqual (ampA, lastAmpAttackMs)
        || ! juce::approximatelyEqual (ampD, lastAmpDecayMs)
        || ! juce::approximatelyEqual (ampS, lastAmpSustain)
        || ! juce::approximatelyEqual (ampR, lastAmpReleaseMs))
    {
        lastAmpAttackMs = ampA;
        lastAmpDecayMs = ampD;
        lastAmpSustain = ampS;
        lastAmpReleaseMs = ampR;

        ampEnv.setParameters (juce::ADSR::Parameters {
            ampA * 0.001f,
            ampD * 0.001f,
            ampS,
            ampR * 0.001f
        });
    }

    const float fltA = std::max (1.0f, params.filterAttackMs);
    const float fltD = std::max (1.0f, params.filterDecayMs);
    const float fltS = juce::jlimit (0.0f, 1.0f, params.filterSustain);
    const float fltR = std::max (2.0f, params.filterReleaseMs);

    if (! juce::approximatelyEqual (fltA, lastFilterAttackMs)
        || ! juce::approximatelyEqual (fltD, lastFilterDecayMs)
        || ! juce::approximatelyEqual (fltS, lastFilterSustain)
        || ! juce::approximatelyEqual (fltR, lastFilterReleaseMs))
    {
        lastFilterAttackMs = fltA;
        lastFilterDecayMs = fltD;
        lastFilterSustain = fltS;
        lastFilterReleaseMs = fltR;

        filterEnv.setParameters (juce::ADSR::Parameters {
            fltA * 0.001f,
            fltD * 0.001f,
            fltS,
            fltR * 0.001f
        });
    }
}

float Voice::midiNoteToHz (int noteNumber) noexcept
{
    return 440.0f * std::pow (2.0f, static_cast<float> (noteNumber - 69) / 12.0f);
}

} // namespace nominalgain::dsp
