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

    cutoffSmoother.reset (sampleRate, kSmoothingTimeSeconds);
    resonanceSmoother.reset (sampleRate, kSmoothingTimeSeconds);
    filterEnvAmountSmoother.reset (sampleRate, kSmoothingTimeSeconds);
    outputGainSmoother.reset (sampleRate, kSmoothingTimeSeconds);

    cutoffSmoother.setCurrentAndTargetValue (juce::jlimit (20.0f, 20000.0f, parameters.cutoffHz));
    resonanceSmoother.setCurrentAndTargetValue (juce::jlimit (0.0f, 0.95f, parameters.resonance));
    filterEnvAmountSmoother.setCurrentAndTargetValue (juce::jlimit (-4.0f, 6.0f, parameters.filterEnvOctaves));
    outputGainSmoother.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (parameters.outputGainDb, -100.0f));

    reset();
}

void SynthEngine::reset() noexcept
{
    noteSequenceCounter = 0;
    for (auto& voice : voices)
        voice.reset();
}

void SynthEngine::setParameters (const SynthParameters& newParameters) noexcept
{
    parameters = newParameters;

    const float clampedCutoff = juce::jlimit (20.0f, 20000.0f, parameters.cutoffHz);
    const float clampedRes = juce::jlimit (0.0f, 0.95f, parameters.resonance);
    const float clampedEnvOct = juce::jlimit (-4.0f, 6.0f, parameters.filterEnvOctaves);
    const float targetGain = juce::Decibels::decibelsToGain (
        juce::jlimit (-60.0f, 6.0f, parameters.outputGainDb), -60.0f);

    cutoffSmoother.setTargetValue (clampedCutoff);
    resonanceSmoother.setTargetValue (clampedRes);
    filterEnvAmountSmoother.setTargetValue (clampedEnvOct);
    outputGainSmoother.setTargetValue (targetGain);
}

void SynthEngine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midiMessages) noexcept
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0 || buffer.getNumChannels() <= 0)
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

            if (outputGainSmoother.isSmoothing())
            {
                for (int i = 0; i < chunk; ++i)
                {
                    const float gain = outputGainSmoother.getNextValue();
                    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                        buffer.setSample (ch, sampleCursor + i, buffer.getSample (ch, sampleCursor + i) * gain);
                }
            }
            else
            {
                const float gain = outputGainSmoother.getCurrentValue();
                buffer.applyGain (sampleCursor, chunk, gain);
            }

            sampleCursor += chunk;
        }
    }

    while (midiIt != midiEnd)
    {
        handleMidiMessage ((*midiIt).getMessage());
        ++midiIt;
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
