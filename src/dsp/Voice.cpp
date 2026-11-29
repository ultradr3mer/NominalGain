#include "dsp/Voice.h"

#include <algorithm>
#include <cmath>

namespace nominalgain::dsp
{

void Voice::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    maximumBlockSize = maxBlockSize > 0 ? maxBlockSize : 512;

    oscillator.prepare (sampleRate);
    ampEnv.setSampleRate (sampleRate);

    const juce::dsp::ProcessSpec monoSpec {
        sampleRate,
        static_cast<juce::uint32> (maximumBlockSize),
        1u
    };

    ladderFilter.prepare (monoSpec);
    ladderFilter.setMode (juce::dsp::LadderFilterMode::LPF24);
    ladderFilter.setDrive (1.0f);

    svfFilter.prepare (monoSpec);
    svfFilter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);

    monoBuffer.setSize (1, maximumBlockSize, false, false, true);
    stealTailTotalSamples = std::max (16, static_cast<int> (std::round (0.002 * sampleRate)));

    reset();
}

void Voice::reset() noexcept
{
    oscillator.reset (0.0);
    ladderFilter.reset();
    svfFilter.reset();
    ampEnv.reset();

    active = false;
    releasing = false;
    midiNote = -1;
    velocity = 0.0f;
    lastOutputSample = 0.0f;
    stealTailSample = 0.0f;
    stealTailSamplesRemaining = 0;
}

void Voice::noteOn (int newMidiNote, float newVelocity, std::uint64_t newStartOrder,
                    const SynthParameters& params) noexcept
{
    if (active && std::abs (lastOutputSample) > 1.0e-6f)
    {
        stealTailSample = lastOutputSample;
        stealTailSamplesRemaining = stealTailTotalSamples;
    }

    midiNote = newMidiNote;
    velocity = juce::jlimit (0.0f, 1.0f, newVelocity);
    startOrder = newStartOrder;
    active = true;
    releasing = false;

    oscillator.reset (0.0);
    oscillator.setWaveform (params.waveform);
    oscillator.setFrequency (midiNoteToHz (midiNote));

    ladderFilter.reset();
    svfFilter.reset();
    currentFilterType = params.filterType;

    ampEnv.reset();
    lastAttackMs = -1.0f;
    updateAdsrParameters (params);
    ampEnv.noteOn();
}

void Voice::noteOff() noexcept
{
    if (! active || releasing)
        return;

    releasing = true;
    ampEnv.noteOff();
}

void Voice::applyParameters (const SynthParameters& params, float cutoffHz, float resonanceNorm) noexcept
{
    oscillator.setWaveform (params.waveform);
    currentFilterType = params.filterType;

    const float clampedCutoff = juce::jlimit (20.0f, static_cast<float> (sampleRate * 0.45), cutoffHz);
    const float clampedRes = juce::jlimit (0.0f, 0.95f, resonanceNorm);

    ladderFilter.setCutoffFrequencyHz (clampedCutoff);
    ladderFilter.setResonance (clampedRes);

    // Map normalized resonance [0, 0.95] to SVF Q [0.707, 6.0].
    const float svfQ = 0.70710678f + clampedRes * 5.5f;
    svfFilter.setCutoffFrequency (clampedCutoff);
    svfFilter.setResonance (svfQ);

    if (! active)
        updateAdsrParameters (params);
}

void Voice::renderAndAdd (juce::AudioBuffer<float>& outputBuffer,
                          int startSample,
                          int numSamples,
                          const SynthParameters& params,
                          float cutoffHz,
                          float resonanceNorm) noexcept
{
    if ((! active && stealTailSamplesRemaining <= 0) || numSamples <= 0)
        return;

    applyParameters (params, cutoffHz, resonanceNorm);

    int processed = 0;
    while (processed < numSamples)
    {
        const int chunk = std::min (numSamples - processed, maximumBlockSize);
        auto* mono = monoBuffer.getWritePointer (0);

        if (active)
        {
            for (int i = 0; i < chunk; ++i)
                mono[i] = oscillator.nextSample();

            juce::dsp::AudioBlock<float> block (monoBuffer);
            auto subBlock = block.getSubBlock (0, static_cast<size_t> (chunk));
            juce::dsp::ProcessContextReplacing<float> context (subBlock);

            if (currentFilterType == FilterType::ladder)
                ladderFilter.process (context);
            else
                svfFilter.process (context);

            ampEnv.applyEnvelopeToBuffer (monoBuffer, 0, chunk);

            for (int i = 0; i < chunk; ++i)
                mono[i] *= velocity;
        }
        else
        {
            monoBuffer.clear (0, chunk);
        }

        if (stealTailSamplesRemaining > 0)
        {
            for (int i = 0; i < chunk && stealTailSamplesRemaining > 0; ++i)
            {
                const float fade = static_cast<float> (stealTailSamplesRemaining)
                                 / static_cast<float> (stealTailTotalSamples);
                mono[i] += stealTailSample * fade;
                --stealTailSamplesRemaining;
            }
        }

        const int outChannels = outputBuffer.getNumChannels();
        for (int ch = 0; ch < outChannels; ++ch)
            outputBuffer.addFrom (ch, startSample + processed, mono, chunk);

        lastOutputSample = mono[chunk - 1];

        if (active && ! ampEnv.isActive())
        {
            active = false;
            releasing = false;
            midiNote = -1;
            lastOutputSample = 0.0f;
        }

        processed += chunk;
    }
}

void Voice::updateAdsrParameters (const SynthParameters& params) noexcept
{
    const float attackMs = std::max (1.0f, params.ampAttackMs);
    const float decayMs = std::max (1.0f, params.ampDecayMs);
    const float sustain = juce::jlimit (0.0f, 1.0f, params.ampSustain);
    const float releaseMs = std::max (2.0f, params.ampReleaseMs);

    if (juce::approximatelyEqual (attackMs, lastAttackMs)
        && juce::approximatelyEqual (decayMs, lastDecayMs)
        && juce::approximatelyEqual (sustain, lastSustain)
        && juce::approximatelyEqual (releaseMs, lastReleaseMs))
    {
        return;
    }

    lastAttackMs = attackMs;
    lastDecayMs = decayMs;
    lastSustain = sustain;
    lastReleaseMs = releaseMs;

    ampEnv.setParameters (juce::ADSR::Parameters {
        attackMs * 0.001f,
        decayMs * 0.001f,
        sustain,
        releaseMs * 0.001f
    });
}

float Voice::midiNoteToHz (int noteNumber) noexcept
{
    return 440.0f * std::pow (2.0f, static_cast<float> (noteNumber - 69) / 12.0f);
}

} // namespace nominalgain::dsp
