#include "dsp/SynthEngine.h"

#include <algorithm>
#include <cmath>

namespace nominalgain::dsp
{

namespace
{
constexpr double kSmoothingTimeSeconds = 0.015;
constexpr double kDelayTimeSmoothingSeconds = 0.08;
constexpr int kSubBlockSamples = 16;
constexpr float kSilenceThreshold = 1.0e-5f;

float clampTempo (float bpm) noexcept
{
    return juce::jlimit (40.0f, 300.0f, std::isfinite (bpm) ? bpm : 140.0f);
}

float targetLowCutHz (const SynthParameters& p) noexcept
{
    return juce::jlimit (20.0f, 1000.0f, p.reverbLowCutHz);
}

float clampPitchEnvSemitones (const SynthParameters& p) noexcept { return juce::jlimit (0.0f, 24.0f, p.pitchEnvSemitones); }
float clampPitchEnvDecayMs (const SynthParameters& p) noexcept { return juce::jlimit (5.0f, 150.0f, p.pitchEnvDecayMs); }
float clampLfoRateHz (const SynthParameters& p) noexcept { return juce::jlimit (0.2f, 15.0f, p.lfoRateHz); }
float clampLfoToPitchCents (const SynthParameters& p) noexcept { return juce::jlimit (0.0f, 50.0f, p.lfoToPitchCents); }
float clampLfoToFilterOct (const SynthParameters& p) noexcept { return juce::jlimit (0.0f, 1.5f, p.lfoToFilterOct); }

float targetSidechainAmount (const SynthParameters& p) noexcept
{
    return p.sidechainEnabled ? juce::jlimit (0.0f, 0.85f, p.sidechainDepth) : 0.0f;
}
} // namespace

void SynthEngine::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    maximumBlockSize = maxBlockSize > 0 ? maxBlockSize : 512;

    for (auto& voice : voices)
        voice.prepare (sampleRate, std::min (maximumBlockSize, kSubBlockSamples));

    reverb.setSampleRate (sampleRate);
    reverbScratchBuffer.setSize (2, maximumBlockSize, false, false, true);
    reverbLowCut.prepare ({ sampleRate, static_cast<juce::uint32> (maximumBlockSize), 2u });
    reverbLowCut.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    reverbLowCut.setResonance (0.70710678f);
    reverbLowCut.setCutoffFrequency (targetLowCutHz (parameters));
    lastReverbSize = -1.0f;
    updateReverbParameters (parameters.reverbSize);

    // Delay lines: up to maxDelaySeconds (2 s at 96 kHz = 192000 samples per side) + interpolation headroom.
    delayLineLength = static_cast<int> (std::ceil (maxDelaySeconds * sampleRate)) + 4;
    delayLineLeft.assign (static_cast<size_t> (delayLineLength), 0.0f);
    delayLineRight.assign (static_cast<size_t> (delayLineLength), 0.0f);
    // ~6 kHz one-pole low-pass in the feedback path: each repeat gets a little darker.
    delayDampCoeff = static_cast<float> (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 6000.0 / sampleRate));
    // ~1.5 ms one-pole on the sidechain gain.
    sidechainGainCoeff = static_cast<float> (1.0 - std::exp (-1.0 / (0.0015 * sampleRate)));

    for (auto* s : { &resonanceSmoother, &filterEnvAmountSmoother, &driveSmoother, &unisonDetuneSmoother, &stereoSpreadSmoother,
                     &pitchEnvAmountSmoother, &lfoRateSmoother, &lfoToPitchSmoother, &lfoToFilterSmoother,
                     &reverbSendSmoother, &reverbMixSmoother, &dryDuckSmoother, &delaySendSmoother,
                     &delayMixSmoother, &delayFeedbackSmoother, &sidechainAmountSmoother, &outputGainSmoother })
        s->reset (sampleRate, kSmoothingTimeSeconds);
    cutoffSmoother.reset (sampleRate, kSmoothingTimeSeconds);
    reverbLowCutSmoother.reset (sampleRate, kSmoothingTimeSeconds);
    delayTimeSmoother.reset (sampleRate, kDelayTimeSmoothingSeconds);

    cutoffSmoother.setCurrentAndTargetValue (juce::jlimit (20.0f, 20000.0f, parameters.cutoffHz));
    resonanceSmoother.setCurrentAndTargetValue (juce::jlimit (0.0f, 0.95f, parameters.resonance));
    filterEnvAmountSmoother.setCurrentAndTargetValue (juce::jlimit (-4.0f, 6.0f, parameters.filterEnvOctaves));
    driveSmoother.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, parameters.drive));
    unisonDetuneSmoother.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, parameters.unisonDetune));
    stereoSpreadSmoother.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, parameters.stereoSpread));
    pitchEnvAmountSmoother.setCurrentAndTargetValue (clampPitchEnvSemitones (parameters));
    lfoRateSmoother.setCurrentAndTargetValue (clampLfoRateHz (parameters));
    lfoToPitchSmoother.setCurrentAndTargetValue (clampLfoToPitchCents (parameters));
    lfoToFilterSmoother.setCurrentAndTargetValue (clampLfoToFilterOct (parameters));
    reverbSendSmoother.setCurrentAndTargetValue (parameters.reverbEnabled ? 1.0f : 0.0f);
    reverbMixSmoother.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, parameters.reverbMix));
    dryDuckSmoother.setCurrentAndTargetValue (parameters.reverbEnabled ? juce::jlimit (0.0f, 1.0f, parameters.reverbMix) : 0.0f);
    reverbLowCutSmoother.setCurrentAndTargetValue (targetLowCutHz (parameters));
    delaySendSmoother.setCurrentAndTargetValue (parameters.delayEnabled ? 1.0f : 0.0f);
    delayMixSmoother.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, parameters.delayMix));
    delayFeedbackSmoother.setCurrentAndTargetValue (juce::jlimit (0.0f, 0.85f, parameters.delayFeedback));
    delayTimeSmoother.setCurrentAndTargetValue (static_cast<float> (computeDelaySamples (parameters)));
    sidechainAmountSmoother.setCurrentAndTargetValue (targetSidechainAmount (parameters));
    outputGainSmoother.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (parameters.outputGainDb, -100.0f));

    reset();
}

void SynthEngine::reset() noexcept
{
    noteSequenceCounter = 0;
    for (auto& voice : voices)
        voice.reset();
    reverb.reset();
    reverbScratchBuffer.clear();
    reverbLowCut.reset();
    reverbTailSilent = true;

    std::fill (delayLineLeft.begin(), delayLineLeft.end(), 0.0f);
    std::fill (delayLineRight.begin(), delayLineRight.end(), 0.0f);
    delayWriteIndex = 0;
    delayDampLeft = 0.0f;
    delayDampRight = 0.0f;
    delaySilentSamples = 0;
    delayTailSilent = true;

    beatPhase = 0.0;
    hasPendingBeatPosition = false;
    sidechainGain = 1.0f;
    lfoPhase = 0.0;
}

double SynthEngine::computeDelaySamples (const SynthParameters& params) const noexcept
{
    const double beatSeconds = 60.0 / static_cast<double> (clampTempo (params.tempoBpm));
    const double samples = delayDivisionBeats (params.delayDivision) * beatSeconds * sampleRate;
    const double maxSamples = std::max (2.0, static_cast<double> (delayLineLength) - 3.0);
    return juce::jlimit (1.0, maxSamples, samples);
}

void SynthEngine::setParameters (const SynthParameters& newParameters) noexcept
{
    parameters = newParameters;
    parameters.unisonVoices = juce::jlimit (1, Voice::maxUnisonVoices, parameters.unisonVoices);
    parameters.tempoBpm = clampTempo (parameters.tempoBpm);

    const float clampedCutoff = juce::jlimit (20.0f, 20000.0f, parameters.cutoffHz);
    const float clampedRes = juce::jlimit (0.0f, 0.95f, parameters.resonance);
    const float clampedEnvOct = juce::jlimit (-4.0f, 6.0f, parameters.filterEnvOctaves);
    const float clampedMix = juce::jlimit (0.0f, 1.0f, parameters.reverbMix);
    const float targetGain = juce::Decibels::decibelsToGain (
        juce::jlimit (-60.0f, 6.0f, parameters.outputGainDb), -60.0f);

    cutoffSmoother.setTargetValue (clampedCutoff);
    resonanceSmoother.setTargetValue (clampedRes);
    filterEnvAmountSmoother.setTargetValue (clampedEnvOct);
    driveSmoother.setTargetValue (juce::jlimit (0.0f, 1.0f, parameters.drive));
    unisonDetuneSmoother.setTargetValue (juce::jlimit (0.0f, 1.0f, parameters.unisonDetune));
    stereoSpreadSmoother.setTargetValue (juce::jlimit (0.0f, 1.0f, parameters.stereoSpread));
    pitchEnvAmountSmoother.setTargetValue (clampPitchEnvSemitones (parameters));
    lfoRateSmoother.setTargetValue (clampLfoRateHz (parameters));
    lfoToPitchSmoother.setTargetValue (clampLfoToPitchCents (parameters));
    lfoToFilterSmoother.setTargetValue (clampLfoToFilterOct (parameters));
    reverbSendSmoother.setTargetValue (parameters.reverbEnabled ? 1.0f : 0.0f);
    reverbMixSmoother.setTargetValue (clampedMix);
    dryDuckSmoother.setTargetValue (parameters.reverbEnabled ? clampedMix : 0.0f);
    reverbLowCutSmoother.setTargetValue (targetLowCutHz (parameters));
    delaySendSmoother.setTargetValue (parameters.delayEnabled ? 1.0f : 0.0f);
    delayMixSmoother.setTargetValue (juce::jlimit (0.0f, 1.0f, parameters.delayMix));
    delayFeedbackSmoother.setTargetValue (juce::jlimit (0.0f, 0.85f, parameters.delayFeedback));
    if (delayLineLength > 0)
        delayTimeSmoother.setTargetValue (static_cast<float> (computeDelaySamples (parameters)));
    sidechainAmountSmoother.setTargetValue (targetSidechainAmount (parameters));
    outputGainSmoother.setTargetValue (targetGain);

    updateReverbParameters (parameters.reverbSize);
}

void SynthEngine::setBeatPosition (double quarterNotes) noexcept
{
    if (std::isfinite (quarterNotes))
    {
        pendingBeatPosition = quarterNotes;
        hasPendingBeatPosition = true;
    }
}

void SynthEngine::updateReverbParameters (float roomSize) noexcept
{
    const float clampedSize = juce::jlimit (0.0f, 1.0f, roomSize);
    if (juce::approximatelyEqual (clampedSize, lastReverbSize))
        return;

    lastReverbSize = clampedSize;

    juce::Reverb::Parameters rp;
    rp.roomSize = clampedSize;
    rp.damping = 0.30f;    // slightly brighter, airy tail; the low-cut keeps the low end clean
    rp.wetLevel = 0.3333f; // scaled x3 inside juce::Reverb -> ~1.0 wet gain
    rp.dryLevel = 0.0f;
    rp.width = 0.90f;
    rp.freezeMode = 0.0f;
    reverb.setParameters (rp);
}

void SynthEngine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midiMessages) noexcept
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples <= 0 || numChannels <= 0)
        return;

    buffer.clear();

    const float pitchEnvDecayMs = clampPitchEnvDecayMs (parameters);

    auto midiIt = midiMessages.cbegin();
    const auto midiEnd = midiMessages.cend();

    int sampleCursor = 0;
    while (sampleCursor < numSamples)
    {
        while (midiIt != midiEnd && (*midiIt).samplePosition <= sampleCursor)
        {
            handleMidiMessage ((*midiIt).getMessage());
            ++midiIt;
        }

        int nextBoundary = numSamples;
        if (midiIt != midiEnd)
            nextBoundary = std::min (nextBoundary, (*midiIt).samplePosition);

        while (sampleCursor < nextBoundary)
        {
            const int chunk = std::min (nextBoundary - sampleCursor, kSubBlockSamples);

            const float cutoff = cutoffSmoother.getNextValue();
            const float res = resonanceSmoother.getNextValue();
            const float envOct = filterEnvAmountSmoother.getNextValue();
            const float drive = driveSmoother.getNextValue();
            const float detune = unisonDetuneSmoother.getNextValue();
            const float spread = stereoSpreadSmoother.getNextValue();
            const float lfoRate = lfoRateSmoother.getNextValue();

            VoiceModulation modulation;
            modulation.pitchEnvSemitones = pitchEnvAmountSmoother.getNextValue();
            modulation.lfoToPitchCents = lfoToPitchSmoother.getNextValue();
            modulation.lfoToFilterOct = lfoToFilterSmoother.getNextValue();
            modulation.pitchEnvDecayFactor = static_cast<float> (
                std::exp (-static_cast<double> (chunk) / (0.001 * static_cast<double> (pitchEnvDecayMs) * sampleRate)));

            // Sine LFO: value at the sub-block's midpoint; the phase accumulates, so rate changes never jump.
            const double lfoIncrement = static_cast<double> (lfoRate) * static_cast<double> (chunk) / sampleRate;
            modulation.lfoValue = static_cast<float> (
                std::sin (juce::MathConstants<double>::twoPi * (lfoPhase + 0.5 * lfoIncrement)));
            lfoPhase += lfoIncrement;
            lfoPhase -= std::floor (lfoPhase);

            if (chunk > 1)
            {
                cutoffSmoother.skip (chunk - 1);
                resonanceSmoother.skip (chunk - 1);
                filterEnvAmountSmoother.skip (chunk - 1);
                driveSmoother.skip (chunk - 1);
                unisonDetuneSmoother.skip (chunk - 1);
                stereoSpreadSmoother.skip (chunk - 1);
                pitchEnvAmountSmoother.skip (chunk - 1);
                lfoRateSmoother.skip (chunk - 1);
                lfoToPitchSmoother.skip (chunk - 1);
                lfoToFilterSmoother.skip (chunk - 1);
            }

            for (auto& voice : voices)
                voice.renderAndAdd (buffer, sampleCursor, chunk, parameters, cutoff, res, envOct, detune, spread, drive, modulation);

            sampleCursor += chunk;
        }
    }

    while (midiIt != midiEnd)
    {
        handleMidiMessage ((*midiIt).getMessage());
        ++midiIt;
    }

    processDelay (buffer, numSamples);
    processReverb (buffer, numSamples);
    processSidechain (buffer, numSamples);

    // Apply master output gain after the FX so tails scale with output gain cleanly.
    if (outputGainSmoother.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float gain = outputGainSmoother.getNextValue();
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.setSample (ch, i, buffer.getSample (ch, i) * gain);
        }
    }
    else
    {
        const float gain = outputGainSmoother.getCurrentValue();
        buffer.applyGain (0, numSamples, gain);
    }
}

void SynthEngine::processDelay (juce::AudioBuffer<float>& buffer, int numSamples) noexcept
{
    const bool idle = ! parameters.delayEnabled && delayTailSilent
                      && ! delaySendSmoother.isSmoothing() && delaySendSmoother.getCurrentValue() <= 0.0f;
    if (idle || delayLineLength <= 0)
    {
        delayMixSmoother.skip (numSamples);
        delayFeedbackSmoother.skip (numSamples);
        delayTimeSmoother.skip (numSamples);
        return;
    }

    const int numChannels = buffer.getNumChannels();
    float* left = buffer.getWritePointer (0);
    float* right = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;
    const int length = delayLineLength;

    for (int i = 0; i < numSamples; ++i)
    {
        const float send = delaySendSmoother.getNextValue();
        const float mix = delayMixSmoother.getNextValue();
        const float feedback = delayFeedbackSmoother.getNextValue();
        const float delaySamples = delayTimeSmoother.getNextValue();

        const float dryL = left[i];
        const float dryR = right != nullptr ? right[i] : dryL;
        const float input = 0.5f * (dryL + dryR) * send;

        // Fractional (linear-interpolated) read so tempo changes glide instead of clicking.
        float readPos = static_cast<float> (delayWriteIndex) - delaySamples;
        if (readPos < 0.0f)
            readPos += static_cast<float> (length);
        const int i0 = static_cast<int> (readPos);
        const int i1 = (i0 + 1) % length;
        const float frac = readPos - static_cast<float> (i0);
        const auto s0 = static_cast<size_t> (i0);
        const auto s1 = static_cast<size_t> (i1);
        const float readL = delayLineLeft[s0] + frac * (delayLineLeft[s1] - delayLineLeft[s0]);
        const float readR = delayLineRight[s0] + frac * (delayLineRight[s1] - delayLineRight[s0]);

        delayDampLeft += delayDampCoeff * (readL - delayDampLeft);
        delayDampRight += delayDampCoeff * (readR - delayDampRight);

        // Ping-pong: the input enters the left line, each repeat crosses to the other side.
        const float writeL = input + feedback * delayDampRight;
        const float writeR = feedback * delayDampLeft;
        delayLineLeft[static_cast<size_t> (delayWriteIndex)] = writeL;
        delayLineRight[static_cast<size_t> (delayWriteIndex)] = writeR;
        if (++delayWriteIndex >= length)
            delayWriteIndex = 0;

        if (right != nullptr)
        {
            left[i] = dryL + readL * mix;
            right[i] = dryR + readR * mix;
        }
        else
        {
            left[i] = dryL + 0.5f * (readL + readR) * mix;
        }

        const float level = std::max (std::max (std::abs (readL), std::abs (readR)),
                                      std::max (std::abs (writeL), std::abs (writeR)));
        delaySilentSamples = level < kSilenceThreshold ? delaySilentSamples + 1 : 0;
    }

    // Silent once nothing audible was read or written for longer than the delay time
    // (so nothing audible can still be waiting in the line).
    delayTailSilent = delaySendSmoother.getCurrentValue() <= 0.0f
                      && delaySilentSamples > static_cast<int> (delayTimeSmoother.getCurrentValue()) + 1;
    if (delayTailSilent)
    {
        delayDampLeft = 0.0f;
        delayDampRight = 0.0f;
    }
}

void SynthEngine::processReverb (juce::AudioBuffer<float>& buffer, int numSamples) noexcept
{
    const int numChannels = buffer.getNumChannels();

    // Reverb fully off and its tail has decayed: skip the reverb entirely (dry ducking is 0 then).
    const bool reverbIdle = ! parameters.reverbEnabled && reverbTailSilent
                            && ! reverbSendSmoother.isSmoothing() && ! dryDuckSmoother.isSmoothing();
    if (reverbIdle)
    {
        reverbMixSmoother.skip (numSamples);
        reverbLowCutSmoother.skip (numSamples);
        return;
    }

    // Apply stereo reverb across chunks bounded by pre-allocated reverbScratchBuffer.
    int reverbOffset = 0;
    while (reverbOffset < numSamples)
    {
        const int chunk = std::min (numSamples - reverbOffset, maximumBlockSize);

        for (int ch = 0; ch < 2; ++ch)
        {
            const int srcCh = std::min (ch, numChannels - 1);
            reverbScratchBuffer.copyFrom (ch, 0, buffer, srcCh, reverbOffset, chunk);
        }

        // Crossfade send gain so toggling reverb on/off never clicks and lets tail ring out naturally.
        if (reverbSendSmoother.isSmoothing())
        {
            for (int i = 0; i < chunk; ++i)
            {
                const float send = reverbSendSmoother.getNextValue();
                reverbScratchBuffer.setSample (0, i, reverbScratchBuffer.getSample (0, i) * send);
                reverbScratchBuffer.setSample (1, i, reverbScratchBuffer.getSample (1, i) * send);
            }
        }
        else
        {
            const float send = reverbSendSmoother.getCurrentValue();
            reverbScratchBuffer.applyGain (0, chunk, send);
        }

        reverb.processStereo (reverbScratchBuffer.getWritePointer (0),
                              reverbScratchBuffer.getWritePointer (1),
                              chunk);

        // Low-cut on the wet return keeps the low end clean while the tail stays bright.
        reverbLowCut.setCutoffFrequency (reverbLowCutSmoother.getNextValue());
        if (chunk > 1)
            reverbLowCutSmoother.skip (chunk - 1);
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* wet = reverbScratchBuffer.getWritePointer (ch);
            for (int i = 0; i < chunk; ++i)
                wet[i] = reverbLowCut.processSample (ch, wet[i]);
        }
        reverbLowCut.snapToZero();

        // Once the send is closed, watch the wet output until it has decayed below -100 dBFS.
        reverbTailSilent = ! reverbSendSmoother.isSmoothing()
                           && reverbSendSmoother.getCurrentValue() <= 0.0f
                           && reverbScratchBuffer.getMagnitude (0, chunk) < kSilenceThreshold;

        // Dry ducking follows mix only while reverb is enabled, so "off" leaves the dry signal untouched
        // while the wet tail (send already faded out) keeps ringing at the current mix.
        if (reverbMixSmoother.isSmoothing() || dryDuckSmoother.isSmoothing())
        {
            for (int i = 0; i < chunk; ++i)
            {
                const float mix = reverbMixSmoother.getNextValue();
                const float dryScale = 1.0f - 0.35f * dryDuckSmoother.getNextValue();
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    const int revCh = std::min (ch, 1);
                    const float dry = buffer.getSample (ch, reverbOffset + i);
                    const float wet = reverbScratchBuffer.getSample (revCh, i);
                    buffer.setSample (ch, reverbOffset + i, dry * dryScale + wet * mix);
                }
            }
        }
        else
        {
            const float mix = reverbMixSmoother.getCurrentValue();
            const float duck = dryDuckSmoother.getCurrentValue();
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const int revCh = std::min (ch, 1);
                if (duck > 1.0e-5f)
                    buffer.applyGain (ch, reverbOffset, chunk, 1.0f - 0.35f * duck);
                if (mix > 1.0e-5f)
                    buffer.addFrom (ch, reverbOffset, reverbScratchBuffer, revCh, 0, chunk, mix);
            }
        }

        reverbOffset += chunk;
    }
}

float SynthEngine::sidechainDuckShape (double phase, double beatSeconds) const noexcept
{
    // Kick-like duck: ~5 ms smooth dip at the beat onset, smooth recovery over half a beat.
    const double t = phase * beatSeconds;
    const double attack = std::min (0.005, 0.1 * beatSeconds);
    if (t < attack)
    {
        const double x = t / attack;
        return static_cast<float> (x * x * (3.0 - 2.0 * x));
    }

    const double release = 0.5 * beatSeconds;
    const double r = std::min (1.0, (t - attack) / release);
    return static_cast<float> (1.0 - r * r * (3.0 - 2.0 * r));
}

void SynthEngine::processSidechain (juce::AudioBuffer<float>& buffer, int numSamples) noexcept
{
    if (hasPendingBeatPosition)
    {
        beatPhase = pendingBeatPosition - std::floor (pendingBeatPosition);
        hasPendingBeatPosition = false;
    }

    const double beatSeconds = 60.0 / static_cast<double> (parameters.tempoBpm);
    const double phaseIncrement = 1.0 / (beatSeconds * sampleRate);

    const bool idle = ! sidechainAmountSmoother.isSmoothing()
                      && sidechainAmountSmoother.getCurrentValue() <= 0.0f
                      && sidechainGain >= 0.99999f;
    if (idle)
    {
        sidechainGain = 1.0f;
        const double advanced = beatPhase + phaseIncrement * static_cast<double> (numSamples);
        beatPhase = advanced - std::floor (advanced);
        return;
    }

    const int numChannels = buffer.getNumChannels();
    for (int i = 0; i < numSamples; ++i)
    {
        const float amount = sidechainAmountSmoother.getNextValue();
        const float target = 1.0f - amount * sidechainDuckShape (beatPhase, beatSeconds);
        sidechainGain += sidechainGainCoeff * (target - sidechainGain);

        for (int ch = 0; ch < numChannels; ++ch)
            buffer.setSample (ch, i, buffer.getSample (ch, i) * sidechainGain);

        beatPhase += phaseIncrement;
        if (beatPhase >= 1.0)
            beatPhase -= 1.0;
    }
}

int SynthEngine::getActiveVoiceCount() const noexcept
{
    int count = 0;
    for (const auto& voice : voices)
    {
        if (voice.isActive())
            ++count;
    }
    return count;
}

void SynthEngine::handleMidiMessage (const juce::MidiMessage& message) noexcept
{
    if (message.isNoteOn())
        triggerNoteOn (message.getNoteNumber(), message.getFloatVelocity());
    else if (message.isNoteOff())
        triggerNoteOff (message.getNoteNumber());
    else if (message.isAllNotesOff() || message.isAllSoundOff())
        allNotesOff();
}

void SynthEngine::triggerNoteOn (int midiNote, float velocity) noexcept
{
    if (velocity <= 0.0f)
    {
        triggerNoteOff (midiNote);
        return;
    }

    auto& voice = selectVoiceForNote (midiNote);
    voice.noteOn (midiNote, velocity, ++noteSequenceCounter, parameters);
}

void SynthEngine::triggerNoteOff (int midiNote) noexcept
{
    for (auto& voice : voices)
    {
        if (voice.isActive() && ! voice.isReleasing() && voice.getMidiNote() == midiNote)
            voice.noteOff();
    }
}

void SynthEngine::allNotesOff() noexcept
{
    for (auto& voice : voices)
        voice.noteOff();
}

Voice& SynthEngine::selectVoiceForNote (int midiNote) noexcept
{
    for (auto& voice : voices)
    {
        if (voice.isActive() && voice.getMidiNote() == midiNote)
            return voice;
    }

    for (auto& voice : voices)
    {
        if (! voice.isActive())
            return voice;
    }

    Voice* oldestReleasing = nullptr;
    Voice* oldestActive = &voices[0];

    for (auto& voice : voices)
    {
        if (voice.isReleasing())
        {
            if (oldestReleasing == nullptr || voice.getStartOrder() < oldestReleasing->getStartOrder())
                oldestReleasing = &voice;
        }

        if (voice.getStartOrder() < oldestActive->getStartOrder())
            oldestActive = &voice;
    }

    return oldestReleasing != nullptr ? *oldestReleasing : *oldestActive;
}

} // namespace nominalgain::dsp
