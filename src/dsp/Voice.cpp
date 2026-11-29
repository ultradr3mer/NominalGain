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
    filterEnv.setSampleRate (sampleRate);
    ampEnv.setSampleRate (sampleRate);

    const juce::dsp::ProcessSpec monoSpec {
        sampleRate,
        static_cast<juce::uint32> (maximumBlockSize),
        1u
    };

    ladderFilter.prepare (sampleRate);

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
    filterEnv.reset();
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

void Voice::applyFilterParameters (FilterType filterType, float cutoffHz, float resonanceNorm) noexcept
{
    const float clampedCutoff = juce::jlimit (20.0f, static_cast<float> (sampleRate * 0.45), cutoffHz);
    const float clampedRes = juce::jlimit (0.0f, 0.95f, resonanceNorm);

    if (filterType == FilterType::ladder)
    {
        ladderFilter.setCutoffFrequencyHz (clampedCutoff);
        ladderFilter.setResonance (clampedRes);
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
                          float filterEnvOctaves) noexcept
{
    if ((! active && stealTailSamplesRemaining <= 0) || numSamples <= 0)
        return;

    oscillator.setWaveform (params.waveform);
    if (! active)
        updateAdsrParameters (params);

    const float velToFilter = juce::jlimit (0.0f, 1.0f, params.velocityToFilter);
    const float velScale = (1.0f - velToFilter) + velToFilter * velocity;

    int processed = 0;
    while (processed < numSamples)
    {
        const int chunk = std::min (numSamples - processed, maximumBlockSize);
        auto* mono = monoBuffer.getWritePointer (0);

        if (active)
        {
            for (int i = 0; i < chunk; ++i)
                mono[i] = oscillator.nextSample();

            // Advance filter envelope across the chunk and use midpoint value for smooth sweeps.
            float envVal = 0.0f;
            const int midIndex = chunk / 2;
            for (int i = 0; i < chunk; ++i)
            {
                const float s = filterEnv.getNextSample();
                if (i == midIndex)
                    envVal = s;
            }

            const float modOctaves = filterEnvOctaves * envVal * velScale;
            const float modulatedCutoff = baseCutoffHz * std::exp2 (modOctaves);
            applyFilterParameters (params.filterType, modulatedCutoff, resonanceNorm);

            if (params.filterType == FilterType::ladder)
            {
                for (int i = 0; i < chunk; ++i)
                    mono[i] = ladderFilter.processSample (mono[i]);
            }
            else
            {
                juce::dsp::AudioBlock<float> block (monoBuffer);
                auto subBlock = block.getSubBlock (0, static_cast<size_t> (chunk));
                juce::dsp::ProcessContextReplacing<float> context (subBlock);
                svfFilter.process (context);
            }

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
