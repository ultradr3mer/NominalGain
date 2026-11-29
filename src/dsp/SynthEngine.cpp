#include "dsp/SynthEngine.h"

#include <algorithm>
#include <cmath>

namespace nominalgain::dsp
{

namespace
{
constexpr double kSmoothingTimeSeconds = 0.015;
constexpr int kSubBlockSamples = 16;
} // namespace

void SynthEngine::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    maximumBlockSize = maxBlockSize > 0 ? maxBlockSize : 512;

    for (auto& voice : voices)
        voice.prepare (sampleRate, std::min (maximumBlockSize, kSubBlockSamples));

    reverb.setSampleRate (sampleRate);
    reverbScratchBuffer.setSize (2, maximumBlockSize, false, false, true);
    lastReverbSize = -1.0f;
    updateReverbParameters (parameters.reverbSize);

    cutoffSmoother.reset (sampleRate, kSmoothingTimeSeconds);
    resonanceSmoother.reset (sampleRate, kSmoothingTimeSeconds);
    filterEnvAmountSmoother.reset (sampleRate, kSmoothingTimeSeconds);
    reverbSendSmoother.reset (sampleRate, kSmoothingTimeSeconds);
    reverbMixSmoother.reset (sampleRate, kSmoothingTimeSeconds);
    dryDuckSmoother.reset (sampleRate, kSmoothingTimeSeconds);
    outputGainSmoother.reset (sampleRate, kSmoothingTimeSeconds);

    cutoffSmoother.setCurrentAndTargetValue (juce::jlimit (20.0f, 20000.0f, parameters.cutoffHz));
    resonanceSmoother.setCurrentAndTargetValue (juce::jlimit (0.0f, 0.95f, parameters.resonance));
    filterEnvAmountSmoother.setCurrentAndTargetValue (juce::jlimit (-4.0f, 6.0f, parameters.filterEnvOctaves));
    reverbSendSmoother.setCurrentAndTargetValue (parameters.reverbEnabled ? 1.0f : 0.0f);
    reverbMixSmoother.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, parameters.reverbMix));
    dryDuckSmoother.setCurrentAndTargetValue (parameters.reverbEnabled ? juce::jlimit (0.0f, 1.0f, parameters.reverbMix) : 0.0f);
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
    reverbTailSilent = true;
}

void SynthEngine::setParameters (const SynthParameters& newParameters) noexcept
{
    parameters = newParameters;

    const float clampedCutoff = juce::jlimit (20.0f, 20000.0f, parameters.cutoffHz);
    const float clampedRes = juce::jlimit (0.0f, 0.95f, parameters.resonance);
    const float clampedEnvOct = juce::jlimit (-4.0f, 6.0f, parameters.filterEnvOctaves);
    const float clampedMix = juce::jlimit (0.0f, 1.0f, parameters.reverbMix);
    const float targetGain = juce::Decibels::decibelsToGain (
        juce::jlimit (-60.0f, 6.0f, parameters.outputGainDb), -60.0f);

    cutoffSmoother.setTargetValue (clampedCutoff);
    resonanceSmoother.setTargetValue (clampedRes);
    filterEnvAmountSmoother.setTargetValue (clampedEnvOct);
    reverbSendSmoother.setTargetValue (parameters.reverbEnabled ? 1.0f : 0.0f);
    reverbMixSmoother.setTargetValue (clampedMix);
    dryDuckSmoother.setTargetValue (parameters.reverbEnabled ? clampedMix : 0.0f);
    outputGainSmoother.setTargetValue (targetGain);

    updateReverbParameters (parameters.reverbSize);
}

void SynthEngine::updateReverbParameters (float roomSize) noexcept
{
    const float clampedSize = juce::jlimit (0.0f, 1.0f, roomSize);
    if (juce::approximatelyEqual (clampedSize, lastReverbSize))
        return;

    lastReverbSize = clampedSize;

    juce::Reverb::Parameters rp;
    rp.roomSize = clampedSize;
    rp.damping = 0.40f;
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
            if (chunk > 1)
            {
                cutoffSmoother.skip (chunk - 1);
                resonanceSmoother.skip (chunk - 1);
                filterEnvAmountSmoother.skip (chunk - 1);
            }

            for (auto& voice : voices)
                voice.renderAndAdd (buffer, sampleCursor, chunk, parameters, cutoff, res, envOct);

            sampleCursor += chunk;
        }
    }

    while (midiIt != midiEnd)
    {
        handleMidiMessage ((*midiIt).getMessage());
        ++midiIt;
    }

    // Reverb fully off and its tail has decayed: skip the reverb entirely (dry ducking is 0 then).
    const bool reverbIdle = ! parameters.reverbEnabled && reverbTailSilent
                            && ! reverbSendSmoother.isSmoothing() && ! dryDuckSmoother.isSmoothing();
    if (reverbIdle)
        reverbMixSmoother.skip (numSamples);

    // Apply stereo reverb across chunks bounded by pre-allocated reverbScratchBuffer.
    int reverbOffset = reverbIdle ? numSamples : 0;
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

        // Once the send is closed, watch the wet output until it has decayed below -100 dBFS.
        reverbTailSilent = ! reverbSendSmoother.isSmoothing()
                           && reverbSendSmoother.getCurrentValue() <= 0.0f
                           && reverbScratchBuffer.getMagnitude (0, chunk) < 1.0e-5f;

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

    // Apply master output gain after reverb so tail scales with output gain cleanly.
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
